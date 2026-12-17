// Exercise the native V8 stack implementation on two QNX threads. Walk every
// generated Blink HTML character reference through the production search code.
#include "src/base/platform/platform.h"
#include "src/base/page-allocator.h"
#include "third_party/blink/renderer/core/html/parser/html_entity_search.h"
#include "third_party/blink/renderer/core/html/parser/html_entity_table.h"
#include <cstdio>
#include <pthread.h>
#include <unistd.h>

using v8::base::OS;
using v8::base::Stack;
static bool stack_ok() {
  const auto current = Stack::GetCurrentStackPosition().value;
  const auto high = Stack::GetStackStart().value;
  return high > current && high - current < 64 * 1024 * 1024 &&
         OS::GetCurrentThreadId() == pthread_self() &&
         OS::GetCurrentProcessId() == getpid();
}
static void* check_thread(void* result) {
  *static_cast<bool*>(result) = stack_ok();
  return nullptr;
}
int main() {
  static_assert(sizeof(void*) == 8);
  if (!stack_ok() || v8::base::PageAllocator().AllocatePageSize() != size_t(sysconf(_SC_PAGESIZE))) return 1;
  bool other = false;
  pthread_t thread;
  if (pthread_create(&thread,nullptr,check_thread,&other) ||
      pthread_join(thread,nullptr) || !other) return 2;
  using Table = blink::HTMLEntityTable;
  unsigned count=0;
  for (auto* it=Table::FirstEntry(); it<=Table::LastEntry(); ++it) {
    blink::HTMLEntitySearch search;
    const auto* text=Table::EntityString(*it);
    for (unsigned j=0; j<it->length; ++j) {
      if (!search.IsEntityPrefix()) return 3;
      search.Advance(text[j]);
    }
    if (search.MostRecentMatch()!=it || search.CurrentLength()!=it->length) return 4;
    ++count;
  }
  blink::HTMLEntitySearch invalid;
  invalid.Advance('?');
  if (count!=2231 || invalid.IsEntityPrefix() || invalid.MostRecentMatch()) return 5;
  std::printf("PASS V8 thread IDs and stack bounds, %u Blink entity names\n",count);
  return 0;
}

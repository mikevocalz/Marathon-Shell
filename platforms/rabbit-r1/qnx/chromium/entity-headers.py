"""Prepare two standalone headers for an early QNX ABI check without Oilpan.

The full renderer uses its own original headers. Replace only the allocator
annotations, character typedefs and DCHECK dependencies in this test's overlay.
"""
from pathlib import Path
import sys

parser = Path("third_party/blink/renderer/core/html/parser")
dest = Path(sys.argv[1]) / parser
dest.mkdir(parents=True,exist_ok=True)
includes = """#include "third_party/blink/renderer/platform/wtf/allocator/allocator.h"
#include "third_party/blink/renderer/platform/wtf/text/wtf_string.h" """
includes = includes.rstrip()
for name in ("html_entity_search.h","html_entity_table.h"):
    text = (parser / name).read_text()
    if text.count(includes)!=1:
        raise SystemExit("Recheck Blink header dependencies for this revision")
    text = text.replace(includes, """#include <cassert>
#include <cstddef>
#include <cstdint>
using LChar = unsigned char;
using UChar = char16_t;
using UChar32 = int32_t;""")
    text = text.replace("STACK_ALLOCATED();","void* operator new(std::size_t) = delete;")
    text = text.replace("DISALLOW_NEW();","void* operator new(std::size_t) = delete;")
    text = text.replace("STATIC_ONLY(HTMLEntityTable);","HTMLEntityTable() = delete;")
    if name == "html_entity_search.h":
        text += """
#ifndef DCHECK
#define DCHECK(x) assert(x)
#define DCHECK_EQ(x,y) assert((x)==(y))
#endif
"""
    (dest / name).write_text(text)

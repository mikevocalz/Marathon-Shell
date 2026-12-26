// Isolated page process. The only protocol is one JSON record per line.
// No quickjs-libc, OS modules, native objects, dynamic imports or QML bindings.
#include "quickjs.h"
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <stddef.h>
#include <time.h>
#include <unistd.h>
#include "worker-identity.h"
#ifdef R1_WORKER_POLICY_ID
#include "worker-policy.h"
#elif defined(__QNXNTO__) && !defined(R1_ALLOW_UNCONFINED_JS_DEV)
#error "A production QNX worker requires a reviewed security policy"
#endif
#include "page.inc"

enum { record_limit = 4 * 1024 * 1024, heap_limit = 32 * 1024 * 1024 };
static char line[record_limit + 2];
static int64_t deadline;
static int64_t now_ms(void) {
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts)) _Exit(9);
    return (int64_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}
static int expired(JSContext *ctx, void *unused) {
    return now_ms() >= deadline;
}

// QNX lacks malloc_usable_size in QuickJS. Keep accurate sizes for the heap cap.
typedef union { max_align_t align; size_t bytes; } Header;
static void *resize(void *opaque, void *ptr, size_t size) {
    Header *old = ptr ? (Header *)ptr - 1 : NULL;
    if (!size) { free(old); return NULL; }
    if (size > heap_limit) return NULL;
    Header *h = realloc(old, sizeof(Header) + size);
    if (!h) return NULL;
    h->bytes = size;
    return h + 1;
}
static void *allocate(void *opaque, size_t size) { return resize(opaque, NULL, size); }
static void *zero(void *opaque, size_t count, size_t size) {
    if (count && size > heap_limit / count) return NULL;
    void *ptr = allocate(opaque, count * size);
    if (ptr) memset(ptr, 0, count * size);
    return ptr;
}
static void release(void *opaque, void *ptr) { resize(opaque, ptr, 0); }
static size_t allocated(const void *ptr) { return ptr ? ((const Header *)ptr)[-1].bytes : 0; }
static int drain(JSRuntime *rt) {
    JSContext *job;
    while (JS_IsJobPending(rt)) {
        if (now_ms() >= deadline || JS_ExecutePendingJob(rt, &job) < 0) return -1;
    }
    return 0;
}
static int run(JSRuntime *rt, JSContext *ctx, int test) {
    JSValue init = JS_Eval(ctx, module_source, sizeof(module_source)-1, "dom.mjs", JS_EVAL_TYPE_MODULE);
    int ready = !JS_IsException(init) && !drain(rt) && JS_PromiseState(ctx, init) == JS_PROMISE_FULFILLED;
    if (test && !ready) {
        JSValue error = JS_IsException(init) ? JS_GetException(ctx) : JS_PromiseResult(ctx, init);
        const char *reason = JS_ToCString(ctx,error);
        fprintf(stderr, "Initialization error %s\n",reason ? reason : "unknown");
        if (reason) JS_FreeCString(ctx, reason);
        JS_FreeValue(ctx, error);
    }
    JS_FreeValue(ctx, init);
    if (!ready) return 2;
    JSValue global = JS_GetGlobalObject(ctx);
    JSValue page = JS_GetPropertyStr(ctx, global, "__marathonPage");
    JS_SetPropertyStr(ctx, global, "__marathonPage", JS_UNDEFINED);
    JS_FreeValue(ctx, global);
    if (!JS_IsFunction(ctx, page)) { JS_FreeValue(ctx, page); return 3; }
    static const char *const cases[] = {
        "{\"html\":\"<html><head><title>Initial</title></head><body><b id='x'></b><button>Count</button><script>let count=7;document.querySelector('button').onclick=()=>document.title=String(++count);document.addEventListener('DOMContentLoaded',()=>Promise.resolve(2).then(n=>{document.title='R1 ready';document.querySelector('#x').textContent='sum='+(count+n)}))</script></body></html>\",\"url\":\"https://example.org/\"}",
        "{\"sources\":[]}", "{\"click\":0}"
    };
    int result = 0;
    for (unsigned i=0;;i++) {
        if (test) {
            if (i == 3) break;
            strcpy(line, cases[i]);
        } else {
            if (!fgets(line, sizeof(line), stdin)) break;
            if (!strchr(line,'\n')) { result = 4; break; }
        }
        deadline = now_ms() + 2000;
        JSValue message = JS_ParseJSON(ctx, line, strlen(line), "message");
        if (JS_IsException(message)) { result = 5; break; }
        JSValue task = JS_Call(ctx, page, JS_UNDEFINED, 1, &message);
        JS_FreeValue(ctx, message);
        if (JS_IsException(task) || drain(rt) || JS_PromiseState(ctx, task) != JS_PROMISE_FULFILLED) {
            if (test) {
                JSValue error = JS_IsException(task) ? JS_GetException(ctx) : JS_PromiseResult(ctx, task);
                const char *reason=JS_ToCString(ctx,error);
                fprintf(stderr, "Test step %u failed %s\n",i,reason?reason:"unknown");
                if (reason) JS_FreeCString(ctx,reason);
                JS_FreeValue(ctx,error);
            }
            JS_FreeValue(ctx, task);
            result = 6;
            break;
        }
        JSValue value = JS_PromiseResult(ctx, task);
        JS_FreeValue(ctx, task);
        size_t length = 0;
        const char *out = JS_IsString(value) ? JS_ToCStringLen(ctx, &length, value) : NULL;
        if (!out || !length || length > record_limit || memchr(out,'\n',length)) result = 7;
        else if (test) {
            if ((i==0 && !strstr(out,"\"scripts\":[\"\"]")) ||
                (i==1 && (!strstr(out,"R1 ready") || !strstr(out,"sum=9"))) ||
                (i==2 && !strstr(out,"\"title\":\"8\""))) result = 8;
        } else if (fwrite(out,1,length,stdout)!=length || putchar('\n')==EOF || fflush(stdout)) result=9;
        if (out) JS_FreeCString(ctx,out);
        JS_FreeValue(ctx,value);
        if (result) break;
    }
    JS_FreeValue(ctx, page);
    return result;
}
int main(int argc, char **argv) {
    const int test = argc == 2 && !strcmp(argv[1],"--self-test");
    if (!r1_js_unprivileged()) {
        fputs("marathon-js: refusing to start with an unsafe process identity\n", stderr);
        return 10;
    }
#ifdef R1_WORKER_POLICY_ID
    if (!r1_enter_worker_policy()) {
        fputs("marathon-js: policy verification or type transition failed\n", stderr);
        return 11;
    }
#endif
    const JSMallocFunctions allocator = {zero,allocate,release,resize,allocated};
    JSRuntime *rt = JS_NewRuntime2(&allocator, NULL);
    if (!rt) return 1;
    JS_SetMemoryLimit(rt,heap_limit);
    JS_SetMaxStackSize(rt,512*1024);
    JS_SetCanBlock(rt,false);
    deadline = now_ms()+8000;
    JS_SetInterruptHandler(rt,expired,NULL);
    JSContext *ctx=JS_NewContext(rt);
    int status=ctx ? run(rt,ctx,test) : 1;
    if (ctx) JS_FreeContext(ctx);
    JS_FreeRuntime(rt);
    if (test && !status) puts("PASS JavaScript DOM, promises, events and button state");
    return status;
}

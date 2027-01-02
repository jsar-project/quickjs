#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include "quickjs.h"
#include "cutils.h"

static JSValue eval(JSContext *ctx, const char *code)
{
    return JS_Eval(ctx, code, strlen(code), "<input>", JS_EVAL_TYPE_GLOBAL);
}

static JSValue cfunc_callback(JSContext *ctx, JSValueConst this_val,
                              int argc, JSValueConst *argv)
{
    return JS_ThrowTypeError(ctx, "from cfunc");
}

static JSValue cfuncdata_callback(JSContext *ctx, JSValueConst this_val,
                                  int argc, JSValueConst *argv,
                                  int magic, JSValueConst *func_data)
{
    return JS_ThrowTypeError(ctx, "from cfuncdata");
}

static JSValue cclosure_callback(JSContext *ctx, JSValueConst this_val,
                                 int argc, JSValueConst *argv,
                                 int magic, void *func_data)
{
  return JS_ThrowTypeError(ctx, "from cclosure");
}

static bool closure_finalized = false;

static void cclosure_opaque_finalize(void *opaque)
{
    if ((intptr_t)opaque == 12)
        closure_finalized = true;
}

static void cfunctions(void)
{
    uint32_t length;
    const char *s;
    JSValue ret, stack;

    JSRuntime *rt = JS_NewRuntime();
    JSContext *ctx = JS_NewContext(rt);
    JSValue cfunc = JS_NewCFunction(ctx, cfunc_callback, "cfunc", 42);
    JSValue cfuncdata =
        JS_NewCFunctionData2(ctx, cfuncdata_callback, "cfuncdata",
                             /*length*/1337, /*magic*/0, /*data_len*/0, NULL);
    JSValue cclosure =
        JS_NewCClosure(ctx, cclosure_callback, "cclosure", cclosure_opaque_finalize,
                       /*length*/0xC0DE, /*magic*/11, /*opaque*/(void*)12);
    JSValue global = JS_GetGlobalObject(ctx);
    JS_SetPropertyStr(ctx, global, "cfunc", cfunc);
    JS_SetPropertyStr(ctx, global, "cfuncdata", cfuncdata);
    JS_SetPropertyStr(ctx, global, "cclosure", cclosure);
    JS_FreeValue(ctx, global);

    ret = eval(ctx, "cfunc.name");
    assert(!JS_IsException(ret));
    assert(JS_IsString(ret));
    s = JS_ToCString(ctx, ret);
    JS_FreeValue(ctx, ret);
    assert(s);
    assert(!strcmp(s, "cfunc"));
    JS_FreeCString(ctx, s);
    ret = eval(ctx, "cfunc.length");
    assert(!JS_IsException(ret));
    assert(JS_IsNumber(ret));
    assert(0 == JS_ToUint32(ctx, &length, ret));
    assert(length == 42);

    ret = eval(ctx, "cfuncdata.name");
    assert(!JS_IsException(ret));
    assert(JS_IsString(ret));
    s = JS_ToCString(ctx, ret);
    JS_FreeValue(ctx, ret);
    assert(s);
    assert(!strcmp(s, "cfuncdata"));
    JS_FreeCString(ctx, s);
    ret = eval(ctx, "cfuncdata.length");
    assert(!JS_IsException(ret));
    assert(JS_IsNumber(ret));
    assert(0 == JS_ToUint32(ctx, &length, ret));
    assert(length == 1337);

    ret = eval(ctx, "cclosure.name");
    assert(!JS_IsException(ret));
    assert(JS_IsString(ret));
    s = JS_ToCString(ctx, ret);
    JS_FreeValue(ctx, ret);
    assert(s);
    assert(!strcmp(s, "cclosure"));
    JS_FreeCString(ctx, s);
    ret = eval(ctx, "cclosure.length");
    assert(!JS_IsException(ret));
    assert(JS_IsNumber(ret));
    assert(0 == JS_ToUint32(ctx, &length, ret));
    assert(length == 0xC0DE);

    ret = eval(ctx, "cfunc()");
    assert(JS_IsException(ret));
    ret = JS_GetException(ctx);
    assert(JS_IsError(ret));
    stack = JS_GetPropertyStr(ctx, ret, "stack");
    assert(JS_IsString(stack));
    s = JS_ToCString(ctx, stack);
    JS_FreeValue(ctx, stack);
    assert(s);
    assert(!strcmp(s, "    at cfunc (native)\n    at <eval> (<input>:1:1)\n"));
    JS_FreeCString(ctx, s);
    s = JS_ToCString(ctx, ret);
    JS_FreeValue(ctx, ret);
    assert(s);
    assert(!strcmp(s, "TypeError: from cfunc"));
    JS_FreeCString(ctx, s);

    ret = eval(ctx, "cfuncdata()");
    assert(JS_IsException(ret));
    ret = JS_GetException(ctx);
    assert(JS_IsError(ret));
    stack = JS_GetPropertyStr(ctx, ret, "stack");
    assert(JS_IsString(stack));
    s = JS_ToCString(ctx, stack);
    JS_FreeValue(ctx, stack);
    assert(s);
    assert(!strcmp(s, "    at cfuncdata (native)\n    at <eval> (<input>:1:1)\n"));
    JS_FreeCString(ctx, s);
    s = JS_ToCString(ctx, ret);
    JS_FreeValue(ctx, ret);
    assert(s);
    assert(!strcmp(s, "TypeError: from cfuncdata"));
    JS_FreeCString(ctx, s);

    ret = eval(ctx, "cclosure()");
    assert(JS_IsException(ret));
    ret = JS_GetException(ctx);
    assert(JS_IsError(ret));
    stack = JS_GetPropertyStr(ctx, ret, "stack");
    assert(JS_IsString(stack));
    s = JS_ToCString(ctx, stack);
    JS_FreeValue(ctx, stack);
    assert(s);
    assert(!strcmp(s, "    at cclosure (native)\n    at <eval> (<input>:1:1)\n"));
    JS_FreeCString(ctx, s);
    s = JS_ToCString(ctx, ret);
    JS_FreeValue(ctx, ret);
    assert(s);
    assert(!strcmp(s, "TypeError: from cclosure"));
    JS_FreeCString(ctx, s);

    JS_FreeContext(ctx);
    JS_FreeRuntime(rt);

    assert(closure_finalized);
}

#define MAX_TIME 10

static int timeout_interrupt_handler(JSRuntime *rt, void *opaque)
{
    int *time = (int *)opaque;
    if (*time <= MAX_TIME)
        *time += 1;
    return *time > MAX_TIME;
}

static void sync_call(void)
{
    static const char code[] =
"(function() { \
    try { \
        while (true) {} \
    } catch (e) {} \
})();";

    JSRuntime *rt = JS_NewRuntime();
    JSContext *ctx = JS_NewContext(rt);
    int time = 0;
    JS_SetInterruptHandler(rt, timeout_interrupt_handler, &time);
    JSValue ret = eval(ctx, code);
    assert(time > MAX_TIME);
    assert(JS_IsException(ret));
    JS_FreeValue(ctx, ret);
    assert(JS_HasException(ctx));
    JSValue e = JS_GetException(ctx);
    assert(JS_IsUncatchableError(e));
    JS_FreeValue(ctx, e);
    JS_FreeContext(ctx);
    JS_FreeRuntime(rt);
}

static void async_call(void)
{
    static const char code[] =
"(async function() { \
    const loop = async () => { \
        await Promise.resolve(); \
        while (true) {} \
    }; \
    await loop().catch(() => {}); \
})();";

    JSRuntime *rt = JS_NewRuntime();
    JSContext *ctx = JS_NewContext(rt);
    int time = 0;
    JS_SetInterruptHandler(rt, timeout_interrupt_handler, &time);
    JSValue ret = eval(ctx, code);
    assert(!JS_IsException(ret));
    JS_FreeValue(ctx, ret);
    assert(JS_IsJobPending(rt));
    int r = 0;
    while (JS_IsJobPending(rt)) {
        r = JS_ExecutePendingJob(rt, &ctx);
    }
    assert(time > MAX_TIME);
    assert(r == -1);
    assert(JS_HasException(ctx));
    JSValue e = JS_GetException(ctx);
    assert(JS_IsUncatchableError(e));
    JS_FreeValue(ctx, e);
    JS_FreeContext(ctx);
    JS_FreeRuntime(rt);
}

static JSValue save_value(JSContext *ctx, JSValueConst this_val,
                          int argc, JSValueConst *argv)
{
    assert(argc == 1);
    JSValue *p = (JSValue *)JS_GetContextOpaque(ctx);
    *p = JS_DupValue(ctx, argv[0]);
    return JS_UNDEFINED;
}

static void async_call_stack_overflow(void)
{
    static const char code[] =
"(async function() { \
    const f = () => f(); \
    try { \
        await Promise.resolve(); \
        f(); \
    } catch (e) { \
        save_value(e); \
    } \
})();";

    JSRuntime *rt = JS_NewRuntime();
    JSContext *ctx = JS_NewContext(rt);
    JSValue value = JS_UNDEFINED;
    JS_SetContextOpaque(ctx, &value);
    JSValue global = JS_GetGlobalObject(ctx);
    JS_SetPropertyStr(ctx, global, "save_value", JS_NewCFunction(ctx, save_value, "save_value", 1));
    JS_FreeValue(ctx, global);
    JSValue ret = eval(ctx, code);
    assert(!JS_IsException(ret));
    JS_FreeValue(ctx, ret);
    assert(JS_IsJobPending(rt));
    int r = 0;
    while (JS_IsJobPending(rt)) {
        r = JS_ExecutePendingJob(rt, &ctx);
    }
    assert(r == 1);
    assert(!JS_HasException(ctx));
    assert(JS_IsError(value)); // stack overflow should be caught
    JS_FreeValue(ctx, value);
    JS_FreeContext(ctx);
    JS_FreeRuntime(rt);
}

// https://github.com/quickjs-ng/quickjs/issues/914
static void raw_context_global_var(void)
{
    JSRuntime *rt = JS_NewRuntime();
    JSContext *ctx = JS_NewContextRaw(rt);
    JS_AddIntrinsicEval(ctx);
    {
        JSValue ret = eval(ctx, "globalThis");
        assert(JS_IsException(ret));
        JS_FreeValue(ctx, ret);
    }
    {
        JSValue ret = eval(ctx, "var x = 42");
        assert(JS_IsUndefined(ret));
        JS_FreeValue(ctx, ret);
    }
    {
        JSValue ret = eval(ctx, "function f() {}");
        assert(JS_IsUndefined(ret));
        JS_FreeValue(ctx, ret);
    }
    JS_FreeContext(ctx);
    JS_FreeRuntime(rt);
}

static void is_array(void)
{
    JSRuntime *rt = JS_NewRuntime();
    JSContext *ctx = JS_NewContext(rt);
    {
        JSValue ret = eval(ctx, "[]");
        assert(!JS_IsException(ret));
        assert(JS_IsArray(ret));
        JS_FreeValue(ctx, ret);
    }
    {
        JSValue ret = eval(ctx, "new Proxy([], {})");
        assert(!JS_IsException(ret));
        assert(!JS_IsArray(ret));
        assert(JS_IsProxy(ret));
        JSValue handler = JS_GetProxyHandler(ctx, ret);
        JSValue target = JS_GetProxyTarget(ctx, ret);
        assert(!JS_IsException(handler));
        assert(!JS_IsException(target));
        assert(!JS_IsProxy(handler));
        assert(!JS_IsProxy(target));
        assert(JS_IsObject(handler));
        assert(JS_IsArray(target));
        JS_FreeValue(ctx, handler);
        JS_FreeValue(ctx, target);
        JS_FreeValue(ctx, ret);
    }
    JS_FreeContext(ctx);
    JS_FreeRuntime(rt);
}

static int loader_calls;

static JSModuleDef *loader(JSContext *ctx, const char *name, void *opaque)
{
    loader_calls++;
    assert(!strcmp(name, "b"));
    static const char code[] = "export function f(x){}";
    JSValue ret = JS_Eval(ctx, code, strlen(code), "b",
                          JS_EVAL_TYPE_MODULE|JS_EVAL_FLAG_COMPILE_ONLY);
    assert(!JS_IsException(ret));
    JSModuleDef *m = JS_VALUE_GET_PTR(ret);
    assert(m);
    JS_FreeValue(ctx, ret);
    return m;
}

static void module_serde(void)
{
    JSRuntime *rt = JS_NewRuntime();
    //JS_SetDumpFlags(rt, JS_DUMP_MODULE_RESOLVE);
    JS_SetModuleLoaderFunc(rt, NULL, loader, NULL);
    JSContext *ctx = JS_NewContext(rt);
    static const char code[] = "import {f} from 'b'; f()";
    assert(loader_calls == 0);
    JSValue mod = JS_Eval(ctx, code, strlen(code), "a",
                          JS_EVAL_TYPE_MODULE|JS_EVAL_FLAG_COMPILE_ONLY);
    assert(loader_calls == 1);
    assert(!JS_IsException(mod));
    assert(JS_IsModule(mod));
    size_t len = 0;
    uint8_t *buf = JS_WriteObject(ctx, &len, mod,
                                  JS_WRITE_OBJ_BYTECODE|JS_WRITE_OBJ_REFERENCE);
    assert(buf);
    assert(len > 0);
    JS_FreeValue(ctx, mod);
    assert(loader_calls == 1);
    mod = JS_ReadObject(ctx, buf, len, JS_READ_OBJ_BYTECODE);
    js_free(ctx, buf);
    assert(loader_calls == 1); // 'b' is returned from cache
    assert(!JS_IsException(mod));
    JSValue ret = JS_EvalFunction(ctx, mod);
    assert(!JS_IsException(ret));
    assert(JS_IsPromise(ret));
    JSValue result = JS_PromiseResult(ctx, ret);
    assert(!JS_IsException(result));
    assert(JS_IsUndefined(result));
    JS_FreeValue(ctx, result);
    JS_FreeValue(ctx, ret);
    JS_FreeValue(ctx, mod);
    JS_FreeContext(ctx);
    JS_FreeRuntime(rt);
}

static void module_function_source(void)
{
    enum { padding = 65536 };
    static const char code[] =
        "/*%*s*/ function outer() { return () => { /*%*s*/ return 42; }; }"
        "const inner = '() => { /*' + ' '.repeat(%d) + '*/ return 42; }';"
        "if (outer().toString() !== inner ||"
        "    outer.toString() !== 'function outer() { return ' + inner + '; }')"
        "    throw new Error('incorrect function source');";
    JSRuntime *rt = JS_NewRuntime();
    JSContext *ctx = JS_NewContext(rt);
    JSMemoryUsage before, after;
    size_t cap = 2 * padding + sizeof(code);
    char *src = malloc(cap);
    assert(src);
    int n = snprintf(src, cap, code, padding, "", padding, "", padding);
    assert(n > 0 && (size_t)n < cap);

    JS_ComputeMemoryUsage(rt, &before);
    JSValue mod = JS_Eval(ctx, src, n, "nested.mjs",
                          JS_EVAL_TYPE_MODULE | JS_EVAL_FLAG_COMPILE_ONLY);
    assert(JS_IsModule(mod));
    memset(src, 'x', n); // The caller may reuse the input immediately.
    JS_ComputeMemoryUsage(rt, &after);
    // Dump-enabled builds keep separate NUL-terminated copies.
    JS_SetDumpFlags(rt, JS_DUMP_BYTECODE_FINAL);
    if (!JS_GetDumpFlags(rt)) {
        int64_t retained = after.memory_used_size - before.memory_used_size;
        assert(retained >= padding && retained < 2 * padding);
    }
    JS_SetDumpFlags(rt, 0);

    size_t size;
    uint8_t *buf = JS_WriteObject(ctx, &size, mod, JS_WRITE_OBJ_BYTECODE);
    assert(buf);
    free(src);
    JSValue ret = JS_EvalFunction(ctx, mod);
    assert(JS_IsPromise(ret) && JS_PromiseState(ctx, ret) == JS_PROMISE_FULFILLED);
    JS_FreeValue(ctx, ret);
    JS_FreeContext(ctx);

    ctx = JS_NewContext(rt);
    mod = JS_ReadObject(ctx, buf, size, JS_READ_OBJ_BYTECODE);
    js_free(ctx, buf);
    assert(JS_IsModule(mod));
    ret = JS_EvalFunction(ctx, mod);
    assert(JS_IsPromise(ret) && JS_PromiseState(ctx, ret) == JS_PROMISE_FULFILLED);
    JS_FreeValue(ctx, ret);
    JS_FreeContext(ctx);
    JS_FreeRuntime(rt);
}

static int typed_requests, plain_requests;

static char *attribute_normalize(JSContext *ctx, const char *base,
                                 const char *name, JSValueConst attrs, void *opaque)
{
    JSValue type = JS_IsUndefined(attrs) ? JS_UNDEFINED : JS_GetPropertyStr(ctx, attrs, "type");
    const char *resolved;
    if (JS_IsUndefined(type)) {
        plain_requests++;
        resolved = "plain";
    } else {
        typed_requests++;
        resolved = "typed";
    }
    JS_FreeValue(ctx, type);
    return js_strdup(ctx, resolved);
}

static JSModuleDef *attribute_loader(JSContext *ctx, const char *name, void *opaque,
                                     JSValueConst attrs)
{
    JSValue type = JS_IsUndefined(attrs) ? JS_UNDEFINED : JS_GetPropertyStr(ctx, attrs, "type");
    if (!JS_IsUndefined(type)) {
        const char *value = JS_ToCString(ctx, type);
        if (!value) {
            JS_FreeValue(ctx, type);
            return NULL;
        }
        bool invalid = !strcmp(value, "unsupported");
        JS_FreeCString(ctx, value);
        if (invalid) {
            JS_FreeValue(ctx, type);
            JS_ThrowTypeError(ctx, "unsupported module type");
            return NULL;
        }
    }
    JS_FreeValue(ctx, type);
    const char *code = "export default 1;";
    JSValue value = JS_Eval(ctx, code, strlen(code), name,
                            JS_EVAL_TYPE_MODULE | JS_EVAL_FLAG_COMPILE_ONLY);
    assert(!JS_IsException(value));
    JSModuleDef *module = JS_VALUE_GET_PTR(value);
    JS_FreeValue(ctx, value);
    return module;
}

static void distinct_import_requests(void)
{
    for (int order = 0; order < 2; order++) {
        JSRuntime *rt = JS_NewRuntime();
        JS_SetModuleLoaderFunc2(rt, NULL, attribute_loader, NULL, NULL);
        JS_SetModuleNormalizeFunc2(rt, attribute_normalize);
        JSContext *ctx = JS_NewContext(rt);
        const char *code = order == 0
            ? "import a from 'asset' with {type:'image'}; import b from 'asset';"
            : "import a from 'asset'; import b from 'asset' with {type:'image'};";
        typed_requests = plain_requests = 0;
        JSValue mod = JS_Eval(ctx, code, strlen(code), "entry",
                              JS_EVAL_TYPE_MODULE | JS_EVAL_FLAG_COMPILE_ONLY);
        assert(!JS_IsException(mod));
        assert(typed_requests == 1 && plain_requests == 1);
        JS_FreeValue(ctx, mod);
        JS_FreeContext(ctx);
        JS_FreeRuntime(rt);
    }

    /* A legacy normalizer cannot key modules by attributes. Keep its existing
       resolution behavior, including rejection of unsupported types. */
    for (int null_normalizer = 0; null_normalizer < 2; null_normalizer++) {
        JSRuntime *rt = JS_NewRuntime();
        JS_SetModuleLoaderFunc2(rt, NULL, attribute_loader, NULL, NULL);
        if (null_normalizer)
            JS_SetModuleNormalizeFunc2(rt, NULL);
        JSContext *ctx = JS_NewContext(rt);
        const char *code = "import a from 'asset'; import b from 'asset' with {type:'unsupported'};";
        JSValue mod = JS_Eval(ctx, code, strlen(code), "entry",
                              JS_EVAL_TYPE_MODULE | JS_EVAL_FLAG_COMPILE_ONLY);
        assert(JS_IsException(mod));
        JSValue error = JS_GetException(ctx);
        JS_FreeValue(ctx, error);
        JS_FreeContext(ctx);
        JS_FreeRuntime(rt);
    }
}

static void runtime_cstring_free(void)
{
    JSRuntime *rt = JS_NewRuntime();
    JSContext *ctx = JS_NewContext(rt);
    // string -> cstring + JS_FreeCStringRT
    {
        JSValue ret = eval(ctx, "\"testStringPleaseIgnore\"");
        assert(JS_IsString(ret));
        const char *s = JS_ToCString(ctx, ret);
        assert(s);
        assert(strcmp(s, "testStringPleaseIgnore") == 0);
        JS_FreeCStringRT(rt, s);
        JS_FreeValue(ctx, ret);
    }
    // string -> cstring + JS_FreeCStringRT, destroying the source value first
    {
        JSValue ret = eval(ctx, "\"testStringPleaseIgnore\"");
        assert(JS_IsString(ret));
        const char *s = JS_ToCString(ctx, ret);
        assert(s);
        JS_FreeValue(ctx, ret);
        assert(strcmp(s, "testStringPleaseIgnore") == 0);
        JS_FreeCStringRT(rt, s);
    }
    // number -> cstring + JS_FreeCStringRT
    {
        JSValue ret = eval(ctx, "123987");
        assert(JS_IsNumber(ret));
        const char *s = JS_ToCString(ctx, ret);
        assert(s);
        assert(strcmp(s, "123987") == 0);
        JS_FreeCStringRT(rt, s);
        JS_FreeValue(ctx, ret);
    }
    JS_FreeContext(ctx);
    JS_FreeRuntime(rt);
}

static void cstring_allocation_failure(void)
{
    JSRuntime *rt = JS_NewRuntime();
    JSContext *ctx = JS_NewContext(rt);
    JSMemoryUsage before, after;
    size_t len = 1;

    JS_ComputeMemoryUsage(rt, &before);
    JSValue v = JS_NewStringUTF16(ctx, (uint16_t[]){0x100}, 1);
    assert(JS_IsString(v));
    JS_SetMemoryLimit(rt, 1);
    const char *s = JS_ToCStringLen(ctx, &len, v);
    JS_SetMemoryLimit(rt, SIZE_MAX);
    assert(!s && len == 0);
    assert(JS_HasException(ctx));
    JS_FreeValue(ctx, JS_GetException(ctx));
    JS_FreeValue(ctx, v);
    /* The conversion must drop its temporary reference on failure. */
    JS_ComputeMemoryUsage(rt, &after);
    assert(after.malloc_count == before.malloc_count);
    JS_FreeContext(ctx);
    JS_FreeRuntime(rt);
}

static void utf16_string(void)
{
    JSRuntime *rt = JS_NewRuntime();
    JSContext *ctx = JS_NewContext(rt);
    {
        JSValue v = JS_NewStringUTF16(ctx, NULL, 0);
        assert(!JS_IsException(v));
        const char *s = JS_ToCString(ctx, v);
        assert(s);
        assert(!strcmp(s, ""));
        JS_FreeCString(ctx, s);
        JS_FreeValue(ctx, v);
    }
    {
        JSValue v = JS_NewStringUTF16(ctx, (uint16_t[]){'o','k'}, 2);
        assert(!JS_IsException(v));
        const char *s = JS_ToCString(ctx, v);
        assert(s);
        assert(!strcmp(s, "ok"));
        JS_FreeCString(ctx, s);
        size_t n;
        const uint16_t *u = JS_ToCStringLenUTF16(ctx, &n, v);
        assert(u);
        assert(n == 2);
        assert(u[0] == 'o');
        assert(u[1] == 'k');
        JS_FreeCStringUTF16(ctx, u);
        JS_FreeValue(ctx, v);
    }
    {
        JSValue v = JS_NewStringUTF16(ctx, (uint16_t[]){0xD800}, 1);
        assert(!JS_IsException(v));
        const char *s = JS_ToCString(ctx, v);
        assert(s);
        // questionable but surrogates don't map to UTF-8 without WTF-8
        assert(!strcmp(s, "\xED\xA0\x80"));
        JS_FreeCString(ctx, s);
        size_t n;
        const uint16_t *u = JS_ToCStringLenUTF16(ctx, &n, v);
        assert(u);
        assert(n == 1);
        assert(u[0] == 0xD800);
        JS_FreeCStringUTF16(ctx, u);
        JS_FreeValue(ctx, v);
    }
    {
        JSValue v = JS_NewStringLen(ctx, "ok", 2); // ascii -> ucs
        assert(!JS_IsException(v));
        size_t n;
        const uint16_t *u = JS_ToCStringLenUTF16(ctx, &n, v);
        assert(u);
        assert(n == 2);
        assert(u[0] == 'o');
        assert(u[1] == 'k');
        JS_FreeCStringUTF16(ctx, u);
        JS_FreeValue(ctx, v);
    }
    JS_FreeContext(ctx);
    JS_FreeRuntime(rt);
}

static void weak_map_gc_check(void)
{
    static const char init_code[] =
"const map = new WeakMap(); \
function addItem() { \
    const k = { \
        text: 'a', \
    }; \
    map.set(k, {k}); \
}";
    static const char test_code[] = "addItem()";

    JSRuntime *rt = JS_NewRuntime();
    JSContext *ctx = JS_NewContext(rt);

    JSValue ret = eval(ctx, init_code);
    assert(!JS_IsException(ret));

    JSValue ret_test = eval(ctx, test_code);
    assert(!JS_IsException(ret_test));
    JS_RunGC(rt);
    JSMemoryUsage memory_usage;
    JS_ComputeMemoryUsage(rt, &memory_usage);

    for (int i = 0; i < 3; i++) {
        JSValue ret_test2 = eval(ctx, test_code);
        assert(!JS_IsException(ret_test2));
        JS_RunGC(rt);
        JSMemoryUsage memory_usage2;
        JS_ComputeMemoryUsage(rt, &memory_usage2);

        assert(memory_usage.memory_used_count == memory_usage2.memory_used_count);
        assert(memory_usage.memory_used_size == memory_usage2.memory_used_size);
        JS_FreeValue(ctx, ret_test2);
    }

    JS_FreeValue(ctx, ret);
    JS_FreeValue(ctx, ret_test);
    JS_FreeContext(ctx);
    JS_FreeRuntime(rt);
}

struct {
    int hook_type_call_count[4];
} promise_hook_state;

static void promise_hook_cb(JSContext *ctx, JSPromiseHookType type,
                            JSValueConst promise, JSValueConst parent_promise,
                            void *opaque)
{
    assert(type == JS_PROMISE_HOOK_INIT ||
           type == JS_PROMISE_HOOK_BEFORE ||
           type == JS_PROMISE_HOOK_AFTER ||
           type == JS_PROMISE_HOOK_RESOLVE);
    promise_hook_state.hook_type_call_count[type]++;
    assert(opaque == (void *)&promise_hook_state);
    if (!JS_IsUndefined(parent_promise)) {
        JSValue global_object = JS_GetGlobalObject(ctx);
        JS_SetPropertyStr(ctx, global_object, "actual",
                          JS_DupValue(ctx, parent_promise));
        JS_FreeValue(ctx, global_object);
    }
}

static void promise_hook(void)
{
    int *cc = promise_hook_state.hook_type_call_count;
    JSContext *unused;
    JSRuntime *rt = JS_NewRuntime();
    //JS_SetDumpFlags(rt, JS_DUMP_PROMISE);
    JS_SetPromiseHook(rt, promise_hook_cb, &promise_hook_state);
    JSContext *ctx = JS_NewContext(rt);
    JSValue global_object = JS_GetGlobalObject(ctx);
    {
        // empty module; creates an outer and inner module promise;
        // JS_Eval returns the outer promise
        JSValue ret = JS_Eval(ctx, "", 0, "<input>", JS_EVAL_TYPE_MODULE);
        assert(!JS_IsException(ret));
        assert(JS_IsPromise(ret));
        assert(JS_PROMISE_FULFILLED == JS_PromiseState(ctx, ret));
        JS_FreeValue(ctx, ret);
        assert(2 == cc[JS_PROMISE_HOOK_INIT]);
        assert(0 == cc[JS_PROMISE_HOOK_BEFORE]);
        assert(0 == cc[JS_PROMISE_HOOK_AFTER]);
        assert(2 == cc[JS_PROMISE_HOOK_RESOLVE]);
        assert(!JS_IsJobPending(rt));
    }
    memset(&promise_hook_state, 0, sizeof(promise_hook_state));
    {
        // module with unresolved promise; the outer and inner module promises
        // are resolved but not the user's promise
        static const char code[] = "new Promise(() => {})";
        JSValue ret = JS_Eval(ctx, code, strlen(code), "<input>", JS_EVAL_TYPE_MODULE);
        assert(!JS_IsException(ret));
        assert(JS_IsPromise(ret));
        assert(JS_PROMISE_FULFILLED == JS_PromiseState(ctx, ret)); // outer module promise
        JS_FreeValue(ctx, ret);
        assert(3 == cc[JS_PROMISE_HOOK_INIT]);
        assert(0 == cc[JS_PROMISE_HOOK_BEFORE]);
        assert(0 == cc[JS_PROMISE_HOOK_AFTER]);
        assert(2 == cc[JS_PROMISE_HOOK_RESOLVE]); // outer and inner module promise
        assert(!JS_IsJobPending(rt));
    }
    memset(&promise_hook_state, 0, sizeof(promise_hook_state));
    {
        // module with resolved promise
        static const char code[] = "new Promise((resolve,reject) => resolve())";
        JSValue ret = JS_Eval(ctx, code, strlen(code), "<input>", JS_EVAL_TYPE_MODULE);
        assert(!JS_IsException(ret));
        assert(JS_IsPromise(ret));
        assert(JS_PROMISE_FULFILLED == JS_PromiseState(ctx, ret)); // outer module promise
        JS_FreeValue(ctx, ret);
        assert(3 == cc[JS_PROMISE_HOOK_INIT]);
        assert(0 == cc[JS_PROMISE_HOOK_BEFORE]);
        assert(0 == cc[JS_PROMISE_HOOK_AFTER]);
        assert(3 == cc[JS_PROMISE_HOOK_RESOLVE]);
        assert(!JS_IsJobPending(rt));
    }
    memset(&promise_hook_state, 0, sizeof(promise_hook_state));
    {
        // module with rejected promise
        static const char code[] = "new Promise((resolve,reject) => reject())";
        JSValue ret = JS_Eval(ctx, code, strlen(code), "<input>", JS_EVAL_TYPE_MODULE);
        assert(!JS_IsException(ret));
        assert(JS_IsPromise(ret));
        assert(JS_PROMISE_FULFILLED == JS_PromiseState(ctx, ret)); // outer module promise
        JS_FreeValue(ctx, ret);
        assert(3 == cc[JS_PROMISE_HOOK_INIT]);
        assert(0 == cc[JS_PROMISE_HOOK_BEFORE]);
        assert(0 == cc[JS_PROMISE_HOOK_AFTER]);
        assert(2 == cc[JS_PROMISE_HOOK_RESOLVE]);
        assert(!JS_IsJobPending(rt));
    }
    memset(&promise_hook_state, 0, sizeof(promise_hook_state));
    {
        // module with promise chain
        static const char code[] =
            "globalThis.count = 0;"
            "globalThis.actual = undefined;" // set by promise_hook_cb
            "globalThis.expected = new Promise(resolve => resolve());"
            "expected.then(_ => count++)";
        JSValue ret = JS_Eval(ctx, code, strlen(code), "<input>", JS_EVAL_TYPE_MODULE);
        assert(!JS_IsException(ret));
        assert(JS_IsPromise(ret));
        assert(JS_PROMISE_FULFILLED == JS_PromiseState(ctx, ret)); // outer module promise
        JS_FreeValue(ctx, ret);
        assert(4 == cc[JS_PROMISE_HOOK_INIT]);
        assert(0 == cc[JS_PROMISE_HOOK_BEFORE]);
        assert(0 == cc[JS_PROMISE_HOOK_AFTER]);
        assert(3 == cc[JS_PROMISE_HOOK_RESOLVE]);
        JSValue v = JS_GetPropertyStr(ctx, global_object, "count");
        assert(!JS_IsException(v));
        int32_t count;
        assert(0 == JS_ToInt32(ctx, &count, v));
        assert(0 == count);
        JS_FreeValue(ctx, v);
        assert(JS_IsJobPending(rt));
        assert(1 == JS_ExecutePendingJob(rt, &unused));
        assert(!JS_HasException(ctx));
        assert(4 == cc[JS_PROMISE_HOOK_INIT]);
        assert(0 == cc[JS_PROMISE_HOOK_BEFORE]);
        assert(0 == cc[JS_PROMISE_HOOK_AFTER]);
        assert(4 == cc[JS_PROMISE_HOOK_RESOLVE]);
        assert(!JS_IsJobPending(rt));
        v = JS_GetPropertyStr(ctx, global_object, "count");
        assert(!JS_IsException(v));
        assert(0 == JS_ToInt32(ctx, &count, v));
        assert(1 == count);
        JS_FreeValue(ctx, v);
        JSValue actual = JS_GetPropertyStr(ctx, global_object, "actual");
        JSValue expected = JS_GetPropertyStr(ctx, global_object, "expected");
        assert(!JS_IsException(actual));
        assert(!JS_IsException(expected));
        assert(JS_IsSameValue(ctx, actual, expected));
        JS_FreeValue(ctx, actual);
        JS_FreeValue(ctx, expected);
    }
    memset(&promise_hook_state, 0, sizeof(promise_hook_state));
    {
        // module with thenable; fires before and after hooks
        static const char code[] =
            "new Promise(resolve => resolve({then(resolve){ resolve() }}))";
        JSValue ret = JS_Eval(ctx, code, strlen(code), "<input>", JS_EVAL_TYPE_MODULE);
        assert(!JS_IsException(ret));
        assert(JS_IsPromise(ret));
        assert(JS_PROMISE_FULFILLED == JS_PromiseState(ctx, ret)); // outer module promise
        JS_FreeValue(ctx, ret);
        assert(3 == cc[JS_PROMISE_HOOK_INIT]);
        assert(0 == cc[JS_PROMISE_HOOK_BEFORE]);
        assert(0 == cc[JS_PROMISE_HOOK_AFTER]);
        assert(2 == cc[JS_PROMISE_HOOK_RESOLVE]);
        assert(JS_IsJobPending(rt));
        assert(1 == JS_ExecutePendingJob(rt, &unused));
        assert(!JS_HasException(ctx));
        assert(3 == cc[JS_PROMISE_HOOK_INIT]);
        assert(1 == cc[JS_PROMISE_HOOK_BEFORE]);
        assert(1 == cc[JS_PROMISE_HOOK_AFTER]);
        assert(3 == cc[JS_PROMISE_HOOK_RESOLVE]);
        assert(!JS_IsJobPending(rt));
    }
    JS_FreeValue(ctx, global_object);
    JS_FreeContext(ctx);
    JS_FreeRuntime(rt);
}

static void dump_memory_usage(void)
{
    JSMemoryUsage stats;

    JSRuntime *rt = NULL;
    JSContext *ctx = NULL;

    rt = JS_NewRuntime();
    ctx = JS_NewContext(rt);

    //JS_SetDumpFlags(rt, JS_DUMP_PROMISE);

    static const char code[] =
    "globalThis.count = 0;"
    "globalThis.actual = undefined;" // set by promise_hook_cb
    "globalThis.expected = new Promise(resolve => resolve());"
    "expected.then(_ => count++)";

    JSValue evalVal = JS_Eval(ctx, code, strlen(code), "<input>", 0);
    JS_FreeValue(ctx, evalVal);

    FILE *temp = tmpfile();
    assert(temp != NULL);
    JS_ComputeMemoryUsage(rt, &stats);
    JS_DumpMemoryUsage(temp, &stats, rt);
    // JS_DumpMemoryUsage(stdout, &stats, rt);
    fclose(temp);

    JS_FreeContext(ctx);
    JS_FreeRuntime(rt);
}

static void new_errors(void)
{
    typedef struct {
        const char name[16];
        JSValue (*func)(JSContext *, const char *, ...);
    } Entry;
    static const Entry entries[] = {
        {"Error",           JS_NewPlainError},
        {"InternalError",   JS_NewInternalError},
        {"RangeError",      JS_NewRangeError},
        {"ReferenceError",  JS_NewReferenceError},
        {"SyntaxError",     JS_NewSyntaxError},
        {"TypeError",       JS_NewTypeError},
    };
    const Entry *e;

    JSRuntime *rt = JS_NewRuntime();
    JSContext *ctx = JS_NewContext(rt);
    for (e = entries; e < endof(entries); e++) {
        JSValue obj = (*e->func)(ctx, "the %s", "needle");
        assert(!JS_IsException(obj));
        assert(JS_IsObject(obj));
        assert(JS_IsError(obj));
        const char *haystack = JS_ToCString(ctx, obj);
        char needle[256];
        snprintf(needle, sizeof(needle), "%s: the needle", e->name);
        assert(strstr(haystack, needle));
        JS_FreeCString(ctx, haystack);
        JSValue stack = JS_GetPropertyStr(ctx, obj, "stack");
        assert(!JS_IsException(stack));
        assert(JS_IsString(stack));
        JS_FreeValue(ctx, stack);
        JS_FreeValue(ctx, obj);
    }
    JS_FreeContext(ctx);
    JS_FreeRuntime(rt);
}

static int gop_get_own_property(JSContext *ctx, JSPropertyDescriptor *desc,
                                JSValueConst obj, JSAtom prop)
{
    const char *name;
    int found;

    found = 0;
    name = JS_AtomToCString(ctx, prop);
    if (!name)
        return -1;
    if (!strcmp(name, "answer")) {
        found = 1;
        *desc = (JSPropertyDescriptor){
            .value = JS_NewInt32(ctx, 42),
            .flags = JS_PROP_C_W_E | JS_PROP_HAS_VALUE,
        };
    }
    JS_FreeCString(ctx, name);
    return found;
}

static void global_object_prototype(void)
{
    static const char code[] = "answer";
    JSValue global_object, proto, ret;
    JSClassID class_id;
    JSRuntime *rt;
    JSContext *ctx;
    int32_t answer;
    int res;

    {
        rt = JS_NewRuntime();
        ctx = JS_NewContext(rt);
        proto = JS_NewObject(ctx);
        assert(JS_IsObject(proto));
        JSCFunctionListEntry prop = JS_PROP_INT32_DEF("answer", 42, JS_PROP_C_W_E);
        JS_SetPropertyFunctionList(ctx, proto, &prop, 1);
        global_object = JS_GetGlobalObject(ctx);
        res = JS_SetPrototype(ctx, global_object, proto);
        assert(res == true);
        JS_FreeValue(ctx, global_object);
        JS_FreeValue(ctx, proto);
        ret = eval(ctx, code);
        assert(!JS_IsException(ret));
        assert(JS_IsNumber(ret));
        res = JS_ToInt32(ctx, &answer, ret);
        assert(res == 0);
        assert(answer == 42);
        JS_FreeValue(ctx, ret);
        JS_FreeContext(ctx);
        JS_FreeRuntime(rt);
    }
    {
        JSClassExoticMethods exotic = (JSClassExoticMethods){
            .get_own_property = gop_get_own_property,
        };
        JSClassDef def = (JSClassDef){
            .class_name = "Global Object",
            .exotic = &exotic,
        };
        rt = JS_NewRuntime();
        class_id = 0;
        JS_NewClassID(rt, &class_id);
        res = JS_NewClass(rt, class_id, &def);
        assert(res == 0);
        ctx = JS_NewContext(rt);
        proto = JS_NewObjectClass(ctx, class_id);
        assert(JS_IsObject(proto));
        global_object = JS_GetGlobalObject(ctx);
        res = JS_SetPrototype(ctx, global_object, proto);
        assert(res == true);
        JS_FreeValue(ctx, global_object);
        JS_FreeValue(ctx, proto);
        ret = eval(ctx, code);
        assert(!JS_IsException(ret));
        assert(JS_IsNumber(ret));
        res = JS_ToInt32(ctx, &answer, ret);
        assert(res == 0);
        assert(answer == 42);
        JS_FreeValue(ctx, ret);
        JS_FreeContext(ctx);
        JS_FreeRuntime(rt);
    }
}

// https://github.com/quickjs-ng/quickjs/issues/1178
static void slice_string_tocstring(void)
{
    JSRuntime *rt = JS_NewRuntime();
    JSContext *ctx = JS_NewContext(rt);
    JSValue ret = eval(ctx, "'.'.repeat(16384).slice(1, -1)");
    assert(!JS_IsException(ret));
    assert(JS_IsString(ret));
    const char *str = JS_ToCString(ctx, ret);
    assert(strlen(str) == 16382);
    JS_FreeCString(ctx, str);
    JS_FreeValue(ctx, ret);

    /* Releasing a wide slice must not write a reference count into its parent. */
    ret = eval(ctx, "const parent = '\\u0100\\u0101'.repeat(1024); parent.slice(32, -1)");
    assert(JS_IsString(ret));
    size_t len;
    const uint16_t *u = JS_ToCStringLenUTF16(ctx, &len, ret);
    JS_FreeValue(ctx, ret);
    assert(u && len == 2015);
    assert(u[0] == 0x100 && u[1] == 0x101 && u[len - 1] == 0x100);
    JS_FreeCStringUTF16(ctx, u);
    ret = eval(ctx, "parent === '\\u0100\\u0101'.repeat(1024)");
    assert(JS_IsBool(ret) && JS_VALUE_GET_BOOL(ret));
    JS_FreeValue(ctx, ret);
    JS_FreeContext(ctx);
    JS_FreeRuntime(rt);
}

static void immutable_array_buffer(void)
{
    JSValue obj, ret;
    bool immutable;
    char buf[96];
    int i, v;

    JSRuntime *rt = JS_NewRuntime();
    JSContext *ctx = JS_NewContext(rt);
    for (i = 0; i < 2; i++) {
        obj = JS_NewObject(ctx);
        immutable = (i == 0);
        assert(-1 == JS_IsImmutableArrayBuffer(JS_NULL));
        assert(-1 == JS_IsImmutableArrayBuffer(JS_UNDEFINED));
        assert(-1 == JS_IsImmutableArrayBuffer(obj));
        assert(-1 == JS_SetImmutableArrayBuffer(JS_NULL, immutable));
        assert(-1 == JS_SetImmutableArrayBuffer(JS_UNDEFINED, immutable));
        assert(-1 == JS_SetImmutableArrayBuffer(obj, immutable));
        JS_FreeValue(ctx, obj);
    }
    obj = eval(ctx, "globalThis.ab = new ArrayBuffer(1)");
    assert(!JS_IsException(obj));
    assert(JS_IsArrayBuffer(obj));
    assert(!JS_IsImmutableArrayBuffer(obj));
    for (i = 1; i <= 3; i++) {
        immutable = (i == 2);
        if (i > 1)
            JS_SetImmutableArrayBuffer(obj, immutable);
        assert(immutable == JS_IsImmutableArrayBuffer(obj));
        snprintf(buf, sizeof(buf),
                 "var ta = new Uint8Array(ab); ta[0] = %d; ta[0]", i);
        ret = eval(ctx, buf);
        assert(!JS_IsException(ret));
        assert(JS_IsNumber(ret));
        assert(0 == JS_ToInt32(ctx, &v, ret));
        JS_FreeValue(ctx, ret);
        if (immutable) {
            assert(v != i);
        } else {
            assert(v == i);
        }
    }
    JS_FreeValue(ctx, obj);
    JS_FreeContext(ctx);
    JS_FreeRuntime(rt);
}

static void get_uint8array(void)
{
    JSRuntime *rt = JS_NewRuntime();
    JSContext *ctx = JS_NewContext(rt);
    JSValue val;
    uint8_t *p;
    size_t size;
    uint8_t buf[3] = { 1, 2, 3 };

    val = eval(ctx, "new Uint8Array(0)");
    assert(!JS_IsException(val));
    p = JS_GetUint8Array(ctx, &size, val);
    assert(p != NULL);
    assert(size == 0);
    JS_FreeValue(ctx, val);

    val = JS_NewUint8Array(ctx, NULL, 0, NULL, NULL, false);
    assert(!JS_IsException(val));
    p = JS_GetUint8Array(ctx, &size, val);
    assert(p != NULL);
    assert(size == 0);
    JS_FreeValue(ctx, val);

    val = JS_NewUint8ArrayCopy(ctx, NULL, 0);
    assert(!JS_IsException(val));
    p = JS_GetUint8Array(ctx, &size, val);
    assert(p != NULL);
    assert(size == 0);
    JS_FreeValue(ctx, val);

    val = JS_NewUint8ArrayCopy(ctx, buf, sizeof(buf));
    assert(!JS_IsException(val));
    p = JS_GetUint8Array(ctx, &size, val);
    assert(p != NULL);
    assert(size == 3);
    assert(p[0] == 1 && p[1] == 2 && p[2] == 3);
    JS_FreeValue(ctx, val);

    val = eval(ctx, "new Uint8Array([4, 5, 6])");
    assert(!JS_IsException(val));
    p = JS_GetUint8Array(ctx, &size, val);
    assert(p != NULL);
    assert(size == 3);
    assert(p[0] == 4 && p[1] == 5 && p[2] == 6);
    JS_FreeValue(ctx, val);

    val = eval(ctx, "new Int32Array(4)");
    assert(!JS_IsException(val));
    p = JS_GetUint8Array(ctx, &size, val);
    assert(p == NULL);
    assert(size == 0);
    JS_FreeValue(ctx, val);

    JS_FreeContext(ctx);
    JS_FreeRuntime(rt);
}

static void new_symbol(void)
{
    JSRuntime *rt = JS_NewRuntime();
    JSContext *ctx = JS_NewContext(rt);
    JSValue global = JS_GetGlobalObject(ctx);
    JSValue sym, ret;

    /* Local symbol with NULL description -> Symbol() */
    sym = JS_NewSymbol(ctx, NULL, false);
    assert(!JS_IsException(sym));
    assert(JS_IsSymbol(sym));
    JS_SetPropertyStr(ctx, global, "sym_local_null", sym);

    ret = eval(ctx, "typeof sym_local_null === 'symbol' && sym_local_null.description === undefined && Symbol.keyFor(sym_local_null) === undefined");
    assert(JS_IsBool(ret));
    assert(JS_VALUE_GET_BOOL(ret));
    JS_FreeValue(ctx, ret);

    /* Global symbol with NULL description -> Symbol.for() -> Symbol.for('undefined') */
    sym = JS_NewSymbol(ctx, NULL, true);
    assert(!JS_IsException(sym));
    assert(JS_IsSymbol(sym));
    JS_SetPropertyStr(ctx, global, "sym_global_null", sym);

    ret = eval(ctx, "typeof sym_global_null === 'symbol' && sym_global_null.description === 'undefined' && Symbol.keyFor(sym_global_null) === 'undefined'");
    assert(JS_IsBool(ret));
    assert(JS_VALUE_GET_BOOL(ret));
    JS_FreeValue(ctx, ret);

    /* Local symbol with description -> Symbol('test_local') */
    sym = JS_NewSymbol(ctx, "test_local", false);
    assert(!JS_IsException(sym));
    assert(JS_IsSymbol(sym));
    JS_SetPropertyStr(ctx, global, "sym_local_str", sym);

    ret = eval(ctx, "sym_local_str.description === 'test_local' && Symbol.keyFor(sym_local_str) === undefined");
    assert(JS_IsBool(ret));
    assert(JS_VALUE_GET_BOOL(ret));
    JS_FreeValue(ctx, ret);

    /* Global symbol with description -> Symbol.for('test_global') */
    sym = JS_NewSymbol(ctx, "test_global", true);
    assert(!JS_IsException(sym));
    assert(JS_IsSymbol(sym));
    JS_SetPropertyStr(ctx, global, "sym_global_str", sym);

    ret = eval(ctx, "sym_global_str.description === 'test_global' && Symbol.keyFor(sym_global_str) === 'test_global'");
    assert(JS_IsBool(ret));
    assert(JS_VALUE_GET_BOOL(ret));
    JS_FreeValue(ctx, ret);

    JS_FreeValue(ctx, global);
    JS_FreeContext(ctx);
    JS_FreeRuntime(rt);
}

static JSValue get_embedder_data(JSContext *ctx, JSValueConst this_val,
                                 int argc, JSValueConst *argv)
{
    return JS_GetContinuationPreservedEmbedderData(JS_GetRuntime(ctx));
}

static JSValue set_embedder_data(JSContext *ctx, JSValueConst this_val,
                                 int argc, JSValueConst *argv)
{
    JS_SetContinuationPreservedEmbedderData(JS_GetRuntime(ctx), argc ? argv[0] : JS_UNDEFINED);
    return JS_UNDEFINED;
}

static void continuation_preserved_embedder_data(void)
{
    JSRuntime *rt = JS_NewRuntime();
    JSContext *ctx = JS_NewContext(rt), *job_ctx;
    JSValue global = JS_GetGlobalObject(ctx);
    JS_SetPropertyStr(ctx, global, "getData", JS_NewCFunction(ctx, get_embedder_data, "getData", 0));
    JS_SetPropertyStr(ctx, global, "setData", JS_NewCFunction(ctx, set_embedder_data, "setData", 1));
    JS_FreeValue(ctx, global);

    JSValue ret = eval(ctx,
        "const a = {}, b = {}, outer = {}, seen = [];\n"
        "let complete, fail;\n"
        "const shared = new Promise(resolve => { complete = resolve; });\n"
        "const bad = new Promise((_, reject) => { fail = reject; });\n"
        "function check(expected) { seen.push(getData() === expected); }\n"
        "async function run(expected) { await shared; check(expected); }\n"
        "async function runRejected(expected) {\n"
        "  try { await bad; } catch { check(expected); }\n"
        "}\n"
        "check(undefined);\n"
        "queueMicrotask(() => check(undefined));\n"
        "setData(a); run(a); runRejected(a);\n"
        "setData(b); run(b); runRejected(b);\n"
        "setData(42);\n"
        "Promise.resolve().then(() => check(42));\n"
        "Promise.reject().catch(() => check(42));\n"
        "Promise.resolve({ then(resolve) { check(42); resolve(); } });\n"
        "Promise.resolve({ then(_, reject) { check(42); reject(); } })\n"
        "  .catch(() => check(42));\n"
        "queueMicrotask(() => { setData(a); queueMicrotask(() => check(a)); });\n"
        "setData(outer); complete(); fail();");
    assert(!JS_IsException(ret));
    JS_FreeValue(ctx, ret);
    while (JS_IsJobPending(rt)) {
        assert(JS_ExecutePendingJob(rt, &job_ctx) == 1);
        ret = eval(ctx, "getData() === outer");
        assert(JS_IsBool(ret) && JS_VALUE_GET_BOOL(ret));
        JS_FreeValue(ctx, ret);
    }
    ret = eval(ctx, "seen.length === 12 && seen.every(Boolean)");
    assert(JS_IsBool(ret) && JS_VALUE_GET_BOOL(ret));
    JS_FreeValue(ctx, ret);

    ret = eval(ctx, "setData(a); queueMicrotask(() => { setData(b); throw 7; }); setData(outer);");
    assert(!JS_IsException(ret));
    JS_FreeValue(ctx, ret);
    assert(JS_ExecutePendingJob(rt, &job_ctx) == -1 && job_ctx == ctx);
    ret = JS_GetException(ctx);
    assert(JS_IsNumber(ret) && JS_VALUE_GET_INT(ret) == 7);
    JS_FreeValue(ctx, ret);
    ret = eval(ctx, "getData() === outer");
    assert(JS_IsBool(ret) && JS_VALUE_GET_BOOL(ret));
    JS_FreeValue(ctx, ret);
    JS_FreeContext(ctx);
    JS_FreeRuntime(rt);
}

static JSValue unexpected_job(JSContext *ctx, int argc, JSValueConst *argv)
{
    assert(false && "runtime teardown should discard this job");
    return JS_UNDEFINED;
}

static int embedder_data_finalized;

static void finalize_embedder_data(JSRuntime *rt, JSValueConst val)
{
    embedder_data_finalized++;
}

static void continuation_embedder_data_gc(void)
{
    JSRuntime *rt = JS_NewRuntime();
    JSContext *ctx = JS_NewContext(rt);
    JSClassID class_id = 0;
    JSClassDef def = { .class_name = "EmbedderData", .finalizer = finalize_embedder_data };
    JS_NewClassID(rt, &class_id);
    assert(JS_NewClass(rt, class_id, &def) == 0);
    JSValue data = JS_NewObjectClass(ctx, class_id);
    JS_SetContinuationPreservedEmbedderData(rt, data);
    /* data -> promise -> reactions -> data, with no external references. */
    JSValue resolvers[2];
    JSValue promise = JS_NewPromiseCapability(ctx, resolvers);
    JSAtom then = JS_NewAtom(ctx, "then");
    JSValue chained = JS_Invoke(ctx, promise, then, 0, NULL);
    assert(!JS_IsException(chained));
    JS_FreeAtom(ctx, then);
    JS_FreeValue(ctx, chained);
    JS_FreeValue(ctx, resolvers[0]);
    JS_FreeValue(ctx, resolvers[1]);
    assert(JS_SetPropertyStr(ctx, data, "promise", promise) >= 0);
    JS_FreeValue(ctx, data);
    JS_RunGC(rt);
    assert(embedder_data_finalized == 0);
    JS_SetContinuationPreservedEmbedderData(rt, JS_UNDEFINED);
    JS_RunGC(rt);
    assert(embedder_data_finalized == 1);

    data = JS_NewObjectClass(ctx, class_id);
    JS_SetContinuationPreservedEmbedderData(rt, data);
    JS_FreeValue(ctx, data);
    assert(JS_EnqueueJob(ctx, unexpected_job, 0, NULL) == 0);
    data = JS_NewObjectClass(ctx, class_id);
    JS_SetContinuationPreservedEmbedderData(rt, data);
    JS_FreeValue(ctx, data);
    JS_RunGC(rt);
    assert(embedder_data_finalized == 1);
    JS_FreeContext(ctx);
    JS_FreeRuntime(rt); /* release both the undrained job and the active slot */
    assert(embedder_data_finalized == 3);
}

typedef struct ModuleRejections {
    JSValue promises[2];
    size_t count;
} ModuleRejections;

static void track_module_rejection(JSContext *ctx, JSValueConst promise,
                                   JSValueConst reason, bool handled, void *opaque)
{
    ModuleRejections *rejections = opaque;
    if (!handled) {
        assert(rejections->count < countof(rejections->promises));
        rejections->promises[rejections->count++] = JS_DupValue(ctx, promise);
    }
}

static void sync_module_rejection_tracking(void)
{
    static const char source[] =
        "const reason = new Error('shared'); "
        "globalThis.guestRejection = Promise.reject(reason); "
        "throw reason;";
    JSRuntime *rt = JS_NewRuntime();
    JSContext *ctx = JS_NewContext(rt);
    ModuleRejections rejections = { 0 };
    JS_SetHostPromiseRejectionTracker(rt, track_module_rejection, &rejections);

    JSValue module = JS_Eval(ctx, source, strlen(source), "body.mjs", JS_EVAL_TYPE_MODULE);
    JSValue guest = eval(ctx, "guestRejection");
    assert(JS_PromiseState(ctx, module) == JS_PROMISE_REJECTED);
    assert(rejections.count == 2);
    assert(JS_IsStrictEqual(ctx, guest, rejections.promises[0]));
    assert(JS_IsStrictEqual(ctx, module, rejections.promises[1]));

    JS_FreeValue(ctx, guest);
    JS_FreeValue(ctx, module);
    for (size_t i = 0; i < rejections.count; i++)
        JS_FreeValue(ctx, rejections.promises[i]);
    JS_FreeContext(ctx);
    JS_FreeRuntime(rt);
}

typedef struct TestClock {
    int64_t wall_us;
    uint64_t monotonic_ns;
    int32_t offset_seconds;
    int64_t last_second;
} TestClock;

static int64_t test_date_now(void *opaque)
{
    return ((TestClock *)opaque)->wall_us;
}

static uint64_t test_hrtime(void *opaque)
{
    return ((TestClock *)opaque)->monotonic_ns;
}

static int32_t test_offset(void *opaque, int64_t second)
{
    TestClock *clock = opaque;
    assert(second >= -8640000000000LL && second <= 8640000000000LL);
    clock->last_second = second;
    return clock->offset_seconds;
}

static void check_clock(JSContext *ctx, const char *source)
{
    JSValue result = eval(ctx, source);
    assert(JS_IsBool(result) && JS_VALUE_GET_BOOL(result));
    JS_FreeValue(ctx, result);
}

static void host_hooks(void)
{
    JSHostHooks hooks = { test_date_now, test_hrtime, test_offset };
    TestClock a = { 1234567, 4000000, 8 * 3600, 0 };
    TestClock b = { 9876000, 9000000, -5 * 3600, 0 };
    JSRuntime *rt1 = JS_NewRuntime();
    JSRuntime *rt2 = JS_NewRuntime();
    JSContext *ctx1, *ctx2;

    JS_SetRuntimeOpaque(rt1, &b);
    JS_SetHostHooks(rt1, &hooks, &a);
    assert(JS_GetRuntimeOpaque(rt1) == &b);
    JS_SetHostHooks(rt2, &hooks, &b);
    memset(&hooks, 0, sizeof(hooks)); /* the runtime owns a copy */
    ctx1 = JS_NewContext(rt1);
    ctx2 = JS_NewContext(rt2);
    a.monotonic_ns += 1250000;
    check_clock(ctx1, "Date.now() === 1234 && +new Date() === 1234 && "
                "Date() === new Date(1234).toString() && "
                "performance.timeOrigin === 4 && performance.now() === 1.25 && "
                "new Date(0).getTimezoneOffset() === -480 && "
                "+new Date(1970, 0, 1, 8) === 0 && "
                "new Date(-1).getHours() === 7");
    assert(a.last_second == -1); /* floor Unix seconds before the epoch */
    check_clock(ctx2, "Date.now() === 9876 && performance.timeOrigin === 9 && "
                "performance.now() === 0 && new Date(0).getHours() === 19 && "
                "Date.parse('1969-12-31T19:00:00') === 0");
    check_clock(ctx1, "Date.now() === 1234 && new Date(0).getHours() === 8");
    JS_FreeContext(ctx1);
    JS_FreeContext(ctx2);

    /* An offset alone can include seconds and must be applied before TimeClip. */
    hooks.timezone_offset_seconds = test_offset;
    a.offset_seconds = 90;
    JS_SetHostHooks(rt1, &hooks, &a);
    ctx1 = JS_NewContext(rt1);
    check_clock(ctx1, "Date.now() !== 1234 && new Date(0).getSeconds() === 30 && "
                "new Date(0).getTimezoneOffset() === -1.5 && "
                "+new Date(275760, 8, 13, 0, 1, 30) === 8640000000000000 && "
                "Number.isNaN(+new Date(2026, 0, 1, 1e100))");
    JS_FreeContext(ctx1);
    JS_SetHostHooks(rt2, NULL, NULL);
    ctx2 = JS_NewContext(rt2);
    check_clock(ctx2, "Date.now() !== 9876 && Number.isFinite(performance.now())");
    JS_FreeContext(ctx2);
    JS_FreeRuntime(rt1);
    JS_FreeRuntime(rt2);
}

/* Enter another runtime while a computation is tracking reads. */
static JSValue signal_other_runtime(JSContext *ctx, JSValueConst this_val,
                                    int argc, JSValueConst *argv)
{
    JSContext *other = JS_GetContextOpaque(ctx);
    JSValue ret = eval(other, "state.set(state.get() + 1)");

    assert(JS_IsUndefined(ret));
    return JS_UNDEFINED;
}

static JSValue signal_notify(JSContext *ctx, JSValueConst this_val,
                             int argc, JSValueConst *argv)
{
    /* Synchronous notification only schedules work. Do not pull here. */
    int *calls = JS_GetContextOpaque(ctx);
    (*calls)++;
    return JS_UNDEFINED;
}

static void signal_realms(void)
{
    JSRuntime *rt = JS_NewRuntime();
    JSContext *a = JS_NewContext(rt), *b = JS_NewContext(rt);
    JSValue global, state, ret;

    state = eval(a, "let calls = 0;"
                    "const s = new Signal.State(0);"
                    "const w = new Signal.subtle.Watcher(() => calls++);"
                    "w.watch(s); s");
    assert(JS_IsObject(state));
    global = JS_GetGlobalObject(b);
    assert(JS_SetPropertyStr(b, global, "s", state) >= 0);
    JS_FreeValue(b, global);
    ret = eval(b, "let calls = 0, blocked = false;"
                  "const c = new Signal.Computed(() => s.get() * 2);"
                  "const w = new Signal.subtle.Watcher(() => {"
                  "  calls++;"
                  "  try { s.get(); } catch { blocked = true; }"
                  "}); w.watch(c); c.get() === 0");
    assert(JS_IsBool(ret) && JS_ToBool(b, ret) == 1);
    ret = eval(a, "s.set(1); calls === 1");
    assert(JS_IsBool(ret) && JS_ToBool(a, ret) == 1);
    ret = eval(b, "blocked && calls === 1 && c.get() === 2");
    assert(JS_IsBool(ret) && JS_ToBool(b, ret) == 1);
    ret = eval(b, "w.unwatch(c)");
    assert(JS_IsUndefined(ret));
    JS_FreeContext(b);
    JS_RunGC(rt);
    ret = eval(a, "w.watch(); s.set(2); calls === 2 && "
                  "Signal.subtle.introspectSinks(s).length === 1");
    assert(JS_IsBool(ret) && JS_ToBool(a, ret) == 1);
    JS_FreeContext(a);
    JS_FreeRuntime(rt);
}

static void signals(void)
{
    const char *example =
        "if (Signal !== globalThis.Signal) throw Error();"
        "const servings = new Signal.State(2);"
        "const flour = new Signal.Computed(() => servings.get() * 100);"
        "servings.set(7);"
        "if (flour.get() !== 700) throw Error();"
        "let pending = false;"
        "const w = new Signal.subtle.Watcher(() => { pending = true; });"
        "w.watch(flour); servings.set(8);"
        "if (!pending || w.getPending()[0] !== flour) throw Error();";
    JSRuntime *rt = JS_NewRuntime(), *rt2 = JS_NewRuntime();
    JSContext *ctx = JS_NewContext(rt), *other = JS_NewContext(rt2);
    JSValue ret, global, get, ctor, notify, w, watch, unwatch, c, pending;
    int calls = 0;

    ret = eval(ctx, example);
    assert(JS_IsUndefined(ret));
    JS_FreeContext(ctx);
    JS_RunGC(rt); /* unreachable live graph with pending work */

    ctx = JS_NewContext(rt);
    ret = JS_Eval(ctx, example, strlen(example), "signals.mjs", JS_EVAL_TYPE_MODULE);
    assert(JS_PromiseState(ctx, ret) == JS_PROMISE_FULFILLED);
    JS_FreeValue(ctx, ret);

    ret = eval(other, "const state = new Signal.State(0);"
                      "let calls = 0;"
                      "const w = new Signal.subtle.Watcher(() => calls++);"
                      "w.watch(state)");
    assert(JS_IsUndefined(ret));
    JS_SetContextOpaque(ctx, other);
    global = JS_GetGlobalObject(ctx);
    assert(JS_SetPropertyStr(ctx, global, "enter",
                             JS_NewCFunction(ctx, signal_other_runtime, "enter", 0)) >= 0);
    JS_FreeValue(ctx, global);
    ret = eval(ctx, "new Signal.Computed(enter).get()");
    assert(JS_IsUndefined(ret));
    ret = eval(other, "calls === 1");
    assert(JS_IsBool(ret) && JS_ToBool(other, ret) == 1);

    /* Resolve the lazy method first. Failure to allocate a tracking edge
       must not leave an apparently valid cache without dependencies. */
    get = eval(other, "const c = new Signal.Computed(() => state.get());"
                      "c.get; () => c.get()");
    assert(JS_IsFunction(other, get));
    JS_SetMemoryLimit(rt2, 1);
    ret = JS_Call(other, get, JS_UNDEFINED, 0, NULL);
    JS_SetMemoryLimit(rt2, SIZE_MAX);
    assert(JS_IsException(ret));
    JS_FreeValue(other, JS_GetException(other));
    ret = JS_Call(other, get, JS_UNDEFINED, 0, NULL);
    assert(JS_IsNumber(ret) && JS_VALUE_GET_INT(ret) == 1);

    /* Mount through the public API. Retain the watcher until unmount. */
    JS_SetContextOpaque(other, &calls);
    ctor = eval(other, "Signal.subtle.Watcher");
    notify = JS_NewCFunction(other, signal_notify, "notify", 0);
    w = JS_CallConstructor(other, ctor, 1, (JSValueConst *)&notify);
    assert(JS_IsObject(w));
    JS_FreeValue(other, notify);
    JS_FreeValue(other, ctor);
    watch = JS_GetPropertyStr(other, w, "watch");
    unwatch = JS_GetPropertyStr(other, w, "unwatch");
    pending = JS_GetPropertyStr(other, w, "getPending");
    c = eval(other, "c");
    ret = JS_Call(other, watch, w, 1, (JSValueConst *)&c);
    assert(JS_IsUndefined(ret));
    ret = eval(other, "state.set(3); state.set(4)");
    assert(JS_IsUndefined(ret) && calls == 1);

    /* At a host safe point pull the latest value and rearm. */
    ret = JS_Call(other, pending, w, 0, NULL);
    assert(JS_IsArray(ret));
    global = JS_GetPropertyUint32(other, ret, 0);
    assert(JS_IsStrictEqual(other, global, c));
    JS_FreeValue(other, global);
    JS_FreeValue(other, ret);
    ret = JS_Call(other, get, JS_UNDEFINED, 0, NULL);
    assert(JS_IsNumber(ret) && JS_VALUE_GET_INT(ret) == 4);
    ret = JS_Call(other, watch, w, 0, NULL);
    assert(JS_IsUndefined(ret));
    ret = eval(other, "state.set(5)");
    assert(JS_IsUndefined(ret) && calls == 2);
    ret = JS_Call(other, unwatch, w, 1, (JSValueConst *)&c);
    assert(JS_IsUndefined(ret));
    ret = JS_Call(other, pending, w, 0, NULL);
    assert(JS_IsArray(ret));
    global = JS_GetPropertyUint32(other, ret, 0);
    assert(JS_IsUndefined(global));
    JS_FreeValue(other, ret);
    JS_FreeValue(other, pending);
    JS_FreeValue(other, c);
    JS_FreeValue(other, watch);
    JS_FreeValue(other, unwatch);
    JS_FreeValue(other, w);
    JS_FreeValue(other, get);
    ret = eval(other, "state.set(6)");
    assert(JS_IsUndefined(ret) && calls == 2);

    JS_FreeContext(other);
    JS_FreeRuntime(rt2);
    JS_FreeContext(ctx);
    JS_FreeRuntime(rt);
}

int main(void)
{
    signals();
    signal_realms();
    host_hooks();
    cfunctions();
    sync_call();
    async_call();
    async_call_stack_overflow();
    raw_context_global_var();
    is_array();
    module_serde();
    module_function_source();
    distinct_import_requests();
    runtime_cstring_free();
    cstring_allocation_failure();
    utf16_string();
    weak_map_gc_check();
    promise_hook();
    sync_module_rejection_tracking();
    continuation_preserved_embedder_data();
    continuation_embedder_data_gc();
    dump_memory_usage();
    new_errors();
    global_object_prototype();
    slice_string_tocstring();
    immutable_array_buffer();
    get_uint8array();
    new_symbol();
    return 0;
}

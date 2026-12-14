#include <stdio.h>
#include <string.h>
#include "quickjs.h"

/* Only this test embedder imports the browser's offset function. */
extern int32_t browser_offset_seconds(void *opaque, int64_t unix_seconds);

int main(int argc, char **argv)
{
    JSHostHooks hooks = { 0 };
    JSRuntime *rt = JS_NewRuntime();
    JSContext *ctx;
    JSValue result;
    int failed = 1;

    if (!rt)
        return 1;
    hooks.timezone_offset_seconds = browser_offset_seconds;
    JS_SetHostHooks(rt, &hooks, NULL);
    ctx = JS_NewContext(rt);
    if (ctx && argc == 2) {
        result = JS_Eval(ctx, argv[1], strlen(argv[1]), "<wasm-date>", JS_EVAL_TYPE_GLOBAL);
        failed = JS_IsException(result);
        if (failed) {
            JSValue error = JS_GetException(ctx);
            const char *message = JS_ToCString(ctx, error);
            if (message)
                fprintf(stderr, "%s\n", message);
            JS_FreeCString(ctx, message);
            JS_FreeValue(ctx, error);
        }
        JS_FreeValue(ctx, result);
    }
    if (ctx)
        JS_FreeContext(ctx);
    JS_FreeRuntime(rt);
    return failed;
}

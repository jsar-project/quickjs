/* Standalone benchmark. See SIGNALS.md for the build command and metrics. */
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#ifdef __APPLE__
#include <malloc/malloc.h>
#else
#include <malloc.h>
#endif
#include "quickjs.h"

static int64_t allocations;

static void *count_malloc(void *opaque, size_t size)
{
    allocations++;
    return malloc(size);
}

static void *count_calloc(void *opaque, size_t n, size_t size)
{
    allocations++;
    return calloc(n, size);
}

static void *count_realloc(void *opaque, void *ptr, size_t size)
{
    allocations++;
    return realloc(ptr, size);
}

static void count_free(void *opaque, void *ptr)
{
    free(ptr);
}

static size_t usable(const void *ptr)
{
#ifdef __APPLE__
    return malloc_size(ptr);
#else
    return malloc_usable_size((void *)ptr);
#endif
}

static void check(JSContext *ctx, JSValueConst value)
{
    if (JS_IsException(value)) {
        JSValue error = JS_GetException(ctx);
        fprintf(stderr, "%s\n", JS_ToCString(ctx, error));
        exit(1);
    }
}

static int compare(const void *a, const void *b)
{
    double x = *(const double *)a, y = *(const double *)b;
    return (x > y) - (x < y);
}

static double run(const char *script, const char *name, int n, int native)
{
    static const JSMallocFunctions mf = {
        count_calloc, count_malloc, count_free, count_realloc, usable
    };
    JSRuntime *rt = JS_NewRuntime2(&mf, NULL);
    JSContext *ctx = JS_NewContext(rt);
    JSMemoryUsage before, after;
    JSValue global, setup, fn, args[2], ret;
    double samples[5], checksum = 0, value;
    int64_t setup_calls;
    int i;

    JS_SetMaxStackSize(rt, 4 << 20);
    ret = JS_Eval(ctx, script, strlen(script), "bench_signal.js", JS_EVAL_TYPE_GLOBAL);
    check(ctx, ret);
    JS_FreeValue(ctx, ret);
    global = JS_GetGlobalObject(ctx);
    setup = JS_GetPropertyStr(ctx, global, "setup");
    args[0] = JS_NewBool(ctx, native);
    args[1] = JS_NewString(ctx, name);
    JS_RunGC(rt);
    JS_ComputeMemoryUsage(rt, &before);
    allocations = 0;
    fn = JS_Call(ctx, setup, JS_UNDEFINED, 2, args);
    check(ctx, fn);
    setup_calls = allocations;
    JS_RunGC(rt);
    JS_ComputeMemoryUsage(rt, &after);

    args[0] = JS_NewInt32(ctx, 100);
    ret = JS_Call(ctx, fn, JS_UNDEFINED, 1, args);
    check(ctx, ret);
    JS_FreeValue(ctx, ret);
    args[0] = JS_NewInt32(ctx, n);
    allocations = 0;
    for (i = 0; i < 5; i++) {
        clock_t start = clock();
        ret = JS_Call(ctx, fn, JS_UNDEFINED, 1, args);
        samples[i] = (double)(clock() - start) * 1e9 / CLOCKS_PER_SEC / n;
        check(ctx, ret);
        if (JS_ToFloat64(ctx, &value, ret))
            exit(1);
        checksum += value;
        JS_FreeValue(ctx, ret);
    }
    qsort(samples, 5, sizeof(double), compare);
    printf("%-6s %-6s %9.1f %10" PRId64 " %10" PRId64 " %9" PRId64
           " %10" PRId64 " %10" PRId64 "\n",
           name, native ? "native" : "JS", samples[2],
           after.malloc_size - before.malloc_size,
           after.obj_size + after.prop_size - before.obj_size - before.prop_size,
           after.obj_count - before.obj_count, setup_calls, allocations);
    JS_FreeValue(ctx, args[1]);
    JS_FreeValue(ctx, fn);
    JS_FreeValue(ctx, setup);
    JS_FreeValue(ctx, global);
    JS_FreeContext(ctx);
    JS_FreeRuntime(rt);
    return checksum;
}

int main(void)
{
    static const struct { const char *name; int n; } cases[] = {
        { "read", 1000000 }, { "write", 1000000 }, { "fan", 1000 },
        { "chain", 1000 }, { "sparse", 50000 }
    };
    char script[65536];
    FILE *f = fopen("tests/bench_signal.js", "rb");
    size_t i, len;

    if (!f)
        return 1;
    len = fread(script, 1, sizeof(script) - 1, f);
    if (!feof(f))
        return 1;
    fclose(f);
    script[len] = 0;
    puts("case   impl       ns/op      bytes   obj+prop   objects setupCalls   runCalls");
    for (i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        double js = run(script, cases[i].name, cases[i].n, 0);
        double native = run(script, cases[i].name, cases[i].n, 1);
        if (js != native) {
            fprintf(stderr, "%s checksum mismatch\n", cases[i].name);
            return 1;
        }
    }
    return 0;
}

/*
 * bench_pp.c -- benchmarks for the pretty printer library.
 *
 * Each benchmark runs a workload in a tight loop, reports elapsed time
 * and throughput. Build with Release or Profile for meaningful numbers:
 *
 *   cmake -DCMAKE_BUILD_TYPE=Release -DPP_SANITIZERS=OFF ..
 *   cmake -DCMAKE_BUILD_TYPE=Profile -DPP_SANITIZERS=OFF ..  (for gprof)
 */

#define PP_IMPLEMENTATION
#include "pp.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* -------------------------------------------------------------------------- */
/* Timing helpers                                                             */
/* -------------------------------------------------------------------------- */

static double
now_sec(void) {
    return (double) clock() / (double) CLOCKS_PER_SEC;
}

typedef struct {
    const char *name;
    double      elapsed_sec;
    long        iterations;
} bench_result;

static void
bench_report(bench_result res) {
    double ns_per_iter = (res.elapsed_sec / (double) res.iterations) * 1e9;
    double iters_per_sec = (double) res.iterations / res.elapsed_sec;
    printf("  %-30s  %8ld iters  %10.1f ns/iter  (%9.0f iter/s)\n",
           res.name, res.iterations, ns_per_iter, iters_per_sec);
}

/* Minimum wall-clock seconds to run each benchmark. */
#define MIN_BENCH_SECS 1.0

/* -------------------------------------------------------------------------- */
/* Benchmark: small document build + render                                   */
/* -------------------------------------------------------------------------- */

static bench_result
bench_small_doc(void) {
    pp_arena *arena = pp_arena_new();
    long iters = 0;
    double start = now_sec();
    double elapsed;
    bench_result res;

    do {
        pp_doc *doc;
        char *out;
        pp_arena_reset(arena);

        /* Build: group("hello" <> line <> "world") */
        doc = pp_group(arena,
            pp_concat(arena, pp_text(arena, "hello"),
            pp_concat(arena, pp_line(), pp_text(arena, "world"))));
        out = pp_render(doc, 80);
        free(out);

        iters++;
        elapsed = now_sec() - start;
    } while (elapsed < MIN_BENCH_SECS);

    pp_arena_free(arena);
    res.name = "small_doc (build+render)";
    res.elapsed_sec = elapsed;
    res.iterations = iters;
    return res;
}

/* -------------------------------------------------------------------------- */
/* Benchmark: JSON-like nested structure                                      */
/* -------------------------------------------------------------------------- */

static pp_doc *
make_json_array(pp_arena *arena, int depth, int width) {
    pp_doc *sep = pp_concat(arena, pp_text(arena, ","), pp_line());

    if (depth <= 0) {
        pp_doc *items[8];
        int count = width < 8 ? width : 8;
        int idx;
        for (idx = 0; idx < count; idx++)
            items[idx] = pp_text(arena, "42");
        return pp_group(arena,
            pp_surround(arena, 2, pp_text(arena, "["),
                pp_join(arena, sep, items, (size_t) count),
                pp_text(arena, "]")));
    }

    {
        pp_doc *items[4];
        int count = width < 4 ? width : 4;
        int idx;
        for (idx = 0; idx < count; idx++)
            items[idx] = make_json_array(arena, depth - 1, width);

        return pp_group(arena,
            pp_surround(arena, 2, pp_text(arena, "["),
                pp_join(arena, sep, items, (size_t) count),
                pp_text(arena, "]")));
    }
}

static bench_result
bench_json_nested(void) {
    pp_arena *arena = pp_arena_new();
    long iters = 0;
    double start = now_sec();
    double elapsed;
    bench_result res;

    do {
        pp_doc *doc;
        char *out;
        pp_arena_reset(arena);

        doc = make_json_array(arena, 3, 4);
        out = pp_render(doc, 60);
        free(out);

        iters++;
        elapsed = now_sec() - start;
    } while (elapsed < MIN_BENCH_SECS);

    pp_arena_free(arena);
    res.name = "json_nested (depth=3,w=4)";
    res.elapsed_sec = elapsed;
    res.iterations = iters;
    return res;
}

/* -------------------------------------------------------------------------- */
/* Benchmark: wide join (many siblings)                                       */
/* -------------------------------------------------------------------------- */

#define WIDE_JOIN_COUNT 500

static bench_result
bench_wide_join(void) {
    pp_arena *arena = pp_arena_new();
    long iters = 0;
    double start = now_sec();
    double elapsed;
    bench_result res;

    pp_doc *items[WIDE_JOIN_COUNT];

    do {
        int idx;
        pp_doc *sep;
        pp_doc *doc;
        char *out;
        pp_arena_reset(arena);

        for (idx = 0; idx < WIDE_JOIN_COUNT; idx++)
            items[idx] = pp_text(arena, "item");

        sep = pp_concat(arena, pp_text(arena, ","), pp_line());
        doc = pp_group(arena,
            pp_surround(arena, 2, pp_text(arena, "["),
                pp_join(arena, sep, items, WIDE_JOIN_COUNT),
                pp_text(arena, "]")));
        out = pp_render(doc, 80);
        free(out);

        iters++;
        elapsed = now_sec() - start;
    } while (elapsed < MIN_BENCH_SECS);

    pp_arena_free(arena);
    res.name = "wide_join (500 items)";
    res.elapsed_sec = elapsed;
    res.iterations = iters;
    return res;
}

/* -------------------------------------------------------------------------- */
/* Benchmark: deep nesting (stress stack growth)                              */
/* -------------------------------------------------------------------------- */

#define DEEP_NEST_DEPTH 2000

static bench_result
bench_deep_nesting(void) {
    pp_arena *arena = pp_arena_new();
    long iters = 0;
    double start = now_sec();
    double elapsed;
    bench_result res;

    do {
        pp_doc *doc;
        int idx;
        char *out;
        pp_arena_reset(arena);

        doc = pp_text(arena, "leaf");
        for (idx = 0; idx < DEEP_NEST_DEPTH; idx++)
            doc = pp_group(arena, pp_nest(arena, 1,
                pp_concat(arena, pp_line(), doc)));

        out = pp_render(doc, 80);
        free(out);

        iters++;
        elapsed = now_sec() - start;
    } while (elapsed < MIN_BENCH_SECS);

    pp_arena_free(arena);
    res.name = "deep_nesting (2000 levels)";
    res.elapsed_sec = elapsed;
    res.iterations = iters;
    return res;
}

/* -------------------------------------------------------------------------- */
/* Benchmark: arena allocation throughput                                     */
/* -------------------------------------------------------------------------- */

#define ARENA_ALLOC_COUNT 100000

static bench_result
bench_arena_alloc(void) {
    pp_arena *arena = pp_arena_new();
    long iters = 0;
    double start = now_sec();
    double elapsed;
    bench_result res;

    do {
        pp_doc *sink;
        int idx;
        pp_arena_reset(arena);

        for (idx = 0; idx < ARENA_ALLOC_COUNT; idx++)
            sink = pp_text(arena, "x");
        (void) sink;

        iters++;
        elapsed = now_sec() - start;
    } while (elapsed < MIN_BENCH_SECS);

    pp_arena_free(arena);

    res.name = "arena_alloc (100k texts)";
    res.elapsed_sec = elapsed;
    res.iterations = iters;
    return res;
}

/* -------------------------------------------------------------------------- */
/* Benchmark: render_to (pre-sized buffer, no malloc per render)              */
/* -------------------------------------------------------------------------- */

static bench_result
bench_render_to(void) {
    pp_arena *arena = pp_arena_new();
    pp_doc *sep;
    pp_doc *items[20];
    int idx;
    pp_doc *doc;
    size_t need;
    char *buf;
    long iters = 0;
    double start;
    double elapsed;
    bench_result res;

    /* Build document once. */
    sep = pp_concat(arena, pp_text(arena, ","), pp_line());
    for (idx = 0; idx < 20; idx++)
        items[idx] = pp_text(arena, "element");

    doc = pp_group(arena,
        pp_surround(arena, 2, pp_text(arena, "["),
            pp_join(arena, sep, items, 20),
            pp_text(arena, "]")));

    /* Size the buffer. */
    need = pp_render_to(doc, 80, NULL, 0);
    buf = (char *) malloc(need + 1);

    start = now_sec();

    do {
        pp_render_to(doc, 80, buf, need + 1);
        iters++;
        elapsed = now_sec() - start;
    } while (elapsed < MIN_BENCH_SECS);

    free(buf);
    pp_arena_free(arena);
    res.name = "render_to (20 elems, reuse buf)";
    res.elapsed_sec = elapsed;
    res.iterations = iters;
    return res;
}

/* -------------------------------------------------------------------------- */
/* Main.                                                                      */
/* -------------------------------------------------------------------------- */

int
main(void) {
    printf("pp benchmarks (min %.1fs per bench)\n", MIN_BENCH_SECS);
    printf("----------------------------------------------------------------------\n");

    bench_report(bench_small_doc());
    bench_report(bench_json_nested());
    bench_report(bench_wide_join());
    bench_report(bench_deep_nesting());
    bench_report(bench_arena_alloc());
    bench_report(bench_render_to());

    printf("----------------------------------------------------------------------\n");
    return 0;
}

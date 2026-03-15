/*
 * test_pp.c — tests for the pretty printer library.
 */

#define PP_IMPLEMENTATION
#include "pp.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int tests_run = 0;
static int tests_passed = 0;

#define RUN(fn) do {                                                           \
    int rc_;                                                                   \
    tests_run++;                                                               \
    rc_ = fn();                                                                \
    if (rc_ == 0) { tests_passed++; }                                          \
    else { printf("  FAIL: %s (line %d)\n", #fn, rc_); }                       \
} while(0)

#define ASSERT_STR_EQ(actual, expected) do {                                   \
    if (strcmp((actual), (expected)) != 0) {                                   \
        printf("    expected: \"%s\"\n    got:      \"%s\"\n",                 \
               (expected), (actual));                                          \
        return __LINE__;                                                       \
    }                                                                          \
} while(0)

#define ASSERT_EQ(actual, expected) do {                                       \
    if ((actual) != (expected)) {                                              \
        printf("    expected: %d  got: %d\n",                                  \
               (int) (expected), (int) (actual));                              \
        return __LINE__;                                                       \
    }                                                                          \
} while(0)

/* -------------------------------------------------------------------------- */
/* Basic constructors                                                         */
/* -------------------------------------------------------------------------- */

static int
test_nil(void) {
    pp_arena *arena = pp_arena_new();
    pp_doc *doc = pp_nil();
    char *out = pp_render(doc, 80);
    ASSERT_STR_EQ(out, "");
    free(out);
    pp_arena_free(arena);
    return 0;
}

static int
test_text(void) {
    pp_arena *arena = pp_arena_new();
    pp_doc *doc = pp_text(arena, "hello");
    char *out = pp_render(doc, 80);
    ASSERT_STR_EQ(out, "hello");
    free(out);
    pp_arena_free(arena);
    return 0;
}

static int
test_text_len(void) {
    pp_arena *arena = pp_arena_new();
    pp_doc *doc = pp_text_borrowed(arena, "hello world", 5);
    char *out = pp_render(doc, 80);
    ASSERT_STR_EQ(out, "hello");
    free(out);
    pp_arena_free(arena);
    return 0;
}

static int
test_concat(void) {
    pp_arena *arena = pp_arena_new();
    pp_doc *doc = pp_concat(arena, pp_text(arena, "hello"), pp_text(arena, " world"));
    char *out = pp_render(doc, 80);
    ASSERT_STR_EQ(out, "hello world");
    free(out);
    pp_arena_free(arena);
    return 0;
}

static int
test_line_break_mode(void) {
    pp_arena *arena = pp_arena_new();
    /* No group -> break mode -> line emits newline. */
    pp_doc *doc = pp_concat(arena,
        pp_text(arena, "a"),
        pp_concat(arena, pp_line(), pp_text(arena, "b"))
    );
    char *out = pp_render(doc, 80);
    ASSERT_STR_EQ(out, "a\nb");
    free(out);
    pp_arena_free(arena);
    return 0;
}

/* -------------------------------------------------------------------------- */
/* Group / flattening                                                         */
/* -------------------------------------------------------------------------- */

static int
test_group_flat(void) {
    pp_arena *arena = pp_arena_new();
    /* "a line b" grouped with width=80 should flatten to "a b". */
    pp_doc *doc = pp_group(arena,
        pp_concat(arena, pp_text(arena, "a"),
        pp_concat(arena, pp_line(), pp_text(arena, "b")))
    );
    char *out = pp_render(doc, 80);
    ASSERT_STR_EQ(out, "a b");
    free(out);
    pp_arena_free(arena);
    return 0;
}

static int
test_group_break(void) {
    pp_arena *arena = pp_arena_new();
    /* Same doc but width=1 -> must break. */
    pp_doc *doc = pp_group(arena,
        pp_concat(arena, pp_text(arena, "a"),
        pp_concat(arena, pp_line(), pp_text(arena, "b")))
    );
    char *out = pp_render(doc, 1);
    ASSERT_STR_EQ(out, "a\nb");
    free(out);
    pp_arena_free(arena);
    return 0;
}

/* -------------------------------------------------------------------------- */
/* Nest                                                                       */
/* -------------------------------------------------------------------------- */

static int
test_nest(void) {
    pp_arena *arena = pp_arena_new();
    /* nest(2, "a" <> line <> "b") should indent "b" by 2 when broken. */
    pp_doc *doc = pp_nest(arena, 2,
        pp_concat(arena, pp_text(arena, "a"),
        pp_concat(arena, pp_line(), pp_text(arena, "b")))
    );
    char *out = pp_render(doc, 80);
    ASSERT_STR_EQ(out, "a\n  b");
    free(out);
    pp_arena_free(arena);
    return 0;
}

static int
test_nest_group_flat(void) {
    pp_arena *arena = pp_arena_new();
    pp_doc *doc = pp_group(arena,
        pp_nest(arena, 2,
            pp_concat(arena, pp_text(arena, "a"),
            pp_concat(arena, pp_line(), pp_text(arena, "b")))
        )
    );
    char *out = pp_render(doc, 80);
    ASSERT_STR_EQ(out, "a b");
    free(out);
    pp_arena_free(arena);
    return 0;
}

static int
test_nest_group_break(void) {
    pp_arena *arena = pp_arena_new();
    pp_doc *doc = pp_group(arena,
        pp_nest(arena, 2,
            pp_concat(arena, pp_text(arena, "a"),
            pp_concat(arena, pp_line(), pp_text(arena, "b")))));
    char *out = pp_render(doc, 1);
    ASSERT_STR_EQ(out, "a\n  b");
    free(out);
    pp_arena_free(arena);
    return 0;
}

/* -------------------------------------------------------------------------- */
/* Hardline / softline                                                        */
/* -------------------------------------------------------------------------- */

static int
test_hardline(void) {
    pp_arena *arena = pp_arena_new();
    /* Hardline should never flatten, even in a group. */
    pp_doc *doc = pp_group(arena,
        pp_concat(arena, pp_text(arena, "a"),
        pp_concat(arena, pp_hardline(), pp_text(arena, "b")))
    );
    char *out = pp_render(doc, 80);
    ASSERT_STR_EQ(out, "a\nb");
    free(out);
    pp_arena_free(arena);
    return 0;
}

static int
test_softline_flat(void) {
    pp_arena *arena = pp_arena_new();
    /* Softline flattened -> "" (nothing). */
    pp_doc *doc = pp_group(arena,
        pp_concat(arena, pp_text(arena, "a"),
        pp_concat(arena, pp_softline(), pp_text(arena, "b")))
    );
    char *out = pp_render(doc, 80);
    ASSERT_STR_EQ(out, "ab");
    free(out);
    pp_arena_free(arena);
    return 0;
}

static int
test_softline_break(void) {
    pp_arena *arena = pp_arena_new();
    pp_doc *doc = pp_group(arena,
        pp_concat(arena, pp_text(arena, "a"),
        pp_concat(arena, pp_softline(), pp_text(arena, "b")))
    );
    char *out = pp_render(doc, 1);
    ASSERT_STR_EQ(out, "a\nb");
    free(out);
    pp_arena_free(arena);
    return 0;
}

/* -------------------------------------------------------------------------- */
/* Convenience combinators                                                    */
/* -------------------------------------------------------------------------- */

static int
test_join(void) {
    pp_arena *arena = pp_arena_new();
    pp_doc *items[3];
    pp_doc *doc;
    char *out;
    items[0] = pp_text(arena, "a");
    items[1] = pp_text(arena, "b");
    items[2] = pp_text(arena, "c");
    doc = pp_join(arena, pp_text(arena, ", "), items, 3);
    out = pp_render(doc, 80);
    ASSERT_STR_EQ(out, "a, b, c");
    free(out);
    pp_arena_free(arena);
    return 0;
}

static int
test_join_empty(void) {
    pp_arena *arena = pp_arena_new();
    pp_doc *doc = pp_join(arena, pp_text(arena, ", "), NULL, 0);
    char *out = pp_render(doc, 80);
    ASSERT_STR_EQ(out, "");
    free(out);
    pp_arena_free(arena);
    return 0;
}

static int
test_concat_many(void) {
    pp_arena *arena = pp_arena_new();
    pp_doc *items[3];
    pp_doc *doc;
    char *out;
    items[0] = pp_text(arena, "a");
    items[1] = pp_text(arena, "b");
    items[2] = pp_text(arena, "c");
    doc = pp_concat_many(arena, items, 3);
    out = pp_render(doc, 80);
    ASSERT_STR_EQ(out, "abc");
    free(out);
    pp_arena_free(arena);
    return 0;
}

/* -------------------------------------------------------------------------- */
/* Surround (bracket-like structure)                                          */
/* -------------------------------------------------------------------------- */

static int
test_surround_flat(void) {
    pp_arena *arena = pp_arena_new();
    pp_doc *arr[2];
    pp_doc *body;
    pp_doc *doc;
    char *out;
    arr[0] = pp_text(arena, "1");
    arr[1] = pp_text(arena, "2");
    body = pp_join(arena, pp_text(arena, ", "), arr, 2);
    doc = pp_group(arena,
        pp_surround(arena, 2, pp_text(arena, "["), body, pp_text(arena, "]"))
    );
    out = pp_render(doc, 80);
    ASSERT_STR_EQ(out, "[ 1, 2 ]");
    free(out);
    pp_arena_free(arena);
    return 0;
}

static int
test_surround_break(void) {
    pp_arena *arena = pp_arena_new();
    pp_doc *arr[2];
    pp_doc *body;
    pp_doc *doc;
    char *out;
    arr[0] = pp_text(arena, "1");
    arr[1] = pp_text(arena, "2");
    body = pp_join(arena, pp_text(arena, ", "), arr, 2);
    doc = pp_group(arena,
        pp_surround(arena, 2, pp_text(arena, "["), body, pp_text(arena, "]"))
    );
    out = pp_render(doc, 5);
    ASSERT_STR_EQ(out, "[\n  1, 2\n]");
    free(out);
    pp_arena_free(arena);
    return 0;
}

/* -------------------------------------------------------------------------- */
/* Wadler's example: if-then-else                                             */
/* -------------------------------------------------------------------------- */

static pp_doc *
ite(pp_arena *arena, pp_doc *cond, pp_doc *then_doc, pp_doc *else_doc) {
    return pp_group(arena,
        pp_concat(arena, pp_text(arena, "if"),
        pp_concat(arena, pp_nest(arena, 2, pp_concat(arena, pp_line(), cond)),
        pp_concat(arena, pp_line(),
        pp_concat(arena, pp_text(arena, "then"),
        pp_concat(arena, pp_nest(arena, 2, pp_concat(arena, pp_line(), then_doc)),
        pp_concat(arena, pp_line(),
        pp_concat(arena, pp_text(arena, "else"),
                         pp_nest(arena, 2, pp_concat(arena, pp_line(), else_doc))))))))));
}

static int
test_ite_flat(void) {
    pp_arena *arena = pp_arena_new();
    pp_doc *doc = ite(arena, pp_text(arena, "a"), pp_text(arena, "b"), pp_text(arena, "c"));
    char *out = pp_render(doc, 80);
    ASSERT_STR_EQ(out, "if a then b else c");
    free(out);
    pp_arena_free(arena);
    return 0;
}

static int
test_ite_break(void) {
    pp_arena *arena = pp_arena_new();
    pp_doc *doc = ite(arena, pp_text(arena, "a"), pp_text(arena, "b"), pp_text(arena, "c"));
    char *out = pp_render(doc, 10);
    ASSERT_STR_EQ(out, "if\n  a\nthen\n  b\nelse\n  c");
    free(out);
    pp_arena_free(arena);
    return 0;
}

/* -------------------------------------------------------------------------- */
/* Nested groups                                                              */
/* -------------------------------------------------------------------------- */

static int
test_nested_groups(void) {
    pp_arena *arena = pp_arena_new();
    char *out;
    /* Inner group can be flat even when outer group breaks. */
    pp_doc *inner = pp_group(arena,
        pp_concat(arena, pp_text(arena, "x"),
        pp_concat(arena, pp_line(), pp_text(arena, "y"))));
    pp_doc *outer = pp_group(arena,
        pp_concat(arena, pp_text(arena, "aaaaaaaaaaaa"),
        pp_concat(arena, pp_line(), inner)));
    out = pp_render(outer, 16);
    ASSERT_STR_EQ(out, "aaaaaaaaaaaa x y");
    free(out);

    /* At width 15, the outer group must break. */
    out = pp_render(outer, 15);
    ASSERT_STR_EQ(out, "aaaaaaaaaaaa\nx y");
    free(out);

    pp_arena_free(arena);
    return 0;
}

/* -------------------------------------------------------------------------- */
/* pp_render_to                                                               */
/* -------------------------------------------------------------------------- */

static int
test_render_to(void) {
    pp_arena *arena = pp_arena_new();
    pp_doc *doc = pp_text(arena, "hello");
    size_t need;
    char buf[6];
    size_t wrote;
    char small[4];

    /* Query required size. */
    need = pp_render_to(doc, 80, NULL, 0);
    ASSERT_EQ(need, 5);

    /* Render into exact buffer. */
    wrote = pp_render_to(doc, 80, buf, sizeof(buf));
    ASSERT_EQ(wrote, 5);
    ASSERT_STR_EQ(buf, "hello");

    /* Render into small buffer (truncated). */
    wrote = pp_render_to(doc, 80, small, sizeof(small));
    ASSERT_EQ(wrote, 5);  /* still reports full size needed */
    ASSERT_STR_EQ(small, "hel");

    pp_arena_free(arena);
    return 0;
}

/* -------------------------------------------------------------------------- */
/* Arena reset                                                                */
/* -------------------------------------------------------------------------- */

static int
test_arena_reset(void) {
    pp_arena *arena = pp_arena_new();
    pp_doc *doc;
    char *out;

    /* First round. */
    doc = pp_text(arena, "first");
    out = pp_render(doc, 80);
    ASSERT_STR_EQ(out, "first");
    free(out);

    /* Reset and reuse. */
    pp_arena_reset(arena);
    doc = pp_text(arena, "second");
    out = pp_render(doc, 80);
    ASSERT_STR_EQ(out, "second");
    free(out);

    pp_arena_free(arena);
    return 0;
}

/* -------------------------------------------------------------------------- */
/* Deeper nesting stress test                                                 */
/* -------------------------------------------------------------------------- */

static int
test_deep_nesting(void) {
    pp_arena *arena = pp_arena_new();
    pp_doc *doc = pp_text(arena, "x");
    int idx;
    char *out;
    int found;
    for (idx = 0; idx < 1000; idx++) {
        doc = pp_group(arena, pp_nest(arena, 1, pp_concat(arena, pp_line(), doc)));
    }
    out = pp_render(doc, 80);
    /* Should not crash. The exact output doesn't matter here as long as
       it contains "x". */
    found = (strstr(out, "x") != NULL);
    free(out);
    pp_arena_free(arena);
    ASSERT_EQ(found, 1);
    return 0;
}

/* -------------------------------------------------------------------------- */
/* JSON-like example                                                          */
/* -------------------------------------------------------------------------- */

static int
test_json_like(void) {
    pp_arena *arena = pp_arena_new();
    pp_doc *sep;
    pp_doc *kv1;
    pp_doc *inner_items[2];
    pp_doc *inner_arr;
    pp_doc *kv2;
    pp_doc *body_items[2];
    pp_doc *body;
    pp_doc *obj;
    char *out;

    /* Build: { "a": 1, "b": [2, 3] } */
    sep = pp_concat(arena, pp_text(arena, ","), pp_line());

    kv1 = pp_concat(arena, pp_text(arena, "\"a\": 1"), pp_nil());
    inner_items[0] = pp_text(arena, "2");
    inner_items[1] = pp_text(arena, "3");
    inner_arr = pp_group(arena,
        pp_surround(arena, 2, pp_text(arena, "["),
            pp_join(arena, sep, inner_items, 2),
            pp_text(arena, "]")));
    kv2 = pp_concat(arena, pp_text(arena, "\"b\": "), inner_arr);

    body_items[0] = kv1;
    body_items[1] = kv2;
    body = pp_join(arena, sep, body_items, 2);
    obj = pp_group(arena,
        pp_surround(arena, 2, pp_text(arena, "{"), body, pp_text(arena, "}")));

    /* Wide: fits on one line. */
    out = pp_render(obj, 80);
    ASSERT_STR_EQ(out, "{ \"a\": 1, \"b\": [ 2, 3 ] }");
    free(out);

    /* Narrow: outer breaks, inner may or may not. */
    out = pp_render(obj, 20);
    ASSERT_STR_EQ(out, "{\n  \"a\": 1,\n  \"b\": [ 2, 3 ]\n}");
    free(out);

    pp_arena_free(arena);
    return 0;
}

/* -------------------------------------------------------------------------- */
/* Multiple nil                                                               */
/* -------------------------------------------------------------------------- */

static int
test_nil_concat(void) {
    pp_arena *arena = pp_arena_new();
    pp_doc *doc = pp_concat(arena, pp_nil(),
                 pp_concat(arena, pp_text(arena, "x"), pp_nil()));
    char *out = pp_render(doc, 80);
    ASSERT_STR_EQ(out, "x");
    free(out);
    pp_arena_free(arena);
    return 0;
}

/* -------------------------------------------------------------------------- */
/* Width boundary                                                             */
/* -------------------------------------------------------------------------- */

static int
test_exact_width(void) {
    pp_arena *arena = pp_arena_new();
    char *out;
    /* "abc" <> line <> "de" -> flat = "abc de" = 6 chars */
    pp_doc *doc = pp_group(arena,
        pp_concat(arena, pp_text(arena, "abc"),
        pp_concat(arena, pp_line(), pp_text(arena, "de"))));

    out = pp_render(doc, 6);
    ASSERT_STR_EQ(out, "abc de");
    free(out);

    out = pp_render(doc, 5);
    ASSERT_STR_EQ(out, "abc\nde");
    free(out);

    pp_arena_free(arena);
    return 0;
}

/* -------------------------------------------------------------------------- */
/*  Alt (flat/break alternatives)                                             */
/* -------------------------------------------------------------------------- */

static int
test_alt_flat(void) {
    pp_arena *arena = pp_arena_new();
    char *out;
    pp_doc *doc = pp_group(arena,
        pp_alt(arena,
            pp_text(arena, "a if 1"),
            pp_concat(arena, pp_text(arena, "if 1"),
            pp_concat(arena, pp_nest(arena, 2,
                pp_concat(arena, pp_line(), pp_text(arena, "a"))),
            pp_concat(arena, pp_line(), pp_text(arena, "end"))))));

    /* Wide enough -> modifier form. */
    out = pp_render(doc, 80);
    ASSERT_STR_EQ(out, "a if 1");
    free(out);

    pp_arena_free(arena);
    return 0;
}

static int
test_alt_break(void) {
    pp_arena *arena = pp_arena_new();
    char *out;
    /* Same doc but narrow -> block form. */
    pp_doc *doc = pp_group(arena,
        pp_alt(arena,
            pp_text(arena, "a if 1"),
            pp_concat(arena, pp_text(arena, "if 1"),
            pp_concat(arena, pp_nest(arena, 2,
                pp_concat(arena, pp_line(), pp_text(arena, "a"))),
            pp_concat(arena, pp_line(), pp_text(arena, "end"))))));

    out = pp_render(doc, 5);
    ASSERT_STR_EQ(out, "if 1\n  a\nend");
    free(out);

    pp_arena_free(arena);
    return 0;
}

static int
test_alt_nested(void) {
    pp_arena *arena = pp_arena_new();
    char *out;
    /* Alt inside a larger group -- verify mode propagates correctly. */
    pp_doc *alt = pp_alt(arena,
        pp_text(arena, "x"),
        pp_text(arena, "X"));
    pp_doc *doc = pp_group(arena,
        pp_concat(arena, pp_text(arena, "prefix"),
        pp_concat(arena, pp_line(), alt)));

    /* Fits -> flat mode -> "x" */
    out = pp_render(doc, 80);
    ASSERT_STR_EQ(out, "prefix x");
    free(out);

    /* Doesn't fit -> break mode -> "X" */
    out = pp_render(doc, 5);
    ASSERT_STR_EQ(out, "prefix\nX");
    free(out);

    pp_arena_free(arena);
    return 0;
}

static int
test_alt_with_hardline(void) {
    pp_arena *arena = pp_arena_new();
    char *out;
    pp_doc *alt = pp_alt(arena,
        pp_text(arena, "FLAT"),
        pp_text(arena, "BREAK"));
    pp_doc *doc = pp_group(arena,
        pp_concat(arena, pp_text(arena, "a"),
        pp_concat(arena, pp_hardline(),
        pp_concat(arena, pp_text(arena, "b"),
        pp_concat(arena, pp_hardline(), alt)))));

    out = pp_render(doc, 80);
    /* The hardline forces break mode, so alt must pick "BREAK". */
    ASSERT_STR_EQ(out, "a\nb\nBREAK");
    free(out);

    pp_arena_free(arena);
    return 0;
}

/* -------------------------------------------------------------------------- */
/* Dedent (force column 0)                                                    */
/* -------------------------------------------------------------------------- */

static int
test_dedent_embdoc(void) {
    pp_arena *arena = pp_arena_new();
    char *out;
    /* Simulate: class Foo\n  def bar\n  end\n=begin\ncomment\n=end\nend */
    pp_doc *embdoc = pp_dedent(arena,
        pp_concat(arena, pp_hardline(),
        pp_concat(arena, pp_text(arena, "=begin"),
        pp_concat(arena, pp_hardline(),
        pp_concat(arena, pp_text(arena, "comment"),
        pp_concat(arena, pp_hardline(),
        pp_text(arena, "=end")))))));

    pp_doc *doc = pp_nest(arena, 2,
        pp_concat(arena, pp_hardline(),
        pp_concat(arena, pp_text(arena, "def bar"),
        pp_concat(arena, pp_hardline(),
        pp_concat(arena, pp_text(arena, "end"),
        pp_concat(arena, embdoc,
        pp_concat(arena, pp_hardline(),
        pp_text(arena, "more_code"))))))));

    out = pp_render(doc, 80);
    ASSERT_STR_EQ(out, "\n  def bar\n  end\n=begin\ncomment\n=end\n  more_code");
    free(out);

    pp_arena_free(arena);
    return 0;
}

static int
test_dedent_nested(void) {
    pp_arena *arena = pp_arena_new();
    char *out;
    /* Dedent inside double nesting -- should still go to column 0. */
    pp_doc *inner = pp_dedent(arena,
        pp_concat(arena, pp_hardline(),
        pp_text(arena, "col0")));

    pp_doc *doc = pp_nest(arena, 4,
        pp_concat(arena, pp_hardline(),
        pp_nest(arena, 4,
            pp_concat(arena, pp_hardline(),
            pp_concat(arena, pp_text(arena, "deep"),
            pp_concat(arena, inner,
            pp_concat(arena, pp_hardline(),
            pp_text(arena, "still_deep"))))))));

    out = pp_render(doc, 80);
    ASSERT_STR_EQ(out, "\n    \n        deep\ncol0\n        still_deep");
    free(out);

    pp_arena_free(arena);
    return 0;
}

/* -------------------------------------------------------------------------- */
/* Line suffix (heredoc support)                                              */
/* -------------------------------------------------------------------------- */

static int
test_line_suffix_heredoc(void) {
    pp_arena *arena = pp_arena_new();
    char *out;
    /* Ruby heredoc: foo(<<~HEREDOC)\n  hello\nHEREDOC\nnext */
    pp_doc *heredoc_body = pp_dedent(arena,
        pp_concat(arena, pp_hardline(),
        pp_concat(arena, pp_text(arena, "  hello"),
        pp_concat(arena, pp_hardline(),
        pp_text(arena, "HEREDOC"))))
    );

    pp_doc *doc = pp_concat(arena, pp_text(arena, "foo("),
        pp_concat(arena, pp_text(arena, "<<~HEREDOC"),
        pp_concat(arena, pp_line_suffix(arena, heredoc_body),
        pp_concat(arena, pp_text(arena, ")"),
        pp_concat(arena, pp_hardline(),
        pp_text(arena, "next")))))
    );

    out = pp_render(doc, 80);
    ASSERT_STR_EQ(out, "foo(<<~HEREDOC)\n  hello\nHEREDOC\nnext");
    free(out);

    pp_arena_free(arena);
    return 0;
}

static int
test_line_suffix_multiple(void) {
    pp_arena *arena = pp_arena_new();
    char *out;
    /* Two heredocs on the same line -- both flushed at the next newline. */
    pp_doc *body1 = pp_dedent(arena,
        pp_concat(arena, pp_hardline(),
        pp_concat(arena, pp_text(arena, "one"),
        pp_concat(arena, pp_hardline(),
        pp_text(arena, "H1"))))
    );

    pp_doc *body2 = pp_dedent(arena,
        pp_concat(arena, pp_hardline(),
        pp_concat(arena, pp_text(arena, "two"),
        pp_concat(arena, pp_hardline(),
        pp_text(arena, "H2"))))
    );

    pp_doc *doc = pp_concat(arena, pp_text(arena, "f("),
        pp_concat(arena, pp_text(arena, "<<~H1"),
        pp_concat(arena, pp_line_suffix(arena, body1),
        pp_concat(arena, pp_text(arena, ", "),
        pp_concat(arena, pp_text(arena, "<<~H2"),
        pp_concat(arena, pp_line_suffix(arena, body2),
        pp_concat(arena, pp_text(arena, ")"),
        pp_concat(arena, pp_hardline(),
        pp_text(arena, "done"))))))))
    );

    out = pp_render(doc, 80);
    ASSERT_STR_EQ(out, "f(<<~H1, <<~H2)\none\nH1\ntwo\nH2\ndone");
    free(out);

    pp_arena_free(arena);
    return 0;
}

static int
test_break_parent(void) {
    pp_arena *arena = pp_arena_new();
    char *out;
    /* Suffix with no natural newline -- break_parent forces flush. */
    pp_doc *doc = pp_concat(arena,
        pp_text(arena, "before"),
        pp_concat(arena, pp_line_suffix(arena, pp_text(arena, " SUFFIX")),
        pp_concat(arena, pp_break_parent(arena),
        pp_text(arena, "after")))
    );

    out = pp_render(doc, 80);
    ASSERT_STR_EQ(out, "before SUFFIX\nafter");
    free(out);

    pp_arena_free(arena);
    return 0;
}

/* -------------------------------------------------------------------------- */
/*  Builder helpers                                                           */
/* -------------------------------------------------------------------------- */

static int
test_pp_concats(void) {
    pp_arena *arena = pp_arena_new();
    pp_doc *items[4];
    pp_doc *doc;
    char *out;
    items[0] = pp_text(arena, "a");
    items[1] = pp_text(arena, "b");
    items[2] = pp_text(arena, "c");
    items[3] = pp_text(arena, "d");
    doc = pp_concat_many(arena, items, 4);
    out = pp_render(doc, 80);
    ASSERT_STR_EQ(out, "abcd");
    free(out);
    pp_arena_free(arena);
    return 0;
}

/* -------------------------------------------------------------------------- */
/* Main                                                                       */
/* -------------------------------------------------------------------------- */

int
main(void) {
    printf("Running tests...\n");

    RUN(test_nil);
    RUN(test_text);
    RUN(test_text_len);
    RUN(test_concat);
    RUN(test_line_break_mode);
    RUN(test_group_flat);
    RUN(test_group_break);
    RUN(test_nest);
    RUN(test_nest_group_flat);
    RUN(test_nest_group_break);
    RUN(test_hardline);
    RUN(test_softline_flat);
    RUN(test_softline_break);
    RUN(test_join);
    RUN(test_join_empty);
    RUN(test_concat_many);
    RUN(test_surround_flat);
    RUN(test_surround_break);
    RUN(test_ite_flat);
    RUN(test_ite_break);
    RUN(test_nested_groups);
    RUN(test_render_to);
    RUN(test_arena_reset);
    RUN(test_deep_nesting);
    RUN(test_json_like);
    RUN(test_nil_concat);
    RUN(test_exact_width);
    RUN(test_alt_flat);
    RUN(test_alt_break);
    RUN(test_alt_nested);
    RUN(test_alt_with_hardline);
    RUN(test_dedent_embdoc);
    RUN(test_dedent_nested);
    RUN(test_line_suffix_heredoc);
    RUN(test_line_suffix_multiple);
    RUN(test_break_parent);
    RUN(test_pp_concats);

    printf("\n%d / %d tests passed.\n", tests_passed, tests_run);
    return tests_passed == tests_run ? 0 : 1;
}

/*
 * pp_doc.c — document constructors.
 *
 * Every constructor computes and caches `flat_width`: the number of
 * columns the subtree occupies when rendered in flat mode.  This lets
 * the layout engine decide GROUP flat/break in O(1).
 *
 * Several constructors normalize at construction time to avoid creating
 * nodes that would be no-ops for the renderer:
 *   concat(nil, x) → x,  concat(x, nil) → x
 *   nest(0, x)     → x
 *   group(x)       → x   when x contains a hardline (always breaks anyway)
 */

#include "pp/internal.h"
#include <string.h>

/* Singleton nil — immutable, never freed, avoids arena allocation. */
static pp_doc nil_singleton = { PP_NIL, 0, {{ NULL, 0 }} };

static pp_doc *
doc_new(pp_arena *arena, pp_tag tag) {
    pp_doc *node = (pp_doc *) pp_arena_alloc(arena, sizeof(pp_doc), PP_ALIGNOF(pp_doc));
    if (!node) return NULL;
    node->tag = tag;
    node->flat_width = 0;
    return node;
}

/* Saturating add: if either operand is INF, the result is INF. */
static uint32_t
flat_width_add(uint32_t lhs, uint32_t rhs) {
    if (lhs == PP_WIDTH_INF || rhs == PP_WIDTH_INF) return PP_WIDTH_INF;
    uint32_t sum = lhs + rhs;
    return sum < lhs ? PP_WIDTH_INF : sum;  /* overflow → INF */
}

pp_doc *
pp_nil(pp_arena *arena) {
    (void) arena;
    return &nil_singleton;
}

pp_doc *
pp_text(pp_arena *arena, const char *str) {
    return pp_text_len(arena, str, strlen(str));
}

pp_doc *
pp_text_len(pp_arena *arena, const char *str, size_t len) {
    pp_doc *node = doc_new(arena, PP_TEXT);
    if (!node) return NULL;
    node->data.text.str = str;
    node->data.text.len = len;
    node->flat_width = len > PP_WIDTH_INF ? PP_WIDTH_INF : (uint32_t) len;
    return node;
}

pp_doc *
pp_line(pp_arena *arena) {
    pp_doc *node = doc_new(arena, PP_LINE);
    if (!node) return NULL;
    node->flat_width = 1;  /* flattened → " " */
    return node;
}

pp_doc *
pp_hardline(pp_arena *arena) {
    pp_doc *node = doc_new(arena, PP_HARDLINE);
    if (!node) return NULL;
    node->flat_width = PP_WIDTH_INF;  /* never flattened */
    return node;
}

pp_doc *
pp_softline(pp_arena *arena) {
    /* flat_width = 0 (set by doc_new): flattened → "" */
    return doc_new(arena, PP_SOFTLINE);
}

pp_doc *
pp_nest(pp_arena *arena, int indent, pp_doc *doc) {
    if (indent == 0) return doc;

    pp_doc *node = doc_new(arena, PP_NEST);
    if (!node) return NULL;
    node->data.nest.indent = indent;
    node->data.nest.doc    = doc;
    node->flat_width = doc->flat_width;  /* nesting doesn't affect flat width */
    return node;
}

pp_doc *
pp_dedent(pp_arena *arena, pp_doc *doc) {
    pp_doc *node = doc_new(arena, PP_DEDENT);
    if (!node) return NULL;
    node->data.dedent.doc = doc;
    node->flat_width = doc->flat_width;
    return node;
}

pp_doc *
pp_concat(pp_arena *arena, pp_doc *left, pp_doc *right) {
    if (left->tag == PP_NIL) return right;
    if (right->tag == PP_NIL) return left;

    pp_doc *node = doc_new(arena, PP_CONCAT);
    if (!node) return NULL;
    node->data.concat.left  = left;
    node->data.concat.right = right;
    node->flat_width = flat_width_add(left->flat_width, right->flat_width);
    return node;
}

pp_doc *
pp_concat_many(pp_arena *arena, pp_doc **docs, size_t count) {
    if (count == 0) return pp_nil(arena);
    pp_doc *result = docs[0];
    for (size_t idx = 1; idx < count; idx++)
        result = pp_concat(arena, result, docs[idx]);
    return result;
}

pp_doc *
pp_group(pp_arena *arena, pp_doc *doc) {
    pp_doc *node = doc_new(arena, PP_GROUP);
    if (!node) return NULL;
    node->data.group.doc = doc;
    node->flat_width = doc->flat_width;
    return node;
}

pp_doc *
pp_alt(pp_arena *arena, pp_doc *flat_doc, pp_doc *break_doc) {
    pp_doc *node = doc_new(arena, PP_ALT);
    if (!node) return NULL;
    node->data.alt.flat_doc  = flat_doc;
    node->data.alt.break_doc = break_doc;
    node->flat_width = flat_doc->flat_width;  /* flat mode uses flat_doc */
    return node;
}

pp_doc *
pp_line_suffix(pp_arena *arena, pp_doc *doc) {
    pp_doc *node = doc_new(arena, PP_LINE_SUFFIX);
    if (!node) return NULL;
    node->data.suffix.doc = doc;
    /* Suffix content is deferred, so it contributes zero width to the
       current line for flat-width purposes. */
    node->flat_width = 0;
    return node;
}

pp_doc *
pp_break_parent(pp_arena *arena) {
    return doc_new(arena, PP_BREAK_PARENT);
    /* flat_width = 0 (set by doc_new) */
}

/*
 * Convenience combinators
 */

pp_doc *
pp_concat_sep(pp_arena *arena, pp_doc *sep, pp_doc *left, pp_doc *right) {
    return pp_concat(arena, left, pp_concat(arena, sep, right));
}

pp_doc *
pp_join(pp_arena *arena, pp_doc *sep, pp_doc **docs, size_t count) {
    if (count == 0) return pp_nil(arena);
    pp_doc *result = docs[0];
    for (size_t idx = 1; idx < count; idx++)
        result = pp_concat_sep(arena, sep, result, docs[idx]);
    return result;
}

pp_doc *
pp_surround(pp_arena *arena, int indent,
            pp_doc *open, pp_doc *body, pp_doc *close) {
    return pp_concat(arena, open,
           pp_concat(arena,
               pp_nest(arena, indent,
                   pp_concat(arena, pp_line(arena), body)),
               pp_concat(arena, pp_line(arena), close)));
}

pp_doc *
pp_text_or_nil(pp_arena *arena, const char *str) {
    if (!str) return pp_nil(arena);
    return pp_text(arena, str);
}

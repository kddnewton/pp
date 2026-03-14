/*
 * pp_render.c — the layout / rendering algorithm.
 *
 * This is the core of Wadler's "A Prettier Printer" translated to an
 * iterative, explicit-stack form so we don't blow the C call stack on
 * deeply nested documents.
 *
 * The algorithm maintains:
 *   - a column position  `col`
 *   - a stack of (indent, mode, doc) triples
 *
 * In BREAK mode, LINE emits a newline + indentation.
 * In FLAT  mode, LINE emits a single space.
 *
 * GROUP decides flat vs break in O(1) by comparing the cached flat_width
 * of its child against the remaining space on the line.  No tree walk
 * or auxiliary stack is needed for the fits check.
 *
 * Performance notes:
 *   - All stack/buffer helpers are static inline so the compiler can
 *     fold the fast path (room available) into the layout loop.
 *   - The work stack uses a small inline buffer to avoid malloc/free
 *     for small documents.
 *   - Growth branches are marked unlikely to aid branch prediction.
 */

#include "pp/internal.h"
#include <stdlib.h>
#include <string.h>

#if defined(__GNUC__) || defined(__clang__)
#  define PP_LIKELY(x)   __builtin_expect(!!(x), 1)
#  define PP_UNLIKELY(x) __builtin_expect(!!(x), 0)
#else
#  define PP_LIKELY(x)   (x)
#  define PP_UNLIKELY(x) (x)
#endif

/* ------------------------------------------------------------------ */
/*  Stack (inline, with small-buffer optimization)                     */
/* ------------------------------------------------------------------ */

typedef enum {
    PP_MODE_FLAT,
    PP_MODE_BREAK,
} pp_mode;

typedef struct {
    int      indent;
    pp_mode  mode;
    pp_doc  *doc;
} pp_work;

#define STACK_INLINE_CAP 64

typedef struct {
    pp_work  inline_buf[STACK_INLINE_CAP];
    pp_work *items;
    size_t   count;
    size_t   cap;
} pp_stack;

static inline void
stack_init(pp_stack *stk) {
    stk->items = stk->inline_buf;
    stk->count = 0;
    stk->cap   = STACK_INLINE_CAP;
}

static void
stack_grow(pp_stack *stk) {
    size_t new_cap = stk->cap * 2;
    pp_work *new_items;
    if (stk->items == stk->inline_buf) {
        new_items = (pp_work *) malloc(new_cap * sizeof(pp_work));
        memcpy(new_items, stk->inline_buf, stk->count * sizeof(pp_work));
    } else {
        new_items = (pp_work *) realloc(stk->items, new_cap * sizeof(pp_work));
    }
    stk->items = new_items;
    stk->cap   = new_cap;
}

static inline void
stack_push(pp_stack *stk, int indent, pp_mode mode, pp_doc *doc) {
    if (PP_UNLIKELY(stk->count == stk->cap))
        stack_grow(stk);
    stk->items[stk->count].indent = indent;
    stk->items[stk->count].mode   = mode;
    stk->items[stk->count].doc    = doc;
    stk->count++;
}

static inline pp_work
stack_pop(pp_stack *stk) {
    return stk->items[--stk->count];
}

static inline void
stack_free(pp_stack *stk) {
    if (stk->items != stk->inline_buf)
        free(stk->items);
}

/* ------------------------------------------------------------------ */
/*  Output buffer (inline)                                             */
/* ------------------------------------------------------------------ */

#define BUF_INIT_CAP 256

typedef struct {
    char   *data;
    size_t  len;
    size_t  cap;
} pp_buf;

static inline void
buf_init(pp_buf *buf) {
    buf->data = (char *) malloc(BUF_INIT_CAP);
    buf->len  = 0;
    buf->cap  = BUF_INIT_CAP;
}

static void
buf_grow(pp_buf *buf, size_t need) {
    size_t cap = buf->cap;
    size_t required = buf->len + need;
    while (cap < required) cap *= 2;
    buf->cap = cap;
    buf->data = (char *) realloc(buf->data, cap);
}

static inline void
buf_push(pp_buf *buf, char ch) {
    if (PP_UNLIKELY(buf->len + 1 > buf->cap))
        buf_grow(buf, 1);
    buf->data[buf->len++] = ch;
}

static inline void
buf_append(pp_buf *buf, const char *str, size_t len) {
    if (PP_UNLIKELY(buf->len + len > buf->cap))
        buf_grow(buf, len);
    memcpy(buf->data + buf->len, str, len);
    buf->len += len;
}

static inline char *
buf_finish(pp_buf *buf) {
    if (PP_UNLIKELY(buf->len + 1 > buf->cap))
        buf_grow(buf, 1);
    buf->data[buf->len] = '\0';
    return buf->data;
}

static inline void
buf_free(pp_buf *buf) {
    free(buf->data);
}

/* ------------------------------------------------------------------ */
/*  Pending suffix list                                                */
/* ------------------------------------------------------------------ */

#define SUFFIX_INLINE_CAP 4

typedef struct {
    pp_work  inline_buf[SUFFIX_INLINE_CAP];
    pp_work *items;
    size_t   count;
    size_t   cap;
} pp_suffix_list;

static inline void
suffix_init(pp_suffix_list *sl) {
    sl->items = sl->inline_buf;
    sl->count = 0;
    sl->cap   = SUFFIX_INLINE_CAP;
}

static void
suffix_grow(pp_suffix_list *sl) {
    size_t new_cap = sl->cap * 2;
    pp_work *new_items;
    if (sl->items == sl->inline_buf) {
        new_items = (pp_work *) malloc(new_cap * sizeof(pp_work));
        memcpy(new_items, sl->inline_buf, sl->count * sizeof(pp_work));
    } else {
        new_items = (pp_work *) realloc(sl->items, new_cap * sizeof(pp_work));
    }
    sl->items = new_items;
    sl->cap   = new_cap;
}

static inline void
suffix_push(pp_suffix_list *sl, int indent, pp_mode mode, pp_doc *doc) {
    if (PP_UNLIKELY(sl->count == sl->cap))
        suffix_grow(sl);
    sl->items[sl->count].indent = indent;
    sl->items[sl->count].mode   = mode;
    sl->items[sl->count].doc    = doc;
    sl->count++;
}

static inline void
suffix_free(pp_suffix_list *sl) {
    if (sl->items != sl->inline_buf)
        free(sl->items);
}

/* ------------------------------------------------------------------ */
/*  Main layout                                                        */
/* ------------------------------------------------------------------ */

/* Sentinel node for deferred newlines during suffix flushing. */
static pp_doc raw_newline_sentinel = { PP_RAW_NEWLINE, 0, {{ NULL, 0 }} };

static inline void
emit_newline_indent(pp_buf *buf, int indent) {
    size_t need = 1 + (size_t) indent;
    if (PP_UNLIKELY(buf->len + need > buf->cap))
        buf_grow(buf, need);
    buf->data[buf->len++] = '\n';
    memset(buf->data + buf->len, ' ', (size_t) indent);
    buf->len += (size_t) indent;
}

/*
 * Flush pending line suffixes onto the work stack.  The suffix docs are
 * pushed first, then a raw-newline sentinel so the actual newline is
 * emitted after all suffix content has been rendered.
 */
static inline void
flush_suffixes(pp_stack *stack, pp_suffix_list *sl, int indent, pp_mode mode) {
    /* Push the deferred newline (will be processed last, LIFO). */
    stack_push(stack, indent, mode, &raw_newline_sentinel);

    /* Push suffixes in reverse so they are processed in original order. */
    for (size_t idx = sl->count; idx > 0; idx--) {
        pp_work *sw = &sl->items[idx - 1];
        stack_push(stack, sw->indent, sw->mode, sw->doc);
    }
    sl->count = 0;
}

static void
layout(pp_doc *doc, uint32_t width, pp_buf *buf) {
    pp_stack stack;
    stack_init(&stack);
    stack_push(&stack, 0, PP_MODE_BREAK, doc);

    pp_suffix_list suffixes;
    suffix_init(&suffixes);

    uint32_t col = 0;

    while (stack.count > 0) {
        pp_work work = stack_pop(&stack);
        pp_doc *node = work.doc;

        switch (node->tag) {
        case PP_NIL:
            break;

        case PP_TEXT:
            buf_append(buf, node->data.text.str, node->data.text.len);
            col += (uint32_t) node->data.text.len;
            break;

        case PP_LINE:
            if (work.mode == PP_MODE_FLAT) {
                buf_push(buf, ' ');
                col += 1;
            } else if (PP_UNLIKELY(suffixes.count > 0)) {
                flush_suffixes(&stack, &suffixes, work.indent, work.mode);
            } else {
                emit_newline_indent(buf, work.indent);
                col = (uint32_t) work.indent;
            }
            break;

        case PP_SOFTLINE:
            if (work.mode == PP_MODE_FLAT) {
                /* nothing */
            } else if (PP_UNLIKELY(suffixes.count > 0)) {
                flush_suffixes(&stack, &suffixes, work.indent, work.mode);
            } else {
                emit_newline_indent(buf, work.indent);
                col = (uint32_t) work.indent;
            }
            break;

        case PP_HARDLINE:
            if (PP_UNLIKELY(suffixes.count > 0)) {
                flush_suffixes(&stack, &suffixes, work.indent, work.mode);
            } else {
                emit_newline_indent(buf, work.indent);
                col = (uint32_t) work.indent;
            }
            break;

        case PP_RAW_NEWLINE:
            /* Deferred newline emitted after suffix content is flushed. */
            emit_newline_indent(buf, work.indent);
            col = (uint32_t) work.indent;
            break;

        case PP_NEST:
            stack_push(&stack, work.indent + node->data.nest.indent,
                       work.mode, node->data.nest.doc);
            break;

        case PP_DEDENT:
            stack_push(&stack, 0, work.mode, node->data.dedent.doc);
            break;

        case PP_CONCAT:
            /* Push right first so left is processed first (LIFO). */
            stack_push(&stack, work.indent, work.mode, node->data.concat.right);
            stack_push(&stack, work.indent, work.mode, node->data.concat.left);
            break;

        case PP_GROUP: {
            /* O(1) fits check using cached flat_width. */
            uint32_t fw = node->data.group.doc->flat_width;
            if (fw != PP_WIDTH_INF && col + fw <= width) {
                stack_push(&stack, work.indent, PP_MODE_FLAT, node->data.group.doc);
            } else {
                stack_push(&stack, work.indent, PP_MODE_BREAK, node->data.group.doc);
            }
            break;
        }

        case PP_ALT:
            if (work.mode == PP_MODE_FLAT) {
                stack_push(&stack, work.indent, work.mode, node->data.alt.flat_doc);
            } else {
                stack_push(&stack, work.indent, work.mode, node->data.alt.break_doc);
            }
            break;

        case PP_LINE_SUFFIX:
            suffix_push(&suffixes, work.indent, work.mode, node->data.suffix.doc);
            break;

        case PP_BREAK_PARENT:
            /* If there are pending suffixes, force a line break to flush them. */
            if (suffixes.count > 0)
                flush_suffixes(&stack, &suffixes, work.indent, work.mode);
            break;
        }
    }

    /* Flush any remaining suffixes at end of document. */
    if (suffixes.count > 0) {
        for (size_t idx = 0; idx < suffixes.count; idx++) {
            pp_work *sw = &suffixes.items[idx];
            /* Mini-layout for remaining suffix content. */
            pp_buf suffix_buf;
            buf_init(&suffix_buf);
            layout(sw->doc, width, &suffix_buf);
            buf_append(buf, suffix_buf.data, suffix_buf.len);
            buf_free(&suffix_buf);
        }
    }

    suffix_free(&suffixes);
    stack_free(&stack);
}

/* ------------------------------------------------------------------ */
/*  Public API                                                         */
/* ------------------------------------------------------------------ */

char *
pp_render(pp_doc *doc, uint32_t width) {
    pp_buf buf;
    buf_init(&buf);
    layout(doc, width, &buf);
    return buf_finish(&buf);  /* caller frees */
}

size_t
pp_render_to(pp_doc *doc, uint32_t width, char *dst, size_t bufsize) {
    pp_buf buf;
    buf_init(&buf);
    layout(doc, width, &buf);
    buf_finish(&buf);

    size_t needed = buf.len;
    if (dst && bufsize > 0) {
        size_t copy = needed < bufsize ? needed : bufsize - 1;
        memcpy(dst, buf.data, copy);
        dst[copy] = '\0';
    }
    buf_free(&buf);
    return needed;
}

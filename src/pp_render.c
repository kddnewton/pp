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
 * GROUP tries the FLAT rendering first; if the flattened width exceeds
 * the remaining space on the line, it falls back to BREAK mode.
 */

#include "pp/internal.h"
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------------ */
/*  Stack                                                              */
/* ------------------------------------------------------------------ */

#define STACK_INIT_CAP 64

void
pp_stack_init(pp_stack *stk) {
    stk->items = (pp_work *)malloc(STACK_INIT_CAP * sizeof(pp_work));
    stk->count = 0;
    stk->cap   = STACK_INIT_CAP;
}

void
pp_stack_push(pp_stack *stk, int indent, pp_mode mode, pp_doc *doc) {
    if (stk->count == stk->cap) {
        stk->cap *= 2;
        stk->items = (pp_work *)realloc(stk->items, stk->cap * sizeof(pp_work));
    }
    stk->items[stk->count].indent = indent;
    stk->items[stk->count].mode   = mode;
    stk->items[stk->count].doc    = doc;
    stk->count++;
}

pp_work
pp_stack_pop(pp_stack *stk) {
    return stk->items[--stk->count];
}

void
pp_stack_free(pp_stack *stk) {
    free(stk->items);
    stk->items = NULL;
    stk->count = stk->cap = 0;
}

/* ------------------------------------------------------------------ */
/*  Output buffer                                                      */
/* ------------------------------------------------------------------ */

#define BUF_INIT_CAP 256

void
pp_buf_init(pp_buf *buf) {
    buf->data = (char *)malloc(BUF_INIT_CAP);
    buf->len  = 0;
    buf->cap  = BUF_INIT_CAP;
}

static void
buf_grow(pp_buf *buf, size_t need) {
    if (buf->len + need <= buf->cap) return;
    while (buf->len + need > buf->cap)
        buf->cap *= 2;
    buf->data = (char *)realloc(buf->data, buf->cap);
}

void
pp_buf_push(pp_buf *buf, char ch) {
    buf_grow(buf, 1);
    buf->data[buf->len++] = ch;
}

void
pp_buf_append(pp_buf *buf, const char *str, size_t len) {
    buf_grow(buf, len);
    memcpy(buf->data + buf->len, str, len);
    buf->len += len;
}

char *
pp_buf_finish(pp_buf *buf) {
    buf_grow(buf, 1);
    buf->data[buf->len] = '\0';
    return buf->data;
}

void
pp_buf_free(pp_buf *buf) {
    free(buf->data);
    buf->data = NULL;
    buf->len = buf->cap = 0;
}

/* ------------------------------------------------------------------ */
/*  Fits check — can the rest of the line fit in `remaining` columns?  */
/* ------------------------------------------------------------------ */

/*
 * `fits` checks whether a document rendered in flat mode would fit in
 * `remaining` columns.  It uses its own stack so as not to corrupt the
 * caller's layout stack.
 */
static bool
fits(int remaining, int indent, pp_doc *doc) {
    pp_stack stk;
    pp_stack_init(&stk);
    pp_stack_push(&stk, indent, PP_MODE_FLAT, doc);

    bool result = true;

    while (stk.count > 0) {
        if (remaining < 0) { result = false; break; }

        pp_work work = pp_stack_pop(&stk);
        pp_doc *node = work.doc;

        switch (node->tag) {
        case PP_NIL:
            break;
        case PP_TEXT:
            remaining -= (int)node->data.text.len;
            break;
        case PP_LINE:
        case PP_SOFTLINE:
            if (work.mode == PP_MODE_FLAT) {
                if (node->tag == PP_LINE) remaining -= 1;
            } else {
                /* newline always fits */
                goto done;
            }
            break;
        case PP_HARDLINE:
            goto done;
        case PP_NEST:
            pp_stack_push(&stk, work.indent + node->data.nest.indent,
                          work.mode, node->data.nest.doc);
            break;
        case PP_CONCAT:
            pp_stack_push(&stk, work.indent, work.mode, node->data.concat.right);
            pp_stack_push(&stk, work.indent, work.mode, node->data.concat.left);
            break;
        case PP_GROUP:
            /* In fits(), groups are always tried flat. */
            pp_stack_push(&stk, work.indent, PP_MODE_FLAT, node->data.group.doc);
            break;
        }
    }

done:
    if (remaining < 0) result = false;
    pp_stack_free(&stk);
    return result;
}

/* ------------------------------------------------------------------ */
/*  Main layout                                                        */
/* ------------------------------------------------------------------ */

static void
emit_newline_indent(pp_buf *buf, int indent) {
    buf_grow(buf, 1 + (size_t)indent);
    buf->data[buf->len++] = '\n';
    memset(buf->data + buf->len, ' ', (size_t)indent);
    buf->len += (size_t)indent;
}

static void
layout(pp_doc *doc, int width, pp_buf *buf) {
    pp_stack stack;
    pp_stack_init(&stack);
    pp_stack_push(&stack, 0, PP_MODE_BREAK, doc);

    int col = 0;

    while (stack.count > 0) {
        pp_work work = pp_stack_pop(&stack);
        pp_doc *node = work.doc;

        switch (node->tag) {
        case PP_NIL:
            break;

        case PP_TEXT:
            pp_buf_append(buf, node->data.text.str, node->data.text.len);
            col += (int)node->data.text.len;
            break;

        case PP_LINE:
            if (work.mode == PP_MODE_FLAT) {
                pp_buf_push(buf, ' ');
                col += 1;
            } else {
                emit_newline_indent(buf, work.indent);
                col = work.indent;
            }
            break;

        case PP_SOFTLINE:
            if (work.mode == PP_MODE_FLAT) {
                /* nothing */
            } else {
                emit_newline_indent(buf, work.indent);
                col = work.indent;
            }
            break;

        case PP_HARDLINE:
            emit_newline_indent(buf, work.indent);
            col = work.indent;
            break;

        case PP_NEST:
            pp_stack_push(&stack, work.indent + node->data.nest.indent,
                          work.mode, node->data.nest.doc);
            break;

        case PP_CONCAT:
            /* Push right first so left is processed first (LIFO). */
            pp_stack_push(&stack, work.indent, work.mode, node->data.concat.right);
            pp_stack_push(&stack, work.indent, work.mode, node->data.concat.left);
            break;

        case PP_GROUP: {
            if (fits(width - col, work.indent, node->data.group.doc)) {
                pp_stack_push(&stack, work.indent, PP_MODE_FLAT, node->data.group.doc);
            } else {
                pp_stack_push(&stack, work.indent, PP_MODE_BREAK, node->data.group.doc);
            }
            break;
        }
        }
    }

    pp_stack_free(&stack);
}

/* ------------------------------------------------------------------ */
/*  Public API                                                         */
/* ------------------------------------------------------------------ */

char *
pp_render(pp_doc *doc, int width) {
    pp_buf buf;
    pp_buf_init(&buf);
    layout(doc, width, &buf);
    return pp_buf_finish(&buf);  /* caller frees */
}

size_t
pp_render_to(pp_doc *doc, int width, char *dst, size_t bufsize) {
    pp_buf buf;
    pp_buf_init(&buf);
    layout(doc, width, &buf);
    pp_buf_finish(&buf);

    size_t needed = buf.len;
    if (dst && bufsize > 0) {
        size_t copy = needed < bufsize ? needed : bufsize - 1;
        memcpy(dst, buf.data, copy);
        dst[copy] = '\0';
    }
    pp_buf_free(&buf);
    return needed;
}

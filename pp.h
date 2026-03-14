/*
 * pp.h — A Prettier Printer (Wadler, 2003) in C99
 *
 * Single-header library.  #include this file normally for declarations.
 * In exactly ONE .c file, #define PP_IMPLEMENTATION before including:
 *
 *   #define PP_IMPLEMENTATION
 *   #include "pp.h"
 *
 * Options (define before including):
 *   PP_STATIC — make all functions static (useful for single-TU builds)
 */

#ifndef PP_H
#define PP_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#ifdef PP_STATIC
#  define PP_API static
#else
#  define PP_API
#endif

/* Opaque document handle. */
typedef struct pp_doc pp_doc;

/* Arena for all document allocations. */
typedef struct pp_arena pp_arena;

/*
 * Arena lifetime
 */
PP_API pp_arena *pp_arena_create(void);
PP_API void      pp_arena_destroy(pp_arena *arena);
PP_API void      pp_arena_reset(pp_arena *arena);

/*
 * Document constructors  (all allocations come from the arena)
 *
 * These mirror the combinators in Wadler's paper:
 *   nil, text, line, nest, concat (<>), group
 * plus extensions for real-world formatting.
 */

/* The empty document. */
PP_API pp_doc *pp_nil(pp_arena *arena);

/* A literal string (borrowed — must outlive the document tree). */
PP_API pp_doc *pp_text(pp_arena *arena, const char *str);

/* A literal string with explicit length (borrowed — must outlive the
   document tree; allows embedded NULs). */
PP_API pp_doc *pp_text_len(pp_arena *arena, const char *str, size_t len);

/* A line break; when flattened by group(), becomes a single space. */
PP_API pp_doc *pp_line(pp_arena *arena);

/* A line break that is never flattened (always breaks, even inside group). */
PP_API pp_doc *pp_hardline(pp_arena *arena);

/* A line break that becomes empty when flattened. */
PP_API pp_doc *pp_softline(pp_arena *arena);

/* Nest (increase indentation by `indent` for all lines in `doc`). */
PP_API pp_doc *pp_nest(pp_arena *arena, uint32_t indent, pp_doc *doc);

/* Force indentation to column 0 for all lines in `doc`. */
PP_API pp_doc *pp_dedent(pp_arena *arena, pp_doc *doc);

/* Concatenation:  left <> right */
PP_API pp_doc *pp_concat(pp_arena *arena, pp_doc *left, pp_doc *right);

/* Concatenate an array of documents. */
PP_API pp_doc *pp_concat_many(pp_arena *arena, pp_doc **docs, size_t count);

/* Group: try to flatten `doc` onto one line; break if it doesn't fit. */
PP_API pp_doc *pp_group(pp_arena *arena, pp_doc *doc);

/* Choose between two documents based on the enclosing group's mode.
   When the group flattens: render `flat_doc`.
   When the group breaks:   render `break_doc`. */
PP_API pp_doc *pp_alt(pp_arena *arena, pp_doc *flat_doc, pp_doc *break_doc);

/* Buffer `doc` and flush it just before the next line break. */
PP_API pp_doc *pp_line_suffix(pp_arena *arena, pp_doc *doc);

/* Force a line break if there are pending line suffixes; no-op otherwise. */
PP_API pp_doc *pp_break_parent(pp_arena *arena);

/*
 * Convenience combinators
 */

/* Concatenate two docs with a separator in between. */
PP_API pp_doc *pp_concat_sep(pp_arena *arena, pp_doc *sep, pp_doc *left, pp_doc *right);

/* Fold a list of documents with a separator between each pair. */
PP_API pp_doc *pp_join(pp_arena *arena, pp_doc *sep, pp_doc **docs, size_t count);

/* Surround: open <> nest(indent, line <> body) <> line <> close */
PP_API pp_doc *pp_surround(pp_arena *arena, uint32_t indent,
                           pp_doc *open, pp_doc *body, pp_doc *close);

/* Like text, but returns nil for NULL (useful for optional AST fields). */
PP_API pp_doc *pp_text_or_nil(pp_arena *arena, const char *str);

/*
 * Concat helper macro — counts args automatically.
 *
 * Usage:  pp_cats(arena, pp_text(arena, "a"), pp_line(arena), pp_text(arena, "b"))
 */
#define pp_cats(arena, ...) \
    pp_concat_many((arena), \
        (pp_doc *[]){ __VA_ARGS__ }, \
        sizeof((pp_doc *[]){ __VA_ARGS__ }) / sizeof(pp_doc *))

/*
 * Rendering
 */

/* Render to a malloc'd NUL-terminated string. Caller must free(). */
PP_API char *pp_render(pp_doc *doc, uint32_t width);

/* Render into a caller-supplied buffer.  Returns bytes written (excluding
   NUL), or the required size (excluding NUL) if buf is NULL or too small. */
PP_API size_t pp_render_to(pp_doc *doc, uint32_t width, char *buf, size_t bufsize);

#ifdef __cplusplus
}
#endif

#endif /* PP_H */

/* ========================================================================== */
/*  IMPLEMENTATION                                                            */
/* ========================================================================== */

#ifdef PP_IMPLEMENTATION
#ifndef PP_IMPLEMENTATION_INCLUDED
#define PP_IMPLEMENTATION_INCLUDED

#include <stdlib.h>
#include <string.h>

#if defined(__GNUC__) || defined(__clang__)
#  define PP__LIKELY(x)   __builtin_expect(!!(x), 1)
#  define PP__UNLIKELY(x) __builtin_expect(!!(x), 0)
#else
#  define PP__LIKELY(x)   (x)
#  define PP__UNLIKELY(x) (x)
#endif

/* -------------------------------------------------------------------------- */
/*  Portable alignof                                                          */
/* -------------------------------------------------------------------------- */

#if defined(__STDC_VERSION__) && __STDC_VERSION__ >= 201112L
#  include <stdalign.h>
#  define PP__ALIGNOF(T) alignof(T)
#elif defined(__GNUC__) || defined(__clang__)
#  define PP__ALIGNOF(T) __alignof__(T)
#elif defined(_MSC_VER)
#  define PP__ALIGNOF(T) __alignof(T)
#else
#  define PP__ALIGNOF(T) offsetof(struct { char c_; T t_; }, t_)
#endif

/* -------------------------------------------------------------------------- */
/*  Tagged pointers                                                           */
/*                                                                            */
/*  On 64-bit, pp_doc* is either a real heap pointer (low 3 bits = 0          */
/*  due to 8-byte alignment) or a tagged value encoding a leaf node           */
/*  directly in the pointer — no allocation, no dereference.                  */
/*                                                                            */
/*  Tag  Bits 0-2   Meaning         Payload                                   */
/*  ---- --------   -------         -------                                   */
/*  000  real ptr   heap pp_doc     dereference normally                      */
/*  001  nil        empty doc       none                                      */
/*  010  line       flat→space      none                                      */
/*  011  hardline   always breaks   none                                      */
/*  100  softline   flat→empty      none                                      */
/*  101  itext      inline text     bits 3-5 = len, bits 8+ = chars           */
/* -------------------------------------------------------------------------- */

#define PP__TAG_MASK     ((uintptr_t) 7)
#define PP__TAG_PTR      ((uintptr_t) 0)
#define PP__TAG_NIL      ((uintptr_t) 1)
#define PP__TAG_LINE     ((uintptr_t) 2)
#define PP__TAG_HARDLINE ((uintptr_t) 3)
#define PP__TAG_SOFTLINE ((uintptr_t) 4)
#define PP__TAG_ITEXT    ((uintptr_t) 5)

#define PP__MAX_ITEXT    ((sizeof(uintptr_t) >= 8) ? 7 : 3)

#define PP__GET_TAG(p)   ((uintptr_t) (p) & PP__TAG_MASK)
#define PP__IS_TAGGED(p) (PP__GET_TAG(p) != PP__TAG_PTR)
#define PP__IS_NIL(p)    (PP__GET_TAG(p) == PP__TAG_NIL)

/* ------------------------------------------------------------------ */
/*  Internal types                                                     */
/* ------------------------------------------------------------------ */

#define PP__BLOCK_INIT_SIZE  4096
#define PP__BLOCK_MAX_SIZE   ((size_t) 1 << 20)

typedef struct pp_block {
    struct pp_block *next;
    size_t           capacity;
    size_t           used;
    char             data[];
} pp_block;

struct pp_arena {
    pp_block *blocks;
    pp_block *current;
    size_t    next_capacity;
};

typedef enum {
    PP__NIL,
    PP__TEXT,
    PP__LINE,
    PP__HARDLINE,
    PP__SOFTLINE,
    PP__NEST,
    PP__DEDENT,
    PP__CONCAT,
    PP__CONCAT_MANY,
    PP__GROUP,
    PP__ALT,
    PP__LINE_SUFFIX,
    PP__BREAK_PARENT,
    PP__RAW_NEWLINE,
} pp__tag;

#define PP__WIDTH_INF  UINT32_MAX

struct pp_doc {
    pp__tag  tag;
    uint32_t flat_width;
    union {
        struct { const char *str; size_t len; }       text;
        struct { uint32_t indent; pp_doc *doc; }        nest;
        struct { pp_doc *doc; }                       dedent;
        struct { pp_doc *left; pp_doc *right; }       concat;
        struct { pp_doc *doc; }                       group;
        struct { pp_doc *flat_doc; pp_doc *break_doc; } alt;
        struct { pp_doc *doc; }                       suffix;
    } data;
};

/* Variable-size concat node — flat array of children. */
typedef struct {
    pp__tag   tag;          /* always PP__CONCAT_MANY */
    uint32_t  flat_width;
    uint32_t  count;
    pp_doc   *children[];   /* flexible array member */
} pp__concat_many;

/* Tagged-pointer helpers (need struct pp_doc to be complete). */

static inline pp_doc *
pp__make_itext(const char *str, uint32_t len) {
    uintptr_t val = PP__TAG_ITEXT | ((uintptr_t) len << 3);
    for (uint32_t idx = 0; idx < len; idx++)
        val |= ((uintptr_t) (unsigned char) str[idx]) << (8 + idx * 8);
    return (pp_doc *) val;
}

static inline uint32_t
pp__get_flat_width(pp_doc *doc) {
    uintptr_t val = (uintptr_t) doc;
    uintptr_t tag = val & PP__TAG_MASK;
    if (PP__LIKELY(tag == PP__TAG_PTR)) return doc->flat_width;
    if (tag == PP__TAG_ITEXT) return (uint32_t) ((val >> 3) & 7);
    if (tag == PP__TAG_HARDLINE) return PP__WIDTH_INF;
    return (tag == PP__TAG_LINE) ? 1 : 0;  /* line=1, nil/softline=0 */
}

/* ------------------------------------------------------------------ */
/*  Arena allocator                                                    */
/* ------------------------------------------------------------------ */

static pp_block *
pp__block_new(size_t capacity) {
    pp_block *blk = (pp_block *) malloc(sizeof(pp_block) + capacity);
    if (!blk) return NULL;
    blk->next     = NULL;
    blk->capacity = capacity;
    blk->used     = 0;
    return blk;
}

static size_t
pp__grow_capacity(size_t cur) {
    if (cur >= PP__BLOCK_MAX_SIZE / 2) return PP__BLOCK_MAX_SIZE;
    return cur * 2;
}

PP_API pp_arena *
pp_arena_create(void) {
    pp_arena *arena = (pp_arena *) malloc(sizeof(pp_arena));
    if (!arena) return NULL;
    arena->blocks        = pp__block_new(PP__BLOCK_INIT_SIZE);
    arena->current       = arena->blocks;
    arena->next_capacity = pp__grow_capacity(PP__BLOCK_INIT_SIZE);
    if (!arena->current) { free(arena); return NULL; }
    return arena;
}

PP_API void
pp_arena_destroy(pp_arena *arena) {
    if (!arena) return;
    pp_block *blk = arena->blocks;
    while (blk) {
        pp_block *next = blk->next;
        free(blk);
        blk = next;
    }
    free(arena);
}

PP_API void
pp_arena_reset(pp_arena *arena) {
    if (!arena) return;
    for (pp_block *blk = arena->blocks; blk; blk = blk->next)
        blk->used = 0;
    arena->current       = arena->blocks;
    arena->next_capacity = pp__grow_capacity(arena->blocks->capacity);
}

static size_t
pp__align_up(size_t val, size_t align) {
    return (val + align - 1) & ~(align - 1);
}

/* Slow path for arena allocation — new block or block reuse after reset. */
static void *
pp__arena_alloc_slow(pp_arena *arena, size_t size) {
    if (arena->current->next) {
        arena->current = arena->current->next;
        arena->current->used = 0;
        size_t needed = size;
        if (needed <= arena->current->capacity) {
            void *ptr = arena->current->data;
            arena->current->used = needed;
            return ptr;
        }
    }

    size_t cap = arena->next_capacity;
    if (size > cap) cap = size;

    pp_block *nb = pp__block_new(cap);
    if (!nb) return NULL;
    nb->next              = arena->current->next;
    arena->current->next  = nb;
    arena->current        = nb;

    if (cap == arena->next_capacity)
        arena->next_capacity = pp__grow_capacity(cap);

    nb->used = size;
    return nb->data;
}

/* Fast path — inline bump allocation. */
static inline void *
pp__arena_alloc(pp_arena *arena, size_t size, size_t align) {
    size_t offset = pp__align_up(arena->current->used, align);
    size_t needed = offset + size;
    if (PP__LIKELY(needed <= arena->current->capacity)) {
        void *ptr = arena->current->data + offset;
        arena->current->used = needed;
        return ptr;
    }
    return pp__arena_alloc_slow(arena, size);
}

/* ------------------------------------------------------------------ */
/*  Document constructors                                              */
/* ------------------------------------------------------------------ */

static inline pp_doc *
pp__doc_new(pp_arena *arena, pp__tag tag) {
    pp_doc *node = (pp_doc *) pp__arena_alloc(arena, sizeof(pp_doc), PP__ALIGNOF(pp_doc));
    if (!node) return NULL;
    node->tag = tag;
    return node;
}

static inline uint32_t
pp__flat_width_add(uint32_t lhs, uint32_t rhs) {
    if (lhs == PP__WIDTH_INF || rhs == PP__WIDTH_INF) return PP__WIDTH_INF;
    uint32_t sum = lhs + rhs;
    return sum < lhs ? PP__WIDTH_INF : sum;
}

PP_API pp_doc *
pp_nil(pp_arena *arena) {
    (void) arena;
    return (pp_doc *) PP__TAG_NIL;
}

PP_API pp_doc *
pp_text(pp_arena *arena, const char *str) {
    return pp_text_len(arena, str, strlen(str));
}

PP_API pp_doc *
pp_text_len(pp_arena *arena, const char *str, size_t len) {
    if (len == 0) return pp_nil(arena);
    if (len <= PP__MAX_ITEXT) return pp__make_itext(str, (uint32_t) len);
    pp_doc *node = pp__doc_new(arena, PP__TEXT);
    if (!node) return NULL;
    node->data.text.str = str;
    node->data.text.len = len;
    node->flat_width = len > PP__WIDTH_INF ? PP__WIDTH_INF : (uint32_t) len;
    return node;
}

PP_API pp_doc *
pp_line(pp_arena *arena) {
    (void) arena;
    return (pp_doc *) PP__TAG_LINE;
}

PP_API pp_doc *
pp_hardline(pp_arena *arena) {
    (void) arena;
    return (pp_doc *) PP__TAG_HARDLINE;
}

PP_API pp_doc *
pp_softline(pp_arena *arena) {
    (void) arena;
    return (pp_doc *) PP__TAG_SOFTLINE;
}

PP_API pp_doc *
pp_nest(pp_arena *arena, uint32_t indent, pp_doc *doc) {
    if (indent == 0) return doc;
    pp_doc *node = pp__doc_new(arena, PP__NEST);
    if (!node) return NULL;
    node->data.nest.indent = indent;
    node->data.nest.doc    = doc;
    node->flat_width = pp__get_flat_width(doc);
    return node;
}

PP_API pp_doc *
pp_dedent(pp_arena *arena, pp_doc *doc) {
    pp_doc *node = pp__doc_new(arena, PP__DEDENT);
    if (!node) return NULL;
    node->data.dedent.doc = doc;
    node->flat_width = pp__get_flat_width(doc);
    return node;
}

PP_API pp_doc *
pp_concat(pp_arena *arena, pp_doc *left, pp_doc *right) {
    if (PP__IS_NIL(left)) return right;
    if (PP__IS_NIL(right)) return left;
    pp_doc *node = pp__doc_new(arena, PP__CONCAT);
    if (!node) return NULL;
    node->data.concat.left  = left;
    node->data.concat.right = right;
    node->flat_width = pp__flat_width_add(pp__get_flat_width(left),
                                          pp__get_flat_width(right));
    return node;
}

PP_API pp_doc *
pp_concat_many(pp_arena *arena, pp_doc **docs, size_t count) {
    if (count == 0) return pp_nil(arena);
    if (count == 1) return docs[0];

    /* Filter out nils and count real children. */
    size_t real = 0;
    for (size_t idx = 0; idx < count; idx++)
        if (!PP__IS_NIL(docs[idx])) real++;
    if (real == 0) return pp_nil(arena);
    if (real == 1) {
        for (size_t idx = 0; idx < count; idx++)
            if (!PP__IS_NIL(docs[idx])) return docs[idx];
    }
    if (real == 2) {
        pp_doc *left = NULL, *right = NULL;
        for (size_t idx = 0; idx < count; idx++) {
            if (!PP__IS_NIL(docs[idx])) {
                if (!left) left = docs[idx]; else { right = docs[idx]; break; }
            }
        }
        return pp_concat(arena, left, right);
    }

    /* Allocate a flat CONCAT_MANY node. */
    size_t alloc_size = sizeof(pp__concat_many) + real * sizeof(pp_doc *);
    pp__concat_many *node = (pp__concat_many *) pp__arena_alloc(
        arena, alloc_size, PP__ALIGNOF(pp__concat_many));
    if (!node) return NULL;
    node->tag   = PP__CONCAT_MANY;
    node->count = (uint32_t) real;

    uint32_t fw = 0;
    size_t slot = 0;
    for (size_t idx = 0; idx < count; idx++) {
        if (!PP__IS_NIL(docs[idx])) {
            node->children[slot++] = docs[idx];
            fw = pp__flat_width_add(fw, pp__get_flat_width(docs[idx]));
        }
    }
    node->flat_width = fw;

    return (pp_doc *) node;
}

PP_API pp_doc *
pp_group(pp_arena *arena, pp_doc *doc) {
    pp_doc *node = pp__doc_new(arena, PP__GROUP);
    if (!node) return NULL;
    node->data.group.doc = doc;
    node->flat_width = pp__get_flat_width(doc);
    return node;
}

PP_API pp_doc *
pp_alt(pp_arena *arena, pp_doc *flat_doc, pp_doc *break_doc) {
    pp_doc *node = pp__doc_new(arena, PP__ALT);
    if (!node) return NULL;
    node->data.alt.flat_doc  = flat_doc;
    node->data.alt.break_doc = break_doc;
    node->flat_width = pp__get_flat_width(flat_doc);
    return node;
}

PP_API pp_doc *
pp_line_suffix(pp_arena *arena, pp_doc *doc) {
    pp_doc *node = pp__doc_new(arena, PP__LINE_SUFFIX);
    if (!node) return NULL;
    node->data.suffix.doc = doc;
    node->flat_width = 0;
    return node;
}

PP_API pp_doc *
pp_break_parent(pp_arena *arena) {
    pp_doc *node = pp__doc_new(arena, PP__BREAK_PARENT);
    if (!node) return NULL;
    node->flat_width = 0;
    return node;
}

PP_API pp_doc *
pp_concat_sep(pp_arena *arena, pp_doc *sep, pp_doc *left, pp_doc *right) {
    return pp_concat(arena, left, pp_concat(arena, sep, right));
}

PP_API pp_doc *
pp_join(pp_arena *arena, pp_doc *sep, pp_doc **docs, size_t count) {
    if (count == 0) return pp_nil(arena);
    if (count == 1) return docs[0];

    /* Build interleaved array: [docs[0], sep, docs[1], sep, ..., docs[N-1]] */
    size_t total = count * 2 - 1;
    pp_doc **items = (pp_doc **) pp__arena_alloc(
        arena, total * sizeof(pp_doc *), PP__ALIGNOF(pp_doc *));
    if (!items) return NULL;
    for (size_t idx = 0; idx < count; idx++) {
        items[idx * 2] = docs[idx];
        if (idx < count - 1) items[idx * 2 + 1] = sep;
    }
    return pp_concat_many(arena, items, total);
}

PP_API pp_doc *
pp_surround(pp_arena *arena, uint32_t indent,
            pp_doc *open, pp_doc *body, pp_doc *close) {
    return pp_concat(arena, open,
           pp_concat(arena,
               pp_nest(arena, indent,
                   pp_concat(arena, pp_line(arena), body)),
               pp_concat(arena, pp_line(arena), close)));
}

PP_API pp_doc *
pp_text_or_nil(pp_arena *arena, const char *str) {
    if (!str) return pp_nil(arena);
    return pp_text(arena, str);
}

/* ------------------------------------------------------------------ */
/*  Rendering engine                                                   */
/* ------------------------------------------------------------------ */

typedef enum { PP__MODE_FLAT, PP__MODE_BREAK } pp__mode;

typedef struct {
    uint32_t  indent;
    pp__mode  mode;
    pp_doc   *doc;
} pp__work;

#define PP__STACK_INLINE_CAP 64

typedef struct {
    pp__work  inline_buf[PP__STACK_INLINE_CAP];
    pp__work *items;
    size_t    count;
    size_t    cap;
} pp__stack;

static inline void
pp__stack_init(pp__stack *stk) {
    stk->items = stk->inline_buf;
    stk->count = 0;
    stk->cap   = PP__STACK_INLINE_CAP;
}

static void
pp__stack_grow(pp__stack *stk) {
    size_t new_cap = stk->cap * 2;
    pp__work *new_items;
    if (stk->items == stk->inline_buf) {
        new_items = (pp__work *) malloc(new_cap * sizeof(pp__work));
        memcpy(new_items, stk->inline_buf, stk->count * sizeof(pp__work));
    } else {
        new_items = (pp__work *) realloc(stk->items, new_cap * sizeof(pp__work));
    }
    stk->items = new_items;
    stk->cap   = new_cap;
}

static inline void
pp__stack_push(pp__stack *stk, uint32_t indent, pp__mode mode, pp_doc *doc) {
    if (PP__UNLIKELY(stk->count == stk->cap))
        pp__stack_grow(stk);
    stk->items[stk->count].indent = indent;
    stk->items[stk->count].mode   = mode;
    stk->items[stk->count].doc    = doc;
    stk->count++;
}

static inline pp__work
pp__stack_pop(pp__stack *stk) {
    return stk->items[--stk->count];
}

static inline void
pp__stack_free(pp__stack *stk) {
    if (stk->items != stk->inline_buf)
        free(stk->items);
}

/* --- Output buffer --- */

#define PP__BUF_INIT_CAP 256

typedef struct {
    char   *data;
    size_t  len;
    size_t  cap;
} pp__buf;

static inline void
pp__buf_init(pp__buf *buf) {
    buf->data = (char *) malloc(PP__BUF_INIT_CAP);
    buf->len  = 0;
    buf->cap  = PP__BUF_INIT_CAP;
}

static void
pp__buf_grow(pp__buf *buf, size_t need) {
    size_t cap = buf->cap;
    size_t required = buf->len + need;
    while (cap < required) cap *= 2;
    buf->cap = cap;
    buf->data = (char *) realloc(buf->data, cap);
}

static inline void
pp__buf_push(pp__buf *buf, char ch) {
    if (PP__UNLIKELY(buf->len + 1 > buf->cap))
        pp__buf_grow(buf, 1);
    buf->data[buf->len++] = ch;
}

static inline void
pp__buf_append(pp__buf *buf, const char *str, size_t len) {
    if (PP__UNLIKELY(buf->len + len > buf->cap))
        pp__buf_grow(buf, len);
    memcpy(buf->data + buf->len, str, len);
    buf->len += len;
}

static inline char *
pp__buf_finish(pp__buf *buf) {
    if (PP__UNLIKELY(buf->len + 1 > buf->cap))
        pp__buf_grow(buf, 1);
    buf->data[buf->len] = '\0';
    return buf->data;
}

static inline void
pp__buf_free(pp__buf *buf) {
    free(buf->data);
}

/* --- Suffix list --- */

#define PP__SUFFIX_INLINE_CAP 4

typedef struct {
    pp__work  inline_buf[PP__SUFFIX_INLINE_CAP];
    pp__work *items;
    size_t    count;
    size_t    cap;
} pp__suffix_list;

static inline void
pp__suffix_init(pp__suffix_list *sl) {
    sl->items = sl->inline_buf;
    sl->count = 0;
    sl->cap   = PP__SUFFIX_INLINE_CAP;
}

static void
pp__suffix_grow(pp__suffix_list *sl) {
    size_t new_cap = sl->cap * 2;
    pp__work *new_items;
    if (sl->items == sl->inline_buf) {
        new_items = (pp__work *) malloc(new_cap * sizeof(pp__work));
        memcpy(new_items, sl->inline_buf, sl->count * sizeof(pp__work));
    } else {
        new_items = (pp__work *) realloc(sl->items, new_cap * sizeof(pp__work));
    }
    sl->items = new_items;
    sl->cap   = new_cap;
}

static inline void
pp__suffix_push(pp__suffix_list *sl, uint32_t indent, pp__mode mode, pp_doc *doc) {
    if (PP__UNLIKELY(sl->count == sl->cap))
        pp__suffix_grow(sl);
    sl->items[sl->count].indent = indent;
    sl->items[sl->count].mode   = mode;
    sl->items[sl->count].doc    = doc;
    sl->count++;
}

static inline void
pp__suffix_free(pp__suffix_list *sl) {
    if (sl->items != sl->inline_buf)
        free(sl->items);
}

/* --- Layout engine --- */

static pp_doc pp__raw_newline_sentinel = { PP__RAW_NEWLINE, 0, {{ NULL, 0 }} };

static inline void
pp__emit_newline_indent(pp__buf *buf, uint32_t indent) {
    size_t need = 1 + indent;
    if (PP__UNLIKELY(buf->len + need > buf->cap))
        pp__buf_grow(buf, need);
    buf->data[buf->len++] = '\n';
    memset(buf->data + buf->len, ' ', indent);
    buf->len += indent;
}

static inline void
pp__flush_suffixes(pp__stack *stack, pp__suffix_list *sl, uint32_t indent, pp__mode mode) {
    pp__stack_push(stack, indent, mode, &pp__raw_newline_sentinel);
    for (size_t idx = sl->count; idx > 0; idx--) {
        pp__work *sw = &sl->items[idx - 1];
        pp__stack_push(stack, sw->indent, sw->mode, sw->doc);
    }
    sl->count = 0;
}

static void
pp__layout(pp_doc *doc, uint32_t width, pp__buf *buf) {
    pp__stack stack;
    pp__stack_init(&stack);
    pp__stack_push(&stack, 0, PP__MODE_BREAK, doc);

    pp__suffix_list suffixes;
    pp__suffix_init(&suffixes);

    uint32_t col = 0;

    while (stack.count > 0) {
        pp__work work = pp__stack_pop(&stack);
        uint32_t indent = work.indent;
        pp__mode mode = work.mode;
        pp_doc *node = work.doc;

        /*
         * Dispatch: check for tagged pointers first (no dereference),
         * then fall through to the real-pointer switch.
         *
         * Tail-chase: CONCAT, NEST, DEDENT, GROUP, and ALT follow their
         * child directly via goto instead of push+pop.
         */
dispatch: ;
        uintptr_t pp__val = (uintptr_t) node;
        uintptr_t pp__tag = pp__val & PP__TAG_MASK;

        if (PP__LIKELY(pp__tag == PP__TAG_PTR)) {
            /* Real heap pointer — full switch dispatch. */
            switch (node->tag) {
            case PP__TEXT:
                pp__buf_append(buf, node->data.text.str, node->data.text.len);
                col += (uint32_t) node->data.text.len;
                break;

            case PP__RAW_NEWLINE:
                pp__emit_newline_indent(buf, indent);
                col = indent;
                break;

            case PP__NEST:
                indent += node->data.nest.indent;
                node = node->data.nest.doc;
                goto dispatch;

            case PP__DEDENT:
                indent = 0;
                node = node->data.dedent.doc;
                goto dispatch;

            case PP__CONCAT:
                pp__stack_push(&stack, indent, mode, node->data.concat.right);
                node = node->data.concat.left;
                goto dispatch;

            case PP__CONCAT_MANY: {
                pp__concat_many *cm = (pp__concat_many *) node;
                for (uint32_t idx = cm->count - 1; idx >= 1; idx--)
                    pp__stack_push(&stack, indent, mode, cm->children[idx]);
                node = cm->children[0];
                goto dispatch;
            }

            case PP__GROUP: {
                uint32_t fw = pp__get_flat_width(node->data.group.doc);
                mode = (fw != PP__WIDTH_INF && col + fw <= width)
                     ? PP__MODE_FLAT : PP__MODE_BREAK;
                node = node->data.group.doc;
                goto dispatch;
            }

            case PP__ALT:
                node = (mode == PP__MODE_FLAT)
                     ? node->data.alt.flat_doc : node->data.alt.break_doc;
                goto dispatch;

            case PP__LINE_SUFFIX:
                pp__suffix_push(&suffixes, indent, mode, node->data.suffix.doc);
                break;

            case PP__BREAK_PARENT:
                if (suffixes.count > 0)
                    pp__flush_suffixes(&stack, &suffixes, indent, mode);
                break;

            default: /* PP__NIL and any future leaf tags */
                break;
            }
        } else switch (pp__tag) {
            case PP__TAG_ITEXT: {
                uint32_t len = (uint32_t) ((pp__val >> 3) & 7);
                char tmp[7];
                for (uint32_t idx = 0; idx < len; idx++)
                    tmp[idx] = (char) (pp__val >> (8 + idx * 8));
                pp__buf_append(buf, tmp, len);
                col += len;
                break;
            }

            case PP__TAG_LINE:
                if (mode == PP__MODE_FLAT) {
                    pp__buf_push(buf, ' ');
                    col += 1;
                } else if (PP__UNLIKELY(suffixes.count > 0)) {
                    pp__flush_suffixes(&stack, &suffixes, indent, mode);
                } else {
                    pp__emit_newline_indent(buf, indent);
                    col = indent;
                }
                break;

            case PP__TAG_HARDLINE:
                if (PP__UNLIKELY(suffixes.count > 0)) {
                    pp__flush_suffixes(&stack, &suffixes, indent, mode);
                } else {
                    pp__emit_newline_indent(buf, indent);
                    col = indent;
                }
                break;

            case PP__TAG_SOFTLINE:
                if (mode != PP__MODE_FLAT) {
                    if (PP__UNLIKELY(suffixes.count > 0)) {
                        pp__flush_suffixes(&stack, &suffixes, indent, mode);
                    } else {
                        pp__emit_newline_indent(buf, indent);
                        col = indent;
                    }
                }
                break;

            default: /* PP__TAG_NIL: do nothing */
                break;
        }
    }

    if (suffixes.count > 0) {
        for (size_t idx = 0; idx < suffixes.count; idx++) {
            pp__work *sw = &suffixes.items[idx];
            pp__buf sbuf;
            pp__buf_init(&sbuf);
            pp__layout(sw->doc, width, &sbuf);
            pp__buf_append(buf, sbuf.data, sbuf.len);
            pp__buf_free(&sbuf);
        }
    }

    pp__suffix_free(&suffixes);
    pp__stack_free(&stack);
}

/* --- Public render API --- */

PP_API char *
pp_render(pp_doc *doc, uint32_t width) {
    pp__buf buf;
    pp__buf_init(&buf);
    pp__layout(doc, width, &buf);
    return pp__buf_finish(&buf);
}

PP_API size_t
pp_render_to(pp_doc *doc, uint32_t width, char *dst, size_t bufsize) {
    pp__buf buf;
    pp__buf_init(&buf);
    pp__layout(doc, width, &buf);
    pp__buf_finish(&buf);

    size_t needed = buf.len;
    if (dst && bufsize > 0) {
        size_t copy = needed < bufsize ? needed : bufsize - 1;
        memcpy(dst, buf.data, copy);
        dst[copy] = '\0';
    }
    pp__buf_free(&buf);
    return needed;
}

#endif /* PP_IMPLEMENTATION_INCLUDED */
#endif /* PP_IMPLEMENTATION */

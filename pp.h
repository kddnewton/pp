/**
 * @file pp.h
 * @brief A Prettier Printer (Wadler, 2003)
 *
 * Single-header library. @c \#include this file normally for declarations. In
 * exactly one .c file, @c \#define @c PP_IMPLEMENTATION before including:
 *
 * @code
 * #define PP_IMPLEMENTATION
 * #include "pp.h"
 * @endcode
 *
 * Options (define before including):
 * - @c PP_STATIC — make all functions static.
 * - @c PP_MALLOC / @c PP_REALLOC / @c PP_FREE — plug in a custom allocator.
 * - @c PP_FREE_SIZED — sized deallocation (auto-detected on C23, falls back
 *   to @c PP_FREE).
 */

#ifndef PP_H
#define PP_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#ifdef PP_STATIC
#    define PP_API static
#else
#    define PP_API
#endif

/** @cond INTERNAL */
#if defined(__GNUC__) || defined(__clang__)
#    if defined(__STDC_VERSION__) && __STDC_VERSION__ >= 202311L
#        define PP__NODISCARD   [[nodiscard]]
#    else
#        define PP__NODISCARD   __attribute__((warn_unused_result))
#    endif
#    define PP__RETURNS_NONNULL __attribute__((returns_nonnull))
#    define PP__NONNULL(...)    __attribute__((nonnull(__VA_ARGS__)))
#elif defined(_MSC_VER) && _MSC_VER >= 1700
#    define PP__NODISCARD       _Check_return_
#    define PP__NONNULL(...)
#    define PP__RETURNS_NONNULL
#else
#    define PP__NODISCARD
#    define PP__NONNULL(...)
#    define PP__RETURNS_NONNULL
#endif
/** @endcond */

/** Opaque document handle. */
typedef struct pp_doc pp_doc;

/** Arena for all document allocations. */
typedef struct pp_arena pp_arena;

/**
 * @name Arena lifetime
 * @{
 */

/**
 * Create a new arena.
 * @return A fresh arena. Never NULL (aborts on OOM).
 */
PP_API pp_arena * pp_arena_new(void) PP__NODISCARD PP__RETURNS_NONNULL;

/**
 * Destroy an arena and free all memory it owns.
 * @param arena The arena to destroy.
 */
PP_API void pp_arena_free(pp_arena *arena) PP__NONNULL(1);

/**
 * Reset an arena for reuse without freeing the underlying memory.
 * All previously allocated documents become invalid.
 * @param arena The arena to reset.
 */
PP_API void pp_arena_reset(pp_arena *arena) PP__NONNULL(1);

/** @} */

/**
 * @name Document constructors
 *
 * These mirror and extend the combinators in Wadler's paper:
 * nil, text, line, nest, concat (<>), group, etc.
 * @{
 */

/**
 * The empty document. Produces no output.
 * @return The nil document.
 */
PP_API pp_doc * pp_nil(void) PP__NODISCARD PP__RETURNS_NONNULL;

/**
 * @def pp_text(arena_, str_)
 * Create a text node from a string. For string literals the length is resolved
 * at compile time; for runtime @c char* values it falls back to @c strlen.
 *
 * @param arena_ Allocation arena.
 * @param str_ The string (literal or variable).
 * @return A text document.
 */
#if defined(__GNUC__) || defined(__clang__)
#    define pp_text(arena_, str_) \
        pp_text_borrowed((arena_), (str_), \
            __builtin_constant_p(str_) ? sizeof(str_) - 1 : strlen(str_))
#else
#    define pp_text(arena_, str_) \
        pp_text_borrowed((arena_), (str_), strlen(str_))
#endif

/**
 * Create a text node from a borrowed string with explicit length.
 * The string must outlive the document tree. Allows embedded NULs.
 *
 * @param arena Allocation arena.
 * @param str Pointer to the borrowed string data.
 * @param len Length of the string in bytes.
 * @return A text document.
 */
PP_API pp_doc * pp_text_borrowed(pp_arena *arena, const char *str, size_t len)
    PP__NODISCARD PP__RETURNS_NONNULL PP__NONNULL(1);

/**
 * A line break that becomes a single space when flattened by pp_group().
 *
 * @return A line document.
 */
PP_API pp_doc * pp_line(void) PP__NODISCARD PP__RETURNS_NONNULL;

/**
 * A line break that is never flattened (always breaks, even inside groups).
 *
 * @return A hardline document.
 */
PP_API pp_doc * pp_hardline(void) PP__NODISCARD PP__RETURNS_NONNULL;

/**
 * A line break that becomes empty (zero-width) when flattened.
 *
 * @return A softline document.
 */
PP_API pp_doc * pp_softline(void) PP__NODISCARD PP__RETURNS_NONNULL;

/**
 * Increase indentation by @p indent columns for all lines in @p doc.
 *
 * @param arena Allocation arena.
 * @param indent Number of columns to add.
 * @param doc The child document.
 * @return A nest document (or @p doc unchanged if @p indent is 0).
 */
PP_API pp_doc * pp_nest(pp_arena *arena, uint32_t indent, pp_doc *doc)
    PP__NODISCARD PP__RETURNS_NONNULL PP__NONNULL(1);

/**
 * Force indentation to column 0 for all lines in @p doc.
 * Useful for content that must start at the beginning of the line regardless
 * of nesting.
 *
 * @param arena Allocation arena.
 * @param doc The child document.
 * @return A dedent document.
 */
PP_API pp_doc * pp_dedent(pp_arena *arena, pp_doc *doc)
    PP__NODISCARD PP__RETURNS_NONNULL PP__NONNULL(1);

/**
 * Concatenate two documents: @p left followed by @p right.
 * If either operand is nil, returns the other unchanged.
 *
 * @param arena Allocation arena.
 * @param left  The left document.
 * @param right The right document.
 * @return The concatenation.
 */
PP_API pp_doc * pp_concat(pp_arena *arena, pp_doc *left, pp_doc *right)
    PP__NODISCARD PP__RETURNS_NONNULL PP__NONNULL(1);

/**
 * Concatenate an array of documents.
 * For small counts (2-4), builds an efficient binary chain. For larger counts,
 * allocates a single flat node.
 *
 * @param arena Allocation arena.
 * @param docs  Array of document pointers.
 * @param count Number of elements in @p docs.
 * @return The concatenation of all documents.
 */
PP_API pp_doc * pp_concat_many(pp_arena *arena, pp_doc **docs, size_t count)
    PP__NODISCARD PP__RETURNS_NONNULL PP__NONNULL(1);

/**
 * Try to flatten @p doc onto one line; break if it doesn't fit within the
 * rendering width.
 *
 * @param arena Allocation arena.
 * @param doc The child document.
 * @return A group document.
 */
PP_API pp_doc * pp_group(pp_arena *arena, pp_doc *doc)
    PP__NODISCARD PP__RETURNS_NONNULL PP__NONNULL(1);

/**
 * Choose between two documents based on the enclosing group's mode.
 *
 * @param arena Allocation arena.
 * @param flat_doc Rendered when the group flattens.
 * @param break_doc Rendered when the group breaks.
 * @return An alt document.
 */
PP_API pp_doc * pp_alt(pp_arena *arena, pp_doc *flat_doc, pp_doc *break_doc)
    PP__NODISCARD PP__RETURNS_NONNULL PP__NONNULL(1);

/**
 * Buffer @p doc and flush it just before the next line break. Useful for
 * content that must appear after the current line's text but before the next
 * line.
 *
 * @param arena Allocation arena.
 * @param doc The document to defer.
 * @return A line-suffix document.
 */
PP_API pp_doc * pp_line_suffix(pp_arena *arena, pp_doc *doc)
    PP__NODISCARD PP__RETURNS_NONNULL PP__NONNULL(1);

/**
 * Force a line break if there are pending line suffixes; no-op otherwise.
 * Insert at points where buffered suffixes must be flushed even if no natural
 * line break follows (e.g., before EOF).
 *
 * @param arena Allocation arena.
 * @return A break-parent document.
 */
PP_API pp_doc * pp_break_parent(pp_arena *arena)
    PP__NODISCARD PP__RETURNS_NONNULL PP__NONNULL(1);

/** @} */

/**
 * @name Convenience combinators
 * @{
 */

/**
 * Concatenate two documents with a separator in between:
 * @p left <> @p sep <> @p right.
 *
 * @param arena Allocation arena.
 * @param sep Separator document.
 * @param left Left document.
 * @param right Right document.
 * @return The concatenation with separator.
 */
PP_API pp_doc * pp_concat_sep(pp_arena *arena, pp_doc *sep, pp_doc *left, pp_doc *right)
    PP__NODISCARD PP__RETURNS_NONNULL PP__NONNULL(1);

/**
 * Fold a list of documents with a separator between each pair:
 * docs[0] <> sep <> docs[1] <> sep <> ... <> docs[count-1].
 *
 * @param arena Allocation arena.
 * @param sep Separator document inserted between each pair.
 * @param docs Array of document pointers.
 * @param count Number of elements in @p docs.
 * @return The joined document.
 */
PP_API pp_doc * pp_join(pp_arena *arena, pp_doc *sep, pp_doc **docs, size_t count)
    PP__NODISCARD PP__RETURNS_NONNULL PP__NONNULL(1);

/**
 * Surround a body with delimiters and nesting:
 * @p open <> nest(@p indent, line <> @p body) <> line <> @p close.
 *
 * @param arena Allocation arena.
 * @param indent Nesting depth for the body.
 * @param open Opening delimiter document.
 * @param body Body document.
 * @param close Closing delimiter document.
 * @return The surrounded document.
 */
PP_API pp_doc * pp_surround(pp_arena *arena, uint32_t indent, pp_doc *open, pp_doc *body, pp_doc *close)
    PP__NODISCARD PP__RETURNS_NONNULL PP__NONNULL(1);

/**
 * @def pp_concats(arena_, ...)
 * Concatenate a variable number of documents. The count is determined
 * automatically at compile time.
 *
 * @param arena_ Allocation arena.
 * @param ... Document pointers to concatenate.
 * @return The concatenation of all arguments.
 */
#define pp_concats(arena_, ...) \
    pp_concat_many((arena_), (pp_doc *[]) { __VA_ARGS__ }, sizeof((pp_doc *[]) { __VA_ARGS__ }) / sizeof(pp_doc *))

/** @} */

/**
 * @name Rendering
 * @{
 */

/**
 * Render a document to a NUL-terminated string.
 * The returned string is allocated via @c PP_MALLOC. The caller must free it
 * with @c PP_FREE().
 *
 * @param doc The document to render.
 * @param width Target line width in columns.
 * @return A newly allocated NUL-terminated string. Never NULL.
 */
PP_API char * pp_render(pp_doc *doc, uint32_t width)
    PP__NODISCARD PP__RETURNS_NONNULL;

/**
 * Render a document into a caller-supplied buffer.
 *
 * @param doc The document to render.
 * @param width Target line width in columns.
 * @param buf Destination buffer, or NULL to query the required size.
 * @param bufsize Size of @p buf in bytes (including space for NUL).
 * @return The number of bytes needed (excluding NUL). If @p buf is non-NULL
 *         and large enough, the result is written and NUL-terminated.
 */
PP_API size_t pp_render_to(pp_doc *doc, uint32_t width, char *buf, size_t bufsize);

/** @} */

#ifdef __cplusplus
}
#endif

#endif /* PP_H */

/* ========================================================================== */
/* IMPLEMENTATION                                                             */
/* ========================================================================== */

#ifdef PP_IMPLEMENTATION

#include <stdlib.h>
#include <string.h>

#ifndef PP_MALLOC
#    define PP_MALLOC(sz) malloc(sz)
#endif
#ifndef PP_REALLOC
#    define PP_REALLOC(ptr, sz) realloc(ptr, sz)
#endif
#ifndef PP_FREE
#    define PP_FREE(ptr) free(ptr)
#endif
#ifndef PP_FREE_SIZED
#    if defined(__STDC_VERSION__) && (__STDC_VERSION__ >= 202311L)
#        define PP_FREE_SIZED(ptr, sz) free_sized(ptr, sz)
#    else
#        define PP_FREE_SIZED(ptr, sz) PP_FREE(ptr)
#    endif
#endif

#if defined(__GNUC__) || defined(__clang__)
#    define PP__LIKELY(x_) __builtin_expect(!!(x_), 1)
#    define PP__UNLIKELY(x_) __builtin_expect(!!(x_), 0)
#else
#    define PP__LIKELY(x_) (x_)
#    define PP__UNLIKELY(x_) (x_)
#endif

#if defined(__STDC_VERSION__) && (__STDC_VERSION__ >= 199901L)
#    define PP__INLINE static inline
#elif defined(__GNUC__)
#    define PP__INLINE static __inline__
#elif defined(_MSC_VER)
#    define PP__INLINE static __inline
#else
#    define PP__INLINE static
#endif

PP__INLINE void *
pp__alloc(size_t sz) {
    void *ptr = PP_MALLOC(sz);
    if (PP__UNLIKELY(!ptr)) abort();
    return ptr;
}

PP__INLINE void *
pp__realloc(void *ptr, size_t sz) {
    void *new_ptr = PP_REALLOC(ptr, sz);
    if (PP__UNLIKELY(!new_ptr)) abort();
    return new_ptr;
}

/* -------------------------------------------------------------------------- */
/* Portable alignment                                                         */
/* -------------------------------------------------------------------------- */

#if defined(__STDC_VERSION__) && __STDC_VERSION__ >= 201112L
#    define PP__ALIGNOF(T_) _Alignof(T_)
#    define PP__ALIGNAS(n_) _Alignas(n_)
#elif defined(__GNUC__) || defined(__clang__)
#    define PP__ALIGNOF(T_) __alignof__(T_)
#    define PP__ALIGNAS(n_) __attribute__((aligned(n_)))
#elif defined(_MSC_VER)
#    define PP__ALIGNOF(T_) __alignof(T_)
#    define PP__ALIGNAS(n_) __declspec(align(n_))
#else
#    define PP__ALIGNOF(T_) offsetof(struct { char c_; T_ t_; }, t_)
#    define PP__ALIGNAS(n_)
#endif

/* -------------------------------------------------------------------------- */
/* Tagged pointers                                                            */
/*                                                                            */
/* On 64-bit, pp_doc* is either a real heap pointer (low 3 bits = 0           */
/* due to 8-byte alignment) or a tagged value encoding a leaf node            */
/* directly in the pointer — no allocation, no dereference.                   */
/*                                                                            */
/* Tag  Bits 0-2   Meaning         Payload                                    */
/* ---  --------   -------         -------                                    */
/* 000  real ptr   heap pp_doc     dereference normally                       */
/* 001  nil        empty doc       none                                       */
/* 010  line       flat→space      none                                       */
/* 011  hardline   always breaks   none                                       */
/* 100  softline   flat→empty      none                                       */
/* 101  itext      inline text     bits 3-5 = len, bits 8+ = chars            */
/* 110  igroup     inline group    bits 3-15 = flat_width, bits 16-63 = child */
/* 111  isuffix    inline suffix   bits 16-63 = child (flat_width always 0)   */
/* -------------------------------------------------------------------------- */

#define PP__TAG_MASK        ((uintptr_t) 7)
#define PP__TAG_PTR         ((uintptr_t) 0)
#define PP__TAG_NIL         ((uintptr_t) 1)
#define PP__TAG_LINE        ((uintptr_t) 2)
#define PP__TAG_HARDLINE    ((uintptr_t) 3)
#define PP__TAG_SOFTLINE    ((uintptr_t) 4)
#define PP__TAG_ITEXT       ((uintptr_t) 5)
#define PP__TAG_IGROUP      ((uintptr_t) 6)
#define PP__TAG_ISUFFIX     ((uintptr_t) 7)

#define PP__MAX_ITEXT       ((sizeof(uintptr_t) >= 8) ? 7 : 3)
#define PP__IGROUP_FW_BITS  13
#define PP__IGROUP_FW_MAX   ((1u << PP__IGROUP_FW_BITS) - 1)

#define PP__GET_TAG(p_)     ((uintptr_t) (p_) & PP__TAG_MASK)
#define PP__IS_TAGGED(p_)   (PP__GET_TAG(p_) != PP__TAG_PTR)
#define PP__IS_NIL(p_)      (PP__GET_TAG(p_) == PP__TAG_NIL)

/* Detect little-endian at compile time for itext encoding. */
#if defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
#    define PP__LITTLE_ENDIAN 1
#elif defined(_WIN32)
#    define PP__LITTLE_ENDIAN 1
#else
#    define PP__LITTLE_ENDIAN 0
#endif

/* Portable flexible array member. C99 supports `data[]`, GCC supports
 * `data[0]` as an extension, and older compilers require `data[1]`.
 */
#if defined(__STDC_VERSION__) && (__STDC_VERSION__ >= 199901L)
#    define PP__FAM_LEN
#elif defined(__GNUC__) && !defined(__STRICT_ANSI__)
#    define PP__FAM_LEN 0
#else
#    define PP__FAM_LEN 1
#endif

/* -------------------------------------------------------------------------- */
/* Internal types                                                             */
/* -------------------------------------------------------------------------- */

#define PP__BLOCK_INIT_SIZE 4096
#define PP__BLOCK_MAX_SIZE ((size_t) 1 << 20)

typedef struct pp_block {
    struct pp_block *next;
    size_t capacity;
    size_t used;
    char data[PP__FAM_LEN];
} pp_block;

struct pp_arena {
    pp_block *blocks;
    pp_block *current;
    size_t next_capacity;
};

typedef enum {
    PP__TEXT,
    PP__NEST,
    PP__DEDENT,
    PP__CONCAT,
    PP__CONCAT_MANY,
    PP__GROUP,
    PP__ALT,
    PP__LINE_SUFFIX,
    PP__BREAK_PARENT,
    PP__NEWLINE
} pp__tag;

#define PP__WIDTH_INF UINT32_MAX

struct pp_doc { PP__ALIGNAS(8) pp__tag tag; uint32_t flat_width; };

/* Tagged pointers require pp_doc to be 8-byte aligned so the low 3 bits are
 * free for tags. Verify at compile time when the compiler supports it. */
#if defined(__STDC_VERSION__) && __STDC_VERSION__ >= 201112L
_Static_assert(_Alignof(pp_doc) >= 8, "pp_doc must be 8-byte aligned for tagged pointers");
#endif
typedef struct { pp_doc base; const char *str; size_t len; } pp__text;
typedef struct { pp_doc base; uint32_t indent; pp_doc *doc; } pp__nest;
typedef struct { pp_doc base; pp_doc *doc; } pp__unary; /* dedent, group, suffix */
typedef struct { pp_doc base; pp_doc *left; pp_doc *right; } pp__binary; /* concat, alt */
typedef struct pp__concat_many { pp_doc base; uint32_t count; pp_doc *children[PP__FAM_LEN]; } pp__concat_many;

PP__INLINE pp_doc *
pp__make_itext(const char *str, uint32_t len) {
    uintptr_t val = PP__TAG_ITEXT | ((uintptr_t) len << 3);
#if PP__LITTLE_ENDIAN
    memcpy(((unsigned char *) &val) + 1, str, len);
#else
    {
        uint32_t idx;
        for (idx = 0; idx < len; idx++)
            val |= ((uintptr_t) (unsigned char) str[idx]) << (8 + idx * 8);
    }
#endif
    return (pp_doc *) val;
}

PP__INLINE uint32_t
pp__flat_width(pp_doc *doc) {
    uintptr_t val = (uintptr_t) doc;

    switch (val & PP__TAG_MASK) {
        case PP__TAG_PTR:      return doc->flat_width;
        case PP__TAG_ITEXT:    return (uint32_t) ((val >> 3) & 7);
        case PP__TAG_IGROUP:   return (uint32_t) ((val >> 3) & PP__IGROUP_FW_MAX);
        case PP__TAG_LINE:     return 1;
        case PP__TAG_HARDLINE: return PP__WIDTH_INF;
        default:               return 0; /* nil, softline */
    }
}

/* -------------------------------------------------------------------------- */
/* Arena allocator                                                            */
/* -------------------------------------------------------------------------- */

static pp_block *
pp__block_new(size_t capacity) {
    pp_block *blk = (pp_block *) pp__alloc(offsetof(pp_block, data) + capacity);
    blk->next = NULL;
    blk->capacity = capacity;
    blk->used = 0;
    return blk;
}

static size_t
pp__arena_grow_capacity(size_t cur) {
    if (cur >= PP__BLOCK_MAX_SIZE / 2) return PP__BLOCK_MAX_SIZE;
    return cur * 2;
}

PP_API pp_arena *
pp_arena_new(void) {
    pp_arena *arena = (pp_arena *) pp__alloc(sizeof(pp_arena));
    arena->blocks = pp__block_new(PP__BLOCK_INIT_SIZE);
    arena->current = arena->blocks;
    arena->next_capacity = pp__arena_grow_capacity(PP__BLOCK_INIT_SIZE);
    return arena;
}

PP_API void
pp_arena_free(pp_arena *arena) {
    pp_block *blk = arena->blocks;
    while (blk) {
        pp_block *next = blk->next;
        PP_FREE_SIZED(blk, offsetof(pp_block, data) + blk->capacity);
        blk = next;
    }
    PP_FREE_SIZED(arena, sizeof(pp_arena));
}

PP_API void
pp_arena_reset(pp_arena *arena) {
    pp_block *blk;
    for (blk = arena->blocks; blk; blk = blk->next) blk->used = 0;
    arena->current = arena->blocks;
    arena->next_capacity = pp__arena_grow_capacity(arena->blocks->capacity);
}

static size_t
pp__align_up(size_t val, size_t align) {
    return (val + align - 1) & ~(align - 1);
}

/* Slow path for arena allocation — new block or block reuse after reset. */
static void *
pp__arena_alloc_slow(pp_arena *arena, size_t size) {
    size_t needed;
    size_t cap;
    pp_block *nb;

    if (arena->current->next) {
        arena->current = arena->current->next;
        arena->current->used = 0;
        needed = size;

        if (needed <= arena->current->capacity) {
            void *ptr = arena->current->data;
            arena->current->used = needed;
            return ptr;
        }
    }

    cap = arena->next_capacity;
    if (size > cap) cap = size;

    nb = pp__block_new(cap);
    nb->next = arena->current->next;
    arena->current->next = nb;
    arena->current = nb;

    if (cap == arena->next_capacity)
        arena->next_capacity = pp__arena_grow_capacity(cap);

    nb->used = size;
    return nb->data;
}

/* Fast path — inline bump allocation. */
PP__INLINE void *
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

/* -------------------------------------------------------------------------- */
/* Document constructors                                                      */
/* -------------------------------------------------------------------------- */

/* Allocate a typed node and set its tag. */
#define PP__NEW(arena_, TYPE_, TAG_) \
    ((TYPE_ *) pp__doc_init(pp__arena_alloc((arena_), sizeof(TYPE_), PP__ALIGNOF(TYPE_)), (TAG_)))

PP__INLINE pp_doc *
pp__doc_init(void *ptr, pp__tag tag) {
    pp_doc *node = (pp_doc *) ptr;
    node->tag = tag;
    return node;
}

PP__INLINE uint32_t
pp__flat_width_add(uint32_t lhs, uint32_t rhs) {
    uint64_t sum = (uint64_t) lhs + rhs;
    return sum >= PP__WIDTH_INF ? PP__WIDTH_INF : (uint32_t) sum;
}

PP_API pp_doc *
pp_nil(void) {
    return (pp_doc *) PP__TAG_NIL;
}

PP_API pp_doc *
pp_text_borrowed(pp_arena *arena, const char *str, size_t len) {
    if (len == 0) return pp_nil();
    if (len <= PP__MAX_ITEXT) return pp__make_itext(str, (uint32_t) len);
    pp__text *node = PP__NEW(arena, pp__text, PP__TEXT);
    node->str = str;
    node->len = len;
    node->base.flat_width = len > PP__WIDTH_INF ? PP__WIDTH_INF : (uint32_t) len;
    return &node->base;
}

PP_API pp_doc *
pp_line(void) {
    return (pp_doc *) PP__TAG_LINE;
}

PP_API pp_doc *
pp_hardline(void) {
    return (pp_doc *) PP__TAG_HARDLINE;
}

PP_API pp_doc *
pp_softline(void) {
    return (pp_doc *) PP__TAG_SOFTLINE;
}

PP_API pp_doc *
pp_nest(pp_arena *arena, uint32_t indent, pp_doc *doc) {
    pp__nest *node;
    if (indent == 0) return doc;
    node = PP__NEW(arena, pp__nest, PP__NEST);
    node->indent = indent;
    node->doc = doc;
    node->base.flat_width = pp__flat_width(doc);
    return &node->base;
}

PP_API pp_doc *
pp_dedent(pp_arena *arena, pp_doc *doc) {
    pp__unary *node = PP__NEW(arena, pp__unary, PP__DEDENT);
    node->doc = doc;
    node->base.flat_width = pp__flat_width(doc);
    return &node->base;
}

PP_API pp_doc *
pp_concat(pp_arena *arena, pp_doc *left, pp_doc *right) {
    pp__binary *node;
    if (PP__IS_NIL(left)) return right;
    if (PP__IS_NIL(right)) return left;
    node = PP__NEW(arena, pp__binary, PP__CONCAT);
    node->left  = left;
    node->right = right;
    node->base.flat_width = pp__flat_width_add(pp__flat_width(left), pp__flat_width(right));
    return &node->base;
}

PP_API pp_doc *
pp_concat_many(pp_arena *arena, pp_doc **docs, size_t count) {
    switch (count) {
        case 0: return pp_nil();
        case 1: return docs[0];
        case 2: return pp_concat(arena, docs[0], docs[1]);
        case 3: return pp_concat(arena, docs[0], pp_concat(arena, docs[1], docs[2]));
        case 4: return pp_concat(arena, docs[0], pp_concat(arena, docs[1],
                       pp_concat(arena, docs[2], docs[3])));
        default: {
            size_t alloc_size = offsetof(pp__concat_many, children) + count * sizeof(pp_doc *);
            pp__concat_many *node = (pp__concat_many *) pp__arena_alloc(
                arena, alloc_size, PP__ALIGNOF(pp__concat_many)
            );

            uint32_t fw = 0;
            size_t idx;

            pp__doc_init(node, PP__CONCAT_MANY);
            node->count = (uint32_t) count;

            for (idx = 0; idx < count; idx++) {
                node->children[idx] = docs[idx];
                fw = pp__flat_width_add(fw, pp__flat_width(docs[idx]));
            }
            node->base.flat_width = fw;
            return &node->base;
        }
    }
}

PP_API pp_doc *
pp_group(pp_arena *arena, pp_doc *doc) {
    uint32_t fw = pp__flat_width(doc);
    uintptr_t child_val = (uintptr_t) doc;
    pp__unary *node;

    /* Try inline encoding: child must fit in 48 bits, fw in 13 bits. */
    if (sizeof(uintptr_t) >= 8 && fw <= PP__IGROUP_FW_MAX && (child_val >> 48) == 0) {
        return (pp_doc *) (PP__TAG_IGROUP | ((uintptr_t) fw << 3) | (child_val << 16));
    }

    /* Fall back to heap allocation. */
    node = PP__NEW(arena, pp__unary, PP__GROUP);
    node->doc = doc;
    node->base.flat_width = fw;
    return &node->base;
}

PP_API pp_doc *
pp_alt(pp_arena *arena, pp_doc *flat_doc, pp_doc *break_doc) {
    pp__binary *node = PP__NEW(arena, pp__binary, PP__ALT);
    node->left  = flat_doc;
    node->right = break_doc;
    node->base.flat_width = pp__flat_width(flat_doc);
    return &node->base;
}

PP_API pp_doc *
pp_line_suffix(pp_arena *arena, pp_doc *doc) {
    uintptr_t child_val = (uintptr_t) doc;
    pp__unary *node;

    if (sizeof(uintptr_t) >= 8 && (child_val >> 48) == 0) {
        return (pp_doc *) (PP__TAG_ISUFFIX | (child_val << 16));
    }

    node = PP__NEW(arena, pp__unary, PP__LINE_SUFFIX);
    node->doc = doc;
    node->base.flat_width = 0;
    return &node->base;
}

PP_API pp_doc *
pp_break_parent(pp_arena *arena) {
    pp_doc *node = pp__doc_init(
        pp__arena_alloc(arena, sizeof(pp_doc), PP__ALIGNOF(pp_doc)),
        PP__BREAK_PARENT
    );

    node->flat_width = 0;
    return node;
}

PP_API pp_doc *
pp_concat_sep(pp_arena *arena, pp_doc *sep, pp_doc *left, pp_doc *right) {
    return pp_concat(arena, left, pp_concat(arena, sep, right));
}

PP_API pp_doc *
pp_join(pp_arena *arena, pp_doc *sep, pp_doc **docs, size_t count) {
    size_t total;
    pp_doc **items;
    size_t idx;

    if (count == 0) return pp_nil();
    if (count == 1) return docs[0];

    /* Build interleaved array: [docs[0], sep, docs[1], sep, ..., docs[N-1]] */
    total = count * 2 - 1;
    items = (pp_doc **) pp__arena_alloc(
        arena, total * sizeof(pp_doc *), PP__ALIGNOF(pp_doc *)
    );

    for (idx = 0; idx < count; idx++) {
        items[idx * 2] = docs[idx];
        if (idx < count - 1) items[idx * 2 + 1] = sep;
    }
    return pp_concat_many(arena, items, total);
}

PP_API pp_doc *
pp_surround(pp_arena *arena, uint32_t indent, pp_doc *open, pp_doc *body, pp_doc *close) {
    return pp_concat(arena,
        open,
        pp_concat(arena,
            pp_nest(arena, indent,
                pp_concat(arena, pp_line(), body)),
            pp_concat(arena, pp_line(), close)
        )
    );
}

/* -------------------------------------------------------------------------- */
/* Rendering engine                                                           */
/* -------------------------------------------------------------------------- */

typedef enum { PP__MODE_FLAT, PP__MODE_BREAK } pp__mode;

typedef struct {
    uint32_t indent;
    pp__mode mode;
    pp_doc *doc;
} pp__work;

#define PP__STACK_INLINE_CAP 64

typedef struct {
    pp__work inline_buf[PP__STACK_INLINE_CAP];
    pp__work *items;
    size_t count;
    size_t cap;
} pp__stack;

PP__INLINE void
pp__stack_init(pp__stack *stk) {
    stk->items = stk->inline_buf;
    stk->count = 0;
    stk->cap = PP__STACK_INLINE_CAP;
}

static void
pp__stack_grow(pp__stack *stk) {
    size_t new_cap = stk->cap * 2;
    pp__work *new_items;
    if (stk->items == stk->inline_buf) {
        new_items = (pp__work *) pp__alloc(new_cap * sizeof(pp__work));
        memcpy(new_items, stk->inline_buf, stk->count * sizeof(pp__work));
    } else {
        new_items = (pp__work *) pp__realloc(stk->items, new_cap * sizeof(pp__work));
    }
    stk->items = new_items;
    stk->cap = new_cap;
}

PP__INLINE void
pp__stack_push(pp__stack *stk, uint32_t indent, pp__mode mode, pp_doc *doc) {
    if (PP__UNLIKELY(stk->count == stk->cap)) pp__stack_grow(stk);
    stk->items[stk->count].indent = indent;
    stk->items[stk->count].mode = mode;
    stk->items[stk->count].doc = doc;
    stk->count++;
}

PP__INLINE pp__work
pp__stack_pop(pp__stack *stk) {
    return stk->items[--stk->count];
}

PP__INLINE void
pp__stack_free(pp__stack *stk) {
    if (stk->items != stk->inline_buf)
        PP_FREE_SIZED(stk->items, stk->cap * sizeof(pp__work));
}

/* --- Output buffer --- */

#define PP__BUF_INIT_CAP 256

typedef struct {
    char *data;
    size_t len;
    size_t cap;
} pp__buf;

PP__INLINE void
pp__buf_init(pp__buf *buf) {
    buf->data = (char *) pp__alloc(PP__BUF_INIT_CAP);
    buf->len = 0;
    buf->cap = PP__BUF_INIT_CAP;
}

static void
pp__buf_grow(pp__buf *buf, size_t need) {
    size_t cap = buf->cap;
    size_t required = buf->len + need;
    while (cap < required) cap *= 2;
    buf->cap = cap;
    buf->data = (char *) pp__realloc(buf->data, cap);
}

PP__INLINE void
pp__buf_push(pp__buf *buf, char ch) {
    if (PP__UNLIKELY(buf->len + 1 > buf->cap)) pp__buf_grow(buf, 1);
    buf->data[buf->len++] = ch;
}

PP__INLINE void
pp__buf_append(pp__buf *buf, const char *str, size_t len) {
    if (PP__UNLIKELY(buf->len + len > buf->cap)) pp__buf_grow(buf, len);
    memcpy(buf->data + buf->len, str, len);
    buf->len += len;
}

PP__INLINE char *
pp__buf_finish(pp__buf *buf) {
    if (PP__UNLIKELY(buf->len + 1 > buf->cap)) pp__buf_grow(buf, 1);
    buf->data[buf->len] = '\0';
    return buf->data;
}

PP__INLINE void
pp__buf_free(pp__buf *buf) {
    PP_FREE_SIZED(buf->data, buf->cap);
}

/* --- Suffix list --- */

#define PP__SUFFIX_INLINE_CAP 4

typedef struct {
    pp__work inline_buf[PP__SUFFIX_INLINE_CAP];
    pp__work *items;
    size_t count;
    size_t cap;
} pp__suffix_list;

PP__INLINE void
pp__suffix_init(pp__suffix_list *sl) {
    sl->items = sl->inline_buf;
    sl->count = 0;
    sl->cap = PP__SUFFIX_INLINE_CAP;
}

static void
pp__suffix_grow(pp__suffix_list *sl) {
    size_t new_cap = sl->cap * 2;
    pp__work *new_items;
    if (sl->items == sl->inline_buf) {
        new_items = (pp__work *) pp__alloc(new_cap * sizeof(pp__work));
        memcpy(new_items, sl->inline_buf, sl->count * sizeof(pp__work));
    } else {
        new_items = (pp__work *) pp__realloc(sl->items, new_cap * sizeof(pp__work));
    }
    sl->items = new_items;
    sl->cap = new_cap;
}

PP__INLINE void
pp__suffix_push(pp__suffix_list *sl, uint32_t indent, pp__mode mode, pp_doc *doc) {
    if (PP__UNLIKELY(sl->count == sl->cap)) pp__suffix_grow(sl);
    sl->items[sl->count].indent = indent;
    sl->items[sl->count].mode = mode;
    sl->items[sl->count].doc = doc;
    sl->count++;
}

PP__INLINE void
pp__suffix_free(pp__suffix_list *sl) {
    if (sl->items != sl->inline_buf)
        PP_FREE_SIZED(sl->items, sl->cap * sizeof(pp__work));
}

/* --- Layout engine --- */

static pp_doc PP__NEWLINE_sentinel = { PP__NEWLINE, 0 };

PP__INLINE void
pp__emit_newline_indent(pp__buf *buf, uint32_t indent) {
    size_t need = 1 + indent;
    if (PP__UNLIKELY(buf->len + need > buf->cap)) pp__buf_grow(buf, need);
    buf->data[buf->len++] = '\n';
    memset(buf->data + buf->len, ' ', indent);
    buf->len += indent;
}

PP__INLINE void
pp__flush_suffixes(pp__stack *stack, pp__suffix_list *sl, uint32_t indent, pp__mode mode) {
    size_t idx;
    pp__stack_push(stack, indent, mode, &PP__NEWLINE_sentinel);

    for (idx = sl->count; idx > 0; idx--) {
        pp__work *sw = &sl->items[idx - 1];
        pp__stack_push(stack, sw->indent, sw->mode, sw->doc);
    }
    sl->count = 0;
}

static void
pp__layout(pp_doc *doc, uint32_t width, pp__buf *buf) {
    pp__stack stack;
    pp__suffix_list suffixes;
    uint32_t col = 0;
    uintptr_t pp__val;
    uintptr_t pp__ptag;

    pp__stack_init(&stack);
    pp__stack_push(&stack, 0, PP__MODE_BREAK, doc);
    pp__suffix_init(&suffixes);

more:
    while (stack.count > 0) {
        pp__work work = pp__stack_pop(&stack);
        uint32_t indent = work.indent;
        pp__mode mode = work.mode;
        pp_doc *node = work.doc;

dispatch: ;
        pp__val = (uintptr_t) node;
        pp__ptag = pp__val & PP__TAG_MASK;

        if (pp__ptag == PP__TAG_PTR) {
            switch (node->tag) {
                case PP__TEXT: {
                    pp__text *txt = (pp__text *) node;
                    pp__buf_append(buf, txt->str, txt->len);
                    col += (uint32_t) txt->len;
                    break;
                }
                case PP__NEWLINE:
                    pp__emit_newline_indent(buf, indent);
                    col = indent;
                    break;
                case PP__NEST: {
                    pp__nest *nst = (pp__nest *) node;
                    indent += nst->indent;
                    node = nst->doc;
                    goto dispatch;
                }
                case PP__DEDENT:
                    indent = 0;
                    node = ((pp__unary *) node)->doc;
                    goto dispatch;
                case PP__CONCAT: {
                    pp__binary *cat = (pp__binary *) node;
                    pp__stack_push(&stack, indent, mode, cat->right);
                    node = cat->left;
                    goto dispatch;
                }
                case PP__CONCAT_MANY: {
                    pp__concat_many *cm = (pp__concat_many *) node;
                    uint32_t cidx;
                    for (cidx = cm->count - 1; cidx >= 1; cidx--)
                        pp__stack_push(&stack, indent, mode, cm->children[cidx]);
                    node = cm->children[0];
                    goto dispatch;
                }
                case PP__GROUP: {
                    pp_doc *child = ((pp__unary *) node)->doc;
                    uint32_t fw = pp__flat_width(child);
                    mode = (fw != PP__WIDTH_INF && col + fw <= width)
                        ? PP__MODE_FLAT : PP__MODE_BREAK;
                    node = child;
                    goto dispatch;
                }
                case PP__ALT: {
                    pp__binary *alt = (pp__binary *) node;
                    node = (mode == PP__MODE_FLAT) ? alt->left : alt->right;
                    goto dispatch;
                }
                case PP__LINE_SUFFIX:
                    pp__suffix_push(&suffixes, indent, mode, ((pp__unary *) node)->doc);
                    break;
                case PP__BREAK_PARENT:
                    if (suffixes.count > 0)
                        pp__flush_suffixes(&stack, &suffixes, indent, mode);
                    break;
                default:
                    break;
            }
        } else switch (pp__ptag) {
            case PP__TAG_ITEXT: {
                uint32_t len = (uint32_t) ((pp__val >> 3) & 7);
#if PP__LITTLE_ENDIAN && (defined(__LP64__) || defined(_WIN64))
                {
                    /* 8-byte store trick: write all 7 possible bytes in one
                     * constant-size store (compiler inlines to a single mov). Extra
                     * bytes past len sit in unused buffer capacity and are
                     * overwritten by later writes or the NUL terminator. */
                    uintptr_t shifted;
                    if (PP__UNLIKELY(buf->len + 8 > buf->cap))
                        pp__buf_grow(buf, 8);
                    shifted = pp__val >> 8;
                    memcpy(buf->data + buf->len, &shifted, 8);
                }
#else
                {
                    uint32_t tidx;
                    if (PP__UNLIKELY(buf->len + len > buf->cap))
                        pp__buf_grow(buf, len);
                    for (tidx = 0; tidx < len; tidx++)
                        buf->data[buf->len + tidx] = (char) (pp__val >> (8 + tidx * 8));
                }
#endif
                buf->len += len;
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
            case PP__TAG_IGROUP: {
                uint32_t fw = (uint32_t) ((pp__val >> 3) & PP__IGROUP_FW_MAX);
                mode = (col + fw <= width) ? PP__MODE_FLAT : PP__MODE_BREAK;
                node = (pp_doc *) (pp__val >> 16);
                goto dispatch;
            }
            case PP__TAG_ISUFFIX:
                pp__suffix_push(&suffixes, indent, mode, (pp_doc *) (pp__val >> 16));
                break;
            default:
                break;
        }
    }

    /* Flush any remaining suffixes by pushing them onto the work stack and
     * continuing the loop — avoids recursive pp__layout calls. */
    if (PP__UNLIKELY(suffixes.count > 0)) {
        size_t idx;
        for (idx = suffixes.count; idx > 0; idx--) {
            pp__work *sw = &suffixes.items[idx - 1];
            pp__stack_push(&stack, sw->indent, sw->mode, sw->doc);
        }
        suffixes.count = 0;
        goto more;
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
    size_t needed;
    pp__buf_init(&buf);
    pp__layout(doc, width, &buf);
    pp__buf_finish(&buf);

    needed = buf.len;
    if (dst && bufsize > 0) {
        size_t copy = needed < bufsize ? needed : bufsize - 1;
        memcpy(dst, buf.data, copy);
        dst[copy] = '\0';
    }
    pp__buf_free(&buf);
    return needed;
}

#endif /* PP_IMPLEMENTATION */

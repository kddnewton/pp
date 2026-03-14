/*
 * pp/internal.h — internal definitions, not exposed to consumers.
 */

#ifndef PP_INTERNAL_H
#define PP_INTERNAL_H

#include "pp.h"
#include <stddef.h>
#include <stdint.h>

/*
 * PP_ALIGNOF(T) — portable _Alignof / alignof.
 *
 * C11 provides <stdalign.h>; older compilers supply __alignof__ (GCC/Clang)
 * or __alignof (MSVC).  The offsetof trick is a last-resort fallback.
 */
#if defined(__STDC_VERSION__) && __STDC_VERSION__ >= 201112L
#  include <stdalign.h>
#  define PP_ALIGNOF(T) alignof(T)
#elif defined(__GNUC__) || defined(__clang__)
#  define PP_ALIGNOF(T) __alignof__(T)
#elif defined(_MSC_VER)
#  define PP_ALIGNOF(T) __alignof(T)
#else
#  define PP_ALIGNOF(T) offsetof(struct { char c_; T t_; }, t_)
#endif

/*
 * Arena — a pool of geometrically-growing blocks.
 *
 * Each block uses a flexible array member for its data region.  New blocks
 * double in capacity until PP_BLOCK_MAX_SIZE is reached.
 */

#define PP_BLOCK_INIT_SIZE  4096
#define PP_BLOCK_MAX_SIZE   ((size_t)1 << 20)  /* 1 MiB cap */

typedef struct pp_block {
    struct pp_block *next;
    size_t           capacity;
    size_t           used;
    char             data[];   /* C99 flexible array member */
} pp_block;

struct pp_arena {
    pp_block *blocks;          /* singly-linked list of blocks           */
    pp_block *current;         /* block we are currently allocating from */
    size_t    next_capacity;   /* capacity for the next block to create  */
};

/* Allocate `size` bytes with the given `align`ment from the arena. */
void *pp_arena_alloc(pp_arena *arena, size_t size, size_t align);

/*
 * Document node tags (mirrors Wadler's algebraic data type).
 */
typedef enum {
    PP_NIL,
    PP_TEXT,
    PP_LINE,       /* when flattened → " " */
    PP_HARDLINE,   /* never flattened      */
    PP_SOFTLINE,   /* when flattened → ""  */
    PP_NEST,
    PP_DEDENT,
    PP_CONCAT,
    PP_GROUP,
    PP_ALT,
    PP_LINE_SUFFIX,
    PP_BREAK_PARENT,
    PP_RAW_NEWLINE,    /* internal only — deferred newline during suffix flush */
} pp_tag;

/*
 * Flat width: the number of columns this subtree would occupy if rendered
 * entirely in flat mode (all LINE → space, SOFTLINE → nothing).
 * PP_WIDTH_INF means the subtree contains a HARDLINE and cannot be flattened.
 * Computed once at construction; makes the GROUP fits-check O(1).
 */
#define PP_WIDTH_INF  UINT32_MAX

struct pp_doc {
    pp_tag tag;
    uint32_t flat_width;   /* cached width when rendered flat, or PP_WIDTH_INF */
    union {
        /* PP_TEXT */
        struct { const char *str; size_t len; } text;

        /* PP_NEST */
        struct { int indent; pp_doc *doc; } nest;

        /* PP_DEDENT */
        struct { pp_doc *doc; } dedent;

        /* PP_CONCAT */
        struct { pp_doc *left; pp_doc *right; } concat;

        /* PP_GROUP */
        struct { pp_doc *doc; } group;

        /* PP_ALT */
        struct { pp_doc *flat_doc; pp_doc *break_doc; } alt;

        /* PP_LINE_SUFFIX */
        struct { pp_doc *doc; } suffix;
    } data;
};

#endif /* PP_INTERNAL_H */

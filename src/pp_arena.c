/*
 * pp_arena.c — arena allocator implementation.
 */

#include "pp/internal.h"
#include <stdlib.h>
#include <string.h>

static pp_block *
block_new(size_t capacity) {
    pp_block *blk = (pp_block *)malloc(sizeof(pp_block) + capacity);
    if (!blk) return NULL;
    blk->next     = NULL;
    blk->capacity = capacity;
    blk->used     = 0;
    return blk;
}

static size_t
grow_capacity(size_t cur) {
    if (cur >= PP_BLOCK_MAX_SIZE / 2) return PP_BLOCK_MAX_SIZE;
    return cur * 2;
}

pp_arena *
pp_arena_create(void) {
    pp_arena *arena = (pp_arena *)malloc(sizeof(pp_arena));
    if (!arena) return NULL;
    arena->blocks        = block_new(PP_BLOCK_INIT_SIZE);
    arena->current       = arena->blocks;
    arena->next_capacity = grow_capacity(PP_BLOCK_INIT_SIZE);
    if (!arena->current) { free(arena); return NULL; }
    return arena;
}

void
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

void
pp_arena_reset(pp_arena *arena) {
    if (!arena) return;
    /* Keep all blocks but reset their usage. */
    for (pp_block *blk = arena->blocks; blk; blk = blk->next)
        blk->used = 0;
    arena->current       = arena->blocks;
    arena->next_capacity = grow_capacity(arena->blocks->capacity);
}

static size_t
align_up(size_t val, size_t align) {
    return (val + align - 1) & ~(align - 1);
}

void *
pp_arena_alloc(pp_arena *arena, size_t size, size_t align) {
    /* Align the current offset, then check if there's room. */
    size_t offset = align_up(arena->current->used, align);
    size_t needed = offset + size;

    /* Try current block. */
    if (needed <= arena->current->capacity) {
        void *ptr = arena->current->data + offset;
        arena->current->used = needed;
        return ptr;
    }

    /* Try next existing block (available after a reset). */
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

    /* Need a new block.  For oversized requests, allocate exactly what's
       needed and insert it after current so future small allocations still
       go to a normal-capacity block. */
    size_t cap = arena->next_capacity;
    if (size > cap) cap = size;

    pp_block *nb = block_new(cap);
    if (!nb) return NULL;
    nb->next              = arena->current->next;
    arena->current->next  = nb;
    arena->current        = nb;

    /* Only advance the geometric growth if we used a normal-sized block. */
    if (cap == arena->next_capacity)
        arena->next_capacity = grow_capacity(cap);

    nb->used = size;
    return nb->data;
}

char *
pp_arena_strdup(pp_arena *arena, const char *src, size_t len) {
    char *copy = (char *)pp_arena_alloc(arena, len + 1, PP_ALIGNOF(char));
    if (!copy) return NULL;
    memcpy(copy, src, len);
    copy[len] = '\0';
    return copy;
}

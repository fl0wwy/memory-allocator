/*
 * arena.c
 *
 * Implements a virtual memory-backed arena allocator using
 * sequential allocation and incremental page commitment.
 *
 * Arena metadata is stored at the beginning of the reserved
 * memory region, eliminating the need for a separate
 * metadata allocation.
 */

#include <string.h>
#include <stdint.h>
#include "platform.h"
#include "alignment.h"
#include "arena.h"

#define MIN(a, b) (((a) < (b)) ? (a) : (b))
#define ADD_OVERFLOWS(a, b) ((a) > SIZE_MAX - (b))

/* Initial allocation position, immediately after the metadata. */
#define ARENA_BASE_POS (sizeof(Arena))

/* Default alignment for fundamental C types. */
#define ARENA_ALIGN (_Alignof(max_align_t))

/*
 * Arena memory layout:
 *
 * [Metadata | Allocated | Committed free | Uncommitted]
 *
 * The following invariant must hold throughout its lifetime:
 *
 * ARENA_BASE_POS <= position <= commit_position <= reserve_size
 */
struct Arena {
    size_t reserve_size;        /* Total reserved capacity. */
    size_t commit_granularity;  /* Preferred commitment increment. */

    size_t position;            /* Current allocation position. */
    size_t commit_position;     /* End of committed memory. */
};

Arena *arena_create(size_t reserve_size, size_t commit_granularity) {
    size_t page_size = platform_get_page_size();

    /* Round both capacities to platform page boundaries. */
    if (align_up(&reserve_size, page_size) == false || align_up(&commit_granularity, page_size) == false) {
        return NULL;
    }

    /* Ensure the initial commitment can contain the metadata. */
    if (ARENA_BASE_POS > commit_granularity || commit_granularity > reserve_size) {
        return NULL;
    }

    Arena *arena = platform_memory_reserve(reserve_size);

    if (arena == NULL) { return NULL; }

    /* Commit the initial region before accessing its metadata. */
    if (!platform_memory_commit(arena, commit_granularity)) {
        platform_memory_release(arena, reserve_size);
        return NULL;
    }

    arena->reserve_size = reserve_size;
    arena->commit_granularity = commit_granularity;

    arena->position = ARENA_BASE_POS;
    arena->commit_position = commit_granularity;

    return arena;
}

void arena_destroy(Arena *arena) {
    if (arena == NULL) { return; }

    platform_memory_release(arena, arena->reserve_size);
}

void *arena_push(Arena *arena, size_t size, bool zero_initialize) {
    if (arena == NULL || size == 0) { return NULL; }

    size_t new_pos = arena->position;

    /* Determine the aligned starting position of the allocation. */
    if (align_up(&new_pos, ARENA_ALIGN) == false) {
        return NULL;
    }

    size_t aligned_pos = new_pos;

    /* Calculate the allocation's end without unsigned overflow. */
    if (ADD_OVERFLOWS(new_pos, size)) { return NULL; }

    new_pos += size;

    if (new_pos > arena->reserve_size) { return NULL; }

    /* Extend committed memory when the allocation requires it. */
    if (new_pos > arena->commit_position) {
        size_t new_commit_position = new_pos;

        if (ADD_OVERFLOWS(new_commit_position, arena->commit_granularity - 1)) {
            return NULL;
        }

        /*
         * Round upward to the commitment granularity.
         * Arithmetic rounding supports granularities that are
         * not necessarily powers of two.
         */
        new_commit_position += arena->commit_granularity - 1;
        new_commit_position -= new_commit_position % arena->commit_granularity;

        /*
         * The final commitment increment may be smaller than
         * the preferred granularity.
         */
        new_commit_position = MIN(new_commit_position, arena->reserve_size);

        void *current_commit = (unsigned char *)arena + arena->commit_position;

        size_t commit_amount =
            new_commit_position - arena->commit_position;

        if (!platform_memory_commit(current_commit, commit_amount)) {
            return NULL;
        }

        arena->commit_position = new_commit_position;
    }

    /* Update the allocation position only after successful commitment. */
    arena->position = new_pos;

    void *out = (unsigned char *)arena + aligned_pos;

    if (zero_initialize) {
        memset(out, 0, size);
    }

    return out;
}

void arena_pop(Arena *arena, size_t size) {
    if (arena == NULL) { return; }

    /* Prevent rollback into the arena metadata. */
    size = MIN(size, arena->position - ARENA_BASE_POS);
    arena->position -= size;
}

void arena_pop_to(Arena *arena, size_t pos) {
    if (arena == NULL) { return; }

    size_t size = pos < arena->position ? arena->position - pos : 0;

    arena_pop(arena, size);
}

void arena_clear(Arena *arena) {
    arena_pop_to(arena, ARENA_BASE_POS);
}

size_t arena_get_position(const Arena *arena) {
    return arena == NULL ? 0 : arena->position;
}
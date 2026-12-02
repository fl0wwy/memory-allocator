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
#include "virtual_memory.h"
#include "alignment.h"
#include "internal.h"
#include "arena.h"

/* Initial allocation position, immediately after the metadata. */
#define ARENA_BASE_POS (sizeof(Arena))


/*
 * Arena memory layout:
 *
 * [Metadata | Allocated | Committed free | Uncommitted]
 *
 * The following invariant must hold throughout its lifetime:
 *
 * ARENA_BASE_POS <= position <= vm.commit_position <= vm.reserve_size
 */
struct Arena {
    VirtualMemory vm;           /* Must be the first member. */
    size_t position;            /* Current allocation position. */
};

Arena *arena_create(size_t reserve_size, size_t commit_granularity) {
    Arena *arena = vm_create(reserve_size, commit_granularity, ARENA_BASE_POS);

    if (arena == NULL) { return NULL; }

    arena->position = ARENA_BASE_POS;

    return arena;
}

void arena_destroy(Arena *arena) {
    if (arena == NULL) { return; }

    vm_destroy(&arena->vm);
}

void *arena_push(Arena *arena, size_t size, bool zero_initialize) {
    if (arena == NULL || size == 0) { return NULL; }

    size_t new_pos = arena->position;

    /* Determine the aligned starting position of the allocation. */
    if (align_up(&new_pos, ALIGNMENT) == false) {
        return NULL;
    }

    size_t aligned_pos = new_pos;

    /* Calculate the allocation's end without unsigned overflow. */
    if (ADD_OVERFLOWS(new_pos, size)) { return NULL; }

    new_pos += size;

    if (!vm_ensure_committed(&arena->vm, new_pos)) { return NULL; }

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
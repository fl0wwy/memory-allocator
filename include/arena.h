#ifndef ARENA_H
#define ARENA_H

#include <stddef.h>
#include <stdbool.h>

/*
 * Virtual memory-backed arena allocator.
 *
 * Reserves a contiguous virtual address range and commits
 * additional memory as allocations require it.
 *
 * Allocations are performed sequentially and remain at stable
 * addresses throughout the arena's lifetime.
 *
 * Individual allocations cannot be independently freed.
 * Memory is reclaimed by rolling back the allocation position
 * or clearing the entire arena.
 *
 * Arena operations are not thread-safe.
 */

typedef struct Arena Arena;

/*
 * Creates an arena with the specified reservation capacity
 * and commitment granularity.
 *
 * Both sizes are rounded upward to the platform's page size.
 * The initial commitment must accommodate the arena metadata
 * and must not exceed the reservation capacity.
 *
 * The reservation capacity includes internal arena metadata
 * and any alignment padding.
 *
 * Returns a pointer to the initialized arena on success.
 * Returns NULL on invalid capacities, arithmetic overflow
 * or platform memory allocation failure.
 */
Arena *arena_create(size_t reserve_size, size_t commit_granularity);

/*
 * Releases the arena's entire virtual memory reservation,
 * including its internal metadata.
 *
 * All pointers previously obtained from the arena become
 * invalid after destruction.
 *
 * Passing NULL has no effect.
 */
void arena_destroy(Arena *arena);

/*
 * Allocates size bytes from the arena.
 *
 * The returned memory satisfies the alignment requirements
 * of max_align_t.
 *
 * Additional memory is committed automatically when the
 * current commitment cannot accommodate the allocation.
 *
 * If zero_initialize is true, all allocated bytes are
 * initialized to zero. Otherwise, their contents are
 * unspecified.
 *
 * Returns NULL if arena is NULL, size is zero, the request
 * exceeds the reservation capacity, arithmetic overflows
 * or additional memory cannot be committed.
 *
 * Failed allocations leave the arena's logical state unchanged.
 */
void *arena_push(Arena *arena, size_t size, bool zero_initialize);

/*
 * Returns the current allocation position as a byte offset
 * from the beginning of the arena's reservation.
 *
 * The returned position can be saved and subsequently
 * supplied to arena_pop_to() to reclaim temporary allocations.
 *
 * Returns zero if arena is NULL.
 */
size_t arena_get_position(const Arena *arena);

/*
 * Moves the allocation position backward by size bytes.
 *
 * The position is clamped to the end of the arena metadata
 * to prevent internal state from being overwritten.
 *
 * This operation does not account for alignment padding
 * associated with individual allocations.
 *
 * Previously committed memory remains committed.
 * Passing NULL has no effect.
 */
void arena_pop(Arena *arena, size_t size);

/*
 * Restores an earlier allocation position.
 *
 * Positions below the arena's metadata boundary are clamped
 * to that boundary. Positions greater than or equal to the
 * current position have no effect.
 *
 * Previously committed memory remains committed.
 * Passing NULL has no effect.
 */
void arena_pop_to(Arena *arena, size_t pos);

/*
 * Resets the arena to its initial allocation position,
 * making all previously allocated space available for reuse.
 *
 * Existing allocations must no longer be used after clearing.
 * Memory contents are not erased and committed pages are
 * retained for subsequent allocations.
 *
 * Passing NULL has no effect.
 */
void arena_clear(Arena *arena);

#endif
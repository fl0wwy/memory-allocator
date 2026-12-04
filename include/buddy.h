#ifndef BUDDY_H
#define BUDDY_H

#include <stddef.h>

/*
 * Binary buddy allocator.
 *
 * Supports variable-sized allocations and arbitrary deallocation
 * order using power-of-two blocks and segregated free lists.
 *
 * Larger blocks are recursively subdivided to satisfy allocation
 * requests. Matching free buddies are coalesced immediately during
 * deallocation to reconstruct larger blocks.
 *
 * All allocations are aligned to _Alignof(max_align_t).
 * Memory is committed incrementally and retained until destruction.
 *
 * The managed region is rounded down to the largest power of two
 * that fits within the reservation after allocator metadata.
 * Consequently, some reserved memory may remain unused.
 *
 * Allocated payload memory is not initialized.
 *
 * This allocator is not thread-safe. Concurrent access requires
 * external synchronization.
 */

typedef struct Buddy Buddy;

/*
 * Creates a buddy allocator with the specified reservation size
 * and memory commitment granularity, expressed in bytes.
 *
 * The managed region is initialized as a single free block.
 * Reservation and commitment sizes are adjusted to satisfy
 * platform memory requirements.
 *
 * Returns a pointer to the allocator on success.
 * Returns NULL if the supplied configuration is invalid,
 * insufficient memory is available, or initialization fails.
 */
Buddy *buddy_create(size_t reserve_size, size_t commit_granularity);

/*
 * Allocates at least size bytes of aligned, uninitialized memory.
 *
 * The allocation's total footprint, including internal metadata,
 * is rounded upward to a supported power-of-two block size.
 *
 * Returns a pointer to the allocated payload on success.
 * Returns NULL if buddy is NULL, size is zero, the requested
 * footprint overflows, or the allocation cannot be satisfied.
 *
 * Allocation failure leaves existing allocations unchanged.
 */
void *buddy_alloc(Buddy *buddy, size_t size);

/*
 * Releases a previously allocated block.
 *
 * Matching free buddies are coalesced whenever possible,
 * allowing larger blocks to become available for future requests.
 *
 * NULL arguments are ignored. Pointers outside the managed
 * region, outside committed memory or violating the allocator's
 * alignment requirements are also ignored.
 *
 * The pointer must refer to a valid live allocation returned
 * by buddy_alloc() for this allocator.
 *
 * Double frees, stale pointers and interior pointers are invalid
 * and may corrupt allocator state.
 */
void buddy_free(Buddy *buddy, void *ptr);

/*
 * Invalidates all existing allocations and resets the managed
 * region to a single maximum-order free block.
 *
 * Reserved and committed memory are retained for reuse.
 *
 * Does nothing if buddy is NULL.
 */
void buddy_clear(Buddy *buddy);

/*
 * Releases all memory associated with the allocator, including
 * its metadata and virtual memory reservation.
 *
 * The allocator and all previously returned pointers become
 * invalid after this operation.
 *
 * Does nothing if buddy is NULL.
 */
void buddy_destroy(Buddy *buddy);

#endif
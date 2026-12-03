#ifndef FREELIST_H
#define FREELIST_H

#include <stddef.h>

/*
 * Variable-size memory allocator backed by reserved virtual memory.
 *
 * Uses an address-ordered free list with first-fit allocation,
 * block splitting, immediate coalescing and wilderness reclamation.
 *
 * Allocations are aligned to _Alignof(max_align_t).
 * Memory is committed incrementally as required.
 *
 * The allocator is not thread-safe.
 */
typedef struct Freelist Freelist;

/*
 * Creates a free-list allocator with the specified reservation size
 * and commitment granularity, both expressed in bytes.
 *
 * Reservation and commitment sizes are rounded to page boundaries.
 *
 * Returns NULL if the parameters are invalid or the underlying
 * virtual memory operations fail.
 */
Freelist *freelist_create(size_t reserve_size, size_t commit_granularity);

/*
 * Allocates a block containing at least size bytes.
 *
 * Searches the free list using first-fit allocation before
 * extending the allocation position into unused reserved memory.
 *
 * Free blocks are split when the remaining space is sufficient
 * to represent another usable block.
 *
 * Returned memory is aligned but not initialized.
 *
 * Returns NULL if the allocator is NULL, size is zero,
 * insufficient memory is available or commitment fails.
 */
void *freelist_alloc(Freelist *freelist, size_t size);

/*
 * Releases a previously allocated block for reuse.
 *
 * Adjacent free blocks are coalesced immediately. Free blocks
 * bordering the unused reservation are reclaimed by moving
 * the allocation position backwards.
 *
 * NULL arguments and pointers failing basic range or alignment
 * validation are ignored.
 *
 * The pointer must refer to an active allocation belonging to
 * this allocator. Double frees, stale pointers and interior
 * pointers are invalid and may corrupt allocator state.
 */
void freelist_free(Freelist *freelist, void *ptr);

/*
 * Releases the entire virtual memory reservation, invalidating
 * the allocator and all outstanding allocations.
 *
 * A NULL allocator is ignored.
 */
void freelist_destroy(Freelist *freelist);

/*
 * Invalidates all outstanding allocations and resets the allocator
 * to its initial empty state.
 *
 * Previously committed memory remains committed for future reuse.
 * This operation does not traverse the free list.
 *
 * A NULL allocator is ignored.
 */
void freelist_clear(Freelist *freelist);

#endif
/*
 * pool.h
 *
 * Public interface for the fixed-size pool allocator.
 *
 * Provides constant-time block allocation, deallocation and clearing,
 * excluding the cost of operating system memory operations.
 *
 * Blocks are introduced lazily, and freed blocks are reused through
 * an intrusive free list without permanent per-block metadata.
 *
 * The allocator is not thread-safe. Concurrent access to the same
 * pool requires external synchronization.
 */

#ifndef POOL_H
#define POOL_H

#include <stddef.h>

// Opaque pool allocator type.
typedef struct Pool Pool;

/*
 * Creates a pool allocator with the specified reservation size,
 * commitment granularity and fixed block size, in bytes.
 *
 * The block size is rounded up internally to satisfy alignment
 * and free-list storage requirements.
 *
 * Returns NULL on failure.
 */
Pool *pool_create(size_t reserve_size, size_t commit_granularity, size_t block_size);

/*
 * Allocates a single block from the pool.
 *
 * Returns an aligned pointer to uninitialized memory, or NULL
 * if the allocation fails.
 */
void *pool_alloc(Pool *pool);

/*
 * Returns a previously allocated block to the pool for reuse.
 *
 * NULL arguments, out-of-range addresses and addresses that do not
 * correspond to block boundaries are ignored.
 *
 * The caller must ensure that the pointer refers to a currently
 * allocated block belonging to the supplied pool.
 *
 * Double freeing a block or freeing an invalidated allocation
 * results in undefined behavior.
 */
void pool_free(Pool *pool, void *ptr);

/*
 * Destroys the pool and releases its entire memory reservation.
 *
 * All outstanding allocations and the pool itself are invalidated.
 * Passing NULL has no effect.
 */
void pool_destroy(Pool *pool);

/*
 * Invalidates all outstanding allocations and resets the pool
 * to its initial allocation state.
 *
 * Previously committed memory is retained and is not zeroed.
 * Passing NULL has no effect.
 */
void pool_clear(Pool *pool);

#endif
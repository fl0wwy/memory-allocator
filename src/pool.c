/*
 * pool.c
 *
 * Implements a fixed-size block allocator backed by virtual memory.
 *
 * Blocks are introduced lazily as allocations are requested.
 * Previously freed blocks are maintained in an intrusive free list,
 * with each free block storing the offset of the next free block.
 *
 * Memory is committed incrementally as needed. Allocated blocks
 * contain no additional per-block metadata.
 */

#include "virtual_memory.h"
#include "internal.h"
#include "alignment.h"
#include "pool.h"

// Minimum offset of the usable memory region before alignment.
#define POOL_BASE_POS sizeof(Pool)

/*
 * Internal pool allocator state.
 *
 * The virtual memory descriptor must be the first member of the
 * structure, as it resides at the beginning of the reservation.
 */
struct Pool {
    VirtualMemory vm;
    
    size_t block_size;      // Aligned size of each block.
    size_t base_position;   // Offset of the first block.
    size_t position;        // End of the introduced block region.
    size_t head;            // Offset of the first free block, or zero.
};

/*
 * Creates a pool allocator with the specified reservation size,
 * commitment granularity and fixed block size.
 *
 * The block size is increased if necessary to accommodate a free-list
 * offset and is aligned to the default allocation alignment.
 *
 * The initial block position is aligned independently to account
 * for any padding required after the allocator metadata.
 *
 * Returns NULL if the configuration is invalid, alignment fails,
 * virtual memory creation fails or the reservation cannot accommodate
 * at least one block.
 */
Pool *pool_create(size_t reserve_size, size_t commit_granularity, size_t block_size) {
    if (block_size == 0) { return NULL; }

    // Every free block must be large enough to store a size_t offset.
    block_size = MAX(block_size, sizeof(size_t));
    
    size_t base_position = POOL_BASE_POS;

    if (align_up(&block_size, ALIGNMENT) == false || align_up(&base_position, ALIGNMENT) == false) { 
        return NULL; 
    }
    
    Pool *pool = vm_create(reserve_size, commit_granularity, base_position);

    if (pool == NULL) { return NULL; }

    // Ensure that the usable reservation can accommodate at least one block.
    if (block_size > pool->vm.reserve_size - base_position) {
        vm_destroy(&pool->vm);
        return NULL;
    }

    // Initially, no blocks have been introduced or freed.
    pool->head = 0;
    
    pool->position = base_position;
    pool->base_position = base_position;
    
    pool->block_size = block_size;

    return pool;
}

/*
 * Allocates a single block from the pool.
 *
 * Previously freed blocks are reused before introducing new blocks.
 * If the free list is empty, a new block is introduced at the current
 * position and additional memory is committed if necessary.
 *
 * Returns NULL if the pool is invalid, arithmetic overflow occurs
 * or the required memory cannot be committed.
 *
 * The returned memory is aligned but is not initialized.
 */
void *pool_alloc(Pool *pool) {
    if (pool == NULL) { return NULL; }

    size_t alloc_offset = pool->head == 0 ? pool->position : pool->head;

    if (pool->head == 0) {
        // Introduce a new block at the current position.
        if (ADD_OVERFLOWS(alloc_offset, pool->block_size)) { return NULL; }

        size_t new_pos = alloc_offset + pool->block_size;

        if (!vm_ensure_committed(&pool->vm, new_pos)) { return NULL; }
        
        pool->position = new_pos;
    }
    else {
        // Remove the first block from the free list.
        pool->head = *(size_t *)((unsigned char *)pool + alloc_offset);
    }

    return (unsigned char *)pool + alloc_offset;
}

/*
 * Returns a previously allocated block to the pool.
 *
 * Validates that the supplied pointer lies within the introduced
 * block region and corresponds to the beginning of a block.
 *
 * The block is inserted at the beginning of the free list by storing
 * the previous head offset within the block itself.
 *
 * Freed memory remains committed and is available for subsequent
 * allocations.
 *
 * Double-free detection is intentionally unsupported. The caller
 * must ensure that the pointer refers to a currently allocated block
 * belonging to this pool.
 */
void pool_free(Pool *pool, void *ptr) {
    if (pool == NULL || ptr == NULL) { return; }

    uintptr_t address = (uintptr_t)ptr;
    uintptr_t base = (uintptr_t)pool;

    // Reject addresses outside the introduced block region.
    if (address < base + pool->base_position || address >= base + pool->position) { return; }

    size_t offset = address - base;

    // Reject addresses that do not correspond to block boundaries.
    if ((offset - pool->base_position) % pool->block_size != 0) { return; }

    // Insert the block at the beginning of the free list.
    *(size_t *)ptr = pool->head;
    pool->head = offset;
}

/*
 * Destroys the pool and releases its entire virtual memory reservation,
 * including the allocator metadata.
 *
 * All outstanding allocations and the pool itself become invalid.
 */
void pool_destroy(Pool *pool) {
    if (pool == NULL) { return; }

    vm_destroy(&pool->vm);
}

/*
 * Resets the pool to its initial allocation state.
 *
 * Discards the free list and resets the allocation position without
 * releasing, decommitting or clearing the underlying memory.
 *
 * All outstanding allocations are invalidated, and the previously
 * committed memory remains available for subsequent allocations.
 */
void pool_clear(Pool *pool) {
    if (pool == NULL) { return; }

    pool->position = pool->base_position;
    pool->head = 0;
}
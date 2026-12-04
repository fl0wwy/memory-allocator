/*
 * buddy.c
 *
 * Implements a binary buddy allocator using segregated free lists,
 * power-of-two block sizes, iterative splitting and immediate
 * coalescing of matching free buddies.
 *
 * Memory is reserved through the shared virtual memory abstraction
 * and committed incrementally as allocations and block metadata
 * require additional accessible memory.
 */

#include <string.h>
#include <limits.h>
#include "alignment.h"
#include "internal.h"
#include "buddy.h"
#include "virtual_memory.h"

/* Size of the allocator's internal metadata. */
#define BUDDY_BASE_POS sizeof(Buddy)

/* Aligned size of a block header. */
#define HEADER_SIZE ((sizeof(BlockHeader) + ALIGNMENT - 1) & ~(ALIGNMENT - 1))

/* Smallest supported block, including its header and payload. */
#define MIN_BLOCK_SIZE (next_power_of_two(HEADER_SIZE + ALIGNMENT))

/* Maximum number of representable power-of-two block orders. */
#define MAX_ORDERS (sizeof(size_t) * CHAR_BIT)

/*
 * Metadata stored at the beginning of each block.
 *
 * size represents the total block footprint, including the header
 * and payload. It is always a power of two.
 *
 * next links blocks belonging to the same free list and is NULL
 * while the block is allocated.
 */
typedef struct BlockHeader {
    size_t size;
    struct BlockHeader *next;
} BlockHeader;

/*
 * Internal buddy allocator state.
 *
 * vm must remain the first member so that the allocator can be
 * managed directly through the shared virtual memory abstraction.
 *
 * base_position identifies the beginning of the managed region,
 * relative to the reservation base.
 *
 * region_size is the power-of-two capacity of the managed region.
 * Reserved memory beyond this region is not used for allocations.
 *
 * max_order identifies the largest supported block order.
 *
 * heads contains one singly linked free list per block order.
 * A block belonging to order n has a total footprint of
 * MIN_BLOCK_SIZE * 2^n bytes.
 */
struct Buddy {
    VirtualMemory vm;

    size_t base_position;
    size_t region_size;
    size_t max_order;

    BlockHeader *heads[MAX_ORDERS];
};

/*
 * Creates a buddy allocator backed by a virtual memory reservation.
 *
 * Aligns the allocator metadata and determines the largest
 * power-of-two region that fits within the remaining reservation.
 *
 * Initializes the managed region as a single free block belonging
 * to the highest supported order.
 *
 * Only the memory required for allocator metadata and the initial
 * block header must be committed during initialization.
 *
 * Returns NULL if initialization fails or the reservation cannot
 * accommodate at least one minimum-sized block.
 */
Buddy *buddy_create(size_t reserve_size, size_t commit_granularity) {
    size_t base_position = BUDDY_BASE_POS;

    // Align the beginning of the allocation region.
    if (!align_up(&base_position, ALIGNMENT)) { return NULL; }
    
    Buddy *buddy = vm_create(reserve_size, commit_granularity, base_position);

    if (buddy == NULL) { return NULL; }

    // Ensure that the reservation can accommodate at least one block.
    if (MIN_BLOCK_SIZE > buddy->vm.reserve_size - base_position) {
        vm_destroy(&buddy->vm);
        return NULL;
    }

    // Determine the managed capacity and its corresponding maximum order.
    buddy->region_size = prev_power_of_two(buddy->vm.reserve_size - base_position);
    buddy->max_order = LOG2_POW2(buddy->region_size / MIN_BLOCK_SIZE);

    buddy->base_position = base_position;
    
    memset(buddy->heads, 0, sizeof(buddy->heads));

    // Commit enough memory to initialize the first block header.
    if (!vm_ensure_committed(&buddy->vm, base_position + HEADER_SIZE)) { 
        vm_destroy(&buddy->vm);
        return NULL;
    }

    // Represent the entire managed region as a single free block.
    BlockHeader *block = (BlockHeader *)((unsigned char *)buddy + buddy->base_position);
    block->size = buddy->region_size;
    block->next = NULL;
    
    buddy->heads[buddy->max_order] = block;
    
    return buddy;
}

/*
 * Allocates a block capable of accommodating the requested payload.
 *
 * Rounds the combined header and payload footprint upward to a
 * supported power-of-two block size.
 *
 * Searches progressively larger block orders until a suitable
 * free block is found. If necessary, repeatedly divides that block
 * into two equally sized halves, returning unused halves to their
 * corresponding free lists.
 *
 * Required memory is committed before modifying any free lists,
 * preserving allocator state if commitment fails.
 *
 * Returns an aligned pointer to uninitialized payload memory,
 * or NULL if the request cannot be satisfied.
 */
void *buddy_alloc(Buddy *buddy, size_t size) {
    if (buddy == NULL || size == 0) { return NULL; }

    if (ADD_OVERFLOWS(size, HEADER_SIZE)) { return NULL; }
    
    // Round the complete allocation footprint to a power of two.
    size_t footprint = next_power_of_two(size + HEADER_SIZE);

    if (footprint == 0) { return NULL; }

    footprint = MAX(footprint, MIN_BLOCK_SIZE);

    if (footprint > buddy->region_size) { return NULL; }

    size_t order = LOG2_POW2(footprint / MIN_BLOCK_SIZE);
    size_t curr_order = order;

    // Find the smallest available order capable of satisfying the request.
    while (curr_order <= buddy->max_order && buddy->heads[curr_order] == NULL) {
        curr_order++;
    }

    if (curr_order > buddy->max_order) { return NULL; }

    BlockHeader *working_block = buddy->heads[curr_order];

    size_t block_offset = (unsigned char *)working_block - (unsigned char *)buddy;

    /*
     * Commit the complete allocation when no splitting is required.
     *
     * Otherwise, commit through the second-half header produced by
     * the first split. Subsequent splits produce headers at lower
     * addresses, and the requested payload also fits within this
     * committed prefix.
     */
    if (curr_order == order && !vm_ensure_committed(&buddy->vm, block_offset + footprint)) {
        return NULL;
    }
    else if (curr_order != order && !vm_ensure_committed(&buddy->vm, block_offset + working_block->size / 2 + HEADER_SIZE)) {
        return NULL;
    }

    // Remove the selected block before modifying its size.
    buddy->heads[curr_order] = buddy->heads[curr_order]->next;

    /*
     * Repeatedly split the working block until it reaches the
     * requested order.
     *
     * The first half remains the working block, while the second
     * half is inserted into the free list of the resulting order.
     */
    while (curr_order > order) {
        working_block->size /= 2;

        BlockHeader *second_half = (BlockHeader *)((unsigned char *)working_block + working_block->size);
        second_half->size = working_block->size;
        
        curr_order--;
        
        second_half->next = buddy->heads[curr_order];
        buddy->heads[curr_order] = second_half;
    }

    working_block->next = NULL;
    return (unsigned char *)working_block + HEADER_SIZE;
}

/*
 * Releases a previously allocated block.
 *
 * Determines the matching buddy by applying XOR to the block's
 * region-relative offset and total block size.
 *
 * If the matching buddy exists in the same order's free list,
 * removes it and combines both blocks into their common parent.
 * Coalescing continues until no matching free buddy exists or
 * the maximum supported order is reached.
 *
 * The resulting block is inserted into its corresponding free
 * list only after coalescing is complete.
 *
 * Basic range, alignment and commitment checks are performed.
 * The caller must supply a valid live allocation belonging to
 * this allocator. Double frees, stale pointers and interior
 * pointers may corrupt allocator state.
 */
void buddy_free(Buddy *buddy, void *ptr) {
    if (buddy == NULL || ptr == NULL) { return; }

    uintptr_t address = (uintptr_t)ptr;
    uintptr_t base = (uintptr_t)buddy;

    // Reject pointers outside the managed memory region.
    if (address < base + buddy->base_position + HEADER_SIZE || address >= base + buddy->base_position + buddy->region_size) { return; }

    if (!is_aligned(address, ALIGNMENT)) { return; }

    // Prevent header access through pointers outside committed memory.
    if (address >= base + buddy->vm.commit_position) { return; }

    BlockHeader *block = (BlockHeader *)((unsigned char *)ptr - HEADER_SIZE);

    size_t current_order = LOG2_POW2(block->size / MIN_BLOCK_SIZE);
    unsigned char *region = (unsigned char *)buddy + buddy->base_position;

    // Continue coalescing while a larger parent block can exist.
    while (current_order < buddy->max_order) {
        size_t block_offset = (unsigned char *)block - region;

        // Toggle the bit distinguishing the two halves of the parent block.
        size_t buddy_offset = block_offset ^ block->size;

        BlockHeader *buddy_block = (BlockHeader *)(region + buddy_offset);

        BlockHeader *current = buddy->heads[current_order];
        BlockHeader *prev = NULL;

        // Search the current order for the matching free buddy.
        while (current != NULL && current != buddy_block) {
            prev = current;
            current = current->next;
        }

        // The matching buddy is not available for coalescing.
        if (current == NULL) {
            break;
        }
        
        // Remove the matching buddy from its free list.
        if (prev != NULL) {
            prev->next = current->next;
        }
        else {
            buddy->heads[current_order] = current->next;
        }

        // The merged block must begin at the lower of the two addresses.
        if ((uintptr_t)buddy_block < (uintptr_t)block) {
            block = buddy_block;
        }     
        
        block->size *= 2;
        current_order++;
    }

    // Insert the final coalesced block into its corresponding free list.
    block->next = buddy->heads[current_order];
    buddy->heads[current_order] = block;
}

/*
 * Resets the allocator to its initial state.
 *
 * Discards all existing free-list entries and reconstructs the
 * entire managed region as a single maximum-order free block.
 *
 * Previously returned allocations become invalid.
 * Reserved and committed memory are retained for subsequent use.
 */
void buddy_clear(Buddy *buddy) {
    if (buddy == NULL) { return; }

    memset(buddy->heads, 0, sizeof(buddy->heads));

    // Reconstruct the original maximum-order block.
    BlockHeader *block = (BlockHeader *)((unsigned char *)buddy + buddy->base_position);
    block->size = buddy->region_size;
    block->next = NULL;
    
    buddy->heads[buddy->max_order] = block;
}

/*
 * Releases the allocator's entire virtual memory reservation.
 *
 * All previously returned allocations and the allocator itself
 * become invalid after destruction.
 */
void buddy_destroy(Buddy *buddy) {
    if (buddy == NULL) { return; }

    vm_destroy(&buddy->vm);
}
/*
 * freelist.c
 *
 * Implements a variable-size memory allocator using an
 * address-ordered singly linked free list.
 *
 * Memory is reserved through the virtual memory abstraction
 * and committed incrementally as allocation demands increase.
 *
 * Allocation uses first-fit searching and block splitting.
 * Deallocation performs immediate coalescing and reclaims
 * free blocks bordering the unused reservation.
 */

#include "alignment.h"
#include "virtual_memory.h"
#include "internal.h"
#include "freelist.h"

// Initial position occupied by allocator metadata.
#define FREELIST_BASE_POS sizeof(Freelist)

// Aligned block header footprint.
#define HEADER_SIZE ((sizeof(BlockHeader) + ALIGNMENT - 1) & ~(ALIGNMENT - 1))

// Smallest block capable of holding a header and aligned payload.
#define MIN_BLOCK_SIZE (HEADER_SIZE + ALIGNMENT)

/*
 * Metadata preceding each allocation.
 *
 * The size represents the entire block footprint, including
 * the aligned header, payload and alignment padding.
 *
 * The next pointer is used only while the block is free.
 */
typedef struct BlockHeader {
    size_t size;
    struct BlockHeader *next;
} BlockHeader;

/*
 * Internal allocator state.
 *
 * Virtual memory metadata must remain the first member.
 *
 * base_position marks the beginning of the allocation region.
 * position marks the boundary between introduced blocks and
 * unused reserved memory.
 *
 * head points to the first free block in address order.
 */
struct Freelist {
    VirtualMemory vm;

    size_t base_position;
    size_t position;
    BlockHeader *head;
};

Freelist *freelist_create(size_t reserve_size, size_t commit_granularity) {
    size_t base_position = FREELIST_BASE_POS;

    // Align the beginning of the allocation region.
    if (!align_up(&base_position, ALIGNMENT)) { return NULL; }

    Freelist *freelist = vm_create(reserve_size, commit_granularity, base_position);

    if (freelist == NULL) { return NULL; }

    // Ensure the reservation can accommodate at least one block.
    if (MIN_BLOCK_SIZE > freelist->vm.reserve_size - base_position) {
        vm_destroy(&freelist->vm);
        return NULL;
    }

    freelist->head = NULL;
    freelist->base_position = base_position;
    freelist->position = base_position;

    return freelist;
}

void *freelist_alloc(Freelist *freelist, size_t size) {
    if (freelist == NULL || size == 0) { return NULL; }

    // Align the payload and validate the total block footprint.
    if (!align_up(&size, ALIGNMENT) || ADD_OVERFLOWS(HEADER_SIZE, size)) { return NULL; }

    size_t required_size = HEADER_SIZE + size;

    BlockHeader *block;

    BlockHeader *current = freelist->head;
    BlockHeader *prev = NULL;

    // Find the first free block large enough for the allocation.
    while (current != NULL && current->size < required_size) {
        prev = current;
        current = current->next;
    }

    if (current == NULL) {
        // No suitable free block exists. Extend into unused memory.
        if (ADD_OVERFLOWS(freelist->position, required_size)) { return NULL; }

        size_t new_pos = freelist->position + required_size;

        if (!vm_ensure_committed(&freelist->vm, new_pos)) { return NULL; }

        block = (BlockHeader *)((unsigned char *)freelist + freelist->position);
        block->size = required_size;
        block->next = NULL;

        freelist->position = new_pos;
    }
    else {
        block = current;
        BlockHeader *replacement = current->next;

        /*
         * Split the free block only if the remainder can hold
         * another valid block. Otherwise, consume it entirely.
         */
        if (block->size - required_size >= MIN_BLOCK_SIZE) {
            BlockHeader *updated_block = (BlockHeader *)((unsigned char *)current + required_size);
            updated_block->next = current->next;
            updated_block->size = current->size - required_size;

            block->size = required_size;

            replacement = updated_block;
        }

        // Replace or unlink the selected free-list node.
        if (prev != NULL) {
            prev->next = replacement;
        }
        else {
            freelist->head = replacement;
        }
    }

    // Return the aligned payload following the block header.
    return (unsigned char *)block + HEADER_SIZE;
}

void freelist_free(Freelist *freelist, void *ptr) {
    if (freelist == NULL || ptr == NULL) { return; }

    uintptr_t address = (uintptr_t)ptr;
    uintptr_t base = (uintptr_t)freelist;

    // Reject pointers outside the introduced allocation region.
    if (address < base + freelist->base_position + HEADER_SIZE || address >= base + freelist->position) { return; }

    if (!is_aligned(address, ALIGNMENT)) { return; }

    // Recover the metadata preceding the allocation.
    BlockHeader *block = (BlockHeader *)((unsigned char *)ptr - HEADER_SIZE);

    BlockHeader *current = freelist->head;
    BlockHeader *prev = NULL;
    BlockHeader *prev_prev = NULL;

    /*
     * Locate the insertion position in address order.
     *
     * Track the predecessor's predecessor so wilderness
     * reclamation can unlink an adjacent predecessor without
     * performing another traversal.
     */
    while (current != NULL && (uintptr_t)current < (uintptr_t)block) {
        prev_prev = prev;
        prev = current;
        current = current->next;
    }

    block->next = current;

    // Coalesce with the successor if physically adjacent.
    if (current != NULL && (uintptr_t)block + block->size == (uintptr_t)current) {
        block->next = current->next;
        block->size += current->size;
    }

    /*
     * Reclaim blocks bordering the unused reservation instead
     * of inserting them into the free list.
     *
     * Previously committed memory is retained for future use.
     */
    if ((uintptr_t)block + block->size == (uintptr_t)freelist + freelist->position) {
        freelist->position -= block->size;

        // Reclaim and unlink an adjacent free predecessor.
        if (prev != NULL && (uintptr_t)prev + prev->size == (uintptr_t)block) {
            freelist->position -= prev->size;

            if (prev_prev != NULL) {
                prev_prev->next = NULL;
            }
            else {
                freelist->head = NULL;
            }
        }

        return;
    }

    // Insert the block while preserving address ordering.
    if (prev != NULL) {
        prev->next = block;

        // Coalesce with the predecessor if physically adjacent.
        if ((uintptr_t)prev + prev->size == (uintptr_t)block) {
            prev->next = block->next;
            prev->size += block->size;
        }
    }
    else {
        freelist->head = block;
    }
}

void freelist_destroy(Freelist *freelist) {
    if (freelist == NULL) { return; }

    vm_destroy(&freelist->vm);
}

void freelist_clear(Freelist *freelist) {
    if (freelist == NULL) { return; }

    // Discard all allocations without releasing committed memory.
    freelist->position = freelist->base_position;
    freelist->head = NULL;
}
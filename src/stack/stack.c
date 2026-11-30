/*
 * stack.c
 *
 * Implements a virtual memory-backed stack allocator
 * with incremental commitment and LIFO deallocation.
 *
 * Allocator metadata and allocation headers are stored
 * directly inside the reserved memory region, eliminating
 * the need for external metadata allocations.
 */

#include <stdint.h>
#include <stdbool.h>
#include "platform.h"
#include "alignment.h"
#include "stack.h"

#define STACK_BASE_POS (sizeof(Stack))
#define STACK_ALIGN (_Alignof(max_align_t))

#define ADD_OVERFLOWS(a, b) ((a) > SIZE_MAX - (b))
#define MIN(a, b) (((a) < (b)) ? (a) : (b))

/*
 * Per-allocation metadata.
 *
 * Stores the allocator's state immediately before an
 * allocation, allowing exact restoration during a pop,
 * including any alignment padding.
 */
typedef struct {
    size_t previous_position;
    size_t previous_top_position;
} Header;

/*
 * Stack memory layout:
 *
 * [Stack metadata]
 * [Padding][Header A][Payload A]
 * [Padding][Header B][Payload B]
 * [Committed free memory]
 * [Uncommitted memory]
 *
 * Invariants:
 *
 * STACK_BASE_POS <= position <= commit_position <= reserve_size
 *
 * top_position == 0 indicates an empty stack.
 * Otherwise, top_position identifies the latest allocation header.
 *
 * All positions are byte offsets from the reservation base.
 */
struct Stack {
    size_t reserve_size;        /* Total reserved capacity. */
    size_t commit_granularity;  /* Preferred commitment increment. */

    size_t position;            /* End of allocated memory. */
    size_t commit_position;     /* End of committed memory. */
    size_t top_position;        /* Latest allocation header offset. */
};

Stack *stack_create(size_t reserve_size, size_t commit_granularity) {
    size_t page_size = platform_get_page_size();

    /* Round both capacities to platform page boundaries. */
    if (align_up(&reserve_size, page_size) == false || align_up(&commit_granularity, page_size) == false) {
        return NULL;
    }

    /* Ensure the initial commitment can contain the metadata. */
    if (STACK_BASE_POS > commit_granularity || commit_granularity > reserve_size) {
        return NULL;
    }

    Stack *stack = platform_memory_reserve(reserve_size);

    if (stack == NULL) { return NULL; }

    /* Commit the initial region before accessing its metadata. */
    if (!platform_memory_commit(stack, commit_granularity)) {
        platform_memory_release(stack, reserve_size);
        return NULL;
    }

    stack->reserve_size = reserve_size;
    stack->commit_granularity = commit_granularity;

    stack->position = STACK_BASE_POS;
    stack->top_position = 0;
    stack->commit_position = commit_granularity;

    return stack;
}

void *stack_push(Stack *stack, size_t size) {
    if (stack == NULL || size == 0) { return NULL; }

    /* Account for the allocation header before alignment. */
    if (ADD_OVERFLOWS(stack->position, sizeof(Header))) {
        return NULL;
    }

    size_t payload_pos = stack->position + sizeof(Header);

    /*
     * Align the payload rather than the header.
     * This places all alignment padding before the header.
     */
    if (align_up(&payload_pos, STACK_ALIGN) == false) {
        return NULL;
    }

    /* Place the header immediately before the aligned payload. */
    size_t header_pos = payload_pos - sizeof(Header);

    /* Calculate the allocation's end without unsigned overflow. */
    if (ADD_OVERFLOWS(payload_pos, size)) { return NULL; }

    size_t new_pos = payload_pos + size;

    if (new_pos > stack->reserve_size) { return NULL; }

    /* Extend committed memory when the allocation requires it. */
    if (new_pos > stack->commit_position) {
        size_t new_commit_position = new_pos;

        if (ADD_OVERFLOWS(new_commit_position, stack->commit_granularity - 1)) {
            return NULL;
        }

        /*
         * Round upward to the commitment granularity.
         * Arithmetic rounding supports granularities that are
         * not necessarily powers of two.
         */
        new_commit_position += stack->commit_granularity - 1;
        new_commit_position -= new_commit_position % stack->commit_granularity;

        /*
         * The final commitment increment may be smaller than
         * the preferred granularity.
         */
        new_commit_position = MIN(new_commit_position, stack->reserve_size);

        void *current_commit = (unsigned char *)stack + stack->commit_position;

        size_t commit_amount = new_commit_position - stack->commit_position;

        if (!platform_memory_commit(current_commit, commit_amount)) {
            return NULL;
        }

        stack->commit_position = new_commit_position;
    }

    /* Preserve the previous state inside the allocation header. */
    Header *header = (Header *)((unsigned char *)stack + header_pos);

    header->previous_position = stack->position;
    header->previous_top_position = stack->top_position;

    /* Update the allocator state after successful allocation. */
    stack->position = new_pos;
    stack->top_position = header_pos;

    return (unsigned char *)stack + payload_pos;
}

void stack_pop(Stack *stack) {
    if (stack == NULL || stack->top_position == 0) { return; }

    /* Retrieve the most recent allocation header. */
    Header *header = (Header *)((unsigned char *)stack + stack->top_position);

    /*
     * Restore the exact previous allocation state.
     * Committed memory is retained for subsequent allocations.
     */
    stack->top_position = header->previous_top_position;
    stack->position = header->previous_position;
}

void stack_destroy(Stack *stack) {
    if (stack == NULL) { return; }

    platform_memory_release(stack, stack->reserve_size);
}

void stack_clear(Stack *stack) {
    if (stack == NULL) { return; }

    /*
     * Discard all allocations without traversing their headers.
     * Previously committed memory remains available for reuse.
     */
    stack->position = STACK_BASE_POS;
    stack->top_position = 0;
}
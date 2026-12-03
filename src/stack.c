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

#include "virtual_memory.h"
#include "internal.h"
#include "alignment.h"
#include "stack.h"

#define STACK_BASE_POS (sizeof(Stack))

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
 * STACK_BASE_POS <= position <= vm.commit_position <= vm.reserve_size
 *
 * top_position == 0 indicates an empty stack.
 * Otherwise, top_position identifies the latest allocation header.
 *
 * All positions are byte offsets from the reservation base.
 */
struct Stack {
    VirtualMemory vm;           // Must be the first member.

    size_t position;            // End of allocated memory.
    size_t top_position;        // Latest allocation header offset.
};

Stack *stack_create(size_t reserve_size, size_t commit_granularity) {
    Stack *stack = vm_create(reserve_size, commit_granularity, STACK_BASE_POS);

    if (stack == NULL) { return NULL; }

    stack->position = STACK_BASE_POS;
    stack->top_position = 0;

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
    if (align_up(&payload_pos, ALIGNMENT) == false) {
        return NULL;
    }

    /* Place the header immediately before the aligned payload. */
    size_t header_pos = payload_pos - sizeof(Header);

    /* Calculate the allocation's end without unsigned overflow. */
    if (ADD_OVERFLOWS(payload_pos, size)) { return NULL; }

    size_t new_pos = payload_pos + size;

    if (!vm_ensure_committed(&stack->vm, new_pos)) { return NULL; }
    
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

    vm_destroy(&stack->vm);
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
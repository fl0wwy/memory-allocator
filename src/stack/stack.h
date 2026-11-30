#ifndef STACK_H
#define STACK_H

#include <stddef.h>

/*
 * Virtual memory-backed stack allocator.
 *
 * Allocates memory sequentially within a reserved virtual
 * address range, committing additional pages as required.
 *
 * Allocations are reclaimed in last-in, first-out (LIFO)
 * order. Each allocation contains internal metadata used
 * to restore the allocator's previous state.
 *
 * Allocations remain at stable addresses until reclaimed.
 *
 * Stack operations are not thread-safe.
 */

typedef struct Stack Stack;

/*
 * Creates a stack allocator with the specified reservation
 * capacity and commitment granularity.
 *
 * Both sizes are rounded upward to the platform's page size.
 * The initial commitment must accommodate the allocator
 * metadata and must not exceed the reservation capacity.
 *
 * The reservation capacity includes allocator metadata,
 * allocation headers and alignment padding.
 *
 * Returns NULL on invalid capacities, arithmetic overflow
 * or platform memory allocation failure.
 */
Stack *stack_create(size_t reserve_size, size_t commit_granularity);

/*
 * Allocates size bytes from the stack.
 *
 * The returned memory satisfies the alignment requirements
 * of max_align_t.
 *
 * Additional memory is committed automatically when needed.
 * The contents of the returned memory are unspecified.
 *
 * Returns NULL if stack is NULL, size is zero, the request
 * exceeds the reservation capacity, arithmetic overflows
 * or additional memory cannot be committed.
 *
 * Failed allocations leave the allocator's logical state
 * unchanged.
 */
void *stack_push(Stack *stack, size_t size);

/*
 * Reclaims the most recent allocation, including its
 * internal header and alignment padding.
 *
 * Restores the allocation state that existed before the
 * corresponding push operation.
 *
 * Previously committed memory remains committed.
 * The reclaimed allocation must no longer be accessed.
 *
 * Passing NULL or an empty stack has no effect.
 */
void stack_pop(Stack *stack);

/*
 * Releases the entire virtual memory reservation,
 * including allocator metadata and all allocations.
 *
 * All pointers previously obtained from the stack become
 * invalid after destruction.
 *
 * Passing NULL has no effect.
 */
void stack_destroy(Stack *stack);

/*
 * Resets the stack to its initial empty state in O(1) time.
 *
 * All previous allocations become invalid and their memory
 * becomes available for reuse.
 *
 * Memory contents are not erased and committed pages
 * are retained.
 *
 * Passing NULL has no effect.
 */
void stack_clear(Stack *stack);

#endif
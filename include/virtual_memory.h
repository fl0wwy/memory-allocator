#ifndef VIRTUAL_MEMORY_H
#define VIRTUAL_MEMORY_H

/*
 * virtual_memory.h
 *
 * Internal virtual memory management interface shared by
 * allocator implementations.
 *
 * Provides platform-independent reservation, incremental
 * commitment and release of virtual memory regions.
 */

#include <stddef.h>
#include <stdbool.h>

/*
 * Describes the virtual memory region backing an allocator.
 *
 * Must be embedded as the first member of the allocator's
 * structure, at the beginning of the reserved memory region.
 */
typedef struct VirtualMemory {
    size_t reserve_size;        // Total reserved capacity in bytes.
    size_t commit_granularity;  // Preferred commitment increment.
    size_t commit_position;     // End of the committed region.
} VirtualMemory;

/*
 * Reserves a virtual memory region, commits its initial portion
 * and initializes the embedded VirtualMemory metadata.
 *
 * Reservation size and commitment granularity are rounded up
 * to platform page boundaries.
 *
 * metadata_size specifies the size of the complete allocator
 * metadata, including the embedded VirtualMemory structure.
 *
 * Returns the base address of the reservation on success,
 * or NULL if validation, reservation or commitment fails.
 */
void *vm_create(size_t reserve_size, size_t commit_granularity, size_t metadata_size);

/*
 * Ensures that memory up to required_position is committed.
 *
 * Additional memory is committed in multiples of the configured
 * commitment granularity, bounded by the reservation capacity.
 *
 * Returns true if the required position is already committed
 * or additional commitment succeeds.
 *
 * Returns false if the request is invalid, exceeds capacity,
 * causes arithmetic overflow or commitment fails.
 */
bool vm_ensure_committed(VirtualMemory *vm, size_t required_position);

/*
 * Releases the entire virtual memory reservation, including
 * the embedded metadata.
 *
 * All pointers into the reservation become invalid.
 * Passing NULL has no effect.
 */
void vm_destroy(VirtualMemory *vm);

#endif // VIRTUAL_MEMORY_H
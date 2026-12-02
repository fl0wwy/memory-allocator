/*
 * virtual_memory.c
 *
 * Implements shared virtual memory management for allocators.
 *
 * Handles reservation initialization, page-aligned incremental
 * commitment and reservation release through the platform layer.
 *
 * Allocation strategies and allocation-specific metadata are
 * managed independently by individual allocators.
 */

#include "platform.h"
#include "alignment.h"
#include "internal.h"
#include "virtual_memory.h"

void *vm_create(size_t reserve_size, size_t commit_granularity, size_t metadata_size) {
    // Ensure the metadata can contain the VirtualMemory structure.
    if (sizeof(VirtualMemory) > metadata_size) { return NULL; }

    size_t page_size = platform_get_page_size();

    // Round both capacities to platform page boundaries.
    if (!align_up(&reserve_size, page_size) || !align_up(&commit_granularity, page_size)) {
        return NULL;
    }

    // Validate the relationship between metadata and capacities.
    if (metadata_size > commit_granularity || commit_granularity > reserve_size) {
        return NULL;
    }

    void *reservation = platform_memory_reserve(reserve_size);

    if (reservation == NULL) { return NULL; }

    // Commit the initial region containing the allocator metadata.
    if (!platform_memory_commit(reservation, commit_granularity)) {
        platform_memory_release(reservation, reserve_size);
        return NULL;
    }

    // Initialize the shared metadata at the reservation base.
    VirtualMemory *vm = reservation;

    vm->reserve_size = reserve_size;
    vm->commit_granularity = commit_granularity;
    vm->commit_position = commit_granularity;

    return vm;
}

bool vm_ensure_committed(VirtualMemory *vm, size_t required_position) {
    // Reject invalid requests and positions beyond capacity.
    if (vm == NULL || required_position > vm->reserve_size) { return false; }

    // No additional commitment is necessary.
    if (required_position <= vm->commit_position) { return true; }

    // Prevent overflow during commitment rounding.
    if (ADD_OVERFLOWS(required_position, vm->commit_granularity - 1)) {
        return false;
    }

    // Round up to a multiple of the commitment granularity.
    required_position += vm->commit_granularity - 1;
    required_position -= required_position % vm->commit_granularity;

    // Allow a smaller final commitment at the reservation boundary.
    required_position = MIN(required_position, vm->reserve_size);

    // Calculate the address and size of the uncommitted region.
    void *current_commit = (unsigned char *)vm + vm->commit_position;
    size_t commit_amount = required_position - vm->commit_position;

    if (!platform_memory_commit(current_commit, commit_amount)) {
        return false;
    }

    // Update the committed boundary only after successful commitment.
    vm->commit_position = required_position;

    return true;
}

void vm_destroy(VirtualMemory *vm) {
    if (vm == NULL) { return; }

    platform_memory_release(vm, vm->reserve_size);
}
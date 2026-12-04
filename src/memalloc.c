/*
 * memalloc.c
 *
 * Implements shared functionality exposed through the library's
 * public interface.
 *
 * Provides allocator-independent access to virtual memory statistics
 * without introducing additional metadata or allocation overhead.
 */

#include "memalloc.h"
#include "virtual_memory.h"

/*
 * Retrieves the virtual memory statistics of an allocator.
 *
 * Every supported allocator embeds VirtualMemory as its first
 * structure member, allowing the allocator pointer to be
 * interpreted directly as a pointer to its virtual memory state.
 *
 * Returns zero-initialized statistics if allocator is NULL.
 *
 * The supplied pointer must refer to a valid, live allocator
 * instance created by this library.
 */
MemoryStats memalloc_get_stats(const void *allocator) {
    if (allocator == NULL) { return (MemoryStats){0}; }

    const VirtualMemory *vm = allocator;

    MemoryStats mem_stats;

    mem_stats.commit_granularity = vm->commit_granularity;
    mem_stats.reserved = vm->reserve_size;
    mem_stats.committed = vm->commit_position;

    return mem_stats;
}
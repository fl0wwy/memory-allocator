#ifndef MEMALLOC_H
#define MEMALLOC_H

/*
 * memalloc.h
 *
 * Main public interface for the memory allocation library.
 *
 * Provides access to all supported allocators, binary memory
 * size conversion macros and shared virtual memory statistics.
 *
 * Individual allocator headers may also be included independently.
 */

#include <stddef.h>

#include "arena.h"
#include "stack.h"
#include "pool.h"
#include "freelist.h"
#include "buddy.h"

/*
 * Binary memory size conversion macros.
 *
 * Convert kibibytes, mebibytes and gibibytes to bytes.
 * Arguments must be non-negative integer values whose converted
 * byte counts are representable by size_t.
 *
 * These macros do not perform overflow validation.
 */
#define KiB(n) ((size_t)(n) * 1024)
#define MiB(n) (KiB(n) * 1024)
#define GiB(n) (MiB(n) * 1024)

/*
 * Virtual memory statistics shared by all supported allocators.
 *
 * All values are expressed in bytes.
 *
 * reserved:
 *     Total size of the virtual memory reservation, including
 *     allocator metadata and any unused reserved space.
 *
 * committed:
 *     Size of the currently accessible committed memory region,
 *     including allocator metadata and unused committed space.
 *
 * commit_granularity:
 *     Configured increment used when expanding committed memory.
 *
 * These statistics describe virtual memory management rather than
 * live allocation sizes, usable capacity or physical RAM usage.
 */
typedef struct MemoryStats {
    size_t reserved;
    size_t committed;
    size_t commit_granularity;
} MemoryStats;

/*
 * Returns the current virtual memory statistics of any supported
 * allocator instance.
 *
 * Supports arena, stack, pool, free-list and buddy allocators.
 * Statistics are retrieved in constant time without modifying
 * allocator state.
 *
 * Returns zero-initialized statistics if allocator is NULL.
 *
 * The supplied pointer must refer to a valid, live allocator
 * instance created by this library. Unrelated pointers and
 * destroyed allocator instances are invalid.
 *
 * Concurrent access requires external synchronization.
 */
MemoryStats memalloc_get_stats(const void *allocator);

#endif
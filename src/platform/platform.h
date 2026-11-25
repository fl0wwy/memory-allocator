#ifndef PLATFORM_H
#define PLATFORM_H

#include <stddef.h>
#include <stdbool.h>

/*
 * Cross-platform virtual memory interface.
 *
 * Provides operating system-independent operations for reserving,
 * committing, decommitting and releasing virtual memory.
 *
 * Supported platforms:
 *     Windows
 *     Linux
 *     macOS (requires platform validation)
 *
 * All memory sizes must be positive multiples of the system
 * page size. Addresses supplied to commit and decommit must
 * be page-aligned and belong to an existing reservation.
 *
 * Boolean operations return true on success and false on failure.
 */

/*
 * Returns the system memory page size in bytes.
 * Returns zero on failure.
 */
size_t platform_get_page_size(void);

/*
 * Reserves a contiguous range of virtual address space.
 *
 * Reserved memory is initially inaccessible and must be
 * committed before use.
 *
 * Returns the base address of the reservation on success,
 * or NULL on failure.
 */
void *platform_memory_reserve(size_t size);

/*
 * Makes a reserved memory range accessible for reading
 * and writing.
 *
 * Returns true on success, false on failure.
 */
bool platform_memory_commit(void *ptr, size_t size);

/*
 * Makes a memory range inaccessible while retaining its
 * virtual address reservation.
 *
 * Attempts to reclaim the underlying memory resources.
 * Contents are unspecified after subsequent recommitment.
 *
 * Returns true on success, false on failure.
 * Failure may leave the range partially modified.
 */
bool platform_memory_decommit(void *ptr, size_t size);

/*
 * Releases an entire virtual memory reservation.
 *
 * The pointer must be the original reservation base, and
 * size must match the original reservation size.
 *
 * The reservation must not be accessed after release.
 *
 * Returns true on success, false on failure.
 */
bool platform_memory_release(void *ptr, size_t size);

#endif
#ifndef BENCH_ARENA_H
#define BENCH_ARENA_H

#include <stddef.h>
#include <stdbool.h>

/*
 * Executes the arena allocator benchmark suite.
 *
 * Experiments include:
 *
 * - Cold and warm sequential allocation.
 * - Cold and warm zero-initialized allocation.
 * - Cold and warm allocation with page touching.
 * - Bulk reclamation.
 * - Arena creation and destruction.
 *
 * Parameters:
 *     reserve_size:
 *         Requested virtual memory reservation size in bytes.
 *
 *     commit_granularity:
 *         Requested incremental memory commitment size in bytes.
 *
 *     bytes:
 *         Requested payload size of each allocation.
 *
 *     operations_count:
 *         Number of allocations performed per allocation workload.
 *
 * All parameters must be positive. The reservation must be
 * sufficient to accommodate the complete allocation workload,
 * including allocator metadata and alignment padding.
 *
 * Each experiment performs five warm-up executions and thirty
 * measured executions. Results are printed to standard output.
 *
 * Returns true if all experiments complete successfully, or
 * false if configuration, preparation, execution, timing or
 * statistical processing fails.
 *
 * All allocator instances created by the suite are released
 * before returning.
 *
 * Intended for single-threaded benchmarking.
 */
bool bench_arena(size_t reserve_size, size_t commit_granularity, size_t bytes, size_t operations_count, size_t warmups, size_t measurements);

#endif

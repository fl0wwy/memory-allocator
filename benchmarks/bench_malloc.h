#ifndef BENCH_MALLOC_H
#define BENCH_MALLOC_H

#include <stddef.h>
#include <stdbool.h>

/*
 * Executes the standard library allocator benchmark suite.
 *
 * Experiments include:
 *
 * - Standard sequential allocation.
 * - Sequential allocation after reuse.
 * - Standard zero-initialized allocation.
 * - Zero-initialized allocation after reuse.
 * - Standard allocation with page touching.
 * - Allocation with page touching after reuse.
 * - Bulk reclamation.
 *
 * Parameters:
 *     bytes:
 *         Requested payload size of each allocation.
 *
 *     operations_count:
 *         Number of allocations or deallocations performed
 *         per measured workload.
 *
 * Both parameters must be positive.
 *
 * Each experiment performs five warm-up executions and thirty
 * measured executions. Results are printed to standard output.
 *
 * Allocation tracking is performed using a separate pointer
 * array whose allocation and destruction are excluded from
 * the measured region.
 *
 * The reuse preparation stage does not guarantee any specific
 * internal state of the system allocator.
 *
 * Returns true if all experiments complete successfully, or
 * false if configuration, preparation, execution, timing or
 * statistical processing fails.
 *
 * All resources acquired by the suite are released before
 * returning.
 *
 * Intended for single-threaded benchmarking.
 */
bool bench_malloc(size_t bytes, size_t operations_count, size_t warmups, size_t measurements);

#endif

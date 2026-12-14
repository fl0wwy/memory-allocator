/*
 * bench_malloc.c
 *
 * Implements performance benchmarks for the standard C
 * library memory allocation functions.
 *
 * Experiments measure sequential allocation, zero-initialized
 * allocation, page touching and bulk reclamation.
 *
 * Allocation workloads are evaluated under two conditions:
 *
 * Standard:
 *     Allocations are performed without explicit preparation
 *     of the system allocator's reusable memory.
 *
 * After reuse:
 *     A preliminary batch of payloads is allocated and
 *     freed before measurement, allowing the system allocator
 *     to potentially reuse previously allocated memory.
 *
 * Unlike custom virtual memory allocators, the underlying
 * memory commitment and caching policies are controlled by
 * the system allocator.
 *
 * Pointer array allocation and final resource cleanup are
 * performed outside the measured region. Bulk reclamation
 * explicitly measures payload deallocation and pointer resets.
 */

#include <stdlib.h>
#include <stdio.h>
#include <stdint.h>
#include "platform.h"
#include "runner.h"
#include "bench_malloc.h"
#include "experiment.h"


/*
 * Shared configuration and runtime state for malloc benchmarks.
 *
 * The allocations array stores individual payload pointers
 * so that allocations can be reclaimed after each workload.
 *
 * Unoccupied entries contain NULL, allowing cleanup following
 * partially completed allocation workloads.
 */
typedef struct {
    size_t page_size;

    size_t bytes;
    size_t operations_count;

    void **allocations;
} MallocBenchmarkContext;


/*
 * Validates the workload configuration and allocates the
 * pointer array used to track individual allocations.
 *
 * The pointer array is initialized to zero, representing
 * NULL pointers on the supported platforms.
 *
 * The context must not already own a pointer array.
 *
 * Returns false if validation or allocation fails.
 */
static bool malloc_prepare(void *context) {
    if (context == NULL) { return false; }

    MallocBenchmarkContext *malloc_context = context;

    if (
        malloc_context->bytes == 0 ||
        malloc_context->operations_count == 0 ||
        malloc_context->page_size == 0
    ) { return false; }

    if (malloc_context->operations_count > SIZE_MAX / sizeof(void *)) { return false; }

    malloc_context->allocations = calloc(malloc_context->operations_count, sizeof(void *));

    if (malloc_context->allocations == NULL) { return false; }

    return true;
}


/*
 * Performs sequential allocations using malloc without
 * explicitly initializing or accessing the payloads.
 *
 * Each returned pointer is stored in the context's pointer
 * array for subsequent reclamation.
 *
 * Returns false if any allocation fails.
 */
static bool malloc_sequential_allocation(void *context) {
    MallocBenchmarkContext *malloc_context = context;

    for (size_t i = 0; i < malloc_context->operations_count; i++) {
        void *allocation = malloc(malloc_context->bytes);

        if (allocation == NULL) {
            return false;
        }

        malloc_context->allocations[i] = allocation;
    }

    return true;
}

/*
 * Performs sequential zero-initialized allocations using
 * calloc.
 *
 * Measures the cost of obtaining zero-initialized memory
 * through the standard library allocator.
 *
 * The underlying allocator may satisfy zero-initialization
 * requirements without explicitly writing every payload byte.
 *
 * Returns false if any allocation fails.
 */
static bool calloc_sequential_allocation(void *context) {
    MallocBenchmarkContext *malloc_context = context;

    for (size_t i = 0; i < malloc_context->operations_count; i++) {
        void *allocation = calloc(1, malloc_context->bytes);

        if (allocation == NULL) {
            return false;
        }

        malloc_context->allocations[i] = allocation;
    }

    return true;
}

/*
 * Performs sequential allocations and writes to every virtual
 * memory page intersecting each allocated payload.
 *
 * Uses the same page-touching strategy as the arena benchmark
 * to provide comparable payload access patterns.
 *
 * Volatile accesses prevent the compiler from eliminating
 * the page-touching writes.
 *
 * The allocation size and page size must be positive.
 * Offset increments must not overflow size_t.
 *
 * Returns false if any allocation fails.
 */
static bool malloc_allocation_and_touch(void *context) {
    MallocBenchmarkContext *malloc_context = context;

    for (size_t i = 0; i < malloc_context->operations_count; i++) {
        void *allocation = malloc(malloc_context->bytes);

        if (allocation == NULL) { return false; }

        volatile unsigned char *ptr = allocation;

        // Touch memory at page-size intervals.
        for (size_t offset = 0; offset < malloc_context->bytes; offset += malloc_context->page_size) {
            ptr[offset] = 0;
        }

        // Cover the final page of potentially unaligned allocations.
        ptr[malloc_context->bytes - 1] = 0;

        malloc_context->allocations[i] = allocation;
    }

    return true;
}


/*
 * Releases all outstanding payload allocations while
 * retaining the pointer array.
 *
 * Each entry is reset to NULL following reclamation.
 * Unoccupied entries are safely handled by free(NULL).
 *
 * Supports cleanup following partially completed workloads.
 * The pointer array must have been successfully prepared.
 */
static void malloc_cleanup_clear(void *context) {
    MallocBenchmarkContext *malloc_context = context;

    for (size_t i = 0; i < malloc_context->operations_count; i++) {
        free(malloc_context->allocations[i]);
        malloc_context->allocations[i] = NULL;
    }
}

/*
 * Measures reclamation of all outstanding payload allocations.
 *
 * Unlike arena bulk reclamation, each allocation must be
 * individually released through free.
 *
 * Performs one deallocation and pointer reset per allocation.
 * The pointer array itself is retained.
 */
static bool malloc_bulk_reclamation(void *context) {
    malloc_cleanup_clear(context);

    return true;
}

/*
 * Releases all outstanding payload allocations and the
 * pointer array itself.
 *
 * Resets the context pointer to NULL, allowing repeated
 * cleanup without releasing the same resources twice.
 */
static void malloc_cleanup_destroy(void *context) {
    MallocBenchmarkContext *malloc_context = context;

    if (malloc_context->allocations == NULL) { return; }

    malloc_cleanup_clear(context);

    free(malloc_context->allocations);
    malloc_context->allocations = NULL;
}


/*
 * Prepares a populated workload by allocating the pointer
 * array and the configured number of payloads.
 *
 * Used to prepare bulk reclamation and allocation reuse
 * experiments.
 *
 * If population fails, all successfully acquired resources
 * are released before returning false.
 */
static bool malloc_prepare_populated(void *context) {
    if (!malloc_prepare(context)) {
        return false;
    }

    if (!malloc_sequential_allocation(context)) {
        malloc_cleanup_destroy(context);
        return false;
    }

    return true;
}

/*
 * Prepares an allocation reuse workload by allocating and
 * freeing a preliminary batch of payloads.
 *
 * The pointer array is retained for the measured workload.
 *
 * Previously allocated memory may be reused by the system
 * allocator, but retention, commitment and caching behavior
 * are implementation-dependent.
 */
static bool malloc_prepare_warm(void *context) {
    if (!malloc_prepare_populated(context)) { return false; }

    malloc_cleanup_clear(context);

    return true;
}


/*
 * Executes all standard library allocator benchmark
 * experiments using the supplied workload configuration.
 *
 * Delegates experiment execution and statistical reporting
 * to run_experiments, which supplies the shared warm-up
 * and measurement configuration.
 *
 * All workloads are normalized by the number of individual
 * allocation or deallocation operations per measurement.
 *
 * Reports the suite configuration to standard output before
 * delegating execution. Returns false on invalid configuration
 * or the first failed experiment.
 */
bool bench_malloc(size_t bytes, size_t operations_count, size_t warmups, size_t measurements) {
    MallocBenchmarkContext context = {
        .page_size = platform_get_page_size(),
        .bytes = bytes,
        .operations_count = operations_count,
        .allocations = NULL
    };

    if (bytes == 0 || operations_count == 0 || context.page_size == 0) { return false; }

    /*
     * Experiment descriptors define the preparation, execution
     * and cleanup callbacks independently of shared runner
     * configuration in the experiment module.
     */
    const Experiment experiments[] = {
        {
            "Standard sequential allocation",
            malloc_prepare,
            malloc_sequential_allocation,
            malloc_cleanup_destroy,
            operations_count
        },
        {
            "Sequential allocation after reuse",
            malloc_prepare_warm,
            malloc_sequential_allocation,
            malloc_cleanup_destroy,
            operations_count
        },
        {
            "Standard zeroed allocation",
            malloc_prepare,
            calloc_sequential_allocation,
            malloc_cleanup_destroy,
            operations_count
        },
        {
            "Zeroed allocation after reuse",
            malloc_prepare_warm,
            calloc_sequential_allocation,
            malloc_cleanup_destroy,
            operations_count
        },
        {
            "Standard allocation and touch",
            malloc_prepare,
            malloc_allocation_and_touch,
            malloc_cleanup_destroy,
            operations_count
        },
        {
            "Allocation and touch after reuse",
            malloc_prepare_warm,
            malloc_allocation_and_touch,
            malloc_cleanup_destroy,
            operations_count
        },
        {
            "Bulk reclamation",
            malloc_prepare_populated,
            malloc_bulk_reclamation,
            malloc_cleanup_destroy,
            operations_count
        }
    };

    size_t experiment_count = sizeof(experiments) / sizeof(experiments[0]);

    // Report the requested benchmark configuration.
    printf("\n=== Standard library allocator benchmarks ===\n");
    printf("Allocation size: %zu bytes\n", bytes);
    printf("Allocation count: %zu\n\n", operations_count);

    // Delegate execution and statistical reporting.
    return run_experiments(experiments, experiment_count, &context, warmups, measurements);
}

/*
 * bench_arena.c
 *
 * Implements performance benchmarks for the arena allocator.
 *
 * Experiments measure sequential allocation, zero-initialized
 * allocation, page touching, bulk reclamation, creation and
 * destruction.
 *
 * Allocation workloads are evaluated under three memory states:
 *
 * Cold:
 *     A newly created arena with its initial memory commitment.
 *     Allocation may require additional virtual memory commitment.
 *
 * Warm:
 *     A newly created arena that has been populated and cleared
 *     before measurement, ensuring sufficient committed memory.
 *     Payload pages are not necessarily physically accessed.
 *
 * Pretouched:
 *     A newly created arena that has been populated, touched and
 *     cleared before measurement. Sufficient memory is committed
 *     and every page intersecting the payloads has been accessed.
 *     Continued physical residency is not guaranteed.
 *
 * Preparation and cleanup are performed outside the measured
 * region by the benchmark runner.
 */

#include <stdlib.h>
#include <stdio.h>
#include "arena.h"
#include "platform.h"
#include "memalloc.h"
#include "runner.h"
#include "bench_arena.h"
#include "experiment.h"

/*
 * Shared configuration and runtime state for arena benchmarks.
 *
 * The arena pointer represents the currently owned allocator
 * instance and is reset to NULL following destruction.
 */
typedef struct {
    Arena *arena;
    size_t reserve_size;
    size_t commit_granularity;
    size_t page_size;

    size_t bytes;
    size_t operations_count;
} ArenaBenchmarkContext;


/*
 * Performs a sequence of allocations without initializing
 * or accessing the allocated payloads.
 *
 * Measures allocation bookkeeping and any additional memory
 * commitment required to satisfy the workload.
 *
 * Returns false if any allocation fails.
 */
static bool arena_sequential_allocation(void *context) {
    ArenaBenchmarkContext *arena_context = context;

    for (size_t i = 0; i < arena_context->operations_count; i++) {
        if (arena_push(arena_context->arena, arena_context->bytes, false) == NULL) {
            return false;
        }
    }

    return true;
}

/*
 * Resets the arena allocation position while retaining its
 * reserved and committed memory.
 */
static void arena_cleanup_clear(void *context) {
    ArenaBenchmarkContext *arena_context = context;

    arena_clear(arena_context->arena);
}

/*
 * Reclaims all outstanding arena allocations through a single
 * clear operation.
 *
 * The operation does not release reserved or committed memory.
 * Its complexity is independent of the number of allocations.
 */
static bool arena_bulk_reclamation(void *context) {
    arena_cleanup_clear(context);

    return true;
}

/*
 * Releases the arena's virtual memory reservation and resets
 * the context pointer to prevent subsequent use of the
 * destroyed allocator.
 *
 * Supports cleanup following partially executed workloads
 * and contexts whose arena pointer is already NULL.
 */
static void arena_cleanup_destroy(void *context) {
    ArenaBenchmarkContext *arena_context = context;

    arena_destroy(arena_context->arena);
    arena_context->arena = NULL;
}


/*
 * Prepares a cold allocation workload by creating a fresh arena.
 *
 * Validates the workload configuration before acquiring resources.
 * The context must not already own an arena.
 *
 * Only the initial memory region is committed during creation.
 * Additional commitment occurs during the measured workload
 * if required.
 *
 * Returns false if validation or arena creation fails.
 */
static bool arena_prepare(void *context) {
    if (context == NULL) { return false; }

    ArenaBenchmarkContext *arena_context = context;

    if (arena_context->bytes == 0 ||
        arena_context->operations_count == 0 ||
        arena_context->page_size == 0
        ) { return false; }

    arena_context->arena = arena_create(arena_context->reserve_size, arena_context->commit_granularity);

    if (arena_context->arena == NULL) { return false; }

    return true;
}

/*
 * Creates and populates an arena with the configured number
 * of allocations.
 *
 * Population is performed without initializing payload memory.
 * Used to prepare bulk reclamation and warm allocation workloads.
 *
 * If population fails, the partially populated arena is
 * destroyed before returning false.
 */
static bool arena_prepare_populated(void *context) {
    if (!arena_prepare(context)) {
        return false;
    }

    if (!arena_sequential_allocation(context)) {
        arena_cleanup_destroy(context);
        return false;
    }

    return true;
}

/*
 * Prepares a warm allocation workload by populating a fresh
 * arena and subsequently clearing it.
 *
 * The arena retains sufficient committed memory to repeat
 * the allocation workload without additional commitment.
 *
 * This preparation does not guarantee that payload pages
 * have previously been physically accessed.
 */
static bool arena_prepare_warm(void *context) {
    if (!arena_prepare_populated(context)) { return false; }

    arena_cleanup_clear(context);

    return true;
}

/*
 * Performs sequential allocations with zero initialization
 * enabled.
 *
 * Measures allocation bookkeeping, any required memory
 * commitment and initialization of every requested payload byte.
 *
 * Returns false if any allocation fails.
 */
static bool arena_zeroed_allocation(void *context) {
    ArenaBenchmarkContext *arena_context = context;

    for (size_t i = 0; i < arena_context->operations_count; i++) {
        if (arena_push(arena_context->arena, arena_context->bytes, true) == NULL) {
            return false;
        }
    }

    return true;
}

/*
 * Performs sequential allocations and writes to every virtual
 * memory page intersecting each allocated payload.
 *
 * Unlike zero-initialized allocation, this workload does not
 * initialize the entire payload. It measures allocation and
 * page access costs with minimal memory writes.
 *
 * Volatile accesses prevent the compiler from eliminating
 * the page-touching writes.
 *
 * The allocation size and page size must be positive.
 * Offset increments must not overflow size_t.
 *
 * Returns false if any allocation fails.
 */
static bool arena_allocation_and_touch(void *context) {
    ArenaBenchmarkContext *arena_context = context;

    for (size_t i = 0; i < arena_context->operations_count; i++) {
        volatile unsigned char *ptr = arena_push(arena_context->arena, arena_context->bytes, false);

        if (ptr == NULL) {
            return false;
        }

        // Touch memory at page-size intervals.
        for (size_t offset = 0; offset < arena_context->bytes; offset += arena_context->page_size) {
            ptr[offset] = 0;
        }

        // Cover the final page of potentially unaligned allocations.
        ptr[arena_context->bytes - 1] = 0;
    }

    return true;
}

/*
 * Prepares a fresh arena with sufficient committed memory
 * and previously accessed payload pages.
 *
 * Populates the arena while touching every page intersecting
 * the allocated payloads, then clears the allocation position
 * while retaining the committed memory.
 *
 * Used to reduce first-access page costs during measurement
 * and distinguish them from virtual memory commitment costs.
 * Previously accessed pages are not guaranteed to remain
 * physically resident.
 *
 * If population fails, the partially populated arena is
 * destroyed before returning false.
 */
static bool arena_prepare_pretouched(void *context) {
    if (!arena_prepare(context)) { return false; }

    if (!arena_allocation_and_touch(context)) {
        arena_cleanup_destroy(context);
        return false;
    }

    arena_cleanup_clear(context);

    return true;
}


/*
 * Measures creation of a single arena, including virtual
 * memory reservation, initial commitment and initialization
 * of allocator metadata.
 *
 * Stores the created arena in the context so that it can
 * be destroyed outside the measured region.
 *
 * The context must not already own an arena.
 */
static bool arena_create_workload(void *context) {
    ArenaBenchmarkContext *arena_context = context;

    Arena *arena = arena_create(arena_context->reserve_size, arena_context->commit_granularity);

    if (arena == NULL) {
        return false;
    }

    arena_context->arena = arena;
    return true;
}

/*
 * Measures destruction of a previously created arena,
 * including release of its virtual memory reservation.
 *
 * Resets the context pointer following destruction.
 */
static bool arena_destroy_workload(void *context) {
    arena_cleanup_destroy(context);

    return true;
}


/*
 * Executes all arena benchmark experiments using the supplied
 * allocator and workload configuration.
 *
 * Runs nine allocation experiments across cold, warm and
 * pretouched memory states, followed by bulk reclamation,
 * creation and destruction experiments.
 *
 * Delegates experiment execution and statistical reporting
 * to run_experiments, which supplies the shared warm-up
 * and measurement configuration.
 *
 * Allocation workloads are normalized by the number of
 * allocations performed per measurement. Bulk reclamation,
 * creation and destruction are treated as single operations.
 *
 * Reports the suite configuration to standard output before
 * delegating execution. Returns false on invalid configuration
 * or the first failed experiment.
 */
bool bench_arena(size_t reserve_size, size_t commit_granularity, size_t bytes, size_t operations_count, size_t warmups, size_t measurements) {
    ArenaBenchmarkContext context = {
        .arena = NULL,
        .reserve_size = reserve_size,
        .commit_granularity = commit_granularity,
        .page_size = platform_get_page_size(),
        .bytes = bytes,
        .operations_count = operations_count
    };

    if (bytes == 0 || operations_count == 0 || context.page_size == 0) { return false; }

    /*
     * Experiment descriptors define the preparation, execution
     * and cleanup callbacks independently of shared runner
     * configuration in the experiment module.
     *
     * The operations field specifies the number of measured
     * operations used to calculate normalized performance.
     */
    const Experiment experiments[] = {
        {
            "Cold sequential allocation",
            arena_prepare,
            arena_sequential_allocation,
            arena_cleanup_destroy,
            operations_count
        },
        {
            "Warm sequential allocation",
            arena_prepare_warm,
            arena_sequential_allocation,
            arena_cleanup_destroy,
            operations_count
        },
        {
            "Pretouched sequential allocation",
            arena_prepare_pretouched,
            arena_sequential_allocation,
            arena_cleanup_destroy,
            operations_count
        },
        {
            "Cold zeroed allocation",
            arena_prepare,
            arena_zeroed_allocation,
            arena_cleanup_destroy,
            operations_count
        },
        {
            "Warm zeroed allocation",
            arena_prepare_warm,
            arena_zeroed_allocation,
            arena_cleanup_destroy,
            operations_count
        },
        {
            "Pretouched zeroed allocation",
            arena_prepare_pretouched,
            arena_zeroed_allocation,
            arena_cleanup_destroy,
            operations_count
        },
        {
            "Cold allocation and touch",
            arena_prepare,
            arena_allocation_and_touch,
            arena_cleanup_destroy,
            operations_count
        },
        {
            "Warm allocation and touch",
            arena_prepare_warm,
            arena_allocation_and_touch,
            arena_cleanup_destroy,
            operations_count
        },
        {
            "Pretouched allocation and touch",
            arena_prepare_pretouched,
            arena_allocation_and_touch,
            arena_cleanup_destroy,
            operations_count
        },
        {
            "Bulk reclamation",
            arena_prepare_populated,
            arena_bulk_reclamation,
            arena_cleanup_destroy,
            1
        },
        {
            "Arena creation",
            NULL,
            arena_create_workload,
            arena_cleanup_destroy,
            1
        },
        {
            "Arena destruction",
            arena_prepare,
            arena_destroy_workload,
            arena_cleanup_destroy,
            1
        }
    };

    size_t experiment_count = sizeof(experiments) / sizeof(experiments[0]);

    // Report the requested benchmark configuration.
    printf("\n=== Arena benchmarks ===\n");
    printf("Reservation: %zu bytes\n", reserve_size);
    printf("Commit granularity: %zu bytes\n", commit_granularity);
    printf("Allocation size: %zu bytes\n", bytes);
    printf("Allocation count: %zu\n\n", operations_count);

    // Delegate execution and statistical reporting.
    return run_experiments(experiments, experiment_count, &context, warmups, measurements);
}

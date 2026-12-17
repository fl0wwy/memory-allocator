/*
 * experiment.c
 *
 * Provides shared execution and reporting infrastructure
 * for allocator benchmark experiments.
 *
 * Converts experiment descriptors into benchmark runner
 * configurations, executes them sequentially and reports
 * their statistical results.
 *
 * Allocator-specific workload definitions and resource
 * management remain the responsibility of each benchmark suite.
 */

#include "experiment.h"
#include <stdio.h>

/*
 * Executes and reports each experiment using a shared context
 * and consistent runner configuration.
 *
 * Stops immediately if the runner reports a failure.
 */
bool run_experiments(const Experiment *experiments, size_t count, void *context, size_t warmups, size_t measurements) {
    if (experiments == NULL || count == 0) { return false; }

    // Execute each experiment using the shared benchmark runner.
    for (size_t i = 0; i < count; i++) {
        Benchmark benchmark = {
            .prepare = experiments[i].prepare,
            .func = experiments[i].func,
            .cleanup = experiments[i].cleanup,
            .context = context,
            .warmup_count = warmups,
            .measurement_count = measurements,
            .operations_per_measurement = experiments[i].operations
        };

        BenchmarkResult result;

        // Stop execution if the current experiment fails.
        if (!runner(&benchmark, &result)) {
            fprintf(stderr, "Benchmark failed: %s\n", experiments[i].name);
            return false;
        }

        /*
         * Report batch execution statistics in nanoseconds,
         * followed by median-based normalized operation time
         * and throughput.
         */
        printf("%s\n", experiments[i].name);
        printf("  Operations: %zu\n", experiments[i].operations);
        printf("  Min:        %.2f ns\n", result.min_ns);
        printf("  Max:        %.2f ns\n", result.max_ns);
        printf("  Mean:       %.2f ns\n", result.mean_ns);
        printf("  Median:     %.2f ns\n", result.median_ns);
        printf("  Stddev:     %.2f ns\n", result.stddev_ns);
        printf("  NS/op:      %.2f\n", result.ns_per_op);
        printf("  Ops/sec:    %.2f\n\n", result.ops_per_sec);
    }

    return true;
}

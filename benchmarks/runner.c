/*
 * runner.c
 *
 * Implements a reusable benchmark execution framework responsible
 * for workload lifecycle management, warm-up executions, timing
 * sample collection and statistical aggregation.
 *
 * Preparation, cleanup and statistical calculations are performed
 * outside the measured workload to avoid including infrastructure
 * overhead in the recorded execution times.
 *
 * The runner is independent of allocator-specific implementations
 * and operates exclusively through the benchmark callback interface.
 */

#include <stdint.h>
#include <stdlib.h>
#include <math.h>
#include "runner.h"
#include "statistics.h"

/*
 * Executes a single benchmark lifecycle.
 *
 * If result is NULL, the workload is executed without timing.
 * Otherwise, its elapsed execution time is measured and stored
 * in the supplied result location.
 *
 * Preparation must succeed before the workload is executed.
 * Cleanup is performed after successful preparation, including
 * when a timing operation fails.
 *
 * Returns false on preparation failure or an invalid timing
 * measurement, and true otherwise.
 */
static bool execution_sequence(const Benchmark *benchmark, double *result) {
    bool success = true;

    // Prepare the workload before entering the measured region.
    if (benchmark->prepare != NULL && !benchmark->prepare(benchmark->context)) {
        return false;
    }

    // Execute either an unmeasured warm-up or a measured workload.
    if (result == NULL) {
        if (!benchmark->func(benchmark->context)) { success = false; }
    }
    else {
        *result = measure_ns(benchmark->func, benchmark->context);

        // Reject failed or nonfinite timing measurements.
        if (*result < 0.0 || !isfinite(*result)) { success = false; }
    }

    // Restore or release workload state outside the measured region.
    if (benchmark->cleanup != NULL) { benchmark->cleanup(benchmark->context); }

    return success;
}


/*
 * Executes the configured warm-up and measurement sequences,
 * aggregates the collected timing samples and calculates
 * normalized performance metrics.
 *
 * All intermediate results are calculated and validated before
 * modifying the caller's result structure.
 */
bool runner(const Benchmark *benchmark, BenchmarkResult *result) {
    if (benchmark == NULL || result == NULL) { return false; }

    // Validate the required workload configuration.
    if (
        benchmark->func == NULL ||
        benchmark->operations_per_measurement == 0 ||
        benchmark->measurement_count == 0
    ) { return false; }

    // Prevent overflow when calculating the sample array size.
    if (benchmark->measurement_count > SIZE_MAX / sizeof(double)) { return false; }

    double *data = malloc(benchmark->measurement_count * sizeof(double));

    if (data == NULL) { return false; }

    /*
     * Execute preliminary workloads without collecting timing
     * samples. Each warm-up follows the complete workload lifecycle.
     */
    for (size_t i = 0; i < benchmark->warmup_count; i++) {
        if (!execution_sequence(benchmark, NULL)) {
            free(data);
            return false;
        }
    }

    // Collect one elapsed-time sample per measured execution.
    for (size_t i = 0; i < benchmark->measurement_count; i++) {
        if (!execution_sequence(benchmark, &data[i])) {
            free(data);
            return false;
        }
    }

    /*
     * Calculate statistics that may fail due to temporary allocation
     * requirements or nonfinite intermediate calculations.
     */
    double mean_ns = stats_mean(data, benchmark->measurement_count);
    double median_ns = stats_median(data, benchmark->measurement_count);
    double stddev_ns = stats_stddev(data, benchmark->measurement_count);

    if (mean_ns < 0.0 || median_ns < 0.0 || stddev_ns < 0.0) {
        free(data);
        return false;
    }

    // Determine the observed measurement bounds.
    double min_ns = stats_min(data, benchmark->measurement_count);
    double max_ns = stats_max(data, benchmark->measurement_count);

    // Sample storage is no longer required after aggregation.
    free(data);

    /*
     * Normalize the median batch duration by the number of
     * operations performed during each measured execution.
     */
    double ns_per_op = median_ns / benchmark->operations_per_measurement;

    // Reject durations that cannot produce valid throughput metrics.
    if (ns_per_op <= 0.0) { return false; }

    // Convert nanoseconds per operation to operations per second.
    double ops_per_sec = 1e9 / ns_per_op;

    if (!isfinite(ops_per_sec)) { return false; }

    // Publish the results only after all calculations succeed.
    result->min_ns = min_ns;
    result->max_ns = max_ns;
    result->mean_ns = mean_ns;
    result->median_ns = median_ns;
    result->stddev_ns = stddev_ns;
    result->ns_per_op = ns_per_op;
    result->ops_per_sec = ops_per_sec;

    return true;
}

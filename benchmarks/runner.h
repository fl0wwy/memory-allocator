#ifndef RUNNER_H
#define RUNNER_H

#include <stddef.h>
#include <stdbool.h>
#include "benchmark.h"

/*
 * Callback responsible for preparing the benchmark workload.
 *
 * Returns true if preparation succeeds or false if execution
 * cannot proceed.
 *
 * On failure, the callback is responsible for releasing any
 * resources acquired during partial preparation.
 */
typedef bool (*BenchmarkPrepareFunc)(void *context);

/*
 * Configuration describing a benchmark workload and its
 * execution parameters.
 *
 * The runner operates independently of the workload's underlying
 * implementation through callbacks and a shared context pointer.
 */
typedef struct {
    // Optional callback executed before each workload invocation.
    BenchmarkPrepareFunc prepare;

    // Required callback representing the measured workload.
    BenchmarkFunc func;

    // Optional callback executed after each workload invocation.
    BenchmarkFunc cleanup;

    // Shared workload-specific state passed to all callbacks.
    void *context;

    // Number of unmeasured preliminary executions.
    size_t warmup_count;

    // Number of measured executions; must be positive.
    size_t measurement_count;

    // Number of operations performed per execution; must be positive.
    size_t operations_per_measurement;
} Benchmark;

/*
 * Statistical summary of a completed benchmark.
 *
 * All duration fields represent elapsed time in nanoseconds
 * for an entire workload execution.
 *
 * Normalized performance metrics are derived from the median
 * execution time and the number of operations per measurement.
 */
typedef struct {
    double min_ns;
    double max_ns;
    double mean_ns;
    double median_ns;
    double stddev_ns;

    // Median batch duration divided by the operation count.
    double ns_per_op;

    // Estimated operations per second based on ns_per_op.
    double ops_per_sec;
} BenchmarkResult;

/*
 * Executes a benchmark and calculates its statistical results.
 *
 * Each execution consists of preparation, workload execution
 * and cleanup. Only the workload callback is measured.
 *
 * Warm-up executions follow the same lifecycle but are excluded
 * from the collected measurements and statistical calculations.
 *
 * The benchmark and result pointers must not be NULL.
 * The workload callback is required, while preparation and
 * cleanup callbacks are optional.
 *
 * Returns true on success or false on invalid configuration,
 * preparation failure, allocation failure, timing failure
 * or numerical failure.
 *
 * The result structure remains unchanged on failure.
 *
 * The caller retains ownership of the configuration, context
 * and result structure. Temporary measurement storage is managed
 * internally by the runner.
 */
bool runner(const Benchmark *benchmark, BenchmarkResult *result);

#endif

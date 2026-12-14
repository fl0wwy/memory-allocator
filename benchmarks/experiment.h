#ifndef EXPERIMENT_H
#define EXPERIMENT_H

#include "runner.h"

/*
 * Describes an individual benchmark experiment.
 *
 * Associates a descriptive name with the preparation,
 * execution and cleanup callbacks required by the runner.
 *
 * name:
 *     Non-NULL, null-terminated experiment name used for reporting.
 *
 * prepare:
 *     Optional callback executed before each workload.
 *
 * func:
 *     Required callback representing the measured workload.
 *
 * cleanup:
 *     Optional callback executed after each workload.
 *
 * operations:
 *     Number of operations performed per measured execution.
 *     Must be positive and is used to normalize performance.
 */
typedef struct {
    const char *name;
    BenchmarkFunc prepare;
    BenchmarkFunc func;
    BenchmarkCleanup cleanup;
    size_t operations;
} Experiment;

typedef struct {
    size_t warmups;
    size_t measurements;
} ExperimentSettings;

/*
 * Executes a collection of experiments sequentially using
 * a shared workload context.
 *
 * Each experiment is configured with five unmeasured warm-up
 * executions and thirty measured executions.
 *
 * Preparation and cleanup are excluded from measured execution
 * time by the benchmark runner.
 *
 * Reports batch execution statistics, median-based operation
 * duration and throughput to standard output.
 *
 * The experiment array must contain at least one descriptor.
 * The context may be NULL if supported by the supplied callbacks.
 *
 * Returns true if all experiments complete successfully.
 * Returns false if the experiment array is NULL, the count is
 * zero or any experiment fails.
 *
 * Execution stops upon the first failure. Previously reported
 * results are not discarded.
 *
 * Ownership of the experiment array and context remains with
 * the caller.
 */
bool run_experiments(const Experiment *experiments, size_t count, void *context, size_t warmups, size_t measurements);

#endif

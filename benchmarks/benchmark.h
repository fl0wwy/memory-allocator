#ifndef BENCHMARK_H
#define BENCHMARK_H

#include <stdbool.h>

/*
 * Callback representing a benchmark workload.
 *
 * The context pointer provides access to workload-specific state,
 * configuration and data without requiring the timing infrastructure
 * to know their underlying types.
 *
 * true indicates success, false indicates faliure.
 */
typedef bool (*BenchmarkFunc)(void *context);

/*
 * Measures the elapsed execution time of a benchmark callback.
 *
 * The callback is invoked once with the supplied context pointer.
 * Elapsed time is measured using a platform-specific monotonic clock
 * and returned in nanoseconds.
 *
 * The context pointer may be NULL if the callback supports it.
 * The callback must not be NULL.
 *
 * Returns -1.0 if the callback is NULL, workload execution
 * fails or a detected timing operation fails.
 *
 * Intended for single-threaded benchmarking.
 */
double measure_ns(BenchmarkFunc func, void *context);

#endif

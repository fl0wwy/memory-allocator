/*
 * benchmark.c
 *
 * Implements platform-specific high-resolution timing for
 * benchmark workloads through a common callback interface.
 *
 * Windows uses the performance counter API, while Unix-like
 * systems use the POSIX monotonic clock.
 *
 * Measurements represent elapsed wall-clock time rather than
 * CPU execution time and are expressed in nanoseconds.
 */

#include "benchmark.h"

#if defined(_WIN32)

#include <windows.h>

/*
 * Measures callback execution using the Windows high-resolution
 * performance counter.
 *
 * The counter frequency is cached to avoid repeated frequency
 * queries and is used to convert elapsed counter ticks into
 * nanoseconds.
 */
double measure_ns(BenchmarkFunc func, void *context) {
    if (func == NULL) { return -1.0; }

    // Initialize and cache the performance counter frequency.
    static LARGE_INTEGER freq = {0};
    if (freq.QuadPart == 0) {
        QueryPerformanceFrequency(&freq);
    }

    // Measure the elapsed counter ticks around the workload.
    LARGE_INTEGER start, end;
    QueryPerformanceCounter(&start);
    if (!func(context)) { return -1.0; }
    QueryPerformanceCounter(&end);

    // Convert elapsed counter ticks to nanoseconds.
    return (double)(end.QuadPart - start.QuadPart) * 1000000000.0 / freq.QuadPart;
}

#elif defined(__unix__) || defined(__APPLE__)

#include <time.h>

/*
 * Measures callback execution using the POSIX monotonic clock.
 *
 * The monotonic clock is unaffected by discontinuous changes
 * to the system wall clock.
 *
 * Returns -1.0 if either clock query fails.
 */
double measure_ns(BenchmarkFunc func, void *context) {
    if (func == NULL) { return -1.0; }

    struct timespec start, end;

    if (clock_gettime(CLOCK_MONOTONIC, &start) != 0) {
        return -1.0;
    }

    if (!func(context)) { return -1.0; }

    if (clock_gettime(CLOCK_MONOTONIC, &end) != 0) {
        return -1.0;
    }

    // Combine the elapsed seconds and nanoseconds.
    return (double)(end.tv_sec - start.tv_sec) * 1e9 + (double)(end.tv_nsec - start.tv_nsec);
}

#else
#error "Unsupported platform"
#endif

#include "benchmark.h"

#if defined(_WIN32) 

#include <windows.h>

double measure_ns(BenchmarkFunc func, void *context) {
    if (func == NULL) { return -1.0; }
    
    static LARGE_INTEGER freq = {0};
    if (freq.QuadPart == 0) {
        QueryPerformanceFrequency(&freq);
    }

    LARGE_INTEGER start, end;
    QueryPerformanceCounter(&start);
    func(context);
    QueryPerformanceCounter(&end);

    return (double)(end.QuadPart - start.QuadPart) * 1000000000.0 / freq.QuadPart;
}

#elif defined(__unix__) || defined(__APPLE__)

#include <time.h>

double measure_ns(BenchmarkFunc func, void *context) {
    if (func == NULL) { return -1.0; }
    
    struct timespec start, end;

    if (clock_gettime(CLOCK_MONOTONIC, &start) != 0) {
        return -1.0;
    }

    func(context);

    if (clock_gettime(CLOCK_MONOTONIC, &end) != 0) {
        return -1.0;
    }

    return (double)(end.tv_sec - start.tv_sec) * 1e9 + (double)(end.tv_nsec - start.tv_nsec);
}

#endif
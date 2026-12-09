#ifndef BENCHMARK_H
#define BENCHMARK_H

typedef void (*BenchmarkFunc)(void *context);

double measure_ns(BenchmarkFunc func, void *context);

#endif
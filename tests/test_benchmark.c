#include <assert.h>
#include <stdio.h>
#include <stddef.h>
#include <stdbool.h>
#include <math.h>
#include "benchmark.h"

#if defined(_WIN32)
#include <windows.h>
#else
#include <time.h>
#include <errno.h>
#endif

static bool empty_callback(void *context) {
    (void)context;

    return true;
}

static bool increment_callback(void *context) {
    size_t *counter = context;
    (*counter)++;

    return true;
}

static bool failure_callback(void *context) {
    size_t *counter = context;
    (*counter)++;

    return false;
}

static bool sleep_callback(void *context) {
    unsigned int milliseconds = *(unsigned int *)context;

#if defined(_WIN32)
    Sleep(milliseconds);
#else
    struct timespec remaining;

    remaining.tv_sec = milliseconds / 1000;
    remaining.tv_nsec = (milliseconds % 1000) * 1000000L;

    while (nanosleep(&remaining, &remaining) != 0) {
        assert(errno == EINTR);
    }
#endif

    return true;
}

static void test_null_callback(void) {
    assert(measure_ns(NULL, NULL) == -1.0);
}

static void test_empty_callback(void) {
    double elapsed = measure_ns(empty_callback, NULL);

    assert(isfinite(elapsed));
    assert(elapsed >= 0.0);
}

static void test_context_forwarding(void) {
    size_t counter = 0;

    double elapsed = measure_ns(increment_callback, &counter);

    assert(elapsed >= 0.0);
    assert(counter == 1);
}

static void test_callback_failure(void) {
    size_t counter = 0;

    double elapsed = measure_ns(failure_callback, &counter);

    assert(elapsed == -1.0);
    assert(counter == 1);
}

static void test_repeated_measurements(void) {
    size_t counter = 0;

    for (size_t i = 0; i < 10000; i++) {
        double elapsed = measure_ns(increment_callback, &counter);

        assert(isfinite(elapsed));
        assert(elapsed >= 0.0);
    }

    assert(counter == 10000);
}

static void test_nanosecond_units(void) {
    unsigned int duration = 100;

    double elapsed = measure_ns(sleep_callback, &duration);

    assert(isfinite(elapsed));
    assert(elapsed >= 9e7);

    printf("100 ms sleep measured: %.3f ms\n", elapsed / 1e6);
}

static void test_second_boundary(void) {
    unsigned int duration = 1100;

    double elapsed = measure_ns(sleep_callback, &duration);

    assert(isfinite(elapsed));
    assert(elapsed >= 1.08e9);

    printf("1.1 s sleep measured: %.3f ms\n", elapsed / 1e6);
}

int main(void) {
    test_null_callback();
    test_empty_callback();
    test_context_forwarding();
    test_callback_failure();
    test_repeated_measurements();
    test_nanosecond_units();
    test_second_boundary();

    printf("All 7 benchmark timing tests passed.\n");

    return 0;
}

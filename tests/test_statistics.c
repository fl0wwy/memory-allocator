#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <math.h>
#include <float.h>
#include "statistics.h"

#define EPSILON 1e-9
#define ARRAY_COUNT(arr) (sizeof(arr) / sizeof((arr)[0]))

/*
 * Compares floating-point values using a relative tolerance,
 * with an absolute tolerance for values close to zero.
 */
static void assert_close(double actual, double expected) {
    double scale = fmax(1.0, fabs(expected));

    assert(isfinite(actual));
    assert(fabs(actual - expected) <= EPSILON * scale);
}

/* Input validation */

static void test_null_samples(void) {
    assert(stats_min(NULL, 1) == -1.0);
    assert(stats_max(NULL, 1) == -1.0);
    assert(stats_mean(NULL, 1) == -1.0);
    assert(stats_median(NULL, 1) == -1.0);
    assert(stats_stddev(NULL, 1) == -1.0);
}

static void test_empty_samples(void) {
    double samples[] = {1.0};

    assert(stats_min(samples, 0) == -1.0);
    assert(stats_max(samples, 0) == -1.0);
    assert(stats_mean(samples, 0) == -1.0);
    assert(stats_median(samples, 0) == -1.0);
    assert(stats_stddev(samples, 0) == -1.0);
}

/* Basic datasets */

static void test_single_sample(void) {
    double samples[] = {42.5};

    assert_close(stats_min(samples, 1), 42.5);
    assert_close(stats_max(samples, 1), 42.5);
    assert_close(stats_mean(samples, 1), 42.5);
    assert_close(stats_median(samples, 1), 42.5);
    assert_close(stats_stddev(samples, 1), 0.0);
}

static void test_two_samples(void) {
    double samples[] = {2.0, 8.0};

    assert_close(stats_min(samples, 2), 2.0);
    assert_close(stats_max(samples, 2), 8.0);
    assert_close(stats_mean(samples, 2), 5.0);
    assert_close(stats_median(samples, 2), 5.0);
    assert_close(stats_stddev(samples, 2), 3.0);
}

static void test_identical_samples(void) {
    double samples[] = {7.5, 7.5, 7.5, 7.5, 7.5};
    size_t count = ARRAY_COUNT(samples);

    assert_close(stats_min(samples, count), 7.5);
    assert_close(stats_max(samples, count), 7.5);
    assert_close(stats_mean(samples, count), 7.5);
    assert_close(stats_median(samples, count), 7.5);
    assert_close(stats_stddev(samples, count), 0.0);
}

static void test_zero_samples(void) {
    double samples[] = {0.0, 0.0, 0.0, 0.0};
    size_t count = ARRAY_COUNT(samples);

    assert_close(stats_min(samples, count), 0.0);
    assert_close(stats_max(samples, count), 0.0);
    assert_close(stats_mean(samples, count), 0.0);
    assert_close(stats_median(samples, count), 0.0);
    assert_close(stats_stddev(samples, count), 0.0);
}

static void test_ascending_samples(void) {
    double samples[] = {1.0, 2.0, 3.0, 4.0, 5.0};
    size_t count = ARRAY_COUNT(samples);

    assert_close(stats_min(samples, count), 1.0);
    assert_close(stats_max(samples, count), 5.0);
    assert_close(stats_mean(samples, count), 3.0);
    assert_close(stats_median(samples, count), 3.0);
    assert_close(stats_stddev(samples, count), sqrt(2.0));
}

static void test_descending_samples(void) {
    double samples[] = {5.0, 4.0, 3.0, 2.0, 1.0};
    size_t count = ARRAY_COUNT(samples);

    assert_close(stats_min(samples, count), 1.0);
    assert_close(stats_max(samples, count), 5.0);
    assert_close(stats_mean(samples, count), 3.0);
    assert_close(stats_median(samples, count), 3.0);
    assert_close(stats_stddev(samples, count), sqrt(2.0));
}

static void test_unsorted_samples(void) {
    double samples[] = {4.0, 1.0, 5.0, 2.0, 3.0};
    size_t count = ARRAY_COUNT(samples);

    assert_close(stats_min(samples, count), 1.0);
    assert_close(stats_max(samples, count), 5.0);
    assert_close(stats_mean(samples, count), 3.0);
    assert_close(stats_median(samples, count), 3.0);
    assert_close(stats_stddev(samples, count), sqrt(2.0));
}

/* Minimum and maximum */

static void test_extrema_positions(void) {
    double samples[] = {100.0, 20.0, 30.0, 0.5};
    size_t count = ARRAY_COUNT(samples);

    assert_close(stats_min(samples, count), 0.5);
    assert_close(stats_max(samples, count), 100.0);
}

static void test_fractional_extrema(void) {
    double samples[] = {1.25, 1.75, 1.125, 1.875};
    size_t count = ARRAY_COUNT(samples);

    assert_close(stats_min(samples, count), 1.125);
    assert_close(stats_max(samples, count), 1.875);
}

/* Arithmetic mean */

static void test_fractional_mean(void) {
    double samples[] = {0.1, 0.2, 0.3, 0.4};
    size_t count = ARRAY_COUNT(samples);

    assert_close(stats_mean(samples, count), 0.25);
}

static void test_mean_first_element(void) {
    double samples[] = {100.0, 0.0, 0.0, 0.0};
    size_t count = ARRAY_COUNT(samples);

    assert_close(stats_mean(samples, count), 25.0);
}

static void test_mean_overflow(void) {
    double samples[] = {DBL_MAX, DBL_MAX};

    assert(stats_mean(samples, 2) == -1.0);
}

/* Median */

static void test_odd_median(void) {
    double samples[] = {9.0, 1.0, 5.0, 3.0, 7.0};
    size_t count = ARRAY_COUNT(samples);

    assert_close(stats_median(samples, count), 5.0);
}

static void test_even_median(void) {
    double samples[] = {12.0, 2.0, 8.0, 4.0, 10.0, 6.0};
    size_t count = ARRAY_COUNT(samples);

    assert_close(stats_median(samples, count), 7.0);
}

static void test_fractional_median(void) {
    double samples[] = {1.1, 1.4, 1.2, 1.3};
    size_t count = ARRAY_COUNT(samples);

    assert_close(stats_median(samples, count), 1.25);
}

static void test_duplicate_median(void) {
    double samples[] = {9.0, 2.0, 2.0, 2.0, 8.0, 2.0};
    size_t count = ARRAY_COUNT(samples);

    assert_close(stats_median(samples, count), 2.0);
}

static void test_median_with_outlier(void) {
    double samples[] = {10.0, 10.0, 1000000.0, 10.0, 10.0};
    size_t count = ARRAY_COUNT(samples);

    assert_close(stats_median(samples, count), 10.0);
}

static void test_median_preserves_samples(void) {
    double samples[] = {9.0, 3.0, 7.0, 1.0, 5.0};
    double original[ARRAY_COUNT(samples)];

    memcpy(original, samples, sizeof(samples));

    assert_close(stats_median(samples, ARRAY_COUNT(samples)), 5.0);

    assert(memcmp(samples, original, sizeof(samples)) == 0);
}

static void test_median_const_samples(void) {
    static const double samples[] = {8.0, 2.0, 6.0, 4.0};

    assert_close(stats_median(samples, ARRAY_COUNT(samples)), 5.0);
}

static void test_median_allocation_overflow(void) {
    double sample = 1.0;
    size_t count = SIZE_MAX / sizeof(double) + 1;

    assert(stats_median(&sample, count) == -1.0);
}

static void test_median_large_values(void) {
    double samples[] = {DBL_MAX, DBL_MAX};

    assert(stats_median(samples, 2) == DBL_MAX);
}

/* Standard deviation */

static void test_known_distribution(void) {
    double samples[] = {
        2.0, 4.0, 4.0, 4.0,
        5.0, 5.0, 7.0, 9.0
    };

    size_t count = ARRAY_COUNT(samples);

    assert_close(stats_min(samples, count), 2.0);
    assert_close(stats_max(samples, count), 9.0);
    assert_close(stats_mean(samples, count), 5.0);
    assert_close(stats_median(samples, count), 4.5);
    assert_close(stats_stddev(samples, count), 2.0);
}

static void test_fractional_stddev(void) {
    double samples[] = {0.25, 0.75};

    assert_close(stats_stddev(samples, 2), 0.25);
}

static void test_stddev_translation(void) {
    double original[] = {1.0, 2.0, 3.0, 4.0, 5.0};
    double translated[] = {101.0, 102.0, 103.0, 104.0, 105.0};

    size_t count = ARRAY_COUNT(original);

    assert_close(
        stats_stddev(original, count),
        stats_stddev(translated, count)
    );
}

static void test_stddev_scaling(void) {
    double original[] = {1.0, 2.0, 3.0, 4.0, 5.0};
    double scaled[] = {10.0, 20.0, 30.0, 40.0, 50.0};

    size_t count = ARRAY_COUNT(original);

    assert_close(
        stats_stddev(scaled, count),
        stats_stddev(original, count) * 10.0
    );
}

static void test_stddev_large_offset(void) {
    double samples[] = {
        1000000000001.0,
        1000000000002.0,
        1000000000003.0,
        1000000000004.0,
        1000000000005.0
    };

    assert_close(
        stats_stddev(samples, ARRAY_COUNT(samples)),
        sqrt(2.0)
    );
}

static void test_stddev_mean_overflow(void) {
    double samples[] = {DBL_MAX, DBL_MAX};

    assert(stats_stddev(samples, 2) == -1.0);
}

static void test_stddev_squared_overflow(void) {
    double samples[] = {0.0, DBL_MAX / 2.0};

    assert(stats_stddev(samples, 2) == -1.0);
}

/* Integration and stress tests */

static void test_all_functions_preserve_samples(void) {
    double samples[] = {8.0, 3.0, 6.0, 1.0, 9.0, 2.0};
    double original[ARRAY_COUNT(samples)];

    size_t count = ARRAY_COUNT(samples);

    memcpy(original, samples, sizeof(samples));

    stats_min(samples, count);
    stats_max(samples, count);
    stats_mean(samples, count);
    stats_median(samples, count);
    stats_stddev(samples, count);

    assert(memcmp(samples, original, sizeof(samples)) == 0);
}

static void test_large_dataset(void) {
    const size_t count = 100000;

    double *samples = malloc(count * sizeof(double));

    assert(samples != NULL);

    for (size_t i = 0; i < count; i++) {
        samples[i] = (double)(count - i);
    }

    double n = (double)count;
    double expected_mean = (n + 1.0) / 2.0;
    double expected_stddev = sqrt((n * n - 1.0) / 12.0);

    assert_close(stats_min(samples, count), 1.0);
    assert_close(stats_max(samples, count), n);
    assert_close(stats_mean(samples, count), expected_mean);
    assert_close(stats_median(samples, count), expected_mean);
    assert_close(stats_stddev(samples, count), expected_stddev);

    free(samples);
}

static void test_repeated_median(void) {
    double samples[] = {9.0, 3.0, 7.0, 1.0, 5.0};
    size_t count = ARRAY_COUNT(samples);

    for (size_t i = 0; i < 10000; i++) {
        assert_close(stats_median(samples, count), 5.0);
    }
}

static void test_benchmark_samples(void) {
    double samples[] = {
        7100000.0,
        7300000.0,
        7200000.0,
        7400000.0,
        7100000.0,
        7300000.0,
        21800000.0,
        7200000.0,
        7400000.0,
        7200000.0
    };

    size_t count = ARRAY_COUNT(samples);

    assert_close(stats_min(samples, count), 7100000.0);
    assert_close(stats_max(samples, count), 21800000.0);
    assert_close(stats_mean(samples, count), 8700000.0);
    assert_close(stats_median(samples, count), 7250000.0);

    assert(stats_stddev(samples, count) > 0.0);
}

int main(void) {
    test_null_samples();
    test_empty_samples();

    test_single_sample();
    test_two_samples();
    test_identical_samples();
    test_zero_samples();
    test_ascending_samples();
    test_descending_samples();
    test_unsorted_samples();

    test_extrema_positions();
    test_fractional_extrema();

    test_fractional_mean();
    test_mean_first_element();
    test_mean_overflow();

    test_odd_median();
    test_even_median();
    test_fractional_median();
    test_duplicate_median();
    test_median_with_outlier();
    test_median_preserves_samples();
    test_median_const_samples();
    test_median_allocation_overflow();
    test_median_large_values();

    test_known_distribution();
    test_fractional_stddev();
    test_stddev_translation();
    test_stddev_scaling();
    test_stddev_large_offset();
    test_stddev_mean_overflow();
    test_stddev_squared_overflow();

    test_all_functions_preserve_samples();
    test_large_dataset();
    test_repeated_median();
    test_benchmark_samples();

    printf("All 34 statistics tests passed.\n");

    return 0;
}

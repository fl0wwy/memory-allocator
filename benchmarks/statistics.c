/*
 * statistics.c
 *
 * Implements statistical aggregation of benchmark measurements,
 * including minimum, maximum, arithmetic mean, median and
 * population standard deviation.
 *
 * All calculations operate on finite, nonnegative samples
 * without modifying the original dataset.
 *
 * Statistical calculations are intended to run outside the
 * measured benchmark workload.
 */

#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <math.h>
#include "statistics.h"

/*
 * Finds the minimum sample through a linear traversal.
 */
double stats_min(const double *samples, size_t count) {
    if (samples == NULL || count == 0) { return -1.0; }

    double min = samples[0];

    for (size_t i = 1; i < count; i++) {
        if (samples[i] < min) { min = samples[i]; }
    }

    return min;
}

/*
 * Finds the maximum sample through a linear traversal.
 */
double stats_max(const double *samples, size_t count) {
    if (samples == NULL || count == 0) { return -1.0; }

    double max = samples[0];

    for (size_t i = 1; i < count; i++) {
        if (samples[i] > max) { max = samples[i]; }
    }

    return max;
}

/*
 * Calculates the arithmetic mean by accumulating all samples
 * and dividing their sum by the sample count.
 */
double stats_mean(const double *samples, size_t count) {
    if (samples == NULL || count == 0) { return -1.0; }

    double sum = 0.0;

    for (size_t i = 0; i < count; i++) {
        sum += samples[i];
    }

    // Reject nonfinite accumulation results.
    if (!isfinite(sum)) { return -1.0; }

    return sum / count;
}

/*
 * Compares two finite double values in ascending order.
 *
 * Returns a negative value, zero or a positive value according
 * to whether the first value is smaller than, equal to or
 * greater than the second value.
 *
 * Used internally by qsort().
 */
static int compare_asc(const void *a, const void *b) {
    double double_a = *(const double *)a;
    double double_b = *(const double *)b;

    return (double_a > double_b) - (double_a < double_b);
}

/*
 * Calculates the median using a sorted temporary copy of
 * the sample array.
 *
 * Preserving the original sample order allows subsequent
 * analysis of measurements in their execution order.
 */
double stats_median(const double *samples, size_t count) {
    if (samples == NULL || count == 0) { return -1.0; }

    // Prevent overflow when calculating the allocation size.
    if (count > SIZE_MAX / sizeof(double)) { return -1.0; }

    double *temp = malloc(count * sizeof(double));

    if (temp == NULL) { return -1.0; }

    // Copy and sort the samples without modifying the original array.
    memcpy(temp, samples, count * sizeof(double));

    qsort(temp, count, sizeof(double), compare_asc);

    double median;

    /*
     * Even-sized datasets require averaging the two middle
     * elements. Dividing before adding avoids overflow when
     * both elements contain large finite values.
     *
     * Odd-sized datasets have a single middle element.
     */
    if (count % 2 == 0) { median = temp[count / 2 - 1] / 2.0 + temp[count / 2] / 2.0; }
    else { median = temp[count / 2]; }

    free(temp);

    return median;
}

/*
 * Calculates population standard deviation using a two-pass
 * algorithm.
 *
 * The first pass calculates the arithmetic mean. The second
 * accumulates the squared deviations from that mean.
 *
 * This approach avoids the cancellation associated with
 * calculating variance as the difference between the mean
 * of squared samples and the squared arithmetic mean.
 */
double stats_stddev(const double *samples, size_t count) {
    double mean = stats_mean(samples, count);

    if (mean == -1.0) { return -1.0; }

    double squared_deviations_sum = 0;

    for (size_t i = 0; i < count; i++) {
        double deviation = samples[i] - mean;

        squared_deviations_sum += deviation * deviation;
    }

    // Reject nonfinite accumulation results.
    if (!isfinite(squared_deviations_sum)) { return -1.0; }

    // Calculate the population variance and return its square root.
    return sqrt(squared_deviations_sum / count);
}

#ifndef STATISTICS_H
#define STATISTICS_H

#include <stddef.h>

/*
 * Statistical utilities for benchmark measurements.
 *
 * All functions operate on arrays of finite, nonnegative
 * floating-point samples and preserve the original sample data.
 *
 * The count parameter specifies the number of samples, not
 * the size of the array in bytes.
 *
 * All functions return -1.0 for NULL or empty sample arrays.
 * Individual functions may also report additional failures.
 */

/*
 * Returns the smallest value in the sample array.
 *
 * Time complexity: O(n).
 * Auxiliary space complexity: O(1).
 */
double stats_min(const double *samples, size_t count);

/*
 * Returns the largest value in the sample array.
 *
 * Time complexity: O(n).
 * Auxiliary space complexity: O(1).
 */
double stats_max(const double *samples, size_t count);

/*
 * Returns the arithmetic mean of the samples.
 *
 * Returns -1.0 if the accumulated sum is not finite.
 *
 * Time complexity: O(n).
 * Auxiliary space complexity: O(1).
 */
double stats_mean(const double *samples, size_t count);

/*
 * Returns the median of the samples.
 *
 * For an odd sample count, the median is the middle element
 * of the sorted dataset. For an even sample count, it is the
 * arithmetic mean of the two middle elements.
 *
 * A temporary copy is allocated and sorted to preserve the
 * original ordering of the samples.
 *
 * Returns -1.0 if the required allocation size overflows
 * or the temporary allocation fails.
 *
 * Typical time complexity: O(n log n).
 * Auxiliary space complexity: O(n), excluding any additional
 * storage required by the standard library sorting implementation.
 */
double stats_median(const double *samples, size_t count);

/*
 * Returns the population standard deviation of the samples.
 *
 * Calculates the square root of the mean squared deviation
 * from the arithmetic mean.
 *
 * Returns -1.0 if the mean calculation fails or the accumulated
 * squared deviations are not finite.
 *
 * Time complexity: O(n).
 * Auxiliary space complexity: O(1).
 */
double stats_stddev(const double *samples, size_t count);

#endif

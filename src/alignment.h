#ifndef ALIGNMENT_H
#define ALIGNMENT_H

#include <stddef.h>
#include <stdbool.h>

/*
 * Memory alignment utilities.
 *
 * Provides constant-time operations for checking alignment,
 * rounding numerical addresses and sizes, and calculating
 * alignment padding.
 *
 * Supported alignment values are nonzero powers of two.
 *
 * Boolean alignment operations return true on success and
 * false on failure. Failed rounding operations leave the
 * original value unchanged.
 */

/*
 * Returns the base-2 logarithm of a nonzero power of two.
 *
 * The argument must be an unsigned integer of a supported type
 * and must be a nonzero power of two.
 *
 * Uses GCC/Clang trailing-zero intrinsics.
 */
 #define LOG2_POW2(n) _Generic((n), \
    unsigned int:       __builtin_ctz(n), \
    unsigned long:      __builtin_ctzl(n), \
    unsigned long long: __builtin_ctzll(n) \
)

/*
 * Determines whether num is a nonzero power of two.
 *
 * Returns true if num is a power of two, false otherwise.
 */
bool is_power_of_two(size_t num);

/*
 * Rounds num up to the nearest power of two.
 *
 * Returns 1 if num is zero.
 * Returns zero if the result would exceed SIZE_MAX.
 * Already valid powers of two remain unchanged.
 */
size_t next_power_of_two(size_t num);

/*
 * Rounds num down to the nearest power of two.
 *
 * Returns zero if num is zero.
 * Already valid powers of two remain unchanged.
 */
size_t prev_power_of_two(size_t num);

/*
 * Determines whether address is aligned to bytes.
 *
 * Returns true if address satisfies the requested alignment.
 * Returns false if the address is unaligned or the alignment
 * is invalid.
 */
bool is_aligned(size_t address, size_t bytes);

/*
 * Rounds the supplied value down to the nearest multiple
 * of bytes.
 *
 * Already aligned values remain unchanged.
 *
 * Returns true on success.
 * Returns false if address is NULL or bytes is not a
 * nonzero power of two.
 */
bool align_down(size_t *address, size_t bytes);

/*
 * Rounds the supplied value up to the nearest multiple
 * of bytes.
 *
 * Already aligned values remain unchanged.
 *
 * Returns true on success.
 * Returns false if address is NULL, bytes is not a nonzero
 * power of two, or the aligned value exceeds SIZE_MAX.
 */
bool align_up(size_t *address, size_t bytes);

/*
 * Calculates the number of bytes required to advance address
 * to the nearest alignment boundary at or above it.
 *
 * bytes must be a nonzero power of two.
 * The caller is responsible for validating this requirement.
 *
 * Returns a value in the range [0, bytes - 1].
 * Returns zero if address is already aligned.
 *
 * The returned padding may be representable even when adding
 * it to address would cause unsigned integer overflow.
 */
size_t alignment_padding(size_t address, size_t bytes);

#endif
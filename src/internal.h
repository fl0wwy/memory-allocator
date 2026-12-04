#ifndef INTERNAL_H
#define INTERNAL_H

/*
 * internal.h
 *
 * Common internal macros and constants shared by allocator
 * implementations. Not intended for use by library consumers.
 */

#include <stdint.h>
#include <stddef.h>

// Returns the smaller or larger of two values, respectively.
// Arguments must not contain side effects.
#define MIN(a, b) (((a) < (b)) ? (a) : (b))
#define MAX(a, b) (((a) > (b)) ? (a) : (b))

// Determines whether adding two size_t values would overflow.
#define ADD_OVERFLOWS(a, b) ((a) > SIZE_MAX - (b))

// Default alignment suitable for fundamental C types.
#define ALIGNMENT (_Alignof(max_align_t))

#define NEXT_POW2(x) ( \
    ((x) <= 1) ? 1 : ( \
        (((size_t)(x) - 1) | \
        (((size_t)(x) - 1) >> 1) | \
        (((size_t)(x) - 1) >> 2) | \
        (((size_t)(x) - 1) >> 4) | \
        (((size_t)(x) - 1) >> 8) | \
        (((size_t)(x) - 1) >> 16)) + 1 \
    ) \
)

#endif // INTERNAL_H
/*
 * alignment.c
 *
 * Implements power-of-two alignment operations using integer
 * arithmetic and bitwise masks.
 *
 * These utilities are independent of the underlying operating
 * system and are shared by the library's memory allocators.
 */

#include "alignment.h"
#include <stdint.h>
#include <limits.h>

bool is_power_of_two(size_t num) {
    return (num != 0) && (num & (num - 1)) == 0;
}

size_t next_power_of_two(size_t num) {
    const size_t max_pow2 = (SIZE_MAX >> 1) + 1;

    if (num <= 1) return 1;
    if (num > max_pow2) return 0; // Overflow guard

    num--;
    for (size_t shift = 1; shift < sizeof(size_t) * CHAR_BIT; shift <<= 1) {
        num |= num >> shift;
    }
    return num + 1;
}

size_t prev_power_of_two(size_t num) {
    if (num == 0) return 0;

    for (size_t shift = 1; shift < sizeof(size_t) * CHAR_BIT; shift <<= 1) {
        num |= num >> shift;
    }
    return num - (num >> 1);
}

bool is_aligned(size_t address, size_t bytes) {
    return is_power_of_two(bytes) && (address & (bytes - 1)) == 0;
}

bool align_down(size_t *address, size_t bytes) {
    if (!is_power_of_two(bytes) || address == NULL) { return false; }

    *address &= ~(bytes - 1);

    return true;
}

bool align_up(size_t *address, size_t bytes) {
    if (address == NULL || !is_power_of_two(bytes)) { return false; }

    /* Prevent unsigned overflow before rounding upward. */
    if (*address > SIZE_MAX - (bytes - 1)) { return false; }

    *address += bytes - 1;

    return align_down(address, bytes);
}

size_t alignment_padding(size_t address, size_t bytes) {
    /* The final mask reduces a full alignment unit to zero. */
    return (bytes - (address & (bytes - 1))) & (bytes - 1);
}
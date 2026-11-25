/*
 * test_alignment.c
 *
 * Tests alignment utilities for correctness, invalid inputs,
 * integer overflow and mathematical consistency.
 */

#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>

#include "alignment.h"

#define CHECK(condition)                                      \
    do {                                                      \
        if (!(condition)) {                                   \
            fprintf(stderr,                                   \
                    "[FAIL] %s:%d: %s\n",                      \
                    __FILE__, __LINE__, #condition);           \
            exit(EXIT_FAILURE);                               \
        }                                                     \
    } while (0)


static void test_power_of_two(void) {
    size_t value;

    CHECK(!is_power_of_two(0));
    CHECK(is_power_of_two(1));
    CHECK(is_power_of_two(2));
    CHECK(is_power_of_two(4));
    CHECK(is_power_of_two(8));
    CHECK(is_power_of_two(4096));

    CHECK(!is_power_of_two(3));
    CHECK(!is_power_of_two(7));
    CHECK(!is_power_of_two(24));
    CHECK(!is_power_of_two(4095));
    CHECK(!is_power_of_two(SIZE_MAX));

    /* Test every representable power of two. */
    for (value = 1; value != 0; value <<= 1) {
        CHECK(is_power_of_two(value));

        if (value > 2) {
            CHECK(!is_power_of_two(value - 1));
            CHECK(!is_power_of_two(value + 1));
        }
    }

    puts("[PASS] Power of two");
}


static void test_is_aligned(void) {
    CHECK(is_aligned(0, 8));
    CHECK(is_aligned(1, 1));
    CHECK(is_aligned(8, 8));
    CHECK(is_aligned(24, 8));
    CHECK(is_aligned(32, 16));
    CHECK(is_aligned(4096, 4096));

    CHECK(!is_aligned(7, 8));
    CHECK(!is_aligned(9, 8));
    CHECK(!is_aligned(27, 8));
    CHECK(!is_aligned(48, 32));

    CHECK(is_aligned(SIZE_MAX, 1));
    CHECK(!is_aligned(SIZE_MAX, 8));

    /* Invalid alignments. */
    CHECK(!is_aligned(0, 0));
    CHECK(!is_aligned(24, 0));
    CHECK(!is_aligned(24, 3));
    CHECK(!is_aligned(24, 6));

    puts("[PASS] Alignment check");
}


static void test_align_down(void) {
    size_t value;

    value = 27;
    CHECK(align_down(&value, 8));
    CHECK(value == 24);

    value = 32;
    CHECK(align_down(&value, 8));
    CHECK(value == 32);

    value = 7;
    CHECK(align_down(&value, 8));
    CHECK(value == 0);

    value = 5000;
    CHECK(align_down(&value, 4096));
    CHECK(value == 4096);

    value = 0;
    CHECK(align_down(&value, 16));
    CHECK(value == 0);

    value = SIZE_MAX;
    CHECK(align_down(&value, 1));
    CHECK(value == SIZE_MAX);

    value = SIZE_MAX;
    CHECK(align_down(&value, 8));
    CHECK(value == SIZE_MAX - 7);

    puts("[PASS] Align down");
}


static void test_align_up(void) {
    size_t value;

    value = 27;
    CHECK(align_up(&value, 8));
    CHECK(value == 32);

    value = 32;
    CHECK(align_up(&value, 8));
    CHECK(value == 32);

    value = 1;
    CHECK(align_up(&value, 8));
    CHECK(value == 8);

    value = 5000;
    CHECK(align_up(&value, 4096));
    CHECK(value == 8192);

    value = 0;
    CHECK(align_up(&value, 16));
    CHECK(value == 0);

    value = SIZE_MAX;
    CHECK(align_up(&value, 1));
    CHECK(value == SIZE_MAX);

    value = SIZE_MAX - 7;
    CHECK(align_up(&value, 8));
    CHECK(value == SIZE_MAX - 7);

    puts("[PASS] Align up");
}


static void test_padding(void) {
    CHECK(alignment_padding(0, 8) == 0);
    CHECK(alignment_padding(1, 8) == 7);
    CHECK(alignment_padding(5, 8) == 3);
    CHECK(alignment_padding(7, 8) == 1);
    CHECK(alignment_padding(8, 8) == 0);
    CHECK(alignment_padding(9, 8) == 7);
    CHECK(alignment_padding(27, 8) == 5);
    CHECK(alignment_padding(32, 16) == 0);
    CHECK(alignment_padding(5000, 4096) == 3192);

    CHECK(alignment_padding(SIZE_MAX, 1) == 0);
    CHECK(alignment_padding(SIZE_MAX, 8) == 1);

    puts("[PASS] Alignment padding");
}


static void test_invalid_arguments(void) {
    size_t value = 27;

    CHECK(!align_down(NULL, 8));
    CHECK(!align_up(NULL, 8));

    CHECK(!align_down(&value, 0));
    CHECK(value == 27);

    CHECK(!align_down(&value, 3));
    CHECK(value == 27);

    CHECK(!align_up(&value, 0));
    CHECK(value == 27);

    CHECK(!align_up(&value, 3));
    CHECK(value == 27);

    CHECK(!align_up(&value, SIZE_MAX));
    CHECK(value == 27);

    puts("[PASS] Invalid arguments and state preservation");
}


static void test_overflow(void) {
    size_t value;

    value = SIZE_MAX;
    CHECK(!align_up(&value, 8));
    CHECK(value == SIZE_MAX);

    value = SIZE_MAX - 6;
    CHECK(!align_up(&value, 8));
    CHECK(value == SIZE_MAX - 6);

    /* Largest address representable with 8-byte alignment. */
    value = SIZE_MAX - 7;
    CHECK(align_up(&value, 8));
    CHECK(value == SIZE_MAX - 7);

    /* Rounding up to the largest aligned address is valid. */
    value = SIZE_MAX - 8;
    CHECK(align_up(&value, 8));
    CHECK(value == SIZE_MAX - 7);

    puts("[PASS] Overflow protection");
}


static void test_maximum_alignment(void) {
    size_t alignment = (SIZE_MAX / 2) + 1;
    size_t value;

    CHECK(is_power_of_two(alignment));

    value = 1;
    CHECK(align_up(&value, alignment));
    CHECK(value == alignment);

    value = alignment;
    CHECK(align_up(&value, alignment));
    CHECK(value == alignment);

    value = alignment + 1;
    CHECK(!align_up(&value, alignment));
    CHECK(value == alignment + 1);

    value = SIZE_MAX;
    CHECK(align_down(&value, alignment));
    CHECK(value == alignment);

    CHECK(alignment_padding(1, alignment) == alignment - 1);
    CHECK(alignment_padding(alignment, alignment) == 0);
    CHECK(alignment_padding(SIZE_MAX, alignment) == 1);

    puts("[PASS] Maximum representable alignment");
}


static void test_exhaustive(void) {
    size_t address;
    size_t alignment;
    size_t down;
    size_t up;
    size_t padding;
    size_t remainder;
    size_t expected_down;
    size_t expected_up;
    size_t expected_padding;
    size_t count = 0;

    for (alignment = 1; alignment <= 4096; alignment <<= 1) {
        for (address = 0; address <= 65535; address++) {

            /* Independent arithmetic reference calculations. */
            remainder = address % alignment;

            expected_down = address - remainder;

            expected_padding = remainder == 0
                ? 0
                : alignment - remainder;

            expected_up = address + expected_padding;

            down = address;
            up = address;

            CHECK(align_down(&down, alignment));
            CHECK(align_up(&up, alignment));

            padding = alignment_padding(address, alignment);

            CHECK(down == expected_down);
            CHECK(up == expected_up);
            CHECK(padding == expected_padding);

            CHECK(is_aligned(address, alignment)
                  == (remainder == 0));

            /* Mathematical invariants. */
            CHECK(is_aligned(down, alignment));
            CHECK(is_aligned(up, alignment));

            CHECK(down <= address);
            CHECK(up >= address);

            CHECK(address - down < alignment);
            CHECK(up - address < alignment);

            CHECK(padding < alignment);
            CHECK(address + padding == up);

            count++;
        }
    }

    printf("[PASS] Exhaustive comparison (%zu cases)\n", count);
}


int main(void) {
    puts("Running alignment tests...\n");

    test_power_of_two();
    test_is_aligned();
    test_align_down();
    test_align_up();
    test_padding();
    test_invalid_arguments();
    test_overflow();
    test_maximum_alignment();
    test_exhaustive();

    puts("\nAll alignment tests passed.");

    return EXIT_SUCCESS;
}
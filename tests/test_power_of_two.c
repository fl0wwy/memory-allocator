#include <assert.h>
#include <stdio.h>
#include <stdint.h>
#include <stddef.h>
#include <limits.h>
#include "alignment.h"

#define SIZE_BITS (sizeof(size_t) * CHAR_BIT)
#define MAX_POWER_OF_TWO ((SIZE_MAX >> 1) + 1)

#define RUN_TEST(test) do { \
    test(); \
    printf("[PASS] %s\n", #test); \
} while (0)

/* Independent arithmetic implementation for comparison. */
static size_t reference_next_power_of_two(size_t num) {
    size_t result = 1;

    while (result < num) {
        if (result > SIZE_MAX / 2) { return 0; }

        result *= 2;
    }

    return result;
}

/* Independent arithmetic implementation for comparison. */
static size_t reference_prev_power_of_two(size_t num) {
    if (num == 0) { return 0; }

    size_t result = 1;

    while (result <= num / 2) {
        result *= 2;
    }

    return result;
}

static void test_next_zero_and_one(void) {
    assert(next_power_of_two(0) == 1);
    assert(next_power_of_two(1) == 1);
}

static void test_prev_zero_and_one(void) {
    assert(prev_power_of_two(0) == 0);
    assert(prev_power_of_two(1) == 1);
}

static void test_next_known_values(void) {
    assert(next_power_of_two(2) == 2);
    assert(next_power_of_two(3) == 4);
    assert(next_power_of_two(5) == 8);
    assert(next_power_of_two(7) == 8);
    assert(next_power_of_two(9) == 16);
    assert(next_power_of_two(17) == 32);
    assert(next_power_of_two(37) == 64);
    assert(next_power_of_two(100) == 128);
    assert(next_power_of_two(1000) == 1024);
}

static void test_prev_known_values(void) {
    assert(prev_power_of_two(2) == 2);
    assert(prev_power_of_two(3) == 2);
    assert(prev_power_of_two(5) == 4);
    assert(prev_power_of_two(7) == 4);
    assert(prev_power_of_two(9) == 8);
    assert(prev_power_of_two(17) == 16);
    assert(prev_power_of_two(37) == 32);
    assert(prev_power_of_two(100) == 64);
    assert(prev_power_of_two(1000) == 512);
}

static void test_exact_powers_of_two(void) {
    for (size_t i = 0; i < SIZE_BITS; i++) {
        size_t power = (size_t)1 << i;

        assert(next_power_of_two(power) == power);
        assert(prev_power_of_two(power) == power);
    }
}

static void test_next_boundaries(void) {
    for (size_t i = 1; i < SIZE_BITS; i++) {
        size_t power = (size_t)1 << i;

        assert(next_power_of_two(power - 1) == reference_next_power_of_two(power - 1));
        assert(next_power_of_two(power) == power);
        assert(next_power_of_two(power + 1) == reference_next_power_of_two(power + 1));
    }
}

static void test_prev_boundaries(void) {
    for (size_t i = 1; i < SIZE_BITS; i++) {
        size_t power = (size_t)1 << i;

        assert(prev_power_of_two(power - 1) == power / 2);
        assert(prev_power_of_two(power) == power);
        assert(prev_power_of_two(power + 1) == power);
    }
}

static void test_next_overflow(void) {
    assert(next_power_of_two(MAX_POWER_OF_TWO) == MAX_POWER_OF_TWO);
    assert(next_power_of_two(MAX_POWER_OF_TWO + 1) == 0);
    assert(next_power_of_two(SIZE_MAX - 1) == 0);
    assert(next_power_of_two(SIZE_MAX) == 0);
}

static void test_prev_maximum(void) {
    assert(prev_power_of_two(MAX_POWER_OF_TWO) == MAX_POWER_OF_TWO);
    assert(prev_power_of_two(MAX_POWER_OF_TWO + 1) == MAX_POWER_OF_TWO);
    assert(prev_power_of_two(SIZE_MAX - 1) == MAX_POWER_OF_TWO);
    assert(prev_power_of_two(SIZE_MAX) == MAX_POWER_OF_TWO);
}

static void test_exhaustive_small_values(void) {
    for (size_t num = 0; num < 65536; num++) {
        assert(next_power_of_two(num) == reference_next_power_of_two(num));
        assert(prev_power_of_two(num) == reference_prev_power_of_two(num));
    }
}

static void test_rounding_invariants(void) {
    for (size_t num = 1; num < 65536; num++) {
        size_t next = next_power_of_two(num);
        size_t prev = prev_power_of_two(num);

        assert(is_power_of_two(next));
        assert(is_power_of_two(prev));

        assert(prev <= num);
        assert(next >= num);

        if (is_power_of_two(num)) {
            assert(next == num);
            assert(prev == num);
        }
        else {
            assert(next == prev * 2);
        }
    }
}

static void test_log2_known_values(void) {
    assert(LOG2_POW2(1u) == 0);
    assert(LOG2_POW2(2u) == 1);
    assert(LOG2_POW2(4u) == 2);
    assert(LOG2_POW2(8u) == 3);
    assert(LOG2_POW2(16u) == 4);
    assert(LOG2_POW2(32u) == 5);
    assert(LOG2_POW2(1024u) == 10);
}

static void test_log2_unsigned_int(void) {
    for (size_t i = 0; i < sizeof(unsigned int) * CHAR_BIT; i++) {
        unsigned int value = 1u << i;

        assert((size_t)LOG2_POW2(value) == i);
    }
}

static void test_log2_unsigned_long(void) {
    for (size_t i = 0; i < sizeof(unsigned long) * CHAR_BIT; i++) {
        unsigned long value = 1ul << i;

        assert((size_t)LOG2_POW2(value) == i);
    }
}

static void test_log2_unsigned_long_long(void) {
    for (size_t i = 0; i < sizeof(unsigned long long) * CHAR_BIT; i++) {
        unsigned long long value = 1ull << i;

        assert((size_t)LOG2_POW2(value) == i);
    }
}

static void test_log2_size_t(void) {
    for (size_t i = 0; i < SIZE_BITS; i++) {
        size_t value = (size_t)1 << i;

        assert((size_t)LOG2_POW2(value) == i);
    }
}

static void test_log2_order_calculation(void) {
    size_t min_block_size = 32;

    for (size_t order = 0; order < SIZE_BITS - 5; order++) {
        size_t block_size = min_block_size << order;

        assert((size_t)LOG2_POW2(block_size / min_block_size) == order);
    }
}

static void test_randomized_values(void) {
    uint64_t state = UINT64_C(0x123456789ABCDEF0);

    for (size_t i = 0; i < 100000; i++) {
        state = state * UINT64_C(6364136223846793005) + UINT64_C(1);

        size_t num = (size_t)state;

        assert(next_power_of_two(num) == reference_next_power_of_two(num));
        assert(prev_power_of_two(num) == reference_prev_power_of_two(num));
    }
}

int main(void) {
    printf("Running power-of-two utility tests...\n\n");

    RUN_TEST(test_next_zero_and_one);
    RUN_TEST(test_prev_zero_and_one);
    RUN_TEST(test_next_known_values);
    RUN_TEST(test_prev_known_values);
    RUN_TEST(test_exact_powers_of_two);
    RUN_TEST(test_next_boundaries);
    RUN_TEST(test_prev_boundaries);
    RUN_TEST(test_next_overflow);
    RUN_TEST(test_prev_maximum);
    RUN_TEST(test_exhaustive_small_values);
    RUN_TEST(test_rounding_invariants);
    RUN_TEST(test_log2_known_values);
    RUN_TEST(test_log2_unsigned_int);
    RUN_TEST(test_log2_unsigned_long);
    RUN_TEST(test_log2_unsigned_long_long);
    RUN_TEST(test_log2_size_t);
    RUN_TEST(test_log2_order_calculation);
    RUN_TEST(test_randomized_values);

    printf("\nAll 18 power-of-two utility tests passed.\n");

    return 0;
}
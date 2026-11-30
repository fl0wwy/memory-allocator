/*
 * test_stack.c
 *
 * Tests stack initialization, allocation, alignment,
 * incremental commitment, LIFO deallocation, exact memory
 * reuse, capacity enforcement and failure handling.
 */

#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>

#include "stack.h"
#include "platform.h"

#define CHECK(condition)                                      \
    do {                                                      \
        if (!(condition)) {                                   \
            fprintf(stderr,                                   \
                    "[FAIL] %s:%d: %s\n",                      \
                    __FILE__, __LINE__, #condition);           \
            exit(EXIT_FAILURE);                               \
        }                                                     \
    } while (0)


static void test_creation(void) {
    size_t page = platform_get_page_size();

    Stack *stack = stack_create(page * 16, page);

    CHECK(stack != NULL);

    stack_destroy(stack);

    /* Capacities requiring page-size rounding. */
    stack = stack_create(page * 4 + 1, page + 1);

    CHECK(stack != NULL);

    stack_destroy(stack);

    /* Full commitment is also supported. */
    stack = stack_create(page * 4, page * 4);

    CHECK(stack != NULL);

    stack_destroy(stack);

    puts("[PASS] Stack creation");
}


static void test_invalid_creation(void) {
    size_t page = platform_get_page_size();

    CHECK(stack_create(0, 0) == NULL);
    CHECK(stack_create(0, page) == NULL);
    CHECK(stack_create(page, 0) == NULL);
    CHECK(stack_create(page, page * 2) == NULL);

    CHECK(stack_create(SIZE_MAX, page) == NULL);
    CHECK(stack_create(page, SIZE_MAX) == NULL);

    puts("[PASS] Invalid creation parameters");
}


static void test_basic_allocation(void) {
    size_t page = platform_get_page_size();

    Stack *stack = stack_create(page * 4, page);

    CHECK(stack != NULL);

    unsigned char *ptr = stack_push(stack, 128);

    CHECK(ptr != NULL);

    memset(ptr, 0xAB, 128);

    for (size_t i = 0; i < 128; i++) {
        CHECK(ptr[i] == 0xAB);
    }

    stack_destroy(stack);

    puts("[PASS] Basic allocation");
}


static void test_alignment(void) {
    size_t page = platform_get_page_size();

    Stack *stack = stack_create(page * 32, page);

    CHECK(stack != NULL);

    for (size_t size = 1; size <= 256; size++) {
        void *ptr = stack_push(stack, size);

        CHECK(ptr != NULL);
        CHECK((uintptr_t)ptr % _Alignof(max_align_t) == 0);
    }

    stack_destroy(stack);

    puts("[PASS] Allocation alignment");
}


static void test_non_overlapping_allocations(void) {
    size_t page = platform_get_page_size();

    Stack *stack = stack_create(page * 4, page);

    CHECK(stack != NULL);

    unsigned char *a = stack_push(stack, 127);
    unsigned char *b = stack_push(stack, 253);
    unsigned char *c = stack_push(stack, 511);

    CHECK(a != NULL);
    CHECK(b != NULL);
    CHECK(c != NULL);

    CHECK((uintptr_t)b >= (uintptr_t)a + 127);
    CHECK((uintptr_t)c >= (uintptr_t)b + 253);

    memset(a, 0xAA, 127);
    memset(b, 0xBB, 253);
    memset(c, 0xCC, 511);

    for (size_t i = 0; i < 127; i++) {
        CHECK(a[i] == 0xAA);
    }

    for (size_t i = 0; i < 253; i++) {
        CHECK(b[i] == 0xBB);
    }

    for (size_t i = 0; i < 511; i++) {
        CHECK(c[i] == 0xCC);
    }

    stack_destroy(stack);

    puts("[PASS] Non-overlapping allocations");
}


static void test_lifo_order(void) {
    size_t page = platform_get_page_size();

    Stack *stack = stack_create(page * 4, page);

    CHECK(stack != NULL);

    void *a = stack_push(stack, 13);
    void *b = stack_push(stack, 57);
    void *c = stack_push(stack, 129);

    CHECK(a != NULL);
    CHECK(b != NULL);
    CHECK(c != NULL);

    uintptr_t address_a = (uintptr_t)a;
    uintptr_t address_b = (uintptr_t)b;
    uintptr_t address_c = (uintptr_t)c;

    stack_pop(stack);

    CHECK((uintptr_t)stack_push(stack, 129) == address_c);

    stack_pop(stack);
    stack_pop(stack);

    CHECK((uintptr_t)stack_push(stack, 57) == address_b);

    stack_pop(stack);
    stack_pop(stack);

    CHECK((uintptr_t)stack_push(stack, 13) == address_a);

    stack_destroy(stack);

    puts("[PASS] LIFO deallocation order");
}


static void test_alignment_padding_recovery(void) {
    size_t page = platform_get_page_size();

    Stack *stack = stack_create(page * 4, page);

    CHECK(stack != NULL);

    /*
     * Odd-sized allocations deliberately introduce
     * alignment padding between allocations.
     */
    void *first = stack_push(stack, 3);

    CHECK(first != NULL);

    void *second = stack_push(stack, 7);

    CHECK(second != NULL);

    uintptr_t expected = (uintptr_t)second;

    /*
     * Repeated allocation and deallocation must not
     * accumulate alignment padding or header overhead.
     */
    for (size_t i = 0; i < 10000; i++) {
        stack_pop(stack);

        void *ptr = stack_push(stack, 7);

        CHECK(ptr != NULL);
        CHECK((uintptr_t)ptr == expected);
    }

    stack_destroy(stack);

    puts("[PASS] Repeated allocation address restoration");
}


static void test_preserve_previous_allocations(void) {
    size_t page = platform_get_page_size();

    Stack *stack = stack_create(page * 4, page);

    CHECK(stack != NULL);

    unsigned char *first = stack_push(stack, 37);
    unsigned char *second = stack_push(stack, 128);

    CHECK(first != NULL);
    CHECK(second != NULL);

    memset(first, 0xAB, 37);
    memset(second, 0xCD, 128);

    stack_pop(stack);

    unsigned char *replacement = stack_push(stack, 256);

    CHECK(replacement != NULL);

    memset(replacement, 0xEF, 256);

    for (size_t i = 0; i < 37; i++) {
        CHECK(first[i] == 0xAB);
    }

    stack_destroy(stack);

    puts("[PASS] Preservation of previous allocations");
}


static void test_incremental_commitment(void) {
    size_t page = platform_get_page_size();

    Stack *stack = stack_create(page * 16, page);

    CHECK(stack != NULL);

    unsigned char *first = stack_push(stack, page);

    CHECK(first != NULL);

    memset(first, 0xAA, page);

    unsigned char *second = stack_push(stack, page * 5);

    CHECK(second != NULL);

    memset(second, 0xBB, page * 5);

    for (size_t i = 0; i < page; i++) {
        CHECK(first[i] == 0xAA);
    }

    for (size_t i = 0; i < page * 5; i++) {
        CHECK(second[i] == 0xBB);
    }

    uintptr_t second_address = (uintptr_t)second;

    stack_pop(stack);

    unsigned char *reused = stack_push(stack, page * 5);

    CHECK(reused != NULL);
    CHECK((uintptr_t)reused == second_address);

    memset(reused, 0xCC, page * 5);

    for (size_t i = 0; i < page; i++) {
        CHECK(first[i] == 0xAA);
    }

    stack_destroy(stack);

    puts("[PASS] Incremental commitment and memory reuse");
}


static void test_non_power_of_two_granularity(void) {
    size_t page = platform_get_page_size();

    Stack *stack = stack_create(page * 10, page * 3);

    CHECK(stack != NULL);

    unsigned char *ptr = stack_push(stack, page * 7);

    CHECK(ptr != NULL);

    memset(ptr, 0xCD, page * 7);

    for (size_t i = 0; i < page * 7; i++) {
        CHECK(ptr[i] == 0xCD);
    }

    stack_destroy(stack);

    puts("[PASS] Non-power-of-two commitment granularity");
}


static void test_partial_final_commitment(void) {
    size_t page = platform_get_page_size();
    size_t capacity = page * 5;

    Stack *stack = stack_create(capacity, page * 2);

    CHECK(stack != NULL);

    /*
     * Determine the first payload's offset using only
     * the public API, without assuming metadata sizes.
     */
    void *probe = stack_push(stack, 1);

    CHECK(probe != NULL);

    size_t offset = (size_t)((uintptr_t)probe - (uintptr_t)stack);

    CHECK(offset < capacity);

    stack_pop(stack);

    size_t available = capacity - offset;

    unsigned char *ptr = stack_push(stack, available);

    CHECK(ptr != NULL);

    memset(ptr, 0xEF, available);

    CHECK(ptr[0] == 0xEF);
    CHECK(ptr[available - 1] == 0xEF);

    CHECK(stack_push(stack, 1) == NULL);

    stack_pop(stack);

    CHECK(stack_push(stack, available) != NULL);

    stack_destroy(stack);

    puts("[PASS] Partial final commitment and exact capacity");
}


static void test_capacity_exhaustion(void) {
    size_t page = platform_get_page_size();

    Stack *stack = stack_create(page * 2, page);

    CHECK(stack != NULL);

    unsigned char *first = stack_push(stack, 64);
    void *second = stack_push(stack, 128);

    CHECK(first != NULL);
    CHECK(second != NULL);

    memset(first, 0xAA, 64);

    uintptr_t second_address = (uintptr_t)second;

    CHECK(stack_push(stack, page * 2) == NULL);

    /*
     * A failed push must not modify the top allocation.
     */
    stack_pop(stack);

    CHECK((uintptr_t)stack_push(stack, 128) == second_address);

    for (size_t i = 0; i < 64; i++) {
        CHECK(first[i] == 0xAA);
    }

    stack_destroy(stack);

    puts("[PASS] Capacity exhaustion and state preservation");
}


static void test_overflow(void) {
    size_t page = platform_get_page_size();

    Stack *stack = stack_create(page * 4, page);

    CHECK(stack != NULL);

    void *ptr = stack_push(stack, 32);

    CHECK(ptr != NULL);

    uintptr_t address = (uintptr_t)ptr;

    CHECK(stack_push(stack, SIZE_MAX) == NULL);
    CHECK(stack_push(stack, SIZE_MAX - 1) == NULL);

    stack_pop(stack);

    CHECK((uintptr_t)stack_push(stack, 32) == address);

    stack_destroy(stack);

    puts("[PASS] Allocation overflow protection");
}


static void test_empty_stack(void) {
    size_t page = platform_get_page_size();

    Stack *stack = stack_create(page * 4, page);

    CHECK(stack != NULL);

    stack_pop(stack);
    stack_pop(stack);

    void *ptr = stack_push(stack, 64);

    CHECK(ptr != NULL);

    uintptr_t address = (uintptr_t)ptr;

    stack_pop(stack);
    stack_pop(stack);
    stack_pop(stack);

    CHECK((uintptr_t)stack_push(stack, 64) == address);

    stack_destroy(stack);

    puts("[PASS] Empty stack protection");
}


static void test_clear(void) {
    size_t page = platform_get_page_size();

    Stack *stack = stack_create(page * 8, page);

    CHECK(stack != NULL);

    void *first = stack_push(stack, 13);

    CHECK(first != NULL);

    uintptr_t address = (uintptr_t)first;

    CHECK(stack_push(stack, page * 3) != NULL);
    CHECK(stack_push(stack, 257) != NULL);

    stack_clear(stack);
    stack_clear(stack);

    /* Clearing must also reset the top allocation. */
    stack_pop(stack);

    CHECK((uintptr_t)stack_push(stack, 13) == address);

    stack_pop(stack);

    CHECK((uintptr_t)stack_push(stack, 13) == address);

    stack_destroy(stack);

    puts("[PASS] Stack clearing and memory reuse");
}


static void test_invalid_arguments(void) {
    size_t page = platform_get_page_size();

    Stack *stack = stack_create(page * 4, page);

    CHECK(stack != NULL);

    void *ptr = stack_push(stack, 64);

    CHECK(ptr != NULL);

    uintptr_t address = (uintptr_t)ptr;

    CHECK(stack_push(NULL, 64) == NULL);
    CHECK(stack_push(stack, 0) == NULL);

    stack_pop(stack);

    CHECK((uintptr_t)stack_push(stack, 64) == address);

    stack_pop(NULL);
    stack_clear(NULL);
    stack_destroy(NULL);

    stack_destroy(stack);

    puts("[PASS] NULL arguments and zero-size allocations");
}


#define STRESS_COUNT 10000

static void test_stress(void) {
    size_t page = platform_get_page_size();

    Stack *stack = stack_create(page * 1024, page * 3);

    CHECK(stack != NULL);

    unsigned char *allocations[STRESS_COUNT];
    uintptr_t addresses[STRESS_COUNT];
    size_t sizes[STRESS_COUNT];

    /* Populate the stack with differently sized allocations. */
    for (size_t i = 0; i < STRESS_COUNT; i++) {
        sizes[i] = (i % 257) + 1;

        allocations[i] = stack_push(stack, sizes[i]);

        CHECK(allocations[i] != NULL);

        addresses[i] = (uintptr_t)allocations[i];

        CHECK(addresses[i] % _Alignof(max_align_t) == 0);

        if (i > 0) {
            CHECK(addresses[i] >= addresses[i - 1] + sizes[i - 1]);
        }

        memset(allocations[i], (unsigned char)(i % 251), sizes[i]);
    }

    /*
     * Verify every allocation in reverse order and
     * confirm that popping restores its exact address.
     */
    for (size_t i = STRESS_COUNT; i > 0; i--) {
        size_t index = i - 1;

        unsigned char expected = (unsigned char)(index % 251);

        for (size_t j = 0; j < sizes[index]; j++) {
            CHECK(allocations[index][j] == expected);
        }

        stack_pop(stack);

        void *reused = stack_push(stack, sizes[index]);

        CHECK(reused != NULL);
        CHECK((uintptr_t)reused == addresses[index]);

        stack_pop(stack);
    }

    /* The entire allocation sequence has been reclaimed. */
    stack_pop(stack);

    CHECK((uintptr_t)stack_push(stack, sizes[0]) == addresses[0]);

    stack_destroy(stack);

    printf("[PASS] Stress test (%d allocations)\n", STRESS_COUNT);
}


int main(void) {
    puts("Running stack tests...\n");

    test_creation();
    test_invalid_creation();
    test_basic_allocation();
    test_alignment();
    test_non_overlapping_allocations();
    test_lifo_order();
    test_alignment_padding_recovery();
    test_preserve_previous_allocations();
    test_incremental_commitment();
    test_non_power_of_two_granularity();
    test_partial_final_commitment();
    test_capacity_exhaustion();
    test_overflow();
    test_empty_stack();
    test_clear();
    test_invalid_arguments();
    test_stress();

    puts("\nAll stack tests passed.");

    return EXIT_SUCCESS;
}
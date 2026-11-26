/*
 * test_arena.c
 *
 * Tests arena initialization, allocation, alignment,
 * incremental commitment, capacity enforcement, rollback,
 * zero initialization and failure handling.
 */

#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>

#include "arena.h"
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

    Arena *arena = arena_create(page * 16, page);

    CHECK(arena != NULL);
    CHECK(arena_get_position(arena) > 0);
    CHECK(arena_get_position(arena) < page);

    arena_destroy(arena);

    /* Capacities that require page rounding. */
    arena = arena_create(page * 4 + 1, page + 1);

    CHECK(arena != NULL);

    arena_destroy(arena);

    puts("[PASS] Arena creation");
}


static void test_invalid_creation(void) {
    size_t page = platform_get_page_size();

    CHECK(arena_create(0, 0) == NULL);
    CHECK(arena_create(0, page) == NULL);
    CHECK(arena_create(page, 0) == NULL);
    CHECK(arena_create(page, page * 2) == NULL);

    CHECK(arena_create(SIZE_MAX, page) == NULL);
    CHECK(arena_create(page, SIZE_MAX) == NULL);

    puts("[PASS] Invalid creation parameters");
}


static void test_basic_allocation(void) {
    size_t page = platform_get_page_size();

    Arena *arena = arena_create(page * 4, page);

    CHECK(arena != NULL);

    size_t initial_pos = arena_get_position(arena);

    unsigned char *ptr = arena_push(arena, 128, false);

    CHECK(ptr != NULL);
    CHECK(arena_get_position(arena) >= initial_pos + 128);

    memset(ptr, 0xAB, 128);

    for (size_t i = 0; i < 128; i++) {
        CHECK(ptr[i] == 0xAB);
    }

    arena_destroy(arena);

    puts("[PASS] Basic allocation");
}


static void test_alignment(void) {
    size_t page = platform_get_page_size();

    Arena *arena = arena_create(page * 32, page);

    CHECK(arena != NULL);

    for (size_t size = 1; size <= 256; size++) {
        void *ptr = arena_push(arena, size, false);

        CHECK(ptr != NULL);
        CHECK((uintptr_t)ptr % _Alignof(max_align_t) == 0);
    }

    arena_destroy(arena);

    puts("[PASS] Allocation alignment");
}


static void test_non_overlapping_allocations(void) {
    size_t page = platform_get_page_size();

    Arena *arena = arena_create(page * 4, page);

    CHECK(arena != NULL);

    unsigned char *a = arena_push(arena, 127, false);
    unsigned char *b = arena_push(arena, 253, false);
    unsigned char *c = arena_push(arena, 511, false);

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

    arena_destroy(arena);

    puts("[PASS] Non-overlapping allocations");
}


static void test_incremental_commitment(void) {
    size_t page = platform_get_page_size();

    Arena *arena = arena_create(page * 16, page);

    CHECK(arena != NULL);

    /*
     * The first allocation crosses the initial commitment
     * boundary because metadata also occupies memory.
     */
    unsigned char *first = arena_push(arena, page, false);

    CHECK(first != NULL);

    memset(first, 0xAA, page);

    /* Requires several additional commitment increments. */
    unsigned char *second = arena_push(arena, page * 5, false);

    CHECK(second != NULL);

    memset(second, 0xBB, page * 5);

    /* Earlier allocations must survive commitment growth. */
    for (size_t i = 0; i < page; i++) {
        CHECK(first[i] == 0xAA);
    }

    for (size_t i = 0; i < page * 5; i++) {
        CHECK(second[i] == 0xBB);
    }

    arena_destroy(arena);

    puts("[PASS] Incremental commitment and pointer stability");
}


static void test_non_power_of_two_granularity(void) {
    size_t page = platform_get_page_size();

    Arena *arena = arena_create(page * 10, page * 3);

    CHECK(arena != NULL);

    unsigned char *ptr = arena_push(arena, page * 7, false);

    CHECK(ptr != NULL);

    memset(ptr, 0xCD, page * 7);

    for (size_t i = 0; i < page * 7; i++) {
        CHECK(ptr[i] == 0xCD);
    }

    arena_destroy(arena);

    puts("[PASS] Non-power-of-two commitment granularity");
}


static void test_partial_final_commitment(void) {
    size_t page = platform_get_page_size();
    size_t capacity = page * 5;

    /*
     * Commitment grows in increments of two pages.
     * The final increment must be clamped to one page.
     */
    Arena *arena = arena_create(capacity, page * 2);

    CHECK(arena != NULL);

    size_t pos = arena_get_position(arena);
    size_t alignment = _Alignof(max_align_t);

    size_t remainder = pos % alignment;
    size_t padding = remainder == 0
        ? 0
        : alignment - remainder;

    size_t available = capacity - pos - padding;

    unsigned char *ptr = arena_push(arena, available, false);

    CHECK(ptr != NULL);
    CHECK(arena_get_position(arena) == capacity);

    memset(ptr, 0xEF, available);

    CHECK(ptr[0] == 0xEF);
    CHECK(ptr[available - 1] == 0xEF);

    CHECK(arena_push(arena, 1, false) == NULL);
    CHECK(arena_get_position(arena) == capacity);

    arena_destroy(arena);

    puts("[PASS] Partial final commitment and exact capacity");
}


static void test_capacity_exhaustion(void) {
    size_t page = platform_get_page_size();

    Arena *arena = arena_create(page * 2, page);

    CHECK(arena != NULL);

    unsigned char *ptr = arena_push(arena, 64, false);

    CHECK(ptr != NULL);

    memset(ptr, 0xAA, 64);

    size_t pos = arena_get_position(arena);

    CHECK(arena_push(arena, page * 2, false) == NULL);
    CHECK(arena_get_position(arena) == pos);

    for (size_t i = 0; i < 64; i++) {
        CHECK(ptr[i] == 0xAA);
    }

    /* A failed allocation must not prevent later valid requests. */
    CHECK(arena_push(arena, 64, false) != NULL);

    arena_destroy(arena);

    puts("[PASS] Capacity exhaustion and state preservation");
}


static void test_overflow(void) {
    size_t page = platform_get_page_size();

    Arena *arena = arena_create(page * 4, page);

    CHECK(arena != NULL);

    size_t pos = arena_get_position(arena);

    CHECK(arena_push(arena, SIZE_MAX, false) == NULL);
    CHECK(arena_get_position(arena) == pos);

    CHECK(arena_push(arena, SIZE_MAX - 1, false) == NULL);
    CHECK(arena_get_position(arena) == pos);

    CHECK(arena_push(arena, 32, false) != NULL);

    arena_destroy(arena);

    puts("[PASS] Allocation overflow protection");
}


static void test_zero_initialization(void) {
    size_t page = platform_get_page_size();

    Arena *arena = arena_create(page * 4, page);

    CHECK(arena != NULL);

    unsigned char *ptr = arena_push(arena, 256, false);

    CHECK(ptr != NULL);

    memset(ptr, 0xFF, 256);

    uintptr_t original_address = (uintptr_t)ptr;

    arena_clear(arena);

    /*
     * Reallocate previously dirtied memory. Fresh OS pages
     * alone cannot reliably test explicit zero initialization.
     */
    unsigned char *zeroed = arena_push(arena, 256, true);

    CHECK(zeroed != NULL);
    CHECK((uintptr_t)zeroed == original_address);

    for (size_t i = 0; i < 256; i++) {
        CHECK(zeroed[i] == 0);
    }

    arena_destroy(arena);

    puts("[PASS] Zero initialization of reused memory");
}


static void test_position_markers(void) {
    size_t page = platform_get_page_size();

    Arena *arena = arena_create(page * 4, page);

    CHECK(arena != NULL);

    unsigned char *persistent = arena_push(arena, 37, false);

    CHECK(persistent != NULL);

    memset(persistent, 0xAB, 37);

    size_t marker = arena_get_position(arena);

    void *temporary = arena_push(arena, 128, false);

    CHECK(temporary != NULL);

    uintptr_t temporary_address = (uintptr_t)temporary;

    CHECK(arena_push(arena, 256, false) != NULL);

    arena_pop_to(arena, marker);

    CHECK(arena_get_position(arena) == marker);

    void *reused = arena_push(arena, 128, false);

    CHECK(reused != NULL);
    CHECK((uintptr_t)reused == temporary_address);

    for (size_t i = 0; i < 37; i++) {
        CHECK(persistent[i] == 0xAB);
    }

    arena_destroy(arena);

    puts("[PASS] Position markers and temporary allocations");
}


static void test_pop(void) {
    size_t page = platform_get_page_size();

    Arena *arena = arena_create(page * 4, page);

    CHECK(arena != NULL);

    size_t base = arena_get_position(arena);

    CHECK(arena_push(arena, 256, false) != NULL);

    size_t pos = arena_get_position(arena);

    arena_pop(arena, 32);

    CHECK(arena_get_position(arena) == pos - 32);

    arena_pop(arena, 0);

    CHECK(arena_get_position(arena) == pos - 32);

    /* Excessive rollback must not overwrite metadata. */
    arena_pop(arena, SIZE_MAX);

    CHECK(arena_get_position(arena) == base);

    CHECK(arena_push(arena, 64, false) != NULL);

    arena_pop_to(arena, 0);

    CHECK(arena_get_position(arena) == base);

    /* Forward movement must have no effect. */
    arena_pop_to(arena, SIZE_MAX);

    CHECK(arena_get_position(arena) == base);

    arena_destroy(arena);

    puts("[PASS] Pop operations and metadata protection");
}


static void test_clear(void) {
    size_t page = platform_get_page_size();

    Arena *arena = arena_create(page * 8, page);

    CHECK(arena != NULL);

    size_t base = arena_get_position(arena);

    void *first = arena_push(arena, page * 3, false);

    CHECK(first != NULL);

    uintptr_t original_address = (uintptr_t)first;

    arena_clear(arena);

    CHECK(arena_get_position(arena) == base);

    arena_clear(arena);

    CHECK(arena_get_position(arena) == base);

    void *second = arena_push(arena, page * 3, false);

    CHECK(second != NULL);
    CHECK((uintptr_t)second == original_address);

    memset(second, 0xAA, page * 3);

    arena_destroy(arena);

    puts("[PASS] Arena clearing and memory reuse");
}


static void test_invalid_arguments(void) {
    size_t page = platform_get_page_size();

    Arena *arena = arena_create(page * 4, page);

    CHECK(arena != NULL);

    size_t pos = arena_get_position(arena);

    CHECK(arena_push(NULL, 64, false) == NULL);
    CHECK(arena_push(arena, 0, false) == NULL);
    CHECK(arena_push(arena, 0, true) == NULL);

    CHECK(arena_get_position(arena) == pos);
    CHECK(arena_get_position(NULL) == 0);

    arena_destroy(NULL);
    arena_pop(NULL, 64);
    arena_pop_to(NULL, 0);
    arena_clear(NULL);

    arena_destroy(arena);

    puts("[PASS] NULL arguments and zero-size allocations");
}


#define STRESS_COUNT 10000

static void test_stress(void) {
    size_t page = platform_get_page_size();

    Arena *arena = arena_create(page * 1024, page * 3);

    CHECK(arena != NULL);

    unsigned char *allocations[STRESS_COUNT];
    size_t sizes[STRESS_COUNT];

    for (size_t i = 0; i < STRESS_COUNT; i++) {
        sizes[i] = (i % 257) + 1;

        allocations[i] = arena_push(arena, sizes[i], false);

        CHECK(allocations[i] != NULL);

        CHECK((uintptr_t)allocations[i]
              % _Alignof(max_align_t) == 0);

        if (i > 0) {
            CHECK((uintptr_t)allocations[i] >=
                  (uintptr_t)allocations[i - 1] + sizes[i - 1]);
        }

        memset(allocations[i], (unsigned char)(i % 251), sizes[i]);
    }

    /*
     * Verify every allocation after all subsequent allocations
     * and commitment operations have completed.
     */
    for (size_t i = 0; i < STRESS_COUNT; i++) {
        unsigned char expected = (unsigned char)(i % 251);

        for (size_t j = 0; j < sizes[i]; j++) {
            CHECK(allocations[i][j] == expected);
        }
    }

    arena_destroy(arena);

    printf("[PASS] Stress test (%d allocations)\n", STRESS_COUNT);
}


int main(void) {
    puts("Running arena tests...\n");

    test_creation();
    test_invalid_creation();
    test_basic_allocation();
    test_alignment();
    test_non_overlapping_allocations();
    test_incremental_commitment();
    test_non_power_of_two_granularity();
    test_partial_final_commitment();
    test_capacity_exhaustion();
    test_overflow();
    test_zero_initialization();
    test_position_markers();
    test_pop();
    test_clear();
    test_invalid_arguments();
    test_stress();

    puts("\nAll arena tests passed.");

    return EXIT_SUCCESS;
}
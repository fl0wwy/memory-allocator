/*
 * test_virtual_memory.c
 *
 * Tests the shared virtual memory management layer,
 * including initialization, page rounding, incremental
 * commitment, capacity enforcement and state preservation.
 */

#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include "platform.h"
#include "virtual_memory.h"

#define CHECK(condition) do { \
    if (!(condition)) { \
        fprintf(stderr, "[FAIL] %s:%d: %s\n", __FILE__, __LINE__, #condition); \
        exit(EXIT_FAILURE); \
    } \
} while (0)

#define RUN_TEST(test) do { \
    test(); \
    printf("[PASS] %s\n", #test); \
} while (0)

/*
 * Simulates an allocator containing additional metadata
 * after its embedded VirtualMemory structure.
 */
typedef struct {
    VirtualMemory vm;
    size_t position;
    size_t marker;
} TestAllocator;

static void test_creation(void) {
    size_t page = platform_get_page_size();

    VirtualMemory *vm = vm_create(page * 8, page * 2, sizeof(VirtualMemory));

    CHECK(vm != NULL);
    CHECK(vm->reserve_size == page * 8);
    CHECK(vm->commit_granularity == page * 2);
    CHECK(vm->commit_position == page * 2);
    CHECK((uintptr_t)vm % page == 0);

    vm_destroy(vm);
}

static void test_page_rounding(void) {
    size_t page = platform_get_page_size();

    VirtualMemory *vm = vm_create(page * 4 + 1, page + 1, sizeof(VirtualMemory));

    CHECK(vm != NULL);
    CHECK(vm->reserve_size == page * 5);
    CHECK(vm->commit_granularity == page * 2);
    CHECK(vm->commit_position == page * 2);

    vm_destroy(vm);
}

static void test_invalid_creation(void) {
    size_t page = platform_get_page_size();

    // Invalid reservation and commitment capacities.
    CHECK(vm_create(0, page, sizeof(VirtualMemory)) == NULL);
    CHECK(vm_create(page, 0, sizeof(VirtualMemory)) == NULL);
    CHECK(vm_create(page, page * 2, sizeof(VirtualMemory)) == NULL);

    // Invalid metadata sizes.
    CHECK(vm_create(page, page, 0) == NULL);
    CHECK(vm_create(page, page, sizeof(VirtualMemory) - 1) == NULL);
    CHECK(vm_create(page * 4, page, page + 1) == NULL);

    // Overflow during page rounding.
    CHECK(vm_create(SIZE_MAX, page, sizeof(VirtualMemory)) == NULL);
    CHECK(vm_create(page, SIZE_MAX, sizeof(VirtualMemory)) == NULL);
}

static void test_full_initial_commitment(void) {
    size_t page = platform_get_page_size();
    size_t capacity = page * 4;

    VirtualMemory *vm = vm_create(capacity, capacity, sizeof(VirtualMemory));

    CHECK(vm != NULL);
    CHECK(vm->reserve_size == capacity);
    CHECK(vm->commit_position == capacity);

    unsigned char *base = (unsigned char *)vm;

    // Verify that the entire initial commitment is writable.
    memset(base + sizeof(VirtualMemory), 0xAB, capacity - sizeof(VirtualMemory));

    for (size_t i = sizeof(VirtualMemory); i < capacity; i++) {
        CHECK(base[i] == 0xAB);
    }

    vm_destroy(vm);
}

static void test_embedded_metadata(void) {
    size_t page = platform_get_page_size();

    TestAllocator *allocator = vm_create(page * 8, page, sizeof(TestAllocator));

    CHECK(allocator != NULL);
    CHECK((void *)allocator == (void *)&allocator->vm);

    allocator->position = sizeof(TestAllocator);
    allocator->marker = 123456;

    CHECK(allocator->vm.reserve_size == page * 8);
    CHECK(allocator->vm.commit_granularity == page);
    CHECK(allocator->vm.commit_position == page);

    CHECK(vm_ensure_committed(&allocator->vm, page * 3));

    // Commitment must not modify allocator-specific metadata.
    CHECK(allocator->position == sizeof(TestAllocator));
    CHECK(allocator->marker == 123456);
    CHECK(allocator->vm.commit_position == page * 3);

    vm_destroy(&allocator->vm);
}

static void test_already_committed(void) {
    size_t page = platform_get_page_size();

    VirtualMemory *vm = vm_create(page * 8, page * 2, sizeof(VirtualMemory));

    CHECK(vm != NULL);

    size_t original_commit = vm->commit_position;

    CHECK(vm_ensure_committed(vm, 0));
    CHECK(vm_ensure_committed(vm, sizeof(VirtualMemory)));
    CHECK(vm_ensure_committed(vm, page));
    CHECK(vm_ensure_committed(vm, original_commit));

    CHECK(vm->commit_position == original_commit);

    vm_destroy(vm);
}

static void test_incremental_commitment(void) {
    size_t page = platform_get_page_size();

    VirtualMemory *vm = vm_create(page * 16, page * 2, sizeof(VirtualMemory));

    CHECK(vm != NULL);
    CHECK(vm->commit_position == page * 2);

    CHECK(vm_ensure_committed(vm, page * 2 + 1));
    CHECK(vm->commit_position == page * 4);

    CHECK(vm_ensure_committed(vm, page * 4 + 1));
    CHECK(vm->commit_position == page * 6);

    CHECK(vm_ensure_committed(vm, page * 6 + 1));
    CHECK(vm->commit_position == page * 8);

    vm_destroy(vm);
}

static void test_multiple_granularity_commitment(void) {
    size_t page = platform_get_page_size();

    VirtualMemory *vm = vm_create(page * 16, page * 2, sizeof(VirtualMemory));

    CHECK(vm != NULL);

    // A single request requires several commitment increments.
    CHECK(vm_ensure_committed(vm, page * 9 + 1));
    CHECK(vm->commit_position == page * 10);

    vm_destroy(vm);
}

static void test_non_power_of_two_granularity(void) {
    size_t page = platform_get_page_size();

    VirtualMemory *vm = vm_create(page * 15, page * 3, sizeof(VirtualMemory));

    CHECK(vm != NULL);
    CHECK(vm->commit_position == page * 3);

    CHECK(vm_ensure_committed(vm, page * 3 + 1));
    CHECK(vm->commit_position == page * 6);

    CHECK(vm_ensure_committed(vm, page * 7));
    CHECK(vm->commit_position == page * 9);

    CHECK(vm_ensure_committed(vm, page * 10));
    CHECK(vm->commit_position == page * 12);

    vm_destroy(vm);
}

static void test_partial_final_commitment(void) {
    size_t page = platform_get_page_size();

    VirtualMemory *vm = vm_create(page * 10, page * 3, sizeof(VirtualMemory));

    CHECK(vm != NULL);

    CHECK(vm_ensure_committed(vm, page * 8));
    CHECK(vm->commit_position == page * 9);

    // Only one page remains despite the three-page granularity.
    CHECK(vm_ensure_committed(vm, page * 9 + 1));
    CHECK(vm->commit_position == page * 10);
    CHECK(vm->commit_position == vm->reserve_size);

    unsigned char *base = (unsigned char *)vm;

    base[vm->reserve_size - 1] = 0xCD;

    CHECK(base[vm->reserve_size - 1] == 0xCD);

    vm_destroy(vm);
}

static void test_exact_capacity(void) {
    size_t page = platform_get_page_size();

    VirtualMemory *vm = vm_create(page * 10, page * 3, sizeof(VirtualMemory));

    CHECK(vm != NULL);

    CHECK(vm_ensure_committed(vm, vm->reserve_size));
    CHECK(vm->commit_position == vm->reserve_size);

    CHECK(vm_ensure_committed(vm, vm->reserve_size));
    CHECK(vm->commit_position == vm->reserve_size);

    vm_destroy(vm);
}

static void test_capacity_exceeded(void) {
    size_t page = platform_get_page_size();

    VirtualMemory *vm = vm_create(page * 8, page, sizeof(VirtualMemory));

    CHECK(vm != NULL);

    size_t original_commit = vm->commit_position;

    CHECK(!vm_ensure_committed(vm, vm->reserve_size + 1));
    CHECK(!vm_ensure_committed(vm, vm->reserve_size + page));
    CHECK(!vm_ensure_committed(vm, SIZE_MAX));

    CHECK(vm->commit_position == original_commit);
    CHECK(vm->reserve_size == page * 8);
    CHECK(vm->commit_granularity == page);

    // A valid request must still succeed after failed requests.
    CHECK(vm_ensure_committed(vm, page * 4));
    CHECK(vm->commit_position == page * 4);

    vm_destroy(vm);
}

static void test_memory_access(void) {
    size_t page = platform_get_page_size();

    VirtualMemory *vm = vm_create(page * 8, page, sizeof(VirtualMemory));

    CHECK(vm != NULL);

    unsigned char *base = (unsigned char *)vm;

    CHECK(vm_ensure_committed(vm, page * 6));

    // Write and verify every committed byte outside the metadata.
    for (size_t i = sizeof(VirtualMemory); i < vm->commit_position; i++) {
        base[i] = (unsigned char)(i % 251);
    }

    for (size_t i = sizeof(VirtualMemory); i < vm->commit_position; i++) {
        CHECK(base[i] == (unsigned char)(i % 251));
    }

    vm_destroy(vm);
}

static void test_data_preservation(void) {
    size_t page = platform_get_page_size();

    VirtualMemory *vm = vm_create(page * 8, page, sizeof(VirtualMemory));

    CHECK(vm != NULL);

    unsigned char *base = (unsigned char *)vm;

    memset(base + sizeof(VirtualMemory), 0xA5, page - sizeof(VirtualMemory));

    for (size_t i = 2; i <= 8; i++) {
        CHECK(vm_ensure_committed(vm, page * i));

        // Verify that all previously committed data remains intact.
        for (size_t j = sizeof(VirtualMemory); j < page; j++) {
            CHECK(base[j] == 0xA5);
        }

        for (size_t j = page; j < page * (i - 1); j++) {
            CHECK(base[j] == 0x5A);
        }

        memset(base + page * (i - 1), 0x5A, page);
    }

    vm_destroy(vm);
}

static void test_no_commitment_regression(void) {
    size_t page = platform_get_page_size();

    VirtualMemory *vm = vm_create(page * 8, page, sizeof(VirtualMemory));

    CHECK(vm != NULL);
    CHECK(vm_ensure_committed(vm, page * 6));

    // Smaller requests must never reduce the committed region.
    for (size_t i = 6; i > 0; i--) {
        CHECK(vm_ensure_committed(vm, page * i));
        CHECK(vm->commit_position == page * 6);
    }

    CHECK(vm_ensure_committed(vm, 0));
    CHECK(vm->commit_position == page * 6);

    vm_destroy(vm);
}

static void test_null_arguments(void) {
    CHECK(!vm_ensure_committed(NULL, 0));
    CHECK(!vm_ensure_committed(NULL, 1024));

    vm_destroy(NULL);
}

static void test_repeated_creation(void) {
    size_t page = platform_get_page_size();

    for (size_t i = 0; i < 1000; i++) {
        VirtualMemory *vm = vm_create(page * 8, page * 2, sizeof(VirtualMemory));

        CHECK(vm != NULL);
        CHECK(vm->commit_position == page * 2);
        CHECK(vm_ensure_committed(vm, page * 7));
        CHECK(vm->commit_position == page * 8);

        vm_destroy(vm);
    }
}

static void test_stress(void) {
    size_t page = platform_get_page_size();
    size_t capacity = page * 256;
    size_t granularity = page * 3;

    VirtualMemory *vm = vm_create(capacity, granularity, sizeof(VirtualMemory));

    CHECK(vm != NULL);

    unsigned char *base = (unsigned char *)vm;
    size_t previous_commit = vm->commit_position;

    for (size_t i = sizeof(VirtualMemory) + 1; i <= capacity; i += 97) {
        CHECK(vm_ensure_committed(vm, i));

        CHECK(vm->commit_position >= i);
        CHECK(vm->commit_position >= previous_commit);
        CHECK(vm->commit_position <= capacity);
        CHECK(vm->commit_position % page == 0);

        if (vm->commit_position != capacity) {
            CHECK(vm->commit_position % granularity == 0);
        }

        base[i - 1] = (unsigned char)(i % 251);
        previous_commit = vm->commit_position;
    }

    // Verify data written throughout the commitment process.
    for (size_t i = sizeof(VirtualMemory) + 1; i <= capacity; i += 97) {
        CHECK(base[i - 1] == (unsigned char)(i % 251));
    }

    CHECK(vm_ensure_committed(vm, capacity));
    CHECK(vm->commit_position == capacity);
    CHECK(!vm_ensure_committed(vm, capacity + 1));

    vm_destroy(vm);
}

int main(void) {
    printf("Running virtual memory tests...\n\n");

    RUN_TEST(test_creation);
    RUN_TEST(test_page_rounding);
    RUN_TEST(test_invalid_creation);
    RUN_TEST(test_full_initial_commitment);
    RUN_TEST(test_embedded_metadata);
    RUN_TEST(test_already_committed);
    RUN_TEST(test_incremental_commitment);
    RUN_TEST(test_multiple_granularity_commitment);
    RUN_TEST(test_non_power_of_two_granularity);
    RUN_TEST(test_partial_final_commitment);
    RUN_TEST(test_exact_capacity);
    RUN_TEST(test_capacity_exceeded);
    RUN_TEST(test_memory_access);
    RUN_TEST(test_data_preservation);
    RUN_TEST(test_no_commitment_regression);
    RUN_TEST(test_null_arguments);
    RUN_TEST(test_repeated_creation);
    RUN_TEST(test_stress);

    printf("\nAll 18 virtual memory test groups passed.\n");

    return EXIT_SUCCESS;
}
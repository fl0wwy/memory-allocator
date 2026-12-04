#include <assert.h>
#include <stdio.h>
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include "buddy.h"
#include "platform.h"

#define ALIGNMENT _Alignof(max_align_t)
#define ARRAY_SIZE(arr) (sizeof(arr) / sizeof((arr)[0]))
#define STRESS_SLOTS 256
#define STRESS_ITERATIONS 50000

#define RUN_TEST(test) do { \
    test(); \
    printf("[PASS] %s\n", #test); \
} while (0)

static Buddy *create_test_buddy(void) {
    size_t page_size = platform_get_page_size();

    Buddy *buddy = buddy_create(page_size * 256, page_size);

    assert(buddy != NULL);

    return buddy;
}

/* Verify that an allocation satisfies the required alignment. */
static void check_alignment(const void *ptr) {
    assert(ptr != NULL);
    assert((uintptr_t)ptr % ALIGNMENT == 0);
}

/* Verify that every byte contains the expected pattern. */
static void check_pattern(const void *ptr, size_t size, unsigned char pattern) {
    const unsigned char *bytes = ptr;

    for (size_t i = 0; i < size; i++) {
        assert(bytes[i] == pattern);
    }
}

/* Verify that two live payload regions do not overlap. */
static void check_no_overlap(const void *a, size_t a_size, const void *b, size_t b_size) {
    uintptr_t a_address = (uintptr_t)a;
    uintptr_t b_address = (uintptr_t)b;

    if (a_address < b_address) {
        assert(b_address - a_address >= a_size);
    }
    else {
        assert(a_address - b_address >= b_size);
    }
}

/* Find the largest supported power-of-two payload request. */
static size_t find_large_request(Buddy *buddy, size_t limit) {
    size_t largest = 0;

    for (size_t size = 1; size <= limit;) {
        void *ptr = buddy_alloc(buddy, size);

        if (ptr == NULL) {
            break;
        }

        largest = size;
        buddy_free(buddy, ptr);

        if (size > limit / 2) {
            break;
        }

        size *= 2;
    }

    return largest;
}

static void test_create_destroy(void) {
    Buddy *buddy = create_test_buddy();

    buddy_destroy(buddy);
}

static void test_invalid_creation(void) {
    size_t page_size = platform_get_page_size();

    assert(buddy_create(0, page_size) == NULL);
    assert(buddy_create(page_size, 0) == NULL);
    assert(buddy_create(page_size, page_size * 2) == NULL);
}

static void test_creation_overflow(void) {
    size_t page_size = platform_get_page_size();

    assert(buddy_create(SIZE_MAX, page_size) == NULL);
    assert(buddy_create(page_size, SIZE_MAX) == NULL);
}

static void test_null_arguments(void) {
    Buddy *buddy = create_test_buddy();
    int value = 0;

    assert(buddy_alloc(NULL, 32) == NULL);

    buddy_free(NULL, &value);
    buddy_free(buddy, NULL);
    buddy_free(NULL, NULL);
    buddy_clear(NULL);
    buddy_destroy(NULL);

    buddy_destroy(buddy);
}

static void test_zero_allocation(void) {
    Buddy *buddy = create_test_buddy();

    assert(buddy_alloc(buddy, 0) == NULL);

    buddy_destroy(buddy);
}

static void test_allocation_overflow(void) {
    Buddy *buddy = create_test_buddy();

    assert(buddy_alloc(buddy, SIZE_MAX) == NULL);
    assert(buddy_alloc(buddy, SIZE_MAX - 1) == NULL);
    assert(buddy_alloc(buddy, (SIZE_MAX >> 1) + 1) == NULL);

    buddy_destroy(buddy);
}

static void test_single_allocation(void) {
    Buddy *buddy = create_test_buddy();

    void *ptr = buddy_alloc(buddy, 128);

    check_alignment(ptr);

    memset(ptr, 0xAB, 128);
    check_pattern(ptr, 128, 0xAB);

    buddy_free(buddy, ptr);
    buddy_destroy(buddy);
}

static void test_minimum_allocation(void) {
    Buddy *buddy = create_test_buddy();

    unsigned char *ptr = buddy_alloc(buddy, 1);

    check_alignment(ptr);

    *ptr = 0x42;
    assert(*ptr == 0x42);

    buddy_free(buddy, ptr);
    buddy_destroy(buddy);
}

static void test_alignment(void) {
    Buddy *buddy = create_test_buddy();

    for (size_t size = 1; size <= 1024; size++) {
        void *ptr = buddy_alloc(buddy, size);

        check_alignment(ptr);

        memset(ptr, 0xCD, size);
        check_pattern(ptr, size, 0xCD);

        buddy_free(buddy, ptr);
    }

    buddy_destroy(buddy);
}

static void test_power_of_two_boundaries(void) {
    Buddy *buddy = create_test_buddy();

    for (size_t boundary = 2; boundary <= 4096; boundary *= 2) {
        size_t sizes[] = {
            boundary - 1,
            boundary,
            boundary + 1
        };

        void *blocks[ARRAY_SIZE(sizes)];

        for (size_t i = 0; i < ARRAY_SIZE(sizes); i++) {
            blocks[i] = buddy_alloc(buddy, sizes[i]);

            check_alignment(blocks[i]);

            memset(blocks[i], (unsigned char)(i + 1), sizes[i]);
        }

        for (size_t i = 0; i < ARRAY_SIZE(sizes); i++) {
            check_pattern(blocks[i], sizes[i], (unsigned char)(i + 1));

            for (size_t j = i + 1; j < ARRAY_SIZE(sizes); j++) {
                check_no_overlap(blocks[i], sizes[i], blocks[j], sizes[j]);
            }
        }

        for (size_t i = 0; i < ARRAY_SIZE(sizes); i++) {
            buddy_free(buddy, blocks[i]);
        }
    }

    buddy_destroy(buddy);
}

static void test_multiple_allocations(void) {
    Buddy *buddy = create_test_buddy();

    void *blocks[64];

    for (size_t i = 0; i < ARRAY_SIZE(blocks); i++) {
        blocks[i] = buddy_alloc(buddy, 64);

        check_alignment(blocks[i]);

        memset(blocks[i], (unsigned char)i, 64);
    }

    for (size_t i = 0; i < ARRAY_SIZE(blocks); i++) {
        check_pattern(blocks[i], 64, (unsigned char)i);

        for (size_t j = i + 1; j < ARRAY_SIZE(blocks); j++) {
            check_no_overlap(blocks[i], 64, blocks[j], 64);
        }
    }

    for (size_t i = 0; i < ARRAY_SIZE(blocks); i++) {
        buddy_free(buddy, blocks[i]);
    }

    buddy_destroy(buddy);
}

static void test_mixed_sizes(void) {
    Buddy *buddy = create_test_buddy();

    size_t sizes[] = {
        1, 7, 16, 17, 31, 32, 33,
        63, 64, 65, 127, 128, 129,
        255, 256, 257, 511, 512, 513,
        1024, 2048, 4096
    };

    void *blocks[ARRAY_SIZE(sizes)];

    for (size_t i = 0; i < ARRAY_SIZE(sizes); i++) {
        blocks[i] = buddy_alloc(buddy, sizes[i]);

        check_alignment(blocks[i]);

        memset(blocks[i], (unsigned char)(i + 1), sizes[i]);
    }

    for (size_t i = 0; i < ARRAY_SIZE(sizes); i++) {
        check_pattern(blocks[i], sizes[i], (unsigned char)(i + 1));

        for (size_t j = i + 1; j < ARRAY_SIZE(sizes); j++) {
            check_no_overlap(blocks[i], sizes[i], blocks[j], sizes[j]);
        }
    }

    for (size_t i = 0; i < ARRAY_SIZE(sizes); i++) {
        buddy_free(buddy, blocks[i]);
    }

    buddy_destroy(buddy);
}

static void test_single_reuse(void) {
    Buddy *buddy = create_test_buddy();

    void *a = buddy_alloc(buddy, 64);

    assert(a != NULL);

    buddy_free(buddy, a);

    void *b = buddy_alloc(buddy, 64);

    assert(b == a);

    buddy_free(buddy, b);
    buddy_destroy(buddy);
}

static void test_exact_order_reuse(void) {
    Buddy *buddy = create_test_buddy();

    void *a = buddy_alloc(buddy, 64);
    void *b = buddy_alloc(buddy, 64);

    assert(a != NULL && b != NULL);

    buddy_free(buddy, a);

    void *c = buddy_alloc(buddy, 64);

    assert(c == a);

    buddy_free(buddy, c);
    buddy_free(buddy, b);

    buddy_destroy(buddy);
}

static void test_split_reuse(void) {
    Buddy *buddy = create_test_buddy();

    void *large = buddy_alloc(buddy, 1024);
    void *guard = buddy_alloc(buddy, 1024);

    assert(large != NULL && guard != NULL);

    memset(guard, 0xAB, 1024);

    buddy_free(buddy, large);

    void *small = buddy_alloc(buddy, 64);

    assert(small != NULL);

    memset(small, 0xCD, 64);

    check_pattern(guard, 1024, 0xAB);
    check_no_overlap(small, 64, guard, 1024);

    buddy_free(buddy, small);
    buddy_free(buddy, guard);

    buddy_destroy(buddy);
}

static void test_coalesce_lower_first(void) {
    Buddy *buddy = create_test_buddy();

    void *a = buddy_alloc(buddy, 64);
    void *b = buddy_alloc(buddy, 64);
    void *guard = buddy_alloc(buddy, 64);

    assert(a != NULL && b != NULL && guard != NULL);

    buddy_free(buddy, a);
    buddy_free(buddy, b);

    void *merged = buddy_alloc(buddy, 128);

    assert(merged == a);

    memset(merged, 0xAB, 128);

    buddy_free(buddy, merged);
    buddy_free(buddy, guard);

    buddy_destroy(buddy);
}

static void test_coalesce_upper_first(void) {
    Buddy *buddy = create_test_buddy();

    void *a = buddy_alloc(buddy, 64);
    void *b = buddy_alloc(buddy, 64);
    void *guard = buddy_alloc(buddy, 64);

    assert(a != NULL && b != NULL && guard != NULL);

    buddy_free(buddy, b);
    buddy_free(buddy, a);

    void *merged = buddy_alloc(buddy, 128);

    assert(merged == a);

    buddy_free(buddy, merged);
    buddy_free(buddy, guard);

    buddy_destroy(buddy);
}

static void test_multilevel_coalescing(void) {
    Buddy *buddy = create_test_buddy();

    void *blocks[8];

    for (size_t i = 0; i < ARRAY_SIZE(blocks); i++) {
        blocks[i] = buddy_alloc(buddy, 64);

        assert(blocks[i] != NULL);
    }

    void *guard = buddy_alloc(buddy, 64);

    assert(guard != NULL);

    for (size_t i = ARRAY_SIZE(blocks); i > 0; i--) {
        buddy_free(buddy, blocks[i - 1]);
    }

    void *merged = buddy_alloc(buddy, 512);

    assert(merged == blocks[0]);

    memset(merged, 0xEF, 512);
    check_pattern(merged, 512, 0xEF);

    buddy_free(buddy, merged);
    buddy_free(buddy, guard);

    buddy_destroy(buddy);
}

static void test_nonbuddy_neighbors(void) {
    Buddy *buddy = create_test_buddy();

    void *a = buddy_alloc(buddy, 64);
    void *b = buddy_alloc(buddy, 64);
    void *c = buddy_alloc(buddy, 64);
    void *d = buddy_alloc(buddy, 64);

    assert(a != NULL && b != NULL && c != NULL && d != NULL);

    memset(a, 0xAA, 64);
    memset(d, 0xDD, 64);

    // These blocks are adjacent but are not matching buddies.
    buddy_free(buddy, b);
    buddy_free(buddy, c);

    void *large = buddy_alloc(buddy, 128);

    assert(large != NULL);
    assert(large != b);
    assert(large != c);

    memset(large, 0xFF, 128);

    check_pattern(a, 64, 0xAA);
    check_pattern(d, 64, 0xDD);

    buddy_free(buddy, large);
    buddy_free(buddy, a);
    buddy_free(buddy, d);

    buddy_destroy(buddy);
}

static void test_nonhead_buddy_removal(void) {
    Buddy *buddy = create_test_buddy();

    void *blocks[8];

    for (size_t i = 0; i < ARRAY_SIZE(blocks); i++) {
        blocks[i] = buddy_alloc(buddy, 64);

        assert(blocks[i] != NULL);
    }

    // Insert block 0, then block 4 at the head of the same order.
    buddy_free(buddy, blocks[0]);
    buddy_free(buddy, blocks[4]);

    // Block 1 must find block 0 behind block 4.
    buddy_free(buddy, blocks[1]);

    void *merged = buddy_alloc(buddy, 128);
    void *remaining = buddy_alloc(buddy, 64);

    assert(merged == blocks[0]);
    assert(remaining == blocks[4]);

    buddy_free(buddy, merged);
    buddy_free(buddy, remaining);

    buddy_free(buddy, blocks[2]);
    buddy_free(buddy, blocks[3]);
    buddy_free(buddy, blocks[5]);
    buddy_free(buddy, blocks[6]);
    buddy_free(buddy, blocks[7]);

    buddy_destroy(buddy);
}

static void test_free_order(void) {
    Buddy *buddy = create_test_buddy();

    void *blocks[8];
    size_t free_order[] = {3, 6, 1, 7, 0, 4, 2, 5};

    for (size_t i = 0; i < ARRAY_SIZE(blocks); i++) {
        blocks[i] = buddy_alloc(buddy, 64);

        assert(blocks[i] != NULL);
    }

    for (size_t i = 0; i < ARRAY_SIZE(free_order); i++) {
        buddy_free(buddy, blocks[free_order[i]]);
    }

    void *merged = buddy_alloc(buddy, 512);

    assert(merged == blocks[0]);

    buddy_free(buddy, merged);
    buddy_destroy(buddy);
}

static void test_full_region_reconstruction(void) {
    Buddy *buddy = create_test_buddy();

    size_t page_size = platform_get_page_size();
    size_t large_size = find_large_request(buddy, page_size * 256);

    assert(large_size >= page_size);

    void *original = buddy_alloc(buddy, large_size);

    assert(original != NULL);

    buddy_free(buddy, original);

    void *blocks[128];

    for (size_t i = 0; i < ARRAY_SIZE(blocks); i++) {
        blocks[i] = buddy_alloc(buddy, 128);

        assert(blocks[i] != NULL);
    }

    // Free alternating blocks first to create fragmented free lists.
    for (size_t i = 0; i < ARRAY_SIZE(blocks); i += 2) {
        buddy_free(buddy, blocks[i]);
    }

    for (size_t i = 1; i < ARRAY_SIZE(blocks); i += 2) {
        buddy_free(buddy, blocks[i]);
    }

    void *reconstructed = buddy_alloc(buddy, large_size);

    assert(reconstructed == original);

    buddy_free(buddy, reconstructed);
    buddy_destroy(buddy);
}

static void test_maximum_order_reuse(void) {
    Buddy *buddy = create_test_buddy();

    size_t page_size = platform_get_page_size();
    size_t large_size = find_large_request(buddy, page_size * 256);

    assert(large_size != 0);

    for (size_t i = 0; i < 100; i++) {
        void *ptr = buddy_alloc(buddy, large_size);

        assert(ptr != NULL);

        // The maximum-order block occupies the entire managed region.
        assert(buddy_alloc(buddy, 1) == NULL);

        buddy_free(buddy, ptr);
    }

    buddy_destroy(buddy);
}

static void test_large_allocation(void) {
    Buddy *buddy = create_test_buddy();

    size_t size = platform_get_page_size() * 16;

    void *ptr = buddy_alloc(buddy, size);

    check_alignment(ptr);

    memset(ptr, 0xAC, size);
    check_pattern(ptr, size, 0xAC);

    buddy_free(buddy, ptr);
    buddy_destroy(buddy);
}

static void test_incremental_commitment(void) {
    Buddy *buddy = create_test_buddy();

    size_t page_size = platform_get_page_size();

    void *blocks[32];

    for (size_t i = 0; i < ARRAY_SIZE(blocks); i++) {
        blocks[i] = buddy_alloc(buddy, page_size);

        assert(blocks[i] != NULL);

        memset(blocks[i], (unsigned char)i, page_size);
    }

    for (size_t i = 0; i < ARRAY_SIZE(blocks); i++) {
        check_pattern(blocks[i], page_size, (unsigned char)i);
    }

    for (size_t i = 0; i < ARRAY_SIZE(blocks); i++) {
        buddy_free(buddy, blocks[i]);
    }

    buddy_destroy(buddy);
}

static void test_exhaustion(void) {
    size_t page_size = platform_get_page_size();

    Buddy *buddy = buddy_create(page_size * 4, page_size);

    assert(buddy != NULL);

    void *blocks[16];
    size_t count = 0;

    while (count < ARRAY_SIZE(blocks)) {
        void *ptr = buddy_alloc(buddy, page_size / 2);

        if (ptr == NULL) {
            break;
        }

        blocks[count++] = ptr;
    }

    assert(count > 0);
    assert(count < ARRAY_SIZE(blocks));
    assert(buddy_alloc(buddy, page_size / 2) == NULL);

    for (size_t i = 0; i < count; i++) {
        buddy_free(buddy, blocks[i]);
    }

    void *ptr = buddy_alloc(buddy, page_size / 2);

    assert(ptr != NULL);

    buddy_free(buddy, ptr);
    buddy_destroy(buddy);
}

static void test_failed_allocation_preserves_state(void) {
    Buddy *buddy = create_test_buddy();

    size_t page_size = platform_get_page_size();

    void *a = buddy_alloc(buddy, 128);
    void *b = buddy_alloc(buddy, 256);

    assert(a != NULL && b != NULL);

    memset(a, 0xAA, 128);
    memset(b, 0xBB, 256);

    assert(buddy_alloc(buddy, SIZE_MAX) == NULL);
    assert(buddy_alloc(buddy, page_size * 256) == NULL);

    check_pattern(a, 128, 0xAA);
    check_pattern(b, 256, 0xBB);

    void *c = buddy_alloc(buddy, 64);

    assert(c != NULL);

    buddy_free(buddy, a);
    buddy_free(buddy, b);
    buddy_free(buddy, c);

    buddy_destroy(buddy);
}

static void test_invalid_range(void) {
    Buddy *buddy = create_test_buddy();

    int external = 0;

    void *ptr = buddy_alloc(buddy, 128);

    assert(ptr != NULL);

    memset(ptr, 0xAB, 128);

    buddy_free(buddy, &external);
    buddy_free(buddy, buddy);

    check_pattern(ptr, 128, 0xAB);

    buddy_free(buddy, ptr);
    buddy_destroy(buddy);
}

static void test_invalid_alignment(void) {
    Buddy *buddy = create_test_buddy();

    unsigned char *ptr = buddy_alloc(buddy, 128);

    assert(ptr != NULL);

    memset(ptr, 0xCD, 128);

    buddy_free(buddy, ptr + 1);

    check_pattern(ptr, 128, 0xCD);

    buddy_free(buddy, ptr);
    buddy_destroy(buddy);
}

static void test_foreign_allocator(void) {
    Buddy *a = create_test_buddy();
    Buddy *b = create_test_buddy();

    void *ptr = buddy_alloc(a, 128);

    assert(ptr != NULL);

    memset(ptr, 0xEF, 128);

    buddy_free(b, ptr);

    check_pattern(ptr, 128, 0xEF);

    buddy_free(a, ptr);

    buddy_destroy(a);
    buddy_destroy(b);
}

static void test_clear(void) {
    Buddy *buddy = create_test_buddy();

    void *a = buddy_alloc(buddy, 128);
    void *b = buddy_alloc(buddy, 256);

    assert(a != NULL && b != NULL);

    buddy_clear(buddy);

    void *c = buddy_alloc(buddy, 128);

    assert(c == a);

    buddy_free(buddy, c);
    buddy_destroy(buddy);
}

static void test_clear_with_fragmentation(void) {
    Buddy *buddy = create_test_buddy();

    void *blocks[64];

    for (size_t i = 0; i < ARRAY_SIZE(blocks); i++) {
        blocks[i] = buddy_alloc(buddy, 128);

        assert(blocks[i] != NULL);
    }

    for (size_t i = 0; i < ARRAY_SIZE(blocks); i += 2) {
        buddy_free(buddy, blocks[i]);
    }

    buddy_clear(buddy);

    void *ptr = buddy_alloc(buddy, 4096);

    assert(ptr == blocks[0]);

    memset(ptr, 0xAB, 4096);
    check_pattern(ptr, 4096, 0xAB);

    buddy_free(buddy, ptr);
    buddy_destroy(buddy);
}

static void test_repeated_clear(void) {
    Buddy *buddy = create_test_buddy();

    for (size_t i = 0; i < 1000; i++) {
        void *a = buddy_alloc(buddy, 64);
        void *b = buddy_alloc(buddy, 128);
        void *c = buddy_alloc(buddy, 256);

        assert(a != NULL && b != NULL && c != NULL);

        buddy_clear(buddy);
    }

    buddy_destroy(buddy);
}

static void test_repeated_reuse(void) {
    Buddy *buddy = create_test_buddy();

    for (size_t i = 0; i < 100000; i++) {
        size_t size = i % 1024 + 1;

        void *ptr = buddy_alloc(buddy, size);

        assert(ptr != NULL);

        memset(ptr, (unsigned char)i, size);
        check_pattern(ptr, size, (unsigned char)i);

        buddy_free(buddy, ptr);
    }

    buddy_destroy(buddy);
}

typedef struct Allocation {
    void *ptr;
    size_t size;
    unsigned char pattern;
} Allocation;

/* Deterministic random number generator for reproducible testing. */
static uint32_t next_random(uint32_t *state) {
    *state = *state * UINT32_C(1664525) + UINT32_C(1013904223);

    return *state;
}

static void test_randomized_workload(void) {
    Buddy *buddy = create_test_buddy();

    Allocation allocations[STRESS_SLOTS] = {0};

    uint32_t state = UINT32_C(0x12345678);

    for (size_t i = 0; i < STRESS_ITERATIONS; i++) {
        size_t slot = (next_random(&state) >> 16) % STRESS_SLOTS;

        Allocation *allocation = &allocations[slot];

        if (allocation->ptr != NULL) {
            check_pattern(allocation->ptr, allocation->size, allocation->pattern);

            buddy_free(buddy, allocation->ptr);

            allocation->ptr = NULL;
            allocation->size = 0;
        }
        else {
            size_t size = (next_random(&state) >> 16) % 1024 + 1;

            void *ptr = buddy_alloc(buddy, size);

            if (ptr == NULL) {
                continue;
            }

            check_alignment(ptr);

            for (size_t j = 0; j < STRESS_SLOTS; j++) {
                if (allocations[j].ptr != NULL) {
                    check_no_overlap(ptr, size, allocations[j].ptr, allocations[j].size);
                }
            }

            allocation->ptr = ptr;
            allocation->size = size;
            allocation->pattern = (unsigned char)(next_random(&state) >> 24);

            memset(ptr, allocation->pattern, size);
        }

        // Periodically verify every outstanding allocation.
        if (i % 256 == 0) {
            for (size_t j = 0; j < STRESS_SLOTS; j++) {
                if (allocations[j].ptr != NULL) {
                    check_pattern(
                        allocations[j].ptr,
                        allocations[j].size,
                        allocations[j].pattern
                    );
                }
            }
        }
    }

    for (size_t i = 0; i < STRESS_SLOTS; i++) {
        if (allocations[i].ptr != NULL) {
            check_pattern(allocations[i].ptr, allocations[i].size, allocations[i].pattern);

            buddy_free(buddy, allocations[i].ptr);
        }
    }

    // Verify that the fragmented workload did not prevent reconstruction.
    size_t large_size = find_large_request(buddy, platform_get_page_size() * 256);

    assert(large_size != 0);

    void *ptr = buddy_alloc(buddy, large_size);

    assert(ptr != NULL);
    assert(buddy_alloc(buddy, 1) == NULL);

    buddy_free(buddy, ptr);
    buddy_destroy(buddy);
}

int main(void) {
    printf("Running buddy allocator tests...\n\n");

    RUN_TEST(test_create_destroy);
    RUN_TEST(test_invalid_creation);
    RUN_TEST(test_creation_overflow);
    RUN_TEST(test_null_arguments);
    RUN_TEST(test_zero_allocation);
    RUN_TEST(test_allocation_overflow);
    RUN_TEST(test_single_allocation);
    RUN_TEST(test_minimum_allocation);
    RUN_TEST(test_alignment);
    RUN_TEST(test_power_of_two_boundaries);
    RUN_TEST(test_multiple_allocations);
    RUN_TEST(test_mixed_sizes);
    RUN_TEST(test_single_reuse);
    RUN_TEST(test_exact_order_reuse);
    RUN_TEST(test_split_reuse);
    RUN_TEST(test_coalesce_lower_first);
    RUN_TEST(test_coalesce_upper_first);
    RUN_TEST(test_multilevel_coalescing);
    RUN_TEST(test_nonbuddy_neighbors);
    RUN_TEST(test_nonhead_buddy_removal);
    RUN_TEST(test_free_order);
    RUN_TEST(test_full_region_reconstruction);
    RUN_TEST(test_maximum_order_reuse);
    RUN_TEST(test_large_allocation);
    RUN_TEST(test_incremental_commitment);
    RUN_TEST(test_exhaustion);
    RUN_TEST(test_failed_allocation_preserves_state);
    RUN_TEST(test_invalid_range);
    RUN_TEST(test_invalid_alignment);
    RUN_TEST(test_foreign_allocator);
    RUN_TEST(test_clear);
    RUN_TEST(test_clear_with_fragmentation);
    RUN_TEST(test_repeated_clear);
    RUN_TEST(test_repeated_reuse);
    RUN_TEST(test_randomized_workload);

    printf("\nAll 35 buddy allocator tests passed.\n");

    return 0;
}
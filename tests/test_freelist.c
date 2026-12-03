/*
 * test_freelist.c
 *
 * Tests free-list allocator creation, alignment, allocation,
 * block reuse, first-fit searching, splitting, coalescing,
 * wilderness reclamation, exhaustion and randomized workloads.
 */

#include <assert.h>
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>

#include "freelist.h"
#include "platform.h"

#define TEST_ALIGNMENT _Alignof(max_align_t)
#define ACTIVE_SLOTS 256
#define STRESS_ITERATIONS 50000
#define MAX_ALLOC_SIZE 1024

#define RUN_TEST(test) do { \
    test(); \
    printf("[PASS] %s\n", #test); \
} while (0)

typedef struct Allocation {
    void *ptr;
    size_t size;
    unsigned char pattern;
} Allocation;

static Freelist *create_freelist(void) {
    size_t page_size = platform_get_page_size();

    Freelist *freelist = freelist_create(page_size * 256, page_size);

    assert(freelist != NULL);

    return freelist;
}

static void verify_pattern(const void *ptr, size_t size, unsigned char pattern) {
    const unsigned char *bytes = ptr;

    for (size_t i = 0; i < size; i++) {
        assert(bytes[i] == pattern);
    }
}

static void test_create_destroy(void) {
    Freelist *freelist = create_freelist();

    freelist_destroy(freelist);
}

static void test_invalid_creation(void) {
    size_t page_size = platform_get_page_size();

    assert(freelist_create(0, page_size) == NULL);
    assert(freelist_create(page_size, 0) == NULL);
    assert(freelist_create(page_size, page_size * 2) == NULL);
}

static void test_creation_overflow(void) {
    size_t page_size = platform_get_page_size();

    assert(freelist_create(SIZE_MAX, page_size) == NULL);
    assert(freelist_create(page_size, SIZE_MAX) == NULL);
}

static void test_null_arguments(void) {
    assert(freelist_alloc(NULL, 64) == NULL);

    freelist_free(NULL, NULL);
    freelist_destroy(NULL);
    freelist_clear(NULL);

    Freelist *freelist = create_freelist();

    freelist_free(freelist, NULL);
    freelist_destroy(freelist);
}

static void test_zero_allocation(void) {
    Freelist *freelist = create_freelist();

    assert(freelist_alloc(freelist, 0) == NULL);
    assert(freelist_alloc(freelist, 64) != NULL);

    freelist_destroy(freelist);
}

static void test_allocation_overflow(void) {
    Freelist *freelist = create_freelist();

    assert(freelist_alloc(freelist, SIZE_MAX) == NULL);
    assert(freelist_alloc(freelist, SIZE_MAX - TEST_ALIGNMENT + 1) == NULL);
    assert(freelist_alloc(freelist, 64) != NULL);

    freelist_destroy(freelist);
}

static void test_single_allocation(void) {
    Freelist *freelist = create_freelist();

    void *ptr = freelist_alloc(freelist, 128);

    assert(ptr != NULL);

    memset(ptr, 0xAB, 128);
    verify_pattern(ptr, 128, 0xAB);

    freelist_free(freelist, ptr);
    freelist_destroy(freelist);
}

static void test_alignment(void) {
    Freelist *freelist = create_freelist();

    for (size_t size = 1; size <= 512; size++) {
        void *ptr = freelist_alloc(freelist, size);

        assert(ptr != NULL);
        assert((uintptr_t)ptr % TEST_ALIGNMENT == 0);

        memset(ptr, 0xAB, size);
    }

    freelist_destroy(freelist);
}

static void test_allocation_isolation(void) {
    Freelist *freelist = create_freelist();

    void *a = freelist_alloc(freelist, 17);
    void *b = freelist_alloc(freelist, 123);
    void *c = freelist_alloc(freelist, 511);

    assert(a != NULL && b != NULL && c != NULL);

    memset(a, 0x11, 17);
    memset(b, 0x22, 123);
    memset(c, 0x33, 511);

    verify_pattern(a, 17, 0x11);
    verify_pattern(b, 123, 0x22);
    verify_pattern(c, 511, 0x33);

    freelist_destroy(freelist);
}

static void test_exact_reuse(void) {
    Freelist *freelist = create_freelist();

    void *a = freelist_alloc(freelist, 128);
    void *guard = freelist_alloc(freelist, 128);

    assert(a != NULL && guard != NULL);

    freelist_free(freelist, a);

    assert(freelist_alloc(freelist, 128) == a);

    freelist_destroy(freelist);
}

static void test_first_fit(void) {
    Freelist *freelist = create_freelist();

    void *a = freelist_alloc(freelist, 256);
    void *b = freelist_alloc(freelist, 64);
    void *c = freelist_alloc(freelist, 512);
    void *d = freelist_alloc(freelist, 64);

    assert(a != NULL && b != NULL && c != NULL && d != NULL);

    freelist_free(freelist, c);
    freelist_free(freelist, a);

    // Both free blocks fit, but a has the lower address.
    assert(freelist_alloc(freelist, 128) == a);

    freelist_destroy(freelist);
}

static void test_skip_small_block(void) {
    Freelist *freelist = create_freelist();

    void *a = freelist_alloc(freelist, 32);
    void *b = freelist_alloc(freelist, 64);
    void *c = freelist_alloc(freelist, 512);
    void *d = freelist_alloc(freelist, 64);

    assert(a != NULL && b != NULL && c != NULL && d != NULL);

    freelist_free(freelist, a);
    freelist_free(freelist, c);

    assert(freelist_alloc(freelist, 256) == c);
    assert(freelist_alloc(freelist, 32) == a);

    freelist_destroy(freelist);
}

static void test_block_splitting(void) {
    Freelist *freelist = create_freelist();

    void *a = freelist_alloc(freelist, 1024);
    void *guard = freelist_alloc(freelist, 64);

    assert(a != NULL && guard != NULL);

    freelist_free(freelist, a);

    void *b = freelist_alloc(freelist, 128);
    void *c = freelist_alloc(freelist, 128);

    assert(b == a);
    assert(c != NULL);
    assert((uintptr_t)c > (uintptr_t)b);
    assert((uintptr_t)c < (uintptr_t)guard);

    memset(b, 0x11, 128);
    memset(c, 0x22, 128);

    verify_pattern(b, 128, 0x11);
    verify_pattern(c, 128, 0x22);

    freelist_destroy(freelist);
}

static void test_unsplittable_remainder(void) {
    Freelist *freelist = create_freelist();

    size_t size = TEST_ALIGNMENT * 8;

    void *a = freelist_alloc(freelist, size);
    void *guard = freelist_alloc(freelist, size);

    assert(a != NULL && guard != NULL);

    freelist_free(freelist, a);

    // A one-alignment-unit remainder cannot hold another block.
    void *b = freelist_alloc(freelist, size - TEST_ALIGNMENT);

    assert(b == a);

    freelist_free(freelist, b);

    // The original full footprint must have been preserved.
    assert(freelist_alloc(freelist, size) == a);

    freelist_destroy(freelist);
}

static void test_successor_coalescing(void) {
    Freelist *freelist = create_freelist();

    void *a = freelist_alloc(freelist, 128);
    void *b = freelist_alloc(freelist, 128);
    void *guard = freelist_alloc(freelist, 64);

    assert(a != NULL && b != NULL && guard != NULL);

    freelist_free(freelist, b);
    freelist_free(freelist, a);

    assert(freelist_alloc(freelist, 256) == a);

    freelist_destroy(freelist);
}

static void test_predecessor_coalescing(void) {
    Freelist *freelist = create_freelist();

    void *a = freelist_alloc(freelist, 128);
    void *b = freelist_alloc(freelist, 128);
    void *guard = freelist_alloc(freelist, 64);

    assert(a != NULL && b != NULL && guard != NULL);

    freelist_free(freelist, a);
    freelist_free(freelist, b);

    assert(freelist_alloc(freelist, 256) == a);

    freelist_destroy(freelist);
}

static void test_three_block_coalescing(void) {
    Freelist *freelist = create_freelist();

    void *a = freelist_alloc(freelist, 128);
    void *b = freelist_alloc(freelist, 128);
    void *c = freelist_alloc(freelist, 128);
    void *guard = freelist_alloc(freelist, 64);

    assert(a != NULL && b != NULL && c != NULL && guard != NULL);

    freelist_free(freelist, a);
    freelist_free(freelist, c);
    freelist_free(freelist, b);

    void *merged = freelist_alloc(freelist, 384);

    assert(merged == a);

    memset(merged, 0xAB, 384);
    verify_pattern(merged, 384, 0xAB);

    freelist_destroy(freelist);
}

static void test_nonadjacent_blocks(void) {
    Freelist *freelist = create_freelist();

    void *a = freelist_alloc(freelist, 128);
    void *b = freelist_alloc(freelist, 128);
    void *c = freelist_alloc(freelist, 128);
    void *d = freelist_alloc(freelist, 128);

    assert(a != NULL && b != NULL && c != NULL && d != NULL);

    memset(b, 0xAB, 128);

    freelist_free(freelist, a);
    freelist_free(freelist, c);

    void *large = freelist_alloc(freelist, 256);

    assert(large != NULL);
    assert(large != a && large != c);

    verify_pattern(b, 128, 0xAB);

    freelist_destroy(freelist);
}

static void test_wilderness_single_block(void) {
    Freelist *freelist = create_freelist();

    void *a = freelist_alloc(freelist, 64);

    assert(a != NULL);

    freelist_free(freelist, a);

    // A larger allocation must begin at the reclaimed address.
    assert(freelist_alloc(freelist, 4096) == a);

    freelist_destroy(freelist);
}

static void test_wilderness_no_predecessor(void) {
    Freelist *freelist = create_freelist();

    void *a = freelist_alloc(freelist, 128);
    void *b = freelist_alloc(freelist, 128);

    assert(a != NULL && b != NULL);

    memset(a, 0xAB, 128);

    freelist_free(freelist, b);

    assert(freelist_alloc(freelist, 4096) == b);

    verify_pattern(a, 128, 0xAB);

    freelist_destroy(freelist);
}

static void test_wilderness_nonadjacent_predecessor(void) {
    Freelist *freelist = create_freelist();

    void *a = freelist_alloc(freelist, 128);
    void *b = freelist_alloc(freelist, 128);
    void *c = freelist_alloc(freelist, 128);

    assert(a != NULL && b != NULL && c != NULL);

    freelist_free(freelist, a);
    freelist_free(freelist, c);

    // Reclaim c without losing the nonadjacent free block a.
    assert(freelist_alloc(freelist, 4096) == c);
    assert(freelist_alloc(freelist, 128) == a);

    freelist_destroy(freelist);
}

static void test_wilderness_predecessor_at_head(void) {
    Freelist *freelist = create_freelist();

    void *a = freelist_alloc(freelist, 128);
    void *b = freelist_alloc(freelist, 128);

    assert(a != NULL && b != NULL);

    freelist_free(freelist, a);
    freelist_free(freelist, b);

    // Both blocks must be reclaimed, leaving an empty free list.
    void *large = freelist_alloc(freelist, 4096);

    assert(large == a);

    memset(large, 0xAB, 4096);

    void *next = freelist_alloc(freelist, 128);

    assert(next != NULL);
    assert((uintptr_t)next >= (uintptr_t)large + 4096);

    verify_pattern(large, 4096, 0xAB);

    freelist_destroy(freelist);
}

static void test_wilderness_preserve_earlier_nodes(void) {
    Freelist *freelist = create_freelist();

    void *a = freelist_alloc(freelist, 128);
    void *b = freelist_alloc(freelist, 128);
    void *c = freelist_alloc(freelist, 128);
    void *d = freelist_alloc(freelist, 128);

    assert(a != NULL && b != NULL && c != NULL && d != NULL);

    freelist_free(freelist, a);
    freelist_free(freelist, c);
    freelist_free(freelist, d);

    // Reclaim c and d without losing a.
    assert(freelist_alloc(freelist, 4096) == c);
    assert(freelist_alloc(freelist, 128) == a);

    freelist_destroy(freelist);
}

static void test_wilderness_full_reclamation(void) {
    Freelist *freelist = create_freelist();

    void *blocks[64];

    for (size_t i = 0; i < 64; i++) {
        blocks[i] = freelist_alloc(freelist, 128);

        assert(blocks[i] != NULL);
    }

    // Introduce nonadjacent free blocks.
    for (size_t i = 0; i < 64; i += 2) {
        freelist_free(freelist, blocks[i]);
    }

    // Release the remaining allocations.
    for (size_t i = 1; i < 64; i += 2) {
        freelist_free(freelist, blocks[i]);
    }

    // The entire introduced region should now be reclaimed.
    assert(freelist_alloc(freelist, 32768) == blocks[0]);

    freelist_destroy(freelist);
}

static void test_incremental_commitment(void) {
    size_t page_size = platform_get_page_size();

    Freelist *freelist = freelist_create(page_size * 64, page_size);

    assert(freelist != NULL);

    for (size_t i = 0; i < 32; i++) {
        void *ptr = freelist_alloc(freelist, page_size);

        assert(ptr != NULL);

        memset(ptr, (unsigned char)i, page_size);
        verify_pattern(ptr, page_size, (unsigned char)i);
    }

    freelist_destroy(freelist);
}

static void test_large_allocation(void) {
    size_t page_size = platform_get_page_size();

    Freelist *freelist = create_freelist();

    size_t size = page_size * 32;

    void *ptr = freelist_alloc(freelist, size);

    assert(ptr != NULL);

    memset(ptr, 0xAB, size);
    verify_pattern(ptr, size, 0xAB);

    freelist_free(freelist, ptr);

    assert(freelist_alloc(freelist, size) == ptr);

    freelist_destroy(freelist);
}

static void test_exhaustion(void) {
    size_t page_size = platform_get_page_size();

    Freelist *freelist = freelist_create(page_size * 4, page_size);

    assert(freelist != NULL);

    void *blocks[1024];
    size_t count = 0;

    while (count < 1024) {
        void *ptr = freelist_alloc(freelist, 128);

        if (ptr == NULL) { break; }

        blocks[count++] = ptr;

        memset(ptr, 0xAB, 128);
    }

    assert(count > 0);
    assert(count < 1024);
    assert(freelist_alloc(freelist, 128) == NULL);

    for (size_t i = 0; i < count; i++) {
        verify_pattern(blocks[i], 128, 0xAB);
    }

    // Recover space without increasing the reservation.
    freelist_free(freelist, blocks[count / 2]);

    assert(freelist_alloc(freelist, 128) == blocks[count / 2]);

    freelist_destroy(freelist);
}

static void test_failed_allocation_preserves_state(void) {
    Freelist *freelist = create_freelist();

    void *a = freelist_alloc(freelist, 128);
    void *b = freelist_alloc(freelist, 128);

    assert(a != NULL && b != NULL);

    memset(b, 0xAB, 128);

    freelist_free(freelist, a);

    assert(freelist_alloc(freelist, SIZE_MAX) == NULL);
    assert(freelist_alloc(freelist, platform_get_page_size() * 512) == NULL);

    assert(freelist_alloc(freelist, 128) == a);

    verify_pattern(b, 128, 0xAB);

    freelist_destroy(freelist);
}

static void test_invalid_range(void) {
    Freelist *freelist = create_freelist();

    int foreign = 0;

    void *ptr = freelist_alloc(freelist, 128);

    assert(ptr != NULL);

    memset(ptr, 0xAB, 128);

    freelist_free(freelist, &foreign);
    freelist_free(freelist, freelist);

    verify_pattern(ptr, 128, 0xAB);

    freelist_free(freelist, ptr);

    assert(freelist_alloc(freelist, 128) == ptr);

    freelist_destroy(freelist);
}

static void test_invalid_alignment(void) {
    Freelist *freelist = create_freelist();

    void *ptr = freelist_alloc(freelist, 128);

    assert(ptr != NULL);

    memset(ptr, 0xAB, 128);

    freelist_free(freelist, (unsigned char *)ptr + 1);

    verify_pattern(ptr, 128, 0xAB);

    freelist_free(freelist, ptr);

    assert(freelist_alloc(freelist, 128) == ptr);

    freelist_destroy(freelist);
}

static void test_foreign_allocator(void) {
    Freelist *a = create_freelist();
    Freelist *b = create_freelist();

    void *ptr_a = freelist_alloc(a, 128);
    void *ptr_b = freelist_alloc(b, 128);

    assert(ptr_a != NULL && ptr_b != NULL);

    memset(ptr_a, 0x11, 128);
    memset(ptr_b, 0x22, 128);

    freelist_free(a, ptr_b);
    freelist_free(b, ptr_a);

    verify_pattern(ptr_a, 128, 0x11);
    verify_pattern(ptr_b, 128, 0x22);

    freelist_free(a, ptr_a);
    freelist_free(b, ptr_b);

    assert(freelist_alloc(a, 128) == ptr_a);
    assert(freelist_alloc(b, 128) == ptr_b);

    freelist_destroy(a);
    freelist_destroy(b);
}

static void test_clear(void) {
    Freelist *freelist = create_freelist();

    void *a = freelist_alloc(freelist, 128);
    void *b = freelist_alloc(freelist, 256);

    assert(a != NULL && b != NULL);

    freelist_clear(freelist);

    assert(freelist_alloc(freelist, 128) == a);
    assert(freelist_alloc(freelist, 256) == b);

    freelist_destroy(freelist);
}

static void test_clear_with_free_list(void) {
    Freelist *freelist = create_freelist();

    void *a = freelist_alloc(freelist, 128);
    void *b = freelist_alloc(freelist, 128);
    void *c = freelist_alloc(freelist, 128);

    assert(a != NULL && b != NULL && c != NULL);

    freelist_free(freelist, b);

    freelist_clear(freelist);

    void *large = freelist_alloc(freelist, 4096);

    assert(large == a);

    memset(large, 0xAB, 4096);

    void *next = freelist_alloc(freelist, 128);

    assert(next != NULL);
    assert((uintptr_t)next >= (uintptr_t)large + 4096);

    verify_pattern(large, 4096, 0xAB);

    freelist_destroy(freelist);
}

static void test_repeated_clear(void) {
    Freelist *freelist = create_freelist();

    void *first = freelist_alloc(freelist, 128);

    assert(first != NULL);

    for (size_t i = 0; i < 1000; i++) {
        freelist_clear(freelist);
        freelist_clear(freelist);

        assert(freelist_alloc(freelist, 128) == first);
        assert(freelist_alloc(freelist, 256) != NULL);
    }

    freelist_destroy(freelist);
}

static void test_repeated_reuse(void) {
    Freelist *freelist = create_freelist();

    void *first = freelist_alloc(freelist, 128);
    void *guard = freelist_alloc(freelist, 128);

    assert(first != NULL && guard != NULL);

    freelist_free(freelist, first);

    for (size_t i = 0; i < 100000; i++) {
        void *ptr = freelist_alloc(freelist, 128);

        assert(ptr == first);

        memset(ptr, (unsigned char)i, 128);
        verify_pattern(ptr, 128, (unsigned char)i);

        freelist_free(freelist, ptr);
    }

    freelist_destroy(freelist);
}

// Deterministic pseudo-random generator for reproducible tests.
static uint32_t next_random(uint32_t *state) {
    *state = *state * UINT32_C(1664525) + UINT32_C(1013904223);

    return *state;
}

static void verify_no_overlap(const Allocation *slots, size_t index) {
    uintptr_t start = (uintptr_t)slots[index].ptr;
    uintptr_t end = start + slots[index].size;

    for (size_t i = 0; i < ACTIVE_SLOTS; i++) {
        if (i == index || slots[i].ptr == NULL) { continue; }

        uintptr_t other_start = (uintptr_t)slots[i].ptr;
        uintptr_t other_end = other_start + slots[i].size;

        assert(end <= other_start || start >= other_end);
    }
}

static void test_randomized_workload(void) {
    Freelist *freelist = create_freelist();

    Allocation slots[ACTIVE_SLOTS] = {0};

    uint32_t state = UINT32_C(123456789);

    for (size_t i = 0; i < STRESS_ITERATIONS; i++) {
        size_t index = (next_random(&state) >> 16) % ACTIVE_SLOTS;

        Allocation *slot = &slots[index];

        if (slot->ptr != NULL) {
            verify_pattern(slot->ptr, slot->size, slot->pattern);

            freelist_free(freelist, slot->ptr);

            slot->ptr = NULL;
        }
        else {
            size_t size = ((next_random(&state) >> 16) % MAX_ALLOC_SIZE) + 1;

            void *ptr = freelist_alloc(freelist, size);

            assert(ptr != NULL);
            assert((uintptr_t)ptr % TEST_ALIGNMENT == 0);

            slot->ptr = ptr;
            slot->size = size;
            slot->pattern = (unsigned char)(next_random(&state) >> 24);

            verify_no_overlap(slots, index);

            memset(ptr, slot->pattern, size);
        }

        // Periodically verify every outstanding allocation.
        if (i % 256 == 0) {
            for (size_t j = 0; j < ACTIVE_SLOTS; j++) {
                if (slots[j].ptr == NULL) { continue; }

                verify_pattern(slots[j].ptr, slots[j].size, slots[j].pattern);
            }
        }
    }

    // Validate and release all remaining allocations.
    for (size_t i = 0; i < ACTIVE_SLOTS; i++) {
        if (slots[i].ptr == NULL) { continue; }

        verify_pattern(slots[i].ptr, slots[i].size, slots[i].pattern);

        freelist_free(freelist, slots[i].ptr);
    }

    freelist_destroy(freelist);
}

int main(void) {
    RUN_TEST(test_create_destroy);
    RUN_TEST(test_invalid_creation);
    RUN_TEST(test_creation_overflow);
    RUN_TEST(test_null_arguments);
    RUN_TEST(test_zero_allocation);
    RUN_TEST(test_allocation_overflow);
    RUN_TEST(test_single_allocation);
    RUN_TEST(test_alignment);
    RUN_TEST(test_allocation_isolation);
    RUN_TEST(test_exact_reuse);
    RUN_TEST(test_first_fit);
    RUN_TEST(test_skip_small_block);
    RUN_TEST(test_block_splitting);
    RUN_TEST(test_unsplittable_remainder);
    RUN_TEST(test_successor_coalescing);
    RUN_TEST(test_predecessor_coalescing);
    RUN_TEST(test_three_block_coalescing);
    RUN_TEST(test_nonadjacent_blocks);
    RUN_TEST(test_wilderness_single_block);
    RUN_TEST(test_wilderness_no_predecessor);
    RUN_TEST(test_wilderness_nonadjacent_predecessor);
    RUN_TEST(test_wilderness_predecessor_at_head);
    RUN_TEST(test_wilderness_preserve_earlier_nodes);
    RUN_TEST(test_wilderness_full_reclamation);
    RUN_TEST(test_incremental_commitment);
    RUN_TEST(test_large_allocation);
    RUN_TEST(test_exhaustion);
    RUN_TEST(test_failed_allocation_preserves_state);
    RUN_TEST(test_invalid_range);
    RUN_TEST(test_invalid_alignment);
    RUN_TEST(test_foreign_allocator);
    RUN_TEST(test_clear);
    RUN_TEST(test_clear_with_free_list);
    RUN_TEST(test_repeated_clear);
    RUN_TEST(test_repeated_reuse);
    RUN_TEST(test_randomized_workload);

    printf("\nAll freelist tests passed.\n");

    return 0;
}
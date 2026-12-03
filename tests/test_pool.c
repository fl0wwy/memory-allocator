#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <assert.h>
#include <string.h>

#include "pool.h"
#include "platform.h"

#define ALIGNMENT _Alignof(max_align_t)
#define RESERVE_SIZE (1024 * 1024)
#define BLOCK_SIZE 64
#define TEST_BLOCK_COUNT 1024

static size_t tests_passed = 0;

#define RUN_TEST(test) do { \
    printf("Running %-40s", #test); \
    test(); \
    tests_passed++; \
    printf("PASSED\n"); \
} while (0)

/*
 * Creates a pool with a standard configuration for testing.
 */
static Pool *create_test_pool(size_t block_size) {
    Pool *pool = pool_create(RESERVE_SIZE, platform_get_page_size(), block_size);

    assert(pool != NULL);

    return pool;
}

/*
 * Tests successful pool creation and destruction.
 */
static void test_create_destroy(void) {
    Pool *pool = create_test_pool(BLOCK_SIZE);

    pool_destroy(pool);
}

/*
 * Tests invalid creation parameters.
 */
static void test_invalid_creation(void) {
    size_t page_size = platform_get_page_size();

    assert(pool_create(0, page_size, BLOCK_SIZE) == NULL);
    assert(pool_create(RESERVE_SIZE, 0, BLOCK_SIZE) == NULL);
    assert(pool_create(RESERVE_SIZE, page_size, 0) == NULL);
    assert(pool_create(page_size, page_size * 2, BLOCK_SIZE) == NULL);
}

/*
 * Tests a block that cannot fit inside the reservation.
 */
static void test_oversized_block(void) {
    size_t page_size = platform_get_page_size();

    assert(pool_create(page_size, page_size, page_size) == NULL);
    assert(pool_create(page_size, page_size, page_size * 2) == NULL);
}

/*
 * Tests arithmetic overflow during creation.
 */
static void test_creation_overflow(void) {
    size_t page_size = platform_get_page_size();

    assert(pool_create(RESERVE_SIZE, page_size, SIZE_MAX) == NULL);
    assert(pool_create(SIZE_MAX, page_size, BLOCK_SIZE) == NULL);
    assert(pool_create(RESERVE_SIZE, SIZE_MAX, BLOCK_SIZE) == NULL);
}

/*
 * Tests NULL handling in the public interface.
 */
static void test_null_arguments(void) {
    assert(pool_alloc(NULL) == NULL);

    pool_free(NULL, NULL);
    pool_destroy(NULL);
    pool_clear(NULL);

    Pool *pool = create_test_pool(BLOCK_SIZE);

    pool_free(pool, NULL);
    pool_destroy(pool);
}

/*
 * Tests allocation and access to an individual block.
 */
static void test_single_allocation(void) {
    Pool *pool = create_test_pool(BLOCK_SIZE);

    unsigned char *block = pool_alloc(pool);

    assert(block != NULL);

    memset(block, 0xAB, BLOCK_SIZE);

    for (size_t i = 0; i < BLOCK_SIZE; i++) {
        assert(block[i] == 0xAB);
    }

    pool_destroy(pool);
}

/*
 * Tests that allocations satisfy the default alignment requirement.
 */
static void test_alignment(void) {
    const size_t sizes[] = {
        1, 2, 3, 7, 8, 15, 16, 17,
        31, 32, 33, 63, 64, 65, 127, 128
    };

    for (size_t i = 0; i < sizeof(sizes) / sizeof(sizes[0]); i++) {
        Pool *pool = create_test_pool(sizes[i]);

        for (size_t j = 0; j < 100; j++) {
            void *block = pool_alloc(pool);

            assert(block != NULL);
            assert((uintptr_t)block % ALIGNMENT == 0);
        }

        pool_destroy(pool);
    }
}

/*
 * Tests that blocks smaller than sizeof(size_t) can be freed
 * and reused safely.
 */
static void test_small_blocks(void) {
    Pool *pool = create_test_pool(1);

    unsigned char *a = pool_alloc(pool);
    unsigned char *b = pool_alloc(pool);

    assert(a != NULL);
    assert(b != NULL);
    assert(a != b);

    *a = 0xAA;
    *b = 0xBB;

    pool_free(pool, a);

    unsigned char *reused = pool_alloc(pool);

    assert(reused == a);
    assert(*b == 0xBB);

    pool_destroy(pool);
}

/*
 * Tests the spacing between consecutive blocks.
 */
static void test_block_spacing(void) {
    size_t requested_size = 37;
    size_t expected_stride = requested_size;

    if (expected_stride < sizeof(size_t)) {
        expected_stride = sizeof(size_t);
    }

    size_t remainder = expected_stride % ALIGNMENT;

    if (remainder != 0) {
        expected_stride += ALIGNMENT - remainder;
    }

    Pool *pool = create_test_pool(requested_size);

    void *a = pool_alloc(pool);
    void *b = pool_alloc(pool);
    void *c = pool_alloc(pool);

    assert(a != NULL);
    assert(b != NULL);
    assert(c != NULL);

    assert((uintptr_t)b - (uintptr_t)a == expected_stride);
    assert((uintptr_t)c - (uintptr_t)b == expected_stride);

    pool_destroy(pool);
}

/*
 * Tests that writing to one block does not corrupt another.
 */
static void test_memory_isolation(void) {
    Pool *pool = create_test_pool(BLOCK_SIZE);

    unsigned char *blocks[128];

    for (size_t i = 0; i < 128; i++) {
        blocks[i] = pool_alloc(pool);

        assert(blocks[i] != NULL);

        memset(blocks[i], (unsigned char)i, BLOCK_SIZE);
    }

    for (size_t i = 0; i < 128; i++) {
        for (size_t j = 0; j < BLOCK_SIZE; j++) {
            assert(blocks[i][j] == (unsigned char)i);
        }
    }

    pool_destroy(pool);
}

/*
 * Tests reuse of a single freed block.
 */
static void test_single_block_reuse(void) {
    Pool *pool = create_test_pool(BLOCK_SIZE);

    void *a = pool_alloc(pool);
    void *b = pool_alloc(pool);

    assert(a != NULL);
    assert(b != NULL);

    pool_free(pool, a);

    assert(pool_alloc(pool) == a);

    void *c = pool_alloc(pool);

    assert(c != NULL);
    assert(c != a);
    assert(c != b);

    pool_destroy(pool);
}

/*
 * Tests the LIFO ordering of the intrusive free list.
 */
static void test_free_list_lifo(void) {
    Pool *pool = create_test_pool(BLOCK_SIZE);

    void *blocks[10];

    for (size_t i = 0; i < 10; i++) {
        blocks[i] = pool_alloc(pool);

        assert(blocks[i] != NULL);
    }

    for (size_t i = 0; i < 10; i++) {
        pool_free(pool, blocks[i]);
    }

    for (size_t i = 10; i > 0; i--) {
        assert(pool_alloc(pool) == blocks[i - 1]);
    }

    pool_destroy(pool);
}

/*
 * Tests freeing nonconsecutive blocks without corrupting
 * allocations that remain active.
 */
static void test_nonconsecutive_reuse(void) {
    Pool *pool = create_test_pool(BLOCK_SIZE);

    unsigned char *blocks[10];

    for (size_t i = 0; i < 10; i++) {
        blocks[i] = pool_alloc(pool);

        assert(blocks[i] != NULL);

        memset(blocks[i], (unsigned char)i, BLOCK_SIZE);
    }

    for (size_t i = 0; i < 10; i += 2) {
        pool_free(pool, blocks[i]);
    }

    for (size_t i = 8;; i -= 2) {
        assert(pool_alloc(pool) == blocks[i]);

        if (i == 0) { break; }
    }

    for (size_t i = 1; i < 10; i += 2) {
        for (size_t j = 0; j < BLOCK_SIZE; j++) {
            assert(blocks[i][j] == (unsigned char)i);
        }
    }

    pool_destroy(pool);
}

/*
 * Tests that reusing a free block does not move the allocation
 * position backward or overlap existing blocks.
 */
static void test_position_after_reuse(void) {
    Pool *pool = create_test_pool(BLOCK_SIZE);

    void *a = pool_alloc(pool);
    void *b = pool_alloc(pool);
    void *c = pool_alloc(pool);

    assert(a != NULL);
    assert(b != NULL);
    assert(c != NULL);

    uintptr_t stride = (uintptr_t)b - (uintptr_t)a;

    pool_free(pool, a);

    assert(pool_alloc(pool) == a);

    void *d = pool_alloc(pool);

    assert(d != NULL);
    assert((uintptr_t)d == (uintptr_t)c + stride);

    pool_destroy(pool);
}

/*
 * Tests allocations spanning multiple committed pages.
 */
static void test_incremental_commitment(void) {
    Pool *pool = create_test_pool(BLOCK_SIZE);

    unsigned char *blocks[TEST_BLOCK_COUNT];

    for (size_t i = 0; i < TEST_BLOCK_COUNT; i++) {
        blocks[i] = pool_alloc(pool);

        assert(blocks[i] != NULL);

        memset(blocks[i], (unsigned char)i, BLOCK_SIZE);
    }

    for (size_t i = 0; i < TEST_BLOCK_COUNT; i++) {
        for (size_t j = 0; j < BLOCK_SIZE; j++) {
            assert(blocks[i][j] == (unsigned char)i);
        }
    }

    pool_destroy(pool);
}

/*
 * Tests allocations larger than the commitment granularity.
 */
static void test_large_blocks(void) {
    size_t page_size = platform_get_page_size();
    size_t block_size = page_size * 3 + 17;

    Pool *pool = create_test_pool(block_size);

    unsigned char *a = pool_alloc(pool);
    unsigned char *b = pool_alloc(pool);

    assert(a != NULL);
    assert(b != NULL);

    memset(a, 0xAA, block_size);
    memset(b, 0xBB, block_size);

    for (size_t i = 0; i < block_size; i++) {
        assert(a[i] == 0xAA);
        assert(b[i] == 0xBB);
    }

    pool_free(pool, a);

    assert(pool_alloc(pool) == a);

    pool_destroy(pool);
}

/*
 * Tests reservation exhaustion and subsequent reuse of freed blocks.
 */
static void test_reservation_exhaustion(void) {
    size_t page_size = platform_get_page_size();

    Pool *pool = pool_create(page_size, page_size, BLOCK_SIZE);

    assert(pool != NULL);

    size_t capacity = page_size / BLOCK_SIZE + 1;

    void **blocks = malloc(capacity * sizeof(void *));

    assert(blocks != NULL);

    size_t count = 0;

    while (count < capacity) {
        void *block = pool_alloc(pool);

        if (block == NULL) { break; }

        blocks[count++] = block;
    }

    assert(count > 0);
    assert(count < capacity);
    assert(pool_alloc(pool) == NULL);
    assert(pool_alloc(pool) == NULL);

    pool_free(pool, blocks[0]);

    assert(pool_alloc(pool) == blocks[0]);
    assert(pool_alloc(pool) == NULL);

    free(blocks);
    pool_destroy(pool);
}

/*
 * Tests that pointers inside a block are rejected.
 */
static void test_invalid_block_boundary(void) {
    Pool *pool = create_test_pool(BLOCK_SIZE);

    unsigned char *a = pool_alloc(pool);
    unsigned char *b = pool_alloc(pool);

    assert(a != NULL);
    assert(b != NULL);

    memset(a, 0xAA, BLOCK_SIZE);

    pool_free(pool, a + 1);
    pool_free(pool, a + BLOCK_SIZE - 1);

    void *c = pool_alloc(pool);

    assert(c != NULL);
    assert(c != a);
    assert(c != b);

    for (size_t i = 0; i < BLOCK_SIZE; i++) {
        assert(a[i] == 0xAA);
    }

    pool_destroy(pool);
}

/*
 * Tests rejection of pointers outside the introduced block region.
 */
static void test_invalid_pointer_range(void) {
    Pool *pool = create_test_pool(BLOCK_SIZE);

    unsigned char *a = pool_alloc(pool);

    assert(a != NULL);

    unsigned char external[BLOCK_SIZE];

    pool_free(pool, external);
    pool_free(pool, pool);

    // The beginning of the next block has not been allocated yet.
    pool_free(pool, a + BLOCK_SIZE);

    void *b = pool_alloc(pool);
    void *c = pool_alloc(pool);

    assert(b != NULL);
    assert(c != NULL);
    assert(b != a);
    assert(c != a);
    assert(b != c);

    pool_destroy(pool);
}

/*
 * Tests rejection of a block belonging to another pool.
 */
static void test_foreign_pool_pointer(void) {
    Pool *first = create_test_pool(BLOCK_SIZE);
    Pool *second = create_test_pool(BLOCK_SIZE);

    unsigned char *a = pool_alloc(first);
    unsigned char *b = pool_alloc(second);

    assert(a != NULL);
    assert(b != NULL);

    memset(b, 0xBB, BLOCK_SIZE);

    pool_free(first, b);

    void *c = pool_alloc(first);

    assert(c != NULL);
    assert(c != a);
    assert(c != b);

    for (size_t i = 0; i < BLOCK_SIZE; i++) {
        assert(b[i] == 0xBB);
    }

    pool_destroy(first);
    pool_destroy(second);
}

/*
 * Tests resetting the allocation position.
 */
static void test_clear(void) {
    Pool *pool = create_test_pool(BLOCK_SIZE);

    void *blocks[100];

    for (size_t i = 0; i < 100; i++) {
        blocks[i] = pool_alloc(pool);

        assert(blocks[i] != NULL);
    }

    pool_clear(pool);

    for (size_t i = 0; i < 100; i++) {
        assert(pool_alloc(pool) == blocks[i]);
    }

    pool_destroy(pool);
}

/*
 * Tests that clearing the pool also discards the free list.
 */
static void test_clear_with_free_list(void) {
    Pool *pool = create_test_pool(BLOCK_SIZE);

    void *a = pool_alloc(pool);
    void *b = pool_alloc(pool);
    void *c = pool_alloc(pool);

    assert(a != NULL);
    assert(b != NULL);
    assert(c != NULL);

    pool_free(pool, a);
    pool_free(pool, c);

    pool_clear(pool);

    assert(pool_alloc(pool) == a);
    assert(pool_alloc(pool) == b);
    assert(pool_alloc(pool) == c);

    pool_destroy(pool);
}

/*
 * Tests repeated clearing, including clearing an empty pool.
 */
static void test_repeated_clear(void) {
    Pool *pool = create_test_pool(BLOCK_SIZE);

    pool_clear(pool);
    pool_clear(pool);

    void *first = pool_alloc(pool);

    assert(first != NULL);

    for (size_t i = 0; i < 1000; i++) {
        pool_clear(pool);

        assert(pool_alloc(pool) == first);
    }

    pool_destroy(pool);
}

/*
 * Tests repeated allocation and deallocation of the same block.
 */
static void test_repeated_reuse(void) {
    Pool *pool = create_test_pool(BLOCK_SIZE);

    void *first = pool_alloc(pool);

    assert(first != NULL);

    for (size_t i = 0; i < 100000; i++) {
        pool_free(pool, first);

        assert(pool_alloc(pool) == first);
    }

    pool_destroy(pool);
}

/*
 * Tests mixed allocation and deallocation operations while
 * tracking the contents of every active block.
 */
static void test_mixed_operations(void) {
    Pool *pool = create_test_pool(BLOCK_SIZE);

    unsigned char *blocks[256] = { NULL };

    // Deterministic pseudo-random sequence.
    uint32_t state = 123456789u;

    for (size_t i = 0; i < 50000; i++) {
        state = state * 1664525u + 1013904223u;

        size_t index = (state >> 16) % 256;

        if (blocks[index] != NULL) {
            for (size_t j = 0; j < BLOCK_SIZE; j++) {
                assert(blocks[index][j] == (unsigned char)index);
            }

            pool_free(pool, blocks[index]);

            blocks[index] = NULL;
        }
        else {
            unsigned char *block = pool_alloc(pool);

            assert(block != NULL);

            // Ensure the allocation does not overlap an active block.
            for (size_t j = 0; j < 256; j++) {
                assert(block != blocks[j]);
            }

            blocks[index] = block;

            memset(block, (unsigned char)index, BLOCK_SIZE);
        }
    }

    for (size_t i = 0; i < 256; i++) {
        if (blocks[i] != NULL) {
            for (size_t j = 0; j < BLOCK_SIZE; j++) {
                assert(blocks[i][j] == (unsigned char)i);
            }

            pool_free(pool, blocks[i]);
        }
    }

    pool_destroy(pool);
}

int main(void) {
    printf("\n=== Pool Allocator Tests ===\n\n");

    RUN_TEST(test_create_destroy);
    RUN_TEST(test_invalid_creation);
    RUN_TEST(test_oversized_block);
    RUN_TEST(test_creation_overflow);
    RUN_TEST(test_null_arguments);
    RUN_TEST(test_single_allocation);
    RUN_TEST(test_alignment);
    RUN_TEST(test_small_blocks);
    RUN_TEST(test_block_spacing);
    RUN_TEST(test_memory_isolation);
    RUN_TEST(test_single_block_reuse);
    RUN_TEST(test_free_list_lifo);
    RUN_TEST(test_nonconsecutive_reuse);
    RUN_TEST(test_position_after_reuse);
    RUN_TEST(test_incremental_commitment);
    RUN_TEST(test_large_blocks);
    RUN_TEST(test_reservation_exhaustion);
    RUN_TEST(test_invalid_block_boundary);
    RUN_TEST(test_invalid_pointer_range);
    RUN_TEST(test_foreign_pool_pointer);
    RUN_TEST(test_clear);
    RUN_TEST(test_clear_with_free_list);
    RUN_TEST(test_repeated_clear);
    RUN_TEST(test_repeated_reuse);
    RUN_TEST(test_mixed_operations);

    printf("\nAll %zu pool tests passed.\n\n", tests_passed);

    return EXIT_SUCCESS;
}
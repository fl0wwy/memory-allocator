#include <assert.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <stdbool.h>
#include "memalloc.h"

#define RESERVE_SIZE MiB(16)
#define COMMIT_GRANULARITY KiB(64)
#define LARGE_ALLOCATION MiB(1)

#define RUN_TEST(test) do { \
    test(); \
    printf("[PASS] %s\n", #test); \
} while (0)

/* Verify the common invariants of a valid virtual memory state. */
static void check_stats(MemoryStats stats) {
    assert(stats.reserved > 0);
    assert(stats.committed > 0);
    assert(stats.commit_granularity > 0);

    assert(stats.committed <= stats.reserved);
    assert(stats.commit_granularity <= stats.reserved);
    assert(stats.committed >= stats.commit_granularity);
}

/* Verify the initial state of a newly created allocator. */
static void check_initial_stats(MemoryStats stats) {
    check_stats(stats);

    assert(stats.reserved >= RESERVE_SIZE);
    assert(stats.commit_granularity >= COMMIT_GRANULARITY);
    assert(stats.committed == stats.commit_granularity);
}

/* Verify that two statistics snapshots contain identical values. */
static void check_equal_stats(MemoryStats a, MemoryStats b) {
    assert(a.reserved == b.reserved);
    assert(a.committed == b.committed);
    assert(a.commit_granularity == b.commit_granularity);
}

/* Verify that commitment expanded without changing the reservation. */
static void check_commit_growth(MemoryStats before, MemoryStats after) {
    check_stats(before);
    check_stats(after);

    assert(after.reserved == before.reserved);
    assert(after.commit_granularity == before.commit_granularity);
    assert(after.committed > before.committed);
}

static void test_kib_conversion(void) {
    assert(KiB(0) == 0);
    assert(KiB(1) == 1024);
    assert(KiB(2) == 2048);
    assert(KiB(64) == 65536);
    assert(KiB(1024) == 1048576);
}

static void test_mib_conversion(void) {
    assert(MiB(0) == 0);
    assert(MiB(1) == 1048576);
    assert(MiB(2) == 2097152);
    assert(MiB(16) == 16777216);

    assert(MiB(1) == KiB(1024));
}

static void test_gib_conversion(void) {
    assert(GiB(0) == 0);
    assert(GiB(1) == UINT64_C(1073741824));
    assert(GiB(2) == UINT64_C(2147483648));

    assert(GiB(1) == MiB(1024));
}

static void test_memory_size_expressions(void) {
    assert(KiB(2 + 3) == 5120);
    assert(MiB(2 * 3) == 6291456);

    assert(MiB(1) + KiB(512) == 1572864);
    assert(GiB(1) + MiB(512) == UINT64_C(1610612736));
}

static void test_memory_size_argument_evaluation(void) {
    size_t value = 1;

    assert(KiB(value++) == 1024);
    assert(value == 2);

    assert(MiB(value++) == 2097152);
    assert(value == 3);

    assert(GiB(value++) == UINT64_C(3221225472));
    assert(value == 4);
}

static void test_null_stats(void) {
    MemoryStats stats = memalloc_get_stats(NULL);

    assert(stats.reserved == 0);
    assert(stats.committed == 0);
    assert(stats.commit_granularity == 0);
}

static void test_arena_initial_stats(void) {
    Arena *arena = arena_create(RESERVE_SIZE, COMMIT_GRANULARITY);

    assert(arena != NULL);

    check_initial_stats(memalloc_get_stats(arena));

    arena_destroy(arena);
}

static void test_stack_initial_stats(void) {
    Stack *stack = stack_create(RESERVE_SIZE, COMMIT_GRANULARITY);

    assert(stack != NULL);

    check_initial_stats(memalloc_get_stats(stack));

    stack_destroy(stack);
}

static void test_pool_initial_stats(void) {
    Pool *pool = pool_create(RESERVE_SIZE, COMMIT_GRANULARITY, 128);

    assert(pool != NULL);

    check_initial_stats(memalloc_get_stats(pool));

    pool_destroy(pool);
}

static void test_freelist_initial_stats(void) {
    Freelist *freelist = freelist_create(RESERVE_SIZE, COMMIT_GRANULARITY);

    assert(freelist != NULL);

    check_initial_stats(memalloc_get_stats(freelist));

    freelist_destroy(freelist);
}

static void test_buddy_initial_stats(void) {
    Buddy *buddy = buddy_create(RESERVE_SIZE, COMMIT_GRANULARITY);

    assert(buddy != NULL);

    check_initial_stats(memalloc_get_stats(buddy));

    buddy_destroy(buddy);
}

static void test_arena_commit_growth(void) {
    Arena *arena = arena_create(RESERVE_SIZE, COMMIT_GRANULARITY);

    assert(arena != NULL);

    MemoryStats before = memalloc_get_stats(arena);

    void *ptr = arena_push(arena, LARGE_ALLOCATION, false);

    assert(ptr != NULL);

    memset(ptr, 0xAB, LARGE_ALLOCATION);

    MemoryStats after = memalloc_get_stats(arena);

    check_commit_growth(before, after);
    assert(after.committed >= LARGE_ALLOCATION);

    arena_destroy(arena);
}

static void test_stack_commit_growth(void) {
    Stack *stack = stack_create(RESERVE_SIZE, COMMIT_GRANULARITY);

    assert(stack != NULL);

    MemoryStats before = memalloc_get_stats(stack);

    void *ptr = stack_push(stack, LARGE_ALLOCATION);

    assert(ptr != NULL);

    memset(ptr, 0xAB, LARGE_ALLOCATION);

    MemoryStats after = memalloc_get_stats(stack);

    check_commit_growth(before, after);
    assert(after.committed >= LARGE_ALLOCATION);

    stack_destroy(stack);
}

static void test_pool_commit_growth(void) {
    Pool *pool = pool_create(RESERVE_SIZE, COMMIT_GRANULARITY, LARGE_ALLOCATION);

    assert(pool != NULL);

    MemoryStats before = memalloc_get_stats(pool);

    void *ptr = pool_alloc(pool);

    assert(ptr != NULL);

    memset(ptr, 0xAB, LARGE_ALLOCATION);

    MemoryStats after = memalloc_get_stats(pool);

    check_commit_growth(before, after);
    assert(after.committed >= LARGE_ALLOCATION);

    pool_destroy(pool);
}

static void test_freelist_commit_growth(void) {
    Freelist *freelist = freelist_create(RESERVE_SIZE, COMMIT_GRANULARITY);

    assert(freelist != NULL);

    MemoryStats before = memalloc_get_stats(freelist);

    void *ptr = freelist_alloc(freelist, LARGE_ALLOCATION);

    assert(ptr != NULL);

    memset(ptr, 0xAB, LARGE_ALLOCATION);

    MemoryStats after = memalloc_get_stats(freelist);

    check_commit_growth(before, after);
    assert(after.committed >= LARGE_ALLOCATION);

    freelist_destroy(freelist);
}

static void test_buddy_commit_growth(void) {
    Buddy *buddy = buddy_create(RESERVE_SIZE, COMMIT_GRANULARITY);

    assert(buddy != NULL);

    MemoryStats before = memalloc_get_stats(buddy);

    void *ptr = buddy_alloc(buddy, LARGE_ALLOCATION);

    assert(ptr != NULL);

    memset(ptr, 0xAB, LARGE_ALLOCATION);

    MemoryStats after = memalloc_get_stats(buddy);

    check_commit_growth(before, after);
    assert(after.committed >= LARGE_ALLOCATION);

    buddy_destroy(buddy);
}

static void test_arena_clear_retains_commitment(void) {
    Arena *arena = arena_create(RESERVE_SIZE, COMMIT_GRANULARITY);

    assert(arena != NULL);
    assert(arena_push(arena, LARGE_ALLOCATION, false) != NULL);

    MemoryStats before = memalloc_get_stats(arena);

    arena_clear(arena);

    check_equal_stats(before, memalloc_get_stats(arena));

    arena_destroy(arena);
}

static void test_stack_clear_retains_commitment(void) {
    Stack *stack = stack_create(RESERVE_SIZE, COMMIT_GRANULARITY);

    assert(stack != NULL);
    assert(stack_push(stack, LARGE_ALLOCATION) != NULL);

    MemoryStats before = memalloc_get_stats(stack);

    stack_clear(stack);

    check_equal_stats(before, memalloc_get_stats(stack));

    stack_destroy(stack);
}

static void test_pool_clear_retains_commitment(void) {
    Pool *pool = pool_create(RESERVE_SIZE, COMMIT_GRANULARITY, LARGE_ALLOCATION);

    assert(pool != NULL);
    assert(pool_alloc(pool) != NULL);

    MemoryStats before = memalloc_get_stats(pool);

    pool_clear(pool);

    check_equal_stats(before, memalloc_get_stats(pool));

    pool_destroy(pool);
}

static void test_freelist_clear_retains_commitment(void) {
    Freelist *freelist = freelist_create(RESERVE_SIZE, COMMIT_GRANULARITY);

    assert(freelist != NULL);
    assert(freelist_alloc(freelist, LARGE_ALLOCATION) != NULL);

    MemoryStats before = memalloc_get_stats(freelist);

    freelist_clear(freelist);

    check_equal_stats(before, memalloc_get_stats(freelist));

    freelist_destroy(freelist);
}

static void test_buddy_clear_retains_commitment(void) {
    Buddy *buddy = buddy_create(RESERVE_SIZE, COMMIT_GRANULARITY);

    assert(buddy != NULL);
    assert(buddy_alloc(buddy, LARGE_ALLOCATION) != NULL);

    MemoryStats before = memalloc_get_stats(buddy);

    buddy_clear(buddy);

    check_equal_stats(before, memalloc_get_stats(buddy));

    buddy_destroy(buddy);
}

static void test_deallocation_retains_commitment(void) {
    Stack *stack = stack_create(RESERVE_SIZE, COMMIT_GRANULARITY);
    Pool *pool = pool_create(RESERVE_SIZE, COMMIT_GRANULARITY, LARGE_ALLOCATION);
    Freelist *freelist = freelist_create(RESERVE_SIZE, COMMIT_GRANULARITY);
    Buddy *buddy = buddy_create(RESERVE_SIZE, COMMIT_GRANULARITY);

    assert(stack != NULL);
    assert(pool != NULL);
    assert(freelist != NULL);
    assert(buddy != NULL);

    void *a = stack_push(stack, LARGE_ALLOCATION);
    void *b = pool_alloc(pool);
    void *c = freelist_alloc(freelist, LARGE_ALLOCATION);
    void *d = buddy_alloc(buddy, LARGE_ALLOCATION);

    assert(a != NULL && b != NULL && c != NULL && d != NULL);

    MemoryStats stack_stats = memalloc_get_stats(stack);
    MemoryStats pool_stats = memalloc_get_stats(pool);
    MemoryStats freelist_stats = memalloc_get_stats(freelist);
    MemoryStats buddy_stats = memalloc_get_stats(buddy);

    stack_pop(stack);
    pool_free(pool, b);
    freelist_free(freelist, c);
    buddy_free(buddy, d);

    check_equal_stats(stack_stats, memalloc_get_stats(stack));
    check_equal_stats(pool_stats, memalloc_get_stats(pool));
    check_equal_stats(freelist_stats, memalloc_get_stats(freelist));
    check_equal_stats(buddy_stats, memalloc_get_stats(buddy));

    stack_destroy(stack);
    pool_destroy(pool);
    freelist_destroy(freelist);
    buddy_destroy(buddy);
}

static void test_failed_allocation_preserves_stats(void) {
    Arena *arena = arena_create(RESERVE_SIZE, COMMIT_GRANULARITY);
    Stack *stack = stack_create(RESERVE_SIZE, COMMIT_GRANULARITY);
    Freelist *freelist = freelist_create(RESERVE_SIZE, COMMIT_GRANULARITY);
    Buddy *buddy = buddy_create(RESERVE_SIZE, COMMIT_GRANULARITY);

    assert(arena != NULL);
    assert(stack != NULL);
    assert(freelist != NULL);
    assert(buddy != NULL);

    MemoryStats arena_stats = memalloc_get_stats(arena);
    MemoryStats stack_stats = memalloc_get_stats(stack);
    MemoryStats freelist_stats = memalloc_get_stats(freelist);
    MemoryStats buddy_stats = memalloc_get_stats(buddy);

    assert(arena_push(arena, SIZE_MAX, false) == NULL);
    assert(stack_push(stack, SIZE_MAX) == NULL);
    assert(freelist_alloc(freelist, SIZE_MAX) == NULL);
    assert(buddy_alloc(buddy, SIZE_MAX) == NULL);

    check_equal_stats(arena_stats, memalloc_get_stats(arena));
    check_equal_stats(stack_stats, memalloc_get_stats(stack));
    check_equal_stats(freelist_stats, memalloc_get_stats(freelist));
    check_equal_stats(buddy_stats, memalloc_get_stats(buddy));

    arena_destroy(arena);
    stack_destroy(stack);
    freelist_destroy(freelist);
    buddy_destroy(buddy);
}

static void test_independent_allocator_stats(void) {
    Arena *a = arena_create(MiB(16), KiB(64));
    Arena *b = arena_create(MiB(32), KiB(128));

    assert(a != NULL && b != NULL);

    MemoryStats a_before = memalloc_get_stats(a);
    MemoryStats b_before = memalloc_get_stats(b);

    assert(a_before.reserved < b_before.reserved);
    assert(a_before.commit_granularity < b_before.commit_granularity);

    assert(arena_push(a, LARGE_ALLOCATION, false) != NULL);

    check_commit_growth(a_before, memalloc_get_stats(a));
    check_equal_stats(b_before, memalloc_get_stats(b));

    arena_destroy(a);
    arena_destroy(b);
}

static void test_stats_snapshot(void) {
    Arena *arena = arena_create(RESERVE_SIZE, COMMIT_GRANULARITY);

    assert(arena != NULL);

    MemoryStats snapshot = memalloc_get_stats(arena);
    MemoryStats original = snapshot;

    assert(arena_push(arena, LARGE_ALLOCATION, false) != NULL);

    // Previously returned statistics must remain unchanged.
    check_equal_stats(snapshot, original);
    check_commit_growth(snapshot, memalloc_get_stats(arena));

    arena_destroy(arena);
}

static void test_const_allocator_pointer(void) {
    Arena *arena = arena_create(RESERVE_SIZE, COMMIT_GRANULARITY);

    assert(arena != NULL);

    const Arena *const_arena = arena;

    check_equal_stats(
        memalloc_get_stats(arena),
        memalloc_get_stats(const_arena)
    );

    arena_destroy(arena);
}

static void test_all_allocators_through_public_header(void) {
    Arena *arena = arena_create(RESERVE_SIZE, COMMIT_GRANULARITY);
    Stack *stack = stack_create(RESERVE_SIZE, COMMIT_GRANULARITY);
    Pool *pool = pool_create(RESERVE_SIZE, COMMIT_GRANULARITY, sizeof(int));
    Freelist *freelist = freelist_create(RESERVE_SIZE, COMMIT_GRANULARITY);
    Buddy *buddy = buddy_create(RESERVE_SIZE, COMMIT_GRANULARITY);

    assert(arena != NULL);
    assert(stack != NULL);
    assert(pool != NULL);
    assert(freelist != NULL);
    assert(buddy != NULL);

    int *a = arena_push(arena, sizeof(int), false);
    int *b = stack_push(stack, sizeof(int));
    int *c = pool_alloc(pool);
    int *d = freelist_alloc(freelist, sizeof(int));
    int *e = buddy_alloc(buddy, sizeof(int));

    assert(a != NULL && b != NULL && c != NULL && d != NULL && e != NULL);

    *a = 10;
    *b = 20;
    *c = 30;
    *d = 40;
    *e = 50;

    assert(*a + *b + *c + *d + *e == 150);

    const void *allocators[] = {
        arena,
        stack,
        pool,
        freelist,
        buddy
    };

    // Retrieve statistics without knowing the concrete allocator type.
    for (size_t i = 0; i < sizeof(allocators) / sizeof(allocators[0]); i++) {
        check_stats(memalloc_get_stats(allocators[i]));
    }

    arena_clear(arena);
    stack_pop(stack);
    pool_free(pool, c);
    freelist_free(freelist, d);
    buddy_free(buddy, e);

    arena_destroy(arena);
    stack_destroy(stack);
    pool_destroy(pool);
    freelist_destroy(freelist);
    buddy_destroy(buddy);
}

int main(void) {
    printf("Running memalloc public API tests...\n\n");

    RUN_TEST(test_kib_conversion);
    RUN_TEST(test_mib_conversion);
    RUN_TEST(test_gib_conversion);
    RUN_TEST(test_memory_size_expressions);
    RUN_TEST(test_memory_size_argument_evaluation);
    RUN_TEST(test_null_stats);

    RUN_TEST(test_arena_initial_stats);
    RUN_TEST(test_stack_initial_stats);
    RUN_TEST(test_pool_initial_stats);
    RUN_TEST(test_freelist_initial_stats);
    RUN_TEST(test_buddy_initial_stats);

    RUN_TEST(test_arena_commit_growth);
    RUN_TEST(test_stack_commit_growth);
    RUN_TEST(test_pool_commit_growth);
    RUN_TEST(test_freelist_commit_growth);
    RUN_TEST(test_buddy_commit_growth);

    RUN_TEST(test_arena_clear_retains_commitment);
    RUN_TEST(test_stack_clear_retains_commitment);
    RUN_TEST(test_pool_clear_retains_commitment);
    RUN_TEST(test_freelist_clear_retains_commitment);
    RUN_TEST(test_buddy_clear_retains_commitment);

    RUN_TEST(test_deallocation_retains_commitment);
    RUN_TEST(test_failed_allocation_preserves_stats);
    RUN_TEST(test_independent_allocator_stats);
    RUN_TEST(test_stats_snapshot);
    RUN_TEST(test_const_allocator_pointer);
    RUN_TEST(test_all_allocators_through_public_header);

    printf("\nAll 27 memalloc public API tests passed.\n");

    return 0;
}
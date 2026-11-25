#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>

#include "platform.h"

#define CHECK(condition)                                      \
    do {                                                      \
        if (!(condition)) {                                   \
            fprintf(stderr,                                   \
                    "[FAIL] %s:%d: %s\n",                      \
                    __FILE__, __LINE__, #condition);            \
            exit(EXIT_FAILURE);                               \
        }                                                     \
    } while (0)


static void test_page_size(void) {
    size_t page_size = platform_get_page_size();

    CHECK(page_size > 0);

    printf("[PASS] Page size: %zu bytes\n", page_size);
}


static void test_reserve_release(void) {
    size_t page_size = platform_get_page_size();
    void *memory = platform_memory_reserve(page_size);

    CHECK(memory != NULL);
    CHECK((uintptr_t)memory % page_size == 0);
    CHECK(platform_memory_release(memory, page_size));

    puts("[PASS] Reserve and release");
}


static void test_commit(void) {
    size_t page_size = platform_get_page_size();
    unsigned char *memory = platform_memory_reserve(page_size);
    size_t i;

    CHECK(memory != NULL);
    CHECK(platform_memory_commit(memory, page_size));

    memset(memory, 0xAB, page_size);

    for (i = 0; i < page_size; i++) {
        CHECK(memory[i] == 0xAB);
    }

    CHECK(platform_memory_release(memory, page_size));

    puts("[PASS] Commit and memory access");
}


static void test_partial_commit(void) {
    size_t page_size = platform_get_page_size();
    size_t size = page_size * 3;

    unsigned char *memory = platform_memory_reserve(size);

    CHECK(memory != NULL);

    CHECK(platform_memory_commit(memory + page_size,
                                 page_size));

    memset(memory + page_size, 0xCD, page_size);

    CHECK(memory[page_size] == 0xCD);
    CHECK(memory[page_size * 2 - 1] == 0xCD);

    CHECK(platform_memory_release(memory, size));

    puts("[PASS] Partial commitment");
}


static void test_decommit_recommit(void) {
    size_t page_size = platform_get_page_size();
    unsigned char *memory = platform_memory_reserve(page_size);
    size_t i;

    CHECK(memory != NULL);
    CHECK(platform_memory_commit(memory, page_size));

    memset(memory, 0xFF, page_size);

    CHECK(platform_memory_decommit(memory, page_size));
    CHECK(platform_memory_commit(memory, page_size));

    memset(memory, 0x42, page_size);

    for (i = 0; i < page_size; i++) {
        CHECK(memory[i] == 0x42);
    }

    CHECK(platform_memory_release(memory, page_size));

    puts("[PASS] Decommit and recommit");
}


static void test_page_independence(void) {
    size_t page_size = platform_get_page_size();
    size_t size = page_size * 3;
    size_t i;

    unsigned char *memory = platform_memory_reserve(size);

    CHECK(memory != NULL);
    CHECK(platform_memory_commit(memory, size));

    memset(memory,                 0x11, page_size);
    memset(memory + page_size,     0x22, page_size);
    memset(memory + page_size * 2, 0x33, page_size);

    CHECK(platform_memory_decommit(memory + page_size,
                                   page_size));

    CHECK(platform_memory_commit(memory + page_size,
                                 page_size));

    for (i = 0; i < page_size; i++) {
        CHECK(memory[i] == 0x11);
        CHECK(memory[page_size * 2 + i] == 0x33);
    }

    CHECK(platform_memory_release(memory, size));

    puts("[PASS] Page independence");
}


static void test_repeated_lifecycle(void) {
    size_t page_size = platform_get_page_size();
    size_t i;

    for (i = 0; i < 1000; i++) {
        unsigned char *memory =
            platform_memory_reserve(page_size);

        CHECK(memory != NULL);
        CHECK(platform_memory_commit(memory, page_size));

        memory[0] = 0xAA;
        memory[page_size - 1] = 0xBB;

        CHECK(memory[0] == 0xAA);
        CHECK(memory[page_size - 1] == 0xBB);

        CHECK(platform_memory_decommit(memory, page_size));
        CHECK(platform_memory_release(memory, page_size));
    }

    puts("[PASS] Repeated memory lifecycle");
}


int main(void) {
    puts("Running platform tests...\n");

    test_page_size();
    test_reserve_release();
    test_commit();
    test_partial_commit();
    test_decommit_recommit();
    test_page_independence();
    test_repeated_lifecycle();

    puts("\nAll platform tests passed.");

    return EXIT_SUCCESS;
}
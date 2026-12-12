#include <stdlib.h>
#include "memalloc.h"
#include "bench_arena.h"
#include "bench_malloc.h"

int main(void) {
    size_t bytes = 64;
    size_t operations_count = 100000;

    if (!bench_arena(GiB(1), KiB(64), bytes, operations_count)) {
        return EXIT_FAILURE;
    }

    if (!bench_malloc(bytes, operations_count)) {
        return EXIT_FAILURE;
    }

    return EXIT_SUCCESS;
}

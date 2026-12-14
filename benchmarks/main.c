#include <stdlib.h>
#include <stdio.h>
#include "bench_arena.h"
#include "memalloc.h"
#include "bench_malloc.h"
#include "cli.h"

int main(int argc, char *argv[]) {
    CLIConfig config = {
        .bytes = 64,
        .count = 100000,
        .reserve_size = GiB(1),
        .commit = KiB(64),
        .warmups = 5,
        .measurements = 30,
        .allocator = ALLOC_ALL
    };

    EXIT_CODE cli_code = CLI(argc, argv, &config);

    if (cli_code == HELP_SUCCESS) {
        return EXIT_SUCCESS;
    }
    else if (cli_code == FAILURE) {
        return EXIT_FAILURE;
    }
    else {
        switch (config.allocator)
        {
        case ALLOC_ARENA:
            if (!bench_arena(config.reserve_size, config.commit, config.bytes, config.count, config.warmups, config.measurements)) { return EXIT_FAILURE; }
            break;
        case ALLOC_MALLOC:
            if (!bench_malloc(config.bytes, config.count, config.warmups, config.measurements)) { return EXIT_FAILURE; }
            break;
        case ALLOC_ALL:
            if (!bench_arena(config.reserve_size, config.commit, config.bytes, config.count, config.warmups, config.measurements)) { return EXIT_FAILURE; }
            if (!bench_malloc(config.bytes, config.count, config.warmups, config.measurements)) { return EXIT_FAILURE; }

            break;

        default:
            fprintf(stderr, "Selected allocator benchmark is not implemented\n");
            return EXIT_FAILURE;
        }
    }

    return EXIT_SUCCESS;
}

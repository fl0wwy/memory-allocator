/*
 * cli.c
 *
 * Implements command-line argument parsing for the allocator
 * benchmarking executable.
 *
 * Uses lookup tables to identify supported commands, allocator
 * selections and output formats.
 *
 * Validates argument syntax and numeric representability before
 * updating the caller-provided configuration.
 *
 * Configuration defaults, cross-parameter validation and
 * benchmark execution are handled by the caller.
 */

#include "cli.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <inttypes.h>
#include <ctype.h>

/*
 * Identifies supported command-line options.
 *
 * Enumeration values correspond directly to entries in the
 * commands lookup table.
 *
 * CMD_COUNT_TOTAL represents the number of supported commands.
 */
typedef enum {
    CMD_ALLOCATOR,
    CMD_BYTES,
    CMD_COUNT,
    CMD_RESERVE,
    CMD_COMMIT,
    CMD_WARMUPS,
    CMD_MEASUREMENTS,
    CMD_FORMAT,
    CMD_HELP,
    CMD_COUNT_TOTAL
} Command;

/*
 * Maps CLIConfig field names to their corresponding
 * command-line command strings, excluding the leading "--" prefix.
 */
static const char *const commands[CMD_COUNT_TOTAL] = {
    [CMD_ALLOCATOR] = "allocator",
    [CMD_BYTES] = "bytes",
    [CMD_COUNT] = "count",
    [CMD_RESERVE] = "reserve",
    [CMD_COMMIT] = "commit",
    [CMD_WARMUPS] = "warmups",
    [CMD_MEASUREMENTS] = "measurements",
    [CMD_FORMAT] = "format",
    [CMD_HELP] = "help"
};

/*
 * Maps allocator enumeration values to their corresponding
 * command-line argument strings.
 */
static const char *const allocators[ALLOCATOR_COUNT] = {
    [ALLOC_ARENA] = "arena",
    [ALLOC_BUDDY] = "buddy",
    [ALLOC_POOL] = "pool",
    [ALLOC_STACK] = "stack",
    [ALLOC_FREELIST] = "freelist",
    [ALLOC_MALLOC] = "malloc",
    [ALLOC_ALL] = "all"
};

/*
 * Maps format enumeration values to their corresponding
 * command-line argument strings.
 */
static const char *const formats[FORMAT_COUNT] = {
    [FORMAT_TXT] = "txt",
    [FORMAT_CSV] = "csv"
};

// Command-line usage and supported configuration options.
static const char *const HELP =
    "Memory Allocator Benchmark\n"
    "\n"
    "Usage:\n"
    "  benchmark [options]\n"
    "  benchmark --help\n"
    "\n"
    "Options:\n"
    "  --allocator <name>      Select the allocator to benchmark.\n"
    "                          arena, buddy, pool, stack,\n"
    "                          freelist, malloc, all\n"
    "\n"
    "  --bytes <size>          Allocation size in bytes.\n"
    "  --count <number>        Number of allocations per workload.\n"
    "  --reserve <size>        Virtual memory reservation in bytes.\n"
    "  --commit <size>         Memory commitment granularity in bytes.\n"
    "  --warmups <number>      Number of unmeasured warm-up executions.\n"
    "  --measurements <number> Number of measured executions.\n"
    "  --format <format>       Output format: txt or csv.\n"
    "  --help                  Display this help message.\n"
    "\n"
    "Notes:\n"
    "  Commands and argument values are case-insensitive.\n"
    "  Numeric arguments must be unsigned decimal integers.\n"
    "  Zero is accepted only for --warmups.\n"
    "  Repeated options override previously supplied values.\n"
    "  Omitted options retain their configured default values.\n"
    "  The --help option must be used alone.\n"
    "\n"
    "Examples:\n"
    "  benchmark --allocator arena --bytes 64 --count 100000\n"
    "  benchmark --allocator malloc --measurements 50\n"
    "  benchmark --allocator all --format csv\n"
    "\n";

/*
 * Converts a writable, null-terminated string to lowercase.
 *
 * Casting each character to unsigned char ensures that its
 * value is within the valid input domain of tolower.
 */
static void to_lowercase(char *str) {
    for (size_t i = 0; str[i] != '\0'; i++) {
        str[i] = tolower((unsigned char)str[i]);
    }
}

/*
 * Parses command-line options and applies them to the supplied
 * configuration.
 *
 * Processes arguments sequentially, consuming one command
 * and its associated value during each iteration.
 *
 * Terminates immediately upon encountering invalid input
 * or a standalone help command.
 */
EXIT_CODE CLI(int argc, char *argv[], CLIConfig *config) {
    if (argc <= 0 || argv == NULL || config == NULL) {
        fprintf(stderr, "No arguments detected\n");
        return FAILURE;
    }

    // Skip the executable name and process supplied commands.
    for (int i = 1; i < argc; i++) {
        int command_idx = -1;

        to_lowercase(argv[i]);

        // All supported commands require the "--" prefix.
        if (strncmp(argv[i], "--", 2) != 0) {
            fprintf(stderr, "Unexpected argument: %s\n", argv[i]);
            return FAILURE;
        }

        // Identify the command through an exact name comparison.
        for (int j = 0; j < CMD_COUNT_TOTAL; j++) {
            if (strcmp(argv[i] + 2, commands[j]) == 0) {
                command_idx = j;
                break;
            }
        }

        if (command_idx == -1) {
            fprintf(stderr, "Invalid command: %s\n", argv[i]);
            return FAILURE;
        }

        // Help is the only command that does not accept a value.
        if (command_idx == CMD_HELP) {
            if (argc == 2) {
                printf("%s", HELP);
                return HELP_SUCCESS;
            }

            fprintf(stderr, "--help must be used without other arguments\n");
            return FAILURE;
        }

        // Ensure that the command has an associated argument.
        if (i + 1 >= argc) {
            fprintf(stderr, "Command with no argument detected for %s\n", commands[command_idx]);
            return FAILURE;
        }

        // Consume and normalize the command argument.
        i++;

        to_lowercase(argv[i]);

        char *endptr;

        size_t val = SIZE_MAX;

        /*
         * Resolve named allocator and format arguments through
         * their respective lookup tables.
         *
         * An unmatched argument retains the invalid sentinel
         * value and is rejected.
         */
        if (command_idx == CMD_ALLOCATOR) {
            for (size_t j = 0; j < ALLOCATOR_COUNT; j++) {
                if (strcmp(argv[i], allocators[j]) == 0) {
                    val = j;
                    break;
                }
            }

            if (val >= ALLOCATOR_COUNT) {
                fprintf(stderr, "Invalid argument for command: %s\n", commands[command_idx]);
                return FAILURE;
            }
        }
        else if (command_idx == CMD_FORMAT) {
            for (size_t j = 0; j < FORMAT_COUNT; j++) {
                if (strcmp(argv[i], formats[j]) == 0) {
                    val = j;
                    break;
                }
            }

            if (val >= FORMAT_COUNT) {
                fprintf(stderr, "Invalid argument for command: %s\n", commands[command_idx]);
                return FAILURE;
            }
        }
        else {
            errno = 0;

            /*
             * Restrict numeric arguments to decimal digits.
             * Rejects signs, whitespace and nonnumeric characters
             * before performing unsigned integer conversion.
             */
            if (strspn(argv[i], "0123456789") != strlen(argv[i])) {
                fprintf(stderr, "Invalid numeric argument: %s\n", argv[i]);
                return FAILURE;
            }

            /*
             * Convert using the widest standard unsigned integer
             * type to detect values exceeding the size_t range
             * before narrowing the result.
             */
            uintmax_t parsed = strtoumax(argv[i], &endptr, 10);

            if (endptr == argv[i] ||
                *endptr != '\0' ||
                errno == ERANGE ||
                parsed > SIZE_MAX
            ) {
                fprintf(stderr, "Invalid argument for command: %s\n", commands[command_idx]);
                return FAILURE;
            }

            val = (size_t)parsed;

            // Only the warm-up count may be zero.
            if (val == 0 && command_idx != CMD_WARMUPS) {
                fprintf(stderr, "Value 0 not allowed for command %s\n", commands[command_idx]);
                return FAILURE;
            }
        }

        /*
         * Apply the validated value to its corresponding
         * configuration field.
         *
         * Repeated commands overwrite earlier values.
         */
        switch (command_idx)
        {
        case CMD_ALLOCATOR:
            config->allocator = (Allocator)val;
            break;

        case CMD_BYTES:
            config->bytes = val;
            break;

        case CMD_COMMIT:
            config->commit = val;
            break;

        case CMD_COUNT:
            config->count = val;
            break;

        case CMD_FORMAT:
            config->format = (Format)val;
            break;

        case CMD_WARMUPS:
            config->warmups = val;
            break;

        case CMD_MEASUREMENTS:
            config->measurements = val;
            break;

        case CMD_RESERVE:
            config->reserve_size = val;
            break;

        default:
            break;
        }
    }

    return CONFIG_SUCCESS;
}

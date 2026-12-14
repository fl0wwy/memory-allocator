#ifndef CLI_H
#define CLI_H

#include <stddef.h>

/*
 * Represents the outcome of command-line argument parsing.
 *
 * CONFIG_SUCCESS:
 *     Arguments were successfully parsed.
 *
 * HELP_SUCCESS:
 *     Help information was displayed. No benchmarks should
 *     be executed.
 *
 * FAILURE:
 *     Invalid input or an unsupported argument was encountered.
 */
typedef enum {
    CONFIG_SUCCESS,
    HELP_SUCCESS,
    FAILURE
} EXIT_CODE;

typedef enum {
    ALLOC_ARENA,
    ALLOC_BUDDY,
    ALLOC_POOL,
    ALLOC_STACK,
    ALLOC_FREELIST,
    ALLOC_MALLOC,
    ALLOC_ALL,
    ALLOCATOR_COUNT
} Allocator;

typedef enum {
    FORMAT_TXT,
    FORMAT_CSV,
    FORMAT_COUNT
} Format;

/*
 * Stores benchmark configuration parameters.
 *
 * bytes:
 *     Requested payload size in bytes.
 *
 * count:
 *     Number of allocations per workload.
 *
 * reserve_size:
 *     Virtual memory reservation size in bytes.
 *
 * commit:
 *     Memory commitment granularity in bytes.
 *
 * warmups:
 *     Number of unmeasured warm-up executions.
 *
 * measurements:
 *     Number of measured executions.
 *
 * allocator:
 *     Selected allocator, represented by an Allocator value.
 *
 * format:
 *     Selected output format, represented by a Format value.
 *
 * Configuration initialization and default values are the
 * responsibility of the caller.
 */
typedef struct {
    size_t bytes;
    size_t count;
    size_t reserve_size;
    size_t commit;
    size_t warmups;
    size_t measurements;

    Allocator allocator;
    Format format;
} CLIConfig;

/*
 * Parses command-line arguments and updates the supplied
 * benchmark configuration.
 *
 * Arguments must follow the conventional argc and argv
 * representation provided to main.
 *
 * Commands and argument values are case-insensitive and are
 * converted to lowercase in place. Argument strings must
 * therefore be writable.
 *
 * Each command requires exactly one argument, except --help,
 * which must be supplied without any other arguments.
 *
 * Numeric arguments must consist exclusively of decimal digits
 * and represent values within the range of size_t. Zero is
 * accepted only for the warm-up count.
 *
 * Configuration fields corresponding to omitted commands
 * remain unchanged. Repeated commands overwrite previously
 * supplied values.
 *
 * Configuration updates are performed incrementally and are
 * not rolled back if parsing subsequently fails.
 *
 * Returns CONFIG_SUCCESS upon successful parsing,
 * HELP_SUCCESS after displaying help information, or
 * FAILURE upon encountering invalid input.
 *
 * Does not initialize defaults, execute benchmarks or validate
 * relationships between individual configuration parameters.
 */
EXIT_CODE CLI(int argc, char *argv[], CLIConfig *config);

#endif

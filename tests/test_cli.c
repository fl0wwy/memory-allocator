#include <assert.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include "cli.h"

static size_t tests = 0;

static CLIConfig defaults(void) {
    return (CLIConfig){64, 100000, 1073741824, 65536, 5, 30, ALLOC_ALL, FORMAT_TXT};
}

static void check_config(CLIConfig actual, CLIConfig expected) {
    assert(actual.bytes == expected.bytes);
    assert(actual.count == expected.count);
    assert(actual.reserve_size == expected.reserve_size);
    assert(actual.commit == expected.commit);
    assert(actual.warmups == expected.warmups);
    assert(actual.measurements == expected.measurements);
    assert(actual.allocator == expected.allocator);
    assert(actual.format == expected.format);
}

/* Copy literals into writable storage because CLI normalizes argv in place. */
static EXIT_CODE parse(CLIConfig *config, size_t count, const char *const args[]) {
    char storage[32][256];
    char *argv[33];
    assert(count < 32);
    strcpy(storage[0], "benchmark");
    argv[0] = storage[0];
    for (size_t i = 0; i < count; i++) {
        assert(strlen(args[i]) < sizeof(storage[0]));
        strcpy(storage[i + 1], args[i]);
        argv[i + 1] = storage[i + 1];
    }
    argv[count + 1] = NULL;
    return CLI((int)count + 1, argv, config);
}

#define PARSE(config, ...) parse((config), sizeof((const char *[]){__VA_ARGS__}) / sizeof(char *), (const char *[]){__VA_ARGS__})

static void passed(const char *name) {
    tests++;
    printf("PASS: %s\n", name);
}

static void test_inputs(void) {
    CLIConfig config = defaults();
    char name[] = "benchmark";
    char *argv[] = {name, NULL};
    assert(CLI(0, argv, &config) == FAILURE);
    assert(CLI(-1, argv, &config) == FAILURE);
    assert(CLI(1, NULL, &config) == FAILURE);
    assert(CLI(1, argv, NULL) == FAILURE);
    check_config(config, defaults());
    passed("invalid API inputs");
    assert(parse(&config, 0, NULL) == CONFIG_SUCCESS);
    check_config(config, defaults());
    passed("no options preserve caller configuration");
}

static void test_allocators(void) {
    const struct { const char *name; Allocator value; } cases[] = {
        {"arena", ALLOC_ARENA}, {"buddy", ALLOC_BUDDY},
        {"pool", ALLOC_POOL}, {"stack", ALLOC_STACK},
        {"freelist", ALLOC_FREELIST}, {"malloc", ALLOC_MALLOC},
        {"all", ALLOC_ALL}
    };
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        CLIConfig config = defaults();
        CLIConfig expected = config;
        expected.allocator = cases[i].value;
        assert(PARSE(&config, "--allocator", cases[i].name) == CONFIG_SUCCESS);
        check_config(config, expected);
        passed(cases[i].name);
    }
}

static void test_formats(void) {
    CLIConfig config = defaults();
    CLIConfig expected = config;
    expected.format = FORMAT_CSV;
    assert(PARSE(&config, "--format", "csv") == CONFIG_SUCCESS);
    check_config(config, expected);
    passed("CSV format");
    expected.format = FORMAT_TXT;
    assert(PARSE(&config, "--format", "txt") == CONFIG_SUCCESS);
    check_config(config, expected);
    passed("TXT format");
}

static void test_numbers(void) {
    CLIConfig config = defaults();
    CLIConfig expected = config;
    expected.bytes = 128;
    expected.count = 123;
    expected.reserve_size = 8192;
    expected.commit = 4096;
    expected.warmups = 0;
    expected.measurements = 7;
    assert(PARSE(&config, "--bytes", "128", "--count", "123", "--reserve", "8192", "--commit", "4096", "--warmups", "0", "--measurements", "7") == CONFIG_SUCCESS);
    check_config(config, expected);
    passed("all numeric fields and zero warmups");
    char maximum[128];
    snprintf(maximum, sizeof(maximum), "%zu", SIZE_MAX);
    assert(PARSE(&config, "--bytes", maximum) == CONFIG_SUCCESS);
    expected.bytes = SIZE_MAX;
    check_config(config, expected);
    passed("SIZE_MAX accepted");
    char overflow[256];
    snprintf(overflow, sizeof(overflow), "%s0", maximum);
    assert(PARSE(&config, "--bytes", overflow) == FAILURE);
    check_config(config, expected);
    passed("SIZE_MAX overflow rejected");
    assert(PARSE(&config, "--bytes", "00064") == CONFIG_SUCCESS);
    expected.bytes = 64;
    check_config(config, expected);
    passed("leading zeros");
    const char *options[] = {"--bytes", "--count", "--reserve", "--commit", "--measurements"};
    for (size_t i = 0; i < sizeof(options) / sizeof(options[0]); i++) {
        assert(PARSE(&config, options[i], "0") == FAILURE);
        check_config(config, expected);
        passed(options[i]);
    }
    const char *invalid[] = {"-1", "+1", "", " ", " 64", "64 ", "\t64", "1.5", "1e3", "0x40", "64abc", "1_000", "--count"};
    for (size_t i = 0; i < sizeof(invalid) / sizeof(invalid[0]); i++) {
        assert(PARSE(&config, "--bytes", invalid[i]) == FAILURE);
        check_config(config, expected);
        passed("invalid numeric argument");
    }
}

static void test_commands(void) {
    CLIConfig config = defaults();
    const char *invalid[] = {"--unknown", "--byte", "--bytes-extra", "bytes", "-bytes", "--", "", "64", "--bytes=64"};
    for (size_t i = 0; i < sizeof(invalid) / sizeof(invalid[0]); i++) {
        assert(PARSE(&config, invalid[i]) == FAILURE);
        check_config(config, defaults());
        passed("invalid command");
    }
    const char *options[] = {"--allocator", "--format", "--bytes", "--count", "--reserve", "--commit", "--warmups", "--measurements"};
    for (size_t i = 0; i < sizeof(options) / sizeof(options[0]); i++) {
        assert(PARSE(&config, options[i]) == FAILURE);
        check_config(config, defaults());
        passed("missing argument");
    }
    assert(PARSE(&config, "--allocator", "unknown") == FAILURE);
    assert(PARSE(&config, "--allocator", "") == FAILURE);
    assert(PARSE(&config, "--format", "json") == FAILURE);
    assert(PARSE(&config, "--format", "") == FAILURE);
    check_config(config, defaults());
    passed("invalid named values");
    assert(PARSE(&config, "--bytes", "128", "extra") == FAILURE);
    assert(config.bytes == 128);
    passed("unexpected trailing argument");
}

static void test_behavior(void) {
    CLIConfig config = defaults();
    CLIConfig expected = config;
    expected.allocator = ALLOC_STACK;
    expected.format = FORMAT_CSV;
    expected.bytes = 256;
    assert(PARSE(&config, "--AlLoCaToR", "StAcK", "--FORMAT", "CSV", "--BYTES", "256") == CONFIG_SUCCESS);
    check_config(config, expected);
    passed("case-insensitive commands and values");
    expected.bytes = 512;
    expected.allocator = ALLOC_MALLOC;
    expected.format = FORMAT_TXT;
    assert(PARSE(&config, "--bytes", "32", "--bytes", "512", "--allocator", "arena", "--allocator", "malloc", "--format", "csv", "--format", "txt") == CONFIG_SUCCESS);
    check_config(config, expected);
    passed("duplicate options use last value");
    assert(PARSE(&config, "--bytes", "1024", "--count", "invalid") == FAILURE);
    expected.bytes = 1024;
    check_config(config, expected);
    passed("partial updates on failure");
    assert(PARSE(&config, "--count", "17") == CONFIG_SUCCESS);
    expected.count = 17;
    check_config(config, expected);
    passed("recovery after failure");
    assert(PARSE(&config, "--reserve", "1", "--commit", "4096") == CONFIG_SUCCESS);
    expected.reserve_size = 1;
    expected.commit = 4096;
    check_config(config, expected);
    passed("cross-parameter validation belongs to caller");
    char name[] = "benchmark";
    char option[] = "--ALLOCATOR";
    char value[] = "ARENA";
    char *argv[] = {name, option, value, NULL};
    assert(CLI(3, argv, &config) == CONFIG_SUCCESS);
    assert(strcmp(option, "--allocator") == 0);
    assert(strcmp(value, "arena") == 0);
    assert(config.allocator == ALLOC_ARENA);
    passed("in-place normalization");
}

static void test_help(void) {
    CLIConfig config = defaults();
    assert(PARSE(&config, "--help") == HELP_SUCCESS);
    assert(PARSE(&config, "--HELP") == HELP_SUCCESS);
    check_config(config, defaults());
    passed("standalone help");
    assert(PARSE(&config, "--help", "--bytes", "128") == FAILURE);
    assert(PARSE(&config, "--help", "extra") == FAILURE);
    check_config(config, defaults());
    assert(PARSE(&config, "--bytes", "128", "--help") == FAILURE);
    assert(config.bytes == 128);
    passed("help combined with other arguments");
}

int main(void) {
    test_inputs();
    test_allocators();
    test_formats();
    test_numbers();
    test_commands();
    test_behavior();
    test_help();
    printf("\nAll %zu CLI test groups passed.\n", tests);
    return 0;
}

#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <stdbool.h>
#include <math.h>
#include <assert.h>
#include "runner.h"

#define WORKLOAD_OPERATIONS 100000

typedef struct {
    size_t prepare_count;
    size_t execution_count;
    size_t cleanup_count;

    size_t fail_at;
    size_t execution_fail_at;

    int phase;
    bool check_order;

    volatile size_t accumulator;
} TestContext;

static bool prepare(void *context) {
    TestContext *ctx = context;

    if (ctx->check_order) {
        assert(ctx->phase == 0);
    }

    ctx->prepare_count++;

    if (ctx->fail_at != 0 && ctx->prepare_count == ctx->fail_at) {
        return false;
    }

    ctx->phase = 1;

    return true;
}

static bool execute(void *context) {
    TestContext *ctx = context;

    if (ctx->check_order) {
        assert(ctx->phase == 1);
    }

    ctx->execution_count++;
    ctx->phase = 2;

    /*
     * Volatile accesses prevent the compiler from eliminating
     * the synthetic workload.
     */
    for (size_t i = 0; i < WORKLOAD_OPERATIONS; i++) {
        ctx->accumulator += i;
    }

    return ctx->execution_fail_at == 0 || ctx->execution_count != ctx->execution_fail_at;
}

static void cleanup(void *context) {
    TestContext *ctx = context;

    if (ctx->check_order) {
        assert(ctx->phase == 2);
    }

    ctx->cleanup_count++;
    ctx->phase = 0;
}

static bool execute_without_context(void *context) {
    assert(context == NULL);

    volatile size_t accumulator = 0;

    for (size_t i = 0; i < WORKLOAD_OPERATIONS; i++) {
        accumulator += i;
    }

    return true;
}

/*
 * Creates a valid default benchmark configuration.
 */
static Benchmark create_benchmark(TestContext *context) {
    return (Benchmark) {
        .prepare = prepare,
        .func = execute,
        .cleanup = cleanup,
        .context = context,
        .warmup_count = 2,
        .measurement_count = 5,
        .operations_per_measurement = WORKLOAD_OPERATIONS
    };
}

/*
 * Creates a recognizable result structure for verifying that
 * failed runner calls do not modify the caller's output.
 */
static BenchmarkResult create_sentinel(void) {
    return (BenchmarkResult) {
        .min_ns = -1.0,
        .max_ns = -2.0,
        .mean_ns = -3.0,
        .median_ns = -4.0,
        .stddev_ns = -5.0,
        .ns_per_op = -6.0,
        .ops_per_sec = -7.0
    };
}

static void assert_unchanged(const BenchmarkResult *result) {
    assert(result->min_ns == -1.0);
    assert(result->max_ns == -2.0);
    assert(result->mean_ns == -3.0);
    assert(result->median_ns == -4.0);
    assert(result->stddev_ns == -5.0);
    assert(result->ns_per_op == -6.0);
    assert(result->ops_per_sec == -7.0);
}

static void assert_close(double actual, double expected) {
    double tolerance = 1e-9 * fmax(1.0, fabs(expected));

    assert(fabs(actual - expected) <= tolerance);
}

/*
 * Verifies statistical invariants without depending on
 * machine-specific execution times.
 */
static void assert_valid_result(const BenchmarkResult *result, size_t operations) {
    assert(isfinite(result->min_ns));
    assert(isfinite(result->max_ns));
    assert(isfinite(result->mean_ns));
    assert(isfinite(result->median_ns));
    assert(isfinite(result->stddev_ns));
    assert(isfinite(result->ns_per_op));
    assert(isfinite(result->ops_per_sec));

    assert(result->min_ns >= 0.0);
    assert(result->max_ns >= result->min_ns);
    assert(result->median_ns >= result->min_ns);
    assert(result->median_ns <= result->max_ns);
    assert(result->stddev_ns >= 0.0);
    assert(result->ns_per_op > 0.0);
    assert(result->ops_per_sec > 0.0);

    /*
     * Allow floating-point rounding error when checking
     * the bounds of the arithmetic mean.
     */
    double tolerance = 1e-9 * fmax(1.0, result->max_ns);

    assert(result->mean_ns >= result->min_ns - tolerance);
    assert(result->mean_ns <= result->max_ns + tolerance);

    assert_close(result->ns_per_op, result->median_ns / operations);
    assert_close(result->ops_per_sec, 1e9 / result->ns_per_op);
}

static void test_null_benchmark(void) {
    BenchmarkResult result = create_sentinel();

    assert(!runner(NULL, &result));

    assert_unchanged(&result);
}

static void test_null_result(void) {
    TestContext context = {0};
    Benchmark benchmark = create_benchmark(&context);

    assert(!runner(&benchmark, NULL));

    assert(context.prepare_count == 0);
    assert(context.execution_count == 0);
    assert(context.cleanup_count == 0);
}

static void test_null_execution_callback(void) {
    TestContext context = {0};
    Benchmark benchmark = create_benchmark(&context);
    BenchmarkResult result = create_sentinel();

    benchmark.func = NULL;

    assert(!runner(&benchmark, &result));

    assert_unchanged(&result);

    assert(context.prepare_count == 0);
    assert(context.execution_count == 0);
    assert(context.cleanup_count == 0);
}

static void test_zero_measurements(void) {
    TestContext context = {0};
    Benchmark benchmark = create_benchmark(&context);
    BenchmarkResult result = create_sentinel();

    benchmark.measurement_count = 0;

    assert(!runner(&benchmark, &result));

    assert_unchanged(&result);

    assert(context.prepare_count == 0);
    assert(context.execution_count == 0);
    assert(context.cleanup_count == 0);
}

static void test_zero_operations(void) {
    TestContext context = {0};
    Benchmark benchmark = create_benchmark(&context);
    BenchmarkResult result = create_sentinel();

    benchmark.operations_per_measurement = 0;

    assert(!runner(&benchmark, &result));

    assert_unchanged(&result);

    assert(context.prepare_count == 0);
    assert(context.execution_count == 0);
    assert(context.cleanup_count == 0);
}

static void test_measurement_size_overflow(void) {
    TestContext context = {0};
    Benchmark benchmark = create_benchmark(&context);
    BenchmarkResult result = create_sentinel();

    benchmark.measurement_count = SIZE_MAX / sizeof(double) + 1;

    assert(!runner(&benchmark, &result));

    assert_unchanged(&result);

    assert(context.prepare_count == 0);
    assert(context.execution_count == 0);
    assert(context.cleanup_count == 0);
}

static void test_basic_execution(void) {
    TestContext context = {0};
    Benchmark benchmark = create_benchmark(&context);
    BenchmarkResult result;

    assert(runner(&benchmark, &result));

    assert_valid_result(&result, benchmark.operations_per_measurement);
}

static void test_zero_warmups(void) {
    TestContext context = {0};
    Benchmark benchmark = create_benchmark(&context);
    BenchmarkResult result;

    benchmark.warmup_count = 0;

    assert(runner(&benchmark, &result));

    assert(context.prepare_count == benchmark.measurement_count);
    assert(context.execution_count == benchmark.measurement_count);
    assert(context.cleanup_count == benchmark.measurement_count);

    assert_valid_result(&result, benchmark.operations_per_measurement);
}

static void test_single_measurement(void) {
    TestContext context = {0};
    Benchmark benchmark = create_benchmark(&context);
    BenchmarkResult result;

    benchmark.measurement_count = 1;

    assert(runner(&benchmark, &result));

    assert(result.min_ns == result.max_ns);
    assert(result.min_ns == result.mean_ns);
    assert(result.min_ns == result.median_ns);
    assert(result.stddev_ns == 0.0);

    assert_valid_result(&result, benchmark.operations_per_measurement);
}

static void test_callback_counts(void) {
    TestContext context = {0};
    Benchmark benchmark = create_benchmark(&context);
    BenchmarkResult result;

    benchmark.warmup_count = 7;
    benchmark.measurement_count = 13;

    size_t expected = benchmark.warmup_count + benchmark.measurement_count;

    assert(runner(&benchmark, &result));

    assert(context.prepare_count == expected);
    assert(context.execution_count == expected);
    assert(context.cleanup_count == expected);
}

static void test_callback_order(void) {
    TestContext context = {0};
    Benchmark benchmark = create_benchmark(&context);
    BenchmarkResult result;

    context.check_order = true;

    assert(runner(&benchmark, &result));

    assert(context.phase == 0);
}

static void test_context_propagation(void) {
    TestContext context = {0};
    Benchmark benchmark = create_benchmark(&context);
    BenchmarkResult result;

    context.check_order = true;
    context.accumulator = 123;

    benchmark.warmup_count = 1;
    benchmark.measurement_count = 3;

    size_t expected = context.accumulator;

    for (size_t run = 0; run < 4; run++) {
        for (size_t i = 0; i < WORKLOAD_OPERATIONS; i++) {
            expected += i;
        }
    }

    assert(runner(&benchmark, &result));

    assert(context.accumulator == expected);
    assert(context.prepare_count == 4);
    assert(context.execution_count == 4);
    assert(context.cleanup_count == 4);
}

static void test_optional_prepare(void) {
    TestContext context = {0};
    Benchmark benchmark = create_benchmark(&context);
    BenchmarkResult result;

    benchmark.prepare = NULL;

    assert(runner(&benchmark, &result));

    size_t expected = benchmark.warmup_count + benchmark.measurement_count;

    assert(context.prepare_count == 0);
    assert(context.execution_count == expected);
    assert(context.cleanup_count == expected);
}

static void test_optional_cleanup(void) {
    TestContext context = {0};
    Benchmark benchmark = create_benchmark(&context);
    BenchmarkResult result;

    benchmark.cleanup = NULL;

    assert(runner(&benchmark, &result));

    size_t expected = benchmark.warmup_count + benchmark.measurement_count;

    assert(context.prepare_count == expected);
    assert(context.execution_count == expected);
    assert(context.cleanup_count == 0);
}

static void test_execution_only(void) {
    TestContext context = {0};
    Benchmark benchmark = create_benchmark(&context);
    BenchmarkResult result;

    benchmark.prepare = NULL;
    benchmark.cleanup = NULL;

    assert(runner(&benchmark, &result));

    size_t expected = benchmark.warmup_count + benchmark.measurement_count;

    assert(context.prepare_count == 0);
    assert(context.execution_count == expected);
    assert(context.cleanup_count == 0);

    assert_valid_result(&result, benchmark.operations_per_measurement);
}

static void test_null_context(void) {
    Benchmark benchmark = {
        .prepare = NULL,
        .func = execute_without_context,
        .cleanup = NULL,
        .context = NULL,
        .warmup_count = 2,
        .measurement_count = 5,
        .operations_per_measurement = WORKLOAD_OPERATIONS
    };

    BenchmarkResult result;

    assert(runner(&benchmark, &result));

    assert_valid_result(&result, benchmark.operations_per_measurement);
}

static void test_first_preparation_failure(void) {
    TestContext context = {0};
    Benchmark benchmark = create_benchmark(&context);
    BenchmarkResult result = create_sentinel();

    context.fail_at = 1;

    assert(!runner(&benchmark, &result));

    assert(context.prepare_count == 1);
    assert(context.execution_count == 0);
    assert(context.cleanup_count == 0);

    assert_unchanged(&result);
}

static void test_warmup_preparation_failure(void) {
    TestContext context = {0};
    Benchmark benchmark = create_benchmark(&context);
    BenchmarkResult result = create_sentinel();

    benchmark.warmup_count = 5;
    context.fail_at = 3;
    context.check_order = true;

    assert(!runner(&benchmark, &result));

    assert(context.prepare_count == 3);
    assert(context.execution_count == 2);
    assert(context.cleanup_count == 2);
    assert(context.phase == 0);

    assert_unchanged(&result);
}

static void test_first_measurement_preparation_failure(void) {
    TestContext context = {0};
    Benchmark benchmark = create_benchmark(&context);
    BenchmarkResult result = create_sentinel();

    benchmark.warmup_count = 3;
    context.fail_at = 4;
    context.check_order = true;

    assert(!runner(&benchmark, &result));

    assert(context.prepare_count == 4);
    assert(context.execution_count == 3);
    assert(context.cleanup_count == 3);
    assert(context.phase == 0);

    assert_unchanged(&result);
}

static void test_mid_measurement_preparation_failure(void) {
    TestContext context = {0};
    Benchmark benchmark = create_benchmark(&context);
    BenchmarkResult result = create_sentinel();

    benchmark.warmup_count = 2;
    benchmark.measurement_count = 10;

    context.fail_at = 6;
    context.check_order = true;

    assert(!runner(&benchmark, &result));

    assert(context.prepare_count == 6);
    assert(context.execution_count == 5);
    assert(context.cleanup_count == 5);
    assert(context.phase == 0);

    assert_unchanged(&result);
}

static void test_failure_without_warmups(void) {
    TestContext context = {0};
    Benchmark benchmark = create_benchmark(&context);
    BenchmarkResult result = create_sentinel();

    benchmark.warmup_count = 0;
    context.fail_at = 1;

    assert(!runner(&benchmark, &result));

    assert(context.prepare_count == 1);
    assert(context.execution_count == 0);
    assert(context.cleanup_count == 0);

    assert_unchanged(&result);
}

static void test_statistical_consistency(void) {
    TestContext context = {0};
    Benchmark benchmark = create_benchmark(&context);
    BenchmarkResult result;

    benchmark.measurement_count = 30;

    assert(runner(&benchmark, &result));

    assert_valid_result(&result, benchmark.operations_per_measurement);
}

static void test_normalization(void) {
    TestContext context = {0};
    Benchmark benchmark = create_benchmark(&context);
    BenchmarkResult result;

    assert(runner(&benchmark, &result));

    assert_close(
        result.ns_per_op * benchmark.operations_per_measurement,
        result.median_ns
    );

    assert_close(result.ns_per_op * result.ops_per_sec, 1e9);
}

static void test_repeated_execution(void) {
    TestContext context = {0};
    Benchmark benchmark = create_benchmark(&context);
    BenchmarkResult result;

    context.check_order = true;

    size_t repetitions = 100;
    size_t expected = repetitions * (benchmark.warmup_count + benchmark.measurement_count);

    for (size_t i = 0; i < repetitions; i++) {
        assert(runner(&benchmark, &result));

        assert_valid_result(&result, benchmark.operations_per_measurement);
    }

    assert(context.prepare_count == expected);
    assert(context.execution_count == expected);
    assert(context.cleanup_count == expected);
    assert(context.phase == 0);
}

static void test_recovery_after_failure(void) {
    TestContext context = {0};
    Benchmark benchmark = create_benchmark(&context);
    BenchmarkResult result = create_sentinel();

    context.fail_at = 3;
    context.check_order = true;

    assert(!runner(&benchmark, &result));

    assert_unchanged(&result);

    context.fail_at = 0;

    assert(runner(&benchmark, &result));

    assert_valid_result(&result, benchmark.operations_per_measurement);

    assert(context.prepare_count == 10);
    assert(context.execution_count == 9);
    assert(context.cleanup_count == 9);
    assert(context.phase == 0);
}

static void test_result_preservation_after_success(void) {
    TestContext context = {0};
    Benchmark benchmark = create_benchmark(&context);
    BenchmarkResult result;

    assert(runner(&benchmark, &result));

    BenchmarkResult previous = result;

    benchmark.measurement_count = 0;

    assert(!runner(&benchmark, &result));

    assert(result.min_ns == previous.min_ns);
    assert(result.max_ns == previous.max_ns);
    assert(result.mean_ns == previous.mean_ns);
    assert(result.median_ns == previous.median_ns);
    assert(result.stddev_ns == previous.stddev_ns);
    assert(result.ns_per_op == previous.ns_per_op);
    assert(result.ops_per_sec == previous.ops_per_sec);
}

/*
 * Verify that execution failure aborts the runner, cleans up the
 * failed workload and preserves the caller's result.
 */
static void assert_execution_failure(size_t warmups, size_t fail_at) {
    TestContext context = {0};
    Benchmark benchmark = create_benchmark(&context);
    BenchmarkResult result = create_sentinel();

    benchmark.warmup_count = warmups;
    context.execution_fail_at = fail_at;
    context.check_order = true;

    assert(!runner(&benchmark, &result));

    assert(context.prepare_count == fail_at);
    assert(context.execution_count == fail_at);
    assert(context.cleanup_count == fail_at);
    assert(context.phase == 0);
    assert_unchanged(&result);
}

static void test_first_warmup_execution_failure(void) {
    assert_execution_failure(3, 1);
}

static void test_mid_warmup_execution_failure(void) {
    assert_execution_failure(3, 2);
}

static void test_first_measured_execution_failure(void) {
    assert_execution_failure(2, 3);
}

static void test_mid_measured_execution_failure(void) {
    assert_execution_failure(2, 5);
}

static void test_execution_failure_without_warmups(void) {
    assert_execution_failure(0, 1);
}

static void test_recovery_after_execution_failure(void) {
    TestContext context = {0};
    Benchmark benchmark = create_benchmark(&context);
    BenchmarkResult result = create_sentinel();

    context.execution_fail_at = 3;
    context.check_order = true;

    assert(!runner(&benchmark, &result));
    assert_unchanged(&result);

    context.execution_fail_at = 0;

    assert(runner(&benchmark, &result));
    assert_valid_result(&result, benchmark.operations_per_measurement);

    assert(context.prepare_count == 10);
    assert(context.execution_count == 10);
    assert(context.cleanup_count == 10);
    assert(context.phase == 0);
}

#define RUN_TEST(test) do { \
    test(); \
    printf("[PASS] %s\n", #test); \
    passed++; \
} while (0)

int main(void) {
    size_t passed = 0;

    printf("Running runner tests...\n\n");

    RUN_TEST(test_null_benchmark);
    RUN_TEST(test_null_result);
    RUN_TEST(test_null_execution_callback);
    RUN_TEST(test_zero_measurements);
    RUN_TEST(test_zero_operations);
    RUN_TEST(test_measurement_size_overflow);
    RUN_TEST(test_basic_execution);
    RUN_TEST(test_zero_warmups);
    RUN_TEST(test_single_measurement);
    RUN_TEST(test_callback_counts);
    RUN_TEST(test_callback_order);
    RUN_TEST(test_context_propagation);
    RUN_TEST(test_optional_prepare);
    RUN_TEST(test_optional_cleanup);
    RUN_TEST(test_execution_only);
    RUN_TEST(test_null_context);
    RUN_TEST(test_first_preparation_failure);
    RUN_TEST(test_warmup_preparation_failure);
    RUN_TEST(test_first_measurement_preparation_failure);
    RUN_TEST(test_mid_measurement_preparation_failure);
    RUN_TEST(test_failure_without_warmups);
    RUN_TEST(test_statistical_consistency);
    RUN_TEST(test_normalization);
    RUN_TEST(test_repeated_execution);
    RUN_TEST(test_recovery_after_failure);
    RUN_TEST(test_result_preservation_after_success);

    RUN_TEST(test_first_warmup_execution_failure);

    RUN_TEST(test_mid_warmup_execution_failure);

    RUN_TEST(test_first_measured_execution_failure);

    RUN_TEST(test_mid_measured_execution_failure);

    RUN_TEST(test_execution_failure_without_warmups);

    RUN_TEST(test_recovery_after_execution_failure);

    printf("\nAll %zu runner tests passed.\n", passed);

    return EXIT_SUCCESS;
}

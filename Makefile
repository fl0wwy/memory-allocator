# ==============================================================================
# Configuration
# ==============================================================================

CC = gcc
AR = ar

CFLAGS = -std=c11 -Wall -Wextra -Wpedantic -O2
CPPFLAGS = -Iinclude -Isrc
ARFLAGS = rcs
LDLIBS = -lm

SANITIZER_FLAGS = -g -O1 -fsanitize=address,undefined -fno-omit-frame-pointer
SANITIZER_CFLAGS = $(filter-out -O2,$(CFLAGS)) $(SANITIZER_FLAGS)

SRC_DIR = src
INC_DIR = include
TEST_DIR = tests
BENCH_DIR = benchmarks
BUILD_DIR = build


# ==============================================================================
# Platform configuration
# ==============================================================================

ifeq ($(OS),Windows_NT)
    EXE_EXT = .exe
else
    EXE_EXT =
    CPPFLAGS += -D_DEFAULT_SOURCE -D_DARWIN_C_SOURCE
endif


# ==============================================================================
# Source files and build targets
# ==============================================================================

# Static library
TARGET = $(BUILD_DIR)/libmemalloc.a
SOURCES = $(wildcard $(SRC_DIR)/*.c)
OBJECTS = $(patsubst $(SRC_DIR)/%.c,$(BUILD_DIR)/%.o,$(SOURCES))
DEPS = $(OBJECTS:.o=.d)

# Tests
TEST_SOURCES = $(wildcard $(TEST_DIR)/test_*.c)
TEST_TARGETS = $(patsubst $(TEST_DIR)/%.c,$(BUILD_DIR)/%$(EXE_EXT),$(TEST_SOURCES))

# Benchmarks
BENCH_TARGET = $(BUILD_DIR)/benchmark$(EXE_EXT)
BENCH_SOURCES = $(wildcard $(BENCH_DIR)/*.c)
BENCH_HEADERS = $(wildcard $(BENCH_DIR)/*.h)


# ==============================================================================
# Public targets
# ==============================================================================

.DEFAULT_GOAL := all

.PHONY: all test bench bench-build sanitize sanitize-bench clean

# Build the static library
all: $(TARGET)

# Run all correctness tests
test: $(TEST_TARGETS)
	@set -e; for test in $(TEST_TARGETS); do \
		echo "Running $$test"; \
		./$$test; \
	done

# Build and run all benchmarks
bench: $(BENCH_TARGET)
	./$(BENCH_TARGET)

# Build the benchmark executable without running it
bench-build: $(BENCH_TARGET)

# Run correctness tests with sanitizers enabled
sanitize:
	$(MAKE) test BUILD_DIR=build/sanitize CFLAGS="$(SANITIZER_CFLAGS)"

# Run benchmarks with sanitizers enabled
sanitize-bench:
	$(MAKE) bench BUILD_DIR=build/sanitize CFLAGS="$(SANITIZER_CFLAGS)"

# Remove build artifacts
clean:
	rm -rf $(BUILD_DIR)


# ==============================================================================
# Static library build rules
# ==============================================================================

# Archive compiled object files
$(TARGET): $(OBJECTS)
	$(AR) $(ARFLAGS) $@ $^

# Compile allocator source files
$(BUILD_DIR)/%.o: $(SRC_DIR)/%.c | $(BUILD_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) -MMD -MP -c $< -o $@


# ==============================================================================
# Test build rules
# ==============================================================================

# Allocator correctness tests
$(BUILD_DIR)/test_%$(EXE_EXT): $(TEST_DIR)/test_%.c $(TARGET)
	$(CC) $(CPPFLAGS) $(CFLAGS) $< $(TARGET) -o $@

# Benchmark timing tests
$(BUILD_DIR)/test_benchmark$(EXE_EXT): $(TEST_DIR)/test_benchmark.c \
	$(BENCH_DIR)/benchmark.c $(BENCH_DIR)/benchmark.h | $(BUILD_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) -I$(BENCH_DIR) $(filter %.c,$^) -o $@

# Statistics tests
$(BUILD_DIR)/test_statistics$(EXE_EXT): $(TEST_DIR)/test_statistics.c \
	$(BENCH_DIR)/statistics.c $(BENCH_DIR)/statistics.h | $(BUILD_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) -I$(BENCH_DIR) $(filter %.c,$^) -o $@ $(LDLIBS)

# Benchmark runner tests
$(BUILD_DIR)/test_runner$(EXE_EXT): $(TEST_DIR)/test_runner.c \
	$(BENCH_DIR)/runner.c $(BENCH_DIR)/runner.h \
	$(BENCH_DIR)/benchmark.c $(BENCH_DIR)/benchmark.h \
	$(BENCH_DIR)/statistics.c $(BENCH_DIR)/statistics.h | $(BUILD_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) -I$(BENCH_DIR) $(filter %.c,$^) -o $@ $(LDLIBS)

# Benchmark CLI test
$(BUILD_DIR)/test_cli$(EXE_EXT): $(TEST_DIR)/test_cli.c $(BENCH_DIR)/cli.c $(BENCH_DIR)/cli.h | $(BUILD_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) -I$(BENCH_DIR) $(filter %.c,$^) -o $@


# ==============================================================================
# Benchmark build rules
# ==============================================================================

# Compile and link the benchmark executable
$(BENCH_TARGET): $(BENCH_SOURCES) $(BENCH_HEADERS) $(TARGET) | $(BUILD_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) -I$(BENCH_DIR) $(BENCH_SOURCES) $(TARGET) -o $@ $(LDLIBS)


# ==============================================================================
# Build directory and dependencies
# ==============================================================================

$(BUILD_DIR):
	mkdir -p $(BUILD_DIR)

-include $(DEPS)

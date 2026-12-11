CC = gcc
AR = ar

CFLAGS = -std=c11 -Wall -Wextra -Wpedantic -O2
CPPFLAGS = -Iinclude -Isrc
ARFLAGS = rcs
SANITIZER_FLAGS = -g -O1 -fsanitize=address,undefined -fno-omit-frame-pointer

SRC_DIR = src
INC_DIR = include
TEST_DIR = tests
BENCH_DIR = benchmarks
BUILD_DIR = build

TARGET = $(BUILD_DIR)/libmemalloc.a

# Platform-specific configuration
ifeq ($(OS),Windows_NT)
    EXE_EXT = .exe
else
    EXE_EXT =
    CPPFLAGS += -D_DEFAULT_SOURCE -D_DARWIN_C_SOURCE
endif

# Source and object files
SOURCES = $(wildcard $(SRC_DIR)/*.c)
OBJECTS = $(patsubst $(SRC_DIR)/%.c,$(BUILD_DIR)/%.o,$(SOURCES))
DEPS = $(OBJECTS:.o=.d)

# Test files
TEST_SOURCES = $(wildcard $(TEST_DIR)/test_*.c)
TEST_TARGETS = $(patsubst $(TEST_DIR)/%.c,$(BUILD_DIR)/%$(EXE_EXT),$(TEST_SOURCES))

.PHONY: all test sanitize clean

# Build the static library
all: $(TARGET)

$(TARGET): $(OBJECTS)
	$(AR) $(ARFLAGS) $@ $^

# Compile source files
$(BUILD_DIR)/%.o: $(SRC_DIR)/%.c | $(BUILD_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) -MMD -MP -c $< -o $@

# Compile allocator test executables
$(BUILD_DIR)/test_%$(EXE_EXT): $(TEST_DIR)/test_%.c $(TARGET)
	$(CC) $(CPPFLAGS) $(CFLAGS) $< $(TARGET) -o $@

# Compile benchmark timing tests
$(BUILD_DIR)/test_benchmark$(EXE_EXT): $(TEST_DIR)/test_benchmark.c $(BENCH_DIR)/benchmark.c $(BENCH_DIR)/benchmark.h | $(BUILD_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) -I$(BENCH_DIR) $(filter %.c,$^) -o $@

# Compile statistics tests
$(BUILD_DIR)/test_statistics$(EXE_EXT): $(TEST_DIR)/test_statistics.c $(BENCH_DIR)/statistics.c $(BENCH_DIR)/statistics.h | $(BUILD_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) -I$(BENCH_DIR) $(filter %.c,$^) -o $@ -lm

# Compile benchmark runner tests
$(BUILD_DIR)/test_runner$(EXE_EXT): $(TEST_DIR)/test_runner.c \
	$(BENCH_DIR)/runner.c $(BENCH_DIR)/runner.h \
	$(BENCH_DIR)/benchmark.c $(BENCH_DIR)/benchmark.h \
	$(BENCH_DIR)/statistics.c $(BENCH_DIR)/statistics.h | $(BUILD_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) -I$(BENCH_DIR) $(filter %.c,$^) -o $@ -lm

# Run all tests
test: $(TEST_TARGETS)
	@set -e; for test in $(TEST_TARGETS); do \
		echo "Running $$test"; \
		./$$test; \
	done

# Run all tests with sanitizers enabled
sanitize:
	$(MAKE) test BUILD_DIR=build/sanitize CFLAGS="$(filter-out -O2,$(CFLAGS)) $(SANITIZER_FLAGS)"

# Create build directory
$(BUILD_DIR):
	mkdir -p $(BUILD_DIR)

# Remove build artifacts
clean:
	rm -rf $(BUILD_DIR)

# Include generated header dependencies
-include $(DEPS)

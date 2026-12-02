CC = gcc
AR = ar

CFLAGS = -std=c11 -Wall -Wextra -Wpedantic -O2
CPPFLAGS = -Iinclude
ARFLAGS = rcs

SRC_DIR = src
INC_DIR = include
TEST_DIR = tests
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

.PHONY: all test clean

# Build the static library
all: $(TARGET)

$(TARGET): $(OBJECTS)
	$(AR) $(ARFLAGS) $@ $^

# Compile source files
$(BUILD_DIR)/%.o: $(SRC_DIR)/%.c | $(BUILD_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) -MMD -MP -c $< -o $@

# Compile test executables
$(BUILD_DIR)/test_%$(EXE_EXT): $(TEST_DIR)/test_%.c $(TARGET)
	$(CC) $(CPPFLAGS) $(CFLAGS) $< $(TARGET) -o $@

# Run all tests
test: $(TEST_TARGETS)
	@set -e; for test in $(TEST_TARGETS); do \
		echo "Running $$test"; \
		./$$test; \
	done

# Create build directory
$(BUILD_DIR):
	mkdir -p $(BUILD_DIR)

# Remove build artifacts
clean:
	rm -rf $(BUILD_DIR)

# Include generated header dependencies
-include $(DEPS)
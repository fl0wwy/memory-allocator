# Memory Allocator

A lightweight memory allocation library written in C11, implementing five custom allocation strategies backed by native operating system virtual memory APIs.

The library provides specialized allocators for different allocation sizes, lifetimes, and reclamation patterns through a consistent public interface.

The project explores allocator design, virtual memory management, memory alignment, fragmentation, and platform-independent interfaces for low-level memory operations.

**Status:** All five allocators are implemented. The benchmarking framework and automated analysis pipeline are operational, with initial arena-versus-malloc results available. Remaining allocator benchmarks, fragmentation analysis, and concurrency research are planned.

## Features

- Arena allocator with position-based reclamation and marker-based rewinding.
- Stack allocator with last-in, first-out (LIFO) reclamation.
- Pool allocator with fixed-size blocks and intrusive free lists.
- Free-list allocator with first-fit allocation, block splitting, coalescing, and wilderness reclamation.
- Binary buddy allocator with power-of-two blocks, segregated free lists, and immediate coalescing.
- Shared virtual memory reservation and incremental commitment.
- Memory alignment, padding, and power-of-two utilities.
- Allocation size and arithmetic overflow checks.
- Allocator-independent virtual memory statistics.
- Consistent public API accessible through a single header.
- Comprehensive correctness tests and sanitizer verification.
- No third-party dependencies for the C library.
- Configurable benchmark runner, statistical analysis, CSV export, and automated visualization.

## Quick Start

Include the public library header:

```c
#include "memalloc.h"
```

Create an arena with a 64 MiB virtual memory reservation and a 64 KiB commitment granularity:

```c
#include <stdio.h>
#include "memalloc.h"

int main(void) {
    Arena *arena = arena_create(MiB(64), KiB(64));

    if (arena == NULL) { return 1; }

    int *numbers = arena_push(arena, 100 * sizeof(int), false);

    if (numbers == NULL) {
        arena_destroy(arena);
        return 1;
    }

    for (size_t i = 0; i < 100; i++) {
        numbers[i] = (int)i;
    }

    MemoryStats stats = memalloc_get_stats(arena);

    printf("Reserved:  %zu bytes\n", stats.reserved);
    printf("Committed: %zu bytes\n", stats.committed);

    arena_destroy(arena);

    return 0;
}
```

All five allocators are accessible through `memalloc.h`. Individual allocator headers may also be included independently.

## Allocator Selection

Different allocation strategies are suited to different workloads. No single allocator is optimal for every allocation pattern.

| Allocator | Allocation size | Reclamation strategy | Typical use cases |
|---|---|---|---|
| Arena | Variable | Bulk or position-based | Temporary data, parsers, frame allocations |
| Stack | Variable | LIFO | Nested scopes, temporary buffers |
| Pool | Fixed | Arbitrary order | Objects, entities, linked-list nodes |
| Free list | Variable | Arbitrary order | General-purpose dynamic allocations |
| Buddy | Variable | Arbitrary order | Power-of-two allocation workloads, memory managers |

## Architecture

The library separates allocation strategies from shared memory management and platform-specific operations.

```text
┌───────────────────────────────────────────────────┐
│                   Public API                      │
│                   memalloc.h                      │
├───────────────────────────────────────────────────┤
│                 Allocation Layer                  │
│                                                   │
│    Arena    Stack    Pool    Free List    Buddy   │
├───────────────────────────────────────────────────┤
│               Alignment Utilities                 │
├───────────────────────────────────────────────────┤
│            Virtual Memory Abstraction             │
├─────────────────────────┬─────────────────────────┤
│         Windows         │        Unix-like        │
│       VirtualAlloc      │           mmap          │
│       VirtualFree       │         mprotect        │
│                         │          munmap         │
└─────────────────────────┴─────────────────────────┘
```

Each allocator maintains its own allocation metadata while sharing a common virtual memory abstraction.

The virtual memory layer manages reservation sizes, commitment granularity, and the currently committed memory region. Platform-specific operations are isolated within the platform layer, allowing allocator implementations to remain independent of the underlying operating system API.

## Allocators

### Arena Allocator

A linear allocation strategy designed for workloads in which multiple allocations share a common lifetime.

Memory is allocated sequentially from a reserved virtual address range. Additional memory is committed incrementally as required.

Individual allocations do not require per-block metadata. Memory is reclaimed by moving the allocation position backward or resetting the entire arena.

Supported operations include:

- Arena creation and destruction.
- Aligned allocation with optional zero initialization.
- Position-based memory reclamation.
- Marker-based rewinding.
- Resetting the arena for reuse.

```c
Arena *arena = arena_create(MiB(64), KiB(64));

int *numbers = arena_push(arena, 100 * sizeof(int), false);

arena_clear(arena);
arena_destroy(arena);
```

Arena allocation avoids the overhead of managing individual free blocks, making it suitable for temporary allocations and workloads with predictable allocation lifetimes.

### Stack Allocator

A sequential allocation strategy supporting individual allocation reclamation in last-in, first-out order.

Each allocation stores metadata describing the previous allocator state. When an allocation is popped, this metadata is used to restore the previous allocation position.

Supported operations include:

- Stack creation and destruction.
- Aligned allocation.
- LIFO allocation reclamation.
- Resetting the stack for reuse.

```c
Stack *stack = stack_create(MiB(16), KiB(64));

void *first = stack_push(stack, KiB(4));
void *second = stack_push(stack, KiB(8));

stack_pop(stack);
stack_pop(stack);

stack_destroy(stack);
```

Stack allocation is suitable for nested allocation lifetimes where memory can be reclaimed in reverse allocation order.

### Pool Allocator

A fixed-size allocation strategy designed for workloads involving repeated allocation and deallocation of similarly sized objects.

Blocks are introduced incrementally as required. Freed blocks are maintained in an intrusive free list, storing the next free-block offset directly within the released memory.

Allocated blocks do not require permanent per-block headers.

Supported operations include:

- Pool creation with a configurable block size.
- Constant-time allocation and deallocation, excluding operating system operations.
- Reuse of previously released blocks.
- Resetting the pool for reuse.

```c
Pool *pool = pool_create(MiB(16), KiB(64), 128);

void *first = pool_alloc(pool);
void *second = pool_alloc(pool);

pool_free(pool, first);
pool_free(pool, second);

pool_destroy(pool);
```

Pool allocation is particularly suitable for frequently allocated objects with uniform memory requirements.

### Free-List Allocator

A variable-size allocation strategy supporting arbitrary allocation and deallocation order.

Free blocks are maintained in an address-ordered singly linked list. Allocation uses a first-fit search to locate a suitable block.

Larger free blocks are split when the remaining space can accommodate another valid block. Adjacent free blocks are coalesced during deallocation to reduce external fragmentation.

When a released block borders the end of the introduced allocation region, wilderness reclamation moves the allocation position backward instead of retaining the block in the free list.

Supported operations include:

- Variable-sized aligned allocation.
- Arbitrary deallocation order.
- First-fit free-block selection.
- Block splitting.
- Immediate coalescing of adjacent free blocks.
- Wilderness reclamation.
- Resetting the allocator for reuse.

```c
Freelist *freelist = freelist_create(MiB(64), KiB(64));

void *first = freelist_alloc(freelist, 128);
void *second = freelist_alloc(freelist, 512);

freelist_free(freelist, first);
freelist_free(freelist, second);

freelist_destroy(freelist);
```

The free-list allocator provides greater flexibility than sequential and fixed-size allocation strategies, at the cost of free-list traversal and potential external fragmentation.

### Buddy Allocator

A variable-size allocation strategy based on binary subdivision of a power-of-two memory region.

Free blocks are organized into segregated linked lists according to their block sizes. Allocation requests are rounded upward to a supported power-of-two footprint, including allocation metadata.

Larger blocks are repeatedly divided into equally sized halves until the requested block order is reached.

During deallocation, matching buddies are identified using XOR-based address arithmetic relative to the managed memory region. Free buddies are immediately coalesced into larger blocks whenever possible.

Supported operations include:

- Variable-sized aligned allocation.
- Arbitrary deallocation order.
- Power-of-two block splitting.
- Segregated free lists.
- XOR-based buddy identification.
- Multilevel block coalescing.
- Resetting the allocator for reuse.

```c
Buddy *buddy = buddy_create(MiB(64), KiB(64));

void *first = buddy_alloc(buddy, 128);
void *second = buddy_alloc(buddy, 512);

buddy_free(buddy, first);
buddy_free(buddy, second);

buddy_destroy(buddy);
```

The buddy allocator simplifies block subdivision and coalescing through predictable block sizes and relationships. Power-of-two rounding can introduce internal fragmentation, while free-list traversal affects deallocation performance.

## Virtual Memory Management

Allocators operate on reserved virtual address ranges rather than obtaining individual allocations from the standard C heap.

The platform abstraction provides interfaces for:

| Operation | Purpose |
|---|---|
| Reserve | Establish a virtual address range. |
| Commit | Make a portion of the reserved range accessible. |
| Release | Release the reserved virtual address range. |
| Page size | Retrieve the operating system's memory page size. |

The distinction between reservation and commitment allows allocators to reserve larger address ranges while making memory accessible incrementally.

Committed memory is expanded in configurable increments as allocation requirements increase.

Reclaiming individual allocations or clearing an allocator does not release its committed memory. Previously committed memory remains accessible for subsequent allocations.

Destroying an allocator releases its entire virtual memory reservation.

The exact behavior of reservation and commitment depends on the underlying operating system. Committed memory does not necessarily correspond to physically resident memory.

## Memory Statistics

All allocators expose virtual memory statistics through a shared interface:

```c
MemoryStats memalloc_get_stats(const void *allocator);
```

The returned structure contains:

```c
typedef struct MemoryStats {
    size_t reserved;
    size_t committed;
    size_t commit_granularity;
} MemoryStats;
```

| Field | Description |
|---|---|
| `reserved` | Total size of the virtual memory reservation. |
| `committed` | Size of the currently accessible committed memory region. |
| `commit_granularity` | Configured increment used when expanding committed memory. |

All values are expressed in bytes.

Statistics are retrieved in constant time without introducing additional metadata or overhead into allocation and deallocation operations.

The interface accepts any valid allocator instance created by the library. Passing `NULL` returns zero-initialized statistics.

These statistics describe virtual memory management rather than live allocation sizes, usable allocation capacity, fragmentation, or physical RAM usage.

## Memory Size Utilities

The public header provides convenient binary memory size conversion macros:

| Macro | Conversion |
|---|---|
| `KiB(n)` | Kibibytes to bytes |
| `MiB(n)` | Mebibytes to bytes |
| `GiB(n)` | Gibibytes to bytes |

```c
size_t reserve_size = GiB(1);
size_t commit_granularity = KiB(64);
```

Arguments must be non-negative integer values whose converted byte counts are representable by `size_t`.

The conversion macros do not perform overflow validation.

## Algorithmic Complexity

The following table describes the algorithmic complexity of allocator operations, excluding operating system memory operations.

| Allocator | Allocation | Individual reclamation | Clear |
|---|---|---|---|
| Arena | O(1) | O(1), position-based | O(1) |
| Stack | O(1) | O(1), LIFO | O(1) |
| Pool | O(1) | O(1) | O(1) |
| Free list | O(F) | O(F) | O(1) |
| Buddy | O(K) | O(F + K) | O(K) |

Where:

- **F** represents the number of free blocks.
- **K** represents the number of supported block orders.

The buddy allocator uses constant-time arithmetic to identify matching buddy addresses. Locating those buddies within singly linked free lists requires traversal.

These complexities describe algorithmic behavior rather than measured execution times. Optional memory initialization, virtual memory commitment, cache behavior, and allocation patterns can affect actual performance.

## Project Structure

```text
memory-allocator/
├── include/
│   ├── arena.h
│   ├── buddy.h
│   ├── freelist.h
│   ├── memalloc.h
│   ├── pool.h
│   └── stack.h
├── src/
│   ├── alignment.c
│   ├── alignment.h
│   ├── arena.c
│   ├── buddy.c
│   ├── freelist.c
│   ├── internal.h
│   ├── memalloc.c
│   ├── platform.c
│   ├── platform.h
│   ├── pool.c
│   ├── stack.c
│   ├── virtual_memory.c
│   └── virtual_memory.h
├── benchmarks/
│   ├── bench_arena.c / .h
│   ├── bench_malloc.c / .h
│   ├── benchmark.c / .h
│   ├── cli.c / .h
│   ├── experiment.c / .h
│   ├── runner.c / .h
│   ├── statistics.c / .h
│   ├── main.c
│   ├── collect.py
│   ├── analyze.py
│   ├── benchmark.mplstyle
│   └── results/ (generated)
├── tests/
│   ├── test_alignment.c
│   ├── test_arena.c
│   ├── test_benchmark.c
│   ├── test_buddy.c
│   ├── test_cli.c
│   ├── test_freelist.c
│   ├── test_memalloc.c
│   ├── test_platform.c
│   ├── test_pool.c
│   ├── test_power_of_two.c
│   ├── test_runner.c
│   ├── test_stack.c
│   ├── test_statistics.c
│   └── test_virtual_memory.c
├── .gitignore
├── LICENSE
├── Makefile
├── requirements.txt
└── README.md
```

Public headers are separated from internal implementation headers. Allocator structures are opaque, preventing consumers from depending on their internal memory layouts.

## Building

### Requirements

- GCC or a compatible C11 compiler supporting the required compiler intrinsics.
- GNU Make.
- GNU-compatible archiver.
- POSIX-compatible shell.

Build the static library:

```sh
make
```

The compiled library is generated at:

```text
build/libmemalloc.a
```

Remove generated build artifacts:

```sh
make clean
```

### Integration

Include the public headers in the compiler's include path and link against the generated static library.

```sh
gcc -std=c11 -Iinclude example.c build/libmemalloc.a -o example
```

Applications using the library do not require access to its internal headers.

## Testing

Build and execute the complete test suite:

```sh
make test
```

Build and execute the test suite with AddressSanitizer and UndefinedBehaviorSanitizer:

```sh
make sanitize
```

Sanitizer builds are generated separately from regular builds.

### Test Coverage

| Test | Component |
|---|---|
| `test_alignment` | Alignment and padding utilities |
| `test_power_of_two` | Power-of-two rounding and logarithm utilities |
| `test_platform` | Platform-specific virtual memory operations |
| `test_virtual_memory` | Shared virtual memory management |
| `test_arena` | Arena allocator |
| `test_stack` | Stack allocator |
| `test_pool` | Pool allocator |
| `test_freelist` | Free-list allocator |
| `test_buddy` | Buddy allocator |
| `test_memalloc` | Public API and shared memory statistics |
| `test_benchmark` | High-resolution timing and callback execution |
| `test_statistics` | Descriptive statistics and numerical edge cases |
| `test_runner` | Benchmark lifecycle, normalization, and failure handling |
| `test_cli` | Command-line parsing and configuration validation |

The test suite covers:

- Initialization and destruction.
- Invalid configurations and allocation requests.
- Arithmetic overflow and alignment boundaries.
- Allocation exhaustion and recovery.
- Incremental memory commitment.
- Allocation reuse and reclamation.
- Block splitting and coalescing.
- Data integrity and overlapping allocation detection.
- Deterministic randomized allocation workloads.
- Repeated allocation and deallocation cycles.
- Public API integration.

The allocator correctness suite has passed on Windows and Linux through WSL2. The benchmarking infrastructure has also been tested under WSL2. AddressSanitizer and UndefinedBehaviorSanitizer verification has been completed on Linux through WSL2.

Sanitizer availability depends on the compiler and platform. Standard sanitizers do not automatically track the boundaries and lifetimes of individual allocations within custom virtual memory regions.

## Platform Support

| Platform | Backend | Verification |
|---|---|---|
| Windows | Win32 virtual memory API | Tested using MSYS2 GCC |
| Linux | POSIX memory mapping API | Tested using Ubuntu 24.04 under WSL2 |
| macOS | POSIX memory mapping API | Pending verification |

Cross-platform compatibility remains an ongoing development objective.

## Design Considerations

### Incremental Commitment

Allocators reserve a virtual address range during initialization and commit additional memory as allocation requirements increase.

This separates the maximum reservation size from the currently accessible memory region.

Commitment is managed as a contiguous prefix of the reservation. In the buddy allocator, initializing block headers at higher addresses can require committing memory beyond the immediate allocation requirements.

### Memory Alignment

Allocations are aligned to satisfy the fundamental alignment requirements represented by `_Alignof(max_align_t)`.

Dedicated alignment utilities centralize address arithmetic, padding calculations, and power-of-two operations.

### Platform Independence

Operating system-specific operations are isolated within the platform layer.

Allocator implementations interact with a shared virtual memory abstraction rather than directly invoking platform-specific APIs.

### Allocation Metadata

Each allocation strategy maintains only the metadata required by its reclamation model.

| Allocator | Metadata strategy |
|---|---|
| Arena | Allocator-level allocation position |
| Stack | Per-allocation previous-state headers |
| Pool | Intrusive links stored within free blocks |
| Free list | Per-block size and free-list metadata |
| Buddy | Per-block size and segregated free-list metadata |

### Fragmentation

Allocation strategies have different memory utilization characteristics.

Sequential allocators avoid conventional free-block fragmentation by restricting reclamation patterns. Pool allocators avoid variable-size external fragmentation through uniform block sizes.

Free-list allocation can experience external fragmentation, mitigated through block splitting and immediate coalescing.

Buddy allocation can experience internal fragmentation due to power-of-two rounding. Its managed region is also rounded down to the largest power of two that fits within the reservation after allocator metadata, potentially leaving part of the reservation unused.

### Safety and Ownership

Allocation functions return `NULL` when requests cannot be satisfied.

Basic argument validation, alignment checks, and arithmetic overflow checks are performed where applicable.

The library does not attempt to comprehensively detect invalid pointer usage, double frees, stale pointers, or use-after-free errors.

Consumers are responsible for respecting allocator ownership, allocation lifetimes, and reclamation requirements.

Allocator-specific contracts are documented in their respective public headers.

### Thread Safety

Allocator instances are not thread-safe.

Concurrent access to the same allocator instance requires external synchronization.

Independent allocator instances maintain separate allocation state.

## Benchmarking

The project includes a configurable C benchmarking framework and a Python analysis pipeline. The framework is independent of individual allocator implementations, allowing new workloads to reuse the same timing, lifecycle, and statistical infrastructure.

### Benchmark architecture

```text
Allocator workloads
        |
        v
C benchmark runner -> timing and descriptive statistics
        |
        v
collect.py -> timestamped CSV datasets
        |
        v
analyze.py -> validated data -> PNG and SVG figures
```

Each experiment defines a preparation callback, a timed workload, a cleanup callback, and an operation count. Preparation and cleanup are excluded from measured durations. Warmup iterations precede repeated measurements; the median batch duration is normalized by the number of timed operations to obtain ns/op and operations per second.

The timer uses `QueryPerformanceCounter` on Windows and `clock_gettime(CLOCK_MONOTONIC)` on Unix-like systems. The runner reports minimum, maximum, mean, median, and population standard deviation. The analysis script also computes the coefficient of variation to assess repeatability between batches, not individual allocation latencies.

### Running benchmarks

Build the benchmark executable without running it:

```sh
make bench-build
```

Run the currently implemented suites with their default configuration:

```sh
make bench
```

Run a specific configuration (append `.exe` to the executable name on Windows):

```sh
./build/benchmark --allocator arena --bytes 64 --count 100000 --reserve 1073741824 --commit 65536 --warmups 5 --measurements 30
```

Use `./build/benchmark --help` for available arguments. Reservation and commitment sizes are expressed in bytes. Arena and malloc suites are currently implemented; stack, pool, free-list, and buddy suites are pending.

### Automated collection and analysis

The Python tooling requires Matplotlib, NumPy, and pandas. These dependencies are separate from the C library.

From the repository root, using an activated Python virtual environment:

```sh
python -m pip install -r requirements.txt
python benchmarks/collect.py
```

The collection script builds the executable, prompts for benchmark parameters, runs the selected suites, and exports their results to `benchmarks/results/data/`.

Analyze a generated dataset:

```sh
python benchmarks/analyze.py --filename benchmarks/results/data/results_20261217_211933.csv
```

Replace the example filename with the generated CSV. The analysis script validates the dataset structure and configuration, then saves applicable figures in PNG and SVG formats under `benchmarks/results/figures/<csv-stem>/`. The shared `benchmark.mplstyle` defines the visualization style. Generated results are excluded from version control.

### Current workloads

| Workload | Arena | System allocator |
|---|---|---|
| Sequential allocation | Cold, warm, pretouched | Standard, after reuse |
| Zero-initialized allocation | Cold, warm, pretouched | `calloc`, standard and after reuse |
| Allocation and page touching | Cold, warm, pretouched | Standard, after reuse |
| Bulk reclamation | One clear | Individual frees |
| Creation and destruction | Measured separately | Not applicable |

Cold arena measurements begin with a newly created arena. Warm measurements populate and clear the arena before timing, retaining accessible memory. Pretouched measurements additionally write to the relevant payload pages before clearing. Standard malloc measurements do not guarantee a fresh process heap; reuse measurements populate and free allocations before timing.

## Preliminary performance results

The following results are from a WSL2 run with 64-byte allocations, 100,000 allocations per batch, and 30 measured iterations. They characterize these specific workloads, not universal allocator performance.

### Sequential allocation

| Allocator | Preparation | Median ns/op |
|---|---|---:|
| Arena | Cold | 3.77 |
| Arena | Warm | 3.39 |
| Arena | Pretouched | 2.95 |
| Malloc | Standard | 25.38 |
| Malloc | After reuse | 4.09 |

Cold arena allocation achieved approximately 6.73× the throughput of standard malloc in this run. Against reused malloc, warm arena allocation achieved approximately 1.21× and pretouched allocation approximately 1.39×.

![Sequential allocation performance](docs/figures/allocation_latency.svg)

### Impact of memory preparation

Pretouching reduced arena zeroing and page-touching workloads from roughly 15–16 ns/op in the warm state to approximately 6 ns/op. Sequential allocation changed much less. This is consistent with demand paging and first-access costs, although page-fault counters have not yet been collected to establish causation.

![Impact of memory preparation](docs/figures/memory_states.svg)

### Relative speedup

Speedup is calculated as system allocator latency divided by custom allocator latency. Cold arena results use standard malloc as the baseline; warm and pretouched results use malloc after reuse. Values above 1 indicate faster performance for the custom allocator.

The arena does not outperform malloc in every workload: reused malloc remains faster for page touching and warm zero-initialized allocation in this dataset. Pretouched zeroing approaches parity.

![Relative speedup against malloc](docs/figures/speedup.svg)

### Measurement limitations

- Preparation states are comparison conventions, not identical physical memory or cache conditions.
- The malloc workload stores returned pointers for individual reclamation, whereas arena allocation does not require a pointer array.
- `calloc` may exploit operating system zero-page behavior, unlike explicit arena zeroing.
- Bulk reclamation compares different reclamation mechanisms and does not imply equivalent memory retention. Arena clear retains accessible memory.
- Single-operation arena reclamation, creation, and destruction measurements require further batching to reduce timer overhead and noise. Precise reclamation speedup claims are deferred.
- Results are preliminary WSL2 measurements, not native Linux or Windows performance verification.

Future evaluation will include randomized allocation traces, fragmentation and memory utilization, cross-run parameter sweeps, and concurrent workloads.

## Roadmap

- [x] Platform-specific memory abstraction
- [x] Shared virtual memory management
- [x] Alignment and power-of-two utilities
- [x] Arena allocator
- [x] Stack allocator
- [x] Pool allocator
- [x] Free-list allocator
- [x] Buddy allocator
- [x] Unified public header
- [x] Shared virtual memory statistics
- [x] Comprehensive correctness tests
- [x] Windows compatibility verification
- [x] Linux compatibility verification under WSL2
- [x] AddressSanitizer and UndefinedBehaviorSanitizer verification
- [x] Public API documentation
- [ ] macOS compatibility verification
- [ ] Automated cross-platform testing
- [x] Configurable benchmark runner and statistical analysis
- [x] Arena and malloc benchmark suites
- [x] Automated CSV collection, validation, and visualization
- [ ] Stack, pool, free-list, and buddy benchmark suites
- [ ] Batched reclamation and lifecycle measurements
- [ ] Cross-run analysis and parameter sweeps
- [ ] Fragmentation measurement and benchmark-driven optimization
- [ ] Thread-safe allocator variants and concurrent benchmarks

## Project Goals

This project is an exploration of low-level memory management and allocator design, with an emphasis on correctness, portability, minimal dependencies, and understanding the relationship between allocation strategies and operating system memory primitives.

Rather than attempting to replace the standard C allocator universally, the library provides specialized allocation strategies that can be selected according to the requirements of individual workloads.

The library is experimental and is not intended as a production-ready replacement for the standard C memory allocation functions.

## License

This project is licensed under the MIT License.

See the `LICENSE` file for details.

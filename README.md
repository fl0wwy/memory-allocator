# Memory Allocator

A memory allocation library written in C11, implementing custom allocation strategies backed by native operating system virtual memory APIs.

The project explores allocator design, virtual memory management, memory alignment, and platform-independent interfaces for low-level memory operations.

**Status:** Under active development.

## Features

- Arena allocator with marker-based rewinding.
- Stack allocator with LIFO allocation and reclamation.
- Virtual memory reservation, commitment, decommitment, and release abstractions.
- Incremental memory commitment.
- Memory alignment and padding utilities.
- Allocation size and arithmetic overflow checks.
- Platform-specific memory operations abstracted behind a common interface.
- No third-party dependencies.

## Architecture

The library is organized into three primary layers:

```text
┌─────────────────────────────────────┐
│          Allocation Layer           │
│                                     │
│     Arena          Stack            │
├─────────────────────────────────────┤
│          Alignment Utilities        │
├─────────────────────────────────────┤
│       Virtual Memory Abstraction    │
├──────────────────┬──────────────────┤
│     Windows      │    Unix-like     │
│   VirtualAlloc   │      mmap        │
│   VirtualFree    │     mprotect     │
│                  │      munmap      │
└──────────────────┴──────────────────┘
```

The platform layer abstracts operating system-specific memory operations, allowing allocator implementations to remain independent of the underlying virtual memory API.

## Allocators

### Arena Allocator

A linear allocation strategy designed for workloads in which multiple allocations share a common lifetime.

Memory is allocated sequentially from a reserved virtual address range. Additional memory is committed incrementally as required.

Supported operations include:

- Arena creation and destruction.
- Aligned allocation.
- Position-based memory reclamation.
- Marker-based rewinding.
- Resetting the arena for reuse.

Arena allocation avoids the overhead of managing individual free blocks, making it suitable for temporary allocations and workloads with predictable allocation lifetimes.

### Stack Allocator

A sequential allocation strategy supporting individual allocation reclamation in last-in, first-out (LIFO) order.

Each allocation stores metadata describing the previous allocator state. When an allocation is popped, this metadata is used to restore the previous allocation position.

Supported operations include:

- Stack creation and destruction.
- Aligned allocation.
- LIFO allocation reclamation.
- Resetting the stack for reuse.
- Incremental memory commitment.

## Virtual Memory Management

Allocators operate on reserved virtual address ranges rather than obtaining individual allocations from the standard C heap.

The platform abstraction provides interfaces for:

| Operation | Purpose |
|---|---|
| Reserve | Establish a virtual address range. |
| Commit | Make a portion of the reserved range accessible. |
| Decommit | Revoke access to committed memory, with platform-specific reclamation semantics. |
| Release | Release the reserved virtual address range. |
| Page size | Retrieve the operating system's memory page size. |

The distinction between reservation and commitment allows allocators to reserve larger address ranges while making memory accessible incrementally.

The exact behavior of these operations depends on the underlying operating system.

## Project Structure

```text
memory-allocator/
├── include/
│   ├── alignment.h
│   ├── arena.h
│   ├── platform.h
│   └── stack.h
├── src/
│   ├── alignment.c
│   ├── arena.c
│   ├── platform.c
│   └── stack.c
├── tests/
│   ├── test_alignment.c
│   ├── test_arena.c
│   ├── test_platform.c
│   └── test_stack.c
├── .gitignore
├── Makefile
└── README.md
```

## Building

### Requirements

- C11-compatible compiler.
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

## Testing

Build and execute the test suite:

```sh
make test
```

Tests are organized by component:

| Test | Component |
|---|---|
| `test_alignment` | Alignment and padding utilities |
| `test_platform` | Platform-specific virtual memory operations |
| `test_arena` | Arena allocator |
| `test_stack` | Stack allocator |

## Platform Support

| Platform | Backend | Verification |
|---|---|---|
| Windows | Win32 virtual memory API | Locally tested |
| Linux | POSIX memory mapping API | Pending verification |
| macOS | POSIX memory mapping API | Pending verification |

Cross-platform compatibility is an ongoing development objective.

## Design Considerations

### Incremental Commitment

Allocators reserve a virtual address range during initialization and commit additional memory as allocation requirements increase.

This separates the allocator's maximum capacity from its currently accessible memory range.

### Memory Alignment

Allocation addresses are aligned to satisfy alignment requirements. Dedicated alignment utilities centralize the associated address arithmetic and padding calculations.

### Platform Independence

Operating system-specific operations are isolated within the platform layer. Allocator implementations interact with a common interface rather than directly invoking platform-specific APIs.

### Allocation Metadata

The stack allocator maintains metadata for each allocation, allowing its previous state to be restored without traversing the allocation history.

The arena allocator instead uses position-based reclamation, reflecting the different lifetime requirements of the two allocation strategies.

## Roadmap

- [x] Virtual memory abstraction
- [x] Alignment utilities
- [x] Arena allocator
- [x] Stack allocator
- [ ] Virtual memory abstraction refinements
- [ ] Linux compatibility verification
- [ ] macOS compatibility verification
- [ ] Pool allocator
- [ ] Free-list allocator
- [ ] Buddy allocator
- [ ] Unified allocation interface
- [ ] Automated cross-platform testing
- [ ] Performance benchmarks

## Project Goals

This project is an exploration of low-level memory management and allocator design, with an emphasis on correctness, portability, and understanding the relationship between allocation strategies and operating system memory primitives.

The library is currently experimental and is not intended as a production-ready replacement for the standard C memory allocation functions.
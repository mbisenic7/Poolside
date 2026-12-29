# Poolside

A C17 allocator for one fixed-size memory region. Reserve the arena once, then allocate, resize and release objects without calling the system allocator again until teardown.

## Run

On Linux with Make and GCC or Clang, run the following.

    make demo
    make test
    make sanitize

The demo takes a 64 KiB pool through a fragmentation cycle. An x86-64 run produced the following payload capacities in bytes. Header size and alignment depend on the compiler and ABI.

| Stage | Blocks | Allocated | Free | Largest free block |
| --- | ---: | ---: | ---: | ---: |
| Empty | 1 | 0 | 65,488 | 65,488 |
| 80 allocations | 81 | 40,960 | 20,688 | 20,688 |
| Every other allocation freed | 81 | 20,480 | 41,168 | 20,688 |
| All released | 1 | 0 | 65,488 | 65,488 |

Halfway through releasing objects the pool has 41,168 free bytes, yet a 24 KiB request would fail. The remaining live objects separate the holes.

## Design

[pool.c](pool.c) keeps intrusive free lists indexed by the floor of the base-two logarithm of block size. It scans from the first eligible bin. Each aligned header stores the preceding physical block size, so freeing a block can merge both neighbors without walking the arena. The search inside a bin can still be linear.

Shrinking splits off a usable tail. Growth first tries the right neighbor. Otherwise the allocator reserves a replacement, copies bytes and frees the old block only after success. Payloads have fundamental alignment up to max_align_t.

[The API](pool.h) is single-threaded. A nonnull pointer passed to free or resize must be a live pointer from the same pool. A zero-byte request returns NULL. Resizing to zero releases the original. A failed positive-size resize preserves the old allocation. Destroying the pool invalidates all its pointers.

## Validation

[The stress test](test.c) runs 25,000 seeded operations in an 8 KiB arena, checking every live byte and the heap after each operation. The debug checker validates physical boundaries, neighbor links, bin membership, list length and eager coalescing. Its deliberately slow cross-check is separate from the allocation path. The sanitizer target checks the backing allocation and undefined behavior. Byte patterns help catch overlaps inside that allocation.

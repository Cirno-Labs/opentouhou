#pragma once

#include "core/base/memory.h"
#include "core/base/types.h"

// Allocates blocks from one region of memory, reserved up front at a fixed
// capacity and address, and releases them all at once. An allocation that
// does not fit is fatal.

typedef struct {
    const char *name;
    unsigned char *base;
    size_t capacity;
    size_t used;
    ALLOCATOR allocator;
} ARENA;

// Holds a copy of the allocated part of one arena. A zero-initialized
// snapshot is empty. The fields are private.
typedef struct {
    const unsigned char *arena_base;
    unsigned char *data;
    size_t size;
    size_t capacity;
} ARENA_SNAPSHOT;

// Reserves capacity bytes. name, which fatal errors give, must stay valid
// for the life of the arena. The ARENA must not move while its allocator is
// in use. Unused capacity costs address space but no memory.
void Arena_Create(ARENA *arena, const char *name, size_t capacity);

// Releases the region. Every block and every snapshot of the arena becomes
// invalid.
void Arena_Free(ARENA *arena);

// Returns size bytes aligned for any type. A block that does not fit in the
// free part of the region is fatal. Arena_Alloc leaves the block
// uninitialized; Arena_AllocZ fills it with zeros.
void *Arena_Alloc(ARENA *arena, size_t size);
void *Arena_AllocZ(ARENA *arena, size_t size);

// Return count elements of size bytes each, as Arena_Alloc and Arena_AllocZ
// do. A total size that overflows size_t is fatal.
void *Arena_AllocArr(ARENA *arena, size_t count, size_t size);
void *Arena_AllocArrZ(ARENA *arena, size_t count, size_t size);

// Returns an allocator that takes its blocks from the arena. Its free does
// nothing: the memory comes back when the arena is reset or restored.
const ALLOCATOR *Arena_Allocator(ARENA *arena);

// Releases every block. The region stays reserved and the next block starts
// at its beginning.
void Arena_Reset(ARENA *arena);

// Copies the allocated blocks of the arena into a snapshot, reusing its
// buffer. After Arena_Restore, pointers between blocks of the arena are
// valid again. Pointers out of the arena stay valid only if their targets
// outlive the snapshot.
void Arena_Save(const ARENA *arena, ARENA_SNAPSHOT *snapshot);

// Returns the arena to its state when the snapshot was saved, releasing the
// blocks allocated after it. A snapshot of another arena is fatal.
void Arena_Restore(ARENA *arena, const ARENA_SNAPSHOT *snapshot);

// Releases the buffer of a snapshot and empties it.
void Arena_FreeSnapshot(ARENA_SNAPSHOT *snapshot);

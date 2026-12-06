#pragma once

#include "core/base/allocator.h"
#include "core/base/types.h"

// Allocates from the C heap. Running out of memory is fatal, so these
// functions never return nullptr. Mem_Free releases what they return. The
// functions without Z leave the new memory uninitialized; the Z ones fill
// it with zeros.

// Returns size bytes. A size of 0 returns a valid block that must not be
// accessed.
void *Mem_Alloc(size_t size);
void *Mem_AllocZ(size_t size);

// Returns count elements of size bytes each. A total size that overflows
// size_t is fatal.
void *Mem_AllocArr(size_t count, size_t size);
void *Mem_AllocArrZ(size_t count, size_t size);

// Resizes a block to size bytes, which may move it. The contents up to the
// smaller of the two sizes are kept; bytes beyond the old size are
// uninitialized. A memory of nullptr allocates a new block.
void *Mem_Realloc(void *memory, size_t size);

// Resizes a block to count elements of size bytes each, as Mem_Realloc
// does. A total size that overflows size_t is fatal.
void *Mem_ReallocArr(void *memory, size_t count, size_t size);

// Releases a block. A memory of nullptr does nothing.
void Mem_Free(void *memory);

// Returns a copy of size bytes of data.
void *Mem_Dup(const void *data, size_t size);

// Returns count * size, or ends the program if the product overflows
// size_t.
size_t Mem_ArrSize(size_t count, size_t size);

// Takes its memory from the C heap, as the Mem_ functions do.
extern const ALLOCATOR g_HeapAllocator;

#pragma once

#include "core/base/types.h"

// Provides memory to the containers and to other code that does not decide
// where its memory comes from. The functions receive context as their first
// argument. alloc and realloc return nullptr when they cannot provide the
// memory; the Allocator_ functions make that fatal. Blocks are aligned for
// any type. realloc with a memory of nullptr allocates a new block. realloc
// and free receive the size the block has, so that an allocator does not
// have to record it.
//
// g_HeapAllocator takes its memory from the C heap, and Arena_Allocator
// returns one that takes it from an arena.

typedef struct {
    void *(*alloc)(void *context, size_t size);
    void *(*realloc)(
        void *context, void *memory, size_t old_size, size_t new_size);
    void (*free)(void *context, void *memory, size_t size);
    void *context;
} ALLOCATOR;

// Call the functions of an allocator, as Mem_Alloc, Mem_AllocZ, Mem_Realloc
// and Mem_Free do for the heap. An allocator that returns nullptr is fatal.
void *Allocator_Alloc(const ALLOCATOR *allocator, size_t size);
void *Allocator_AllocZ(const ALLOCATOR *allocator, size_t size);
void *Allocator_Realloc(
    const ALLOCATOR *allocator, void *memory, size_t old_size, size_t new_size);
void Allocator_Free(const ALLOCATOR *allocator, void *memory, size_t size);

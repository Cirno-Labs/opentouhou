#include "core/base/allocator.h"

#include "core/base/log.h"

#include <string.h>

void *Allocator_Alloc(const ALLOCATOR *const allocator, const size_t size)
{
    void *const memory = allocator->alloc(allocator->context, size);
    if (memory == nullptr) {
        LOG_FATAL("Out of memory allocating %zu bytes", size);
    }
    return memory;
}

void *Allocator_AllocZ(const ALLOCATOR *const allocator, const size_t size)
{
    void *const memory = Allocator_Alloc(allocator, size);
    memset(memory, 0, size);
    return memory;
}

void *Allocator_Realloc(
    const ALLOCATOR *const allocator, void *const memory, const size_t old_size,
    const size_t new_size)
{
    void *const result =
        allocator->realloc(allocator->context, memory, old_size, new_size);
    if (result == nullptr) {
        LOG_FATAL("Out of memory allocating %zu bytes", new_size);
    }
    return result;
}

void Allocator_Free(
    const ALLOCATOR *const allocator, void *const memory, const size_t size)
{
    if (memory != nullptr) {
        allocator->free(allocator->context, memory, size);
    }
}

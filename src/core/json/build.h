#pragma once

#include "core/base/memory.h"
#include "core/json/types.h"

// Builds JSON trees in code, for Json_Write. Every node, key and string
// comes from allocator, meant to be the arena that holds the tree; nothing
// is released before the arena is.

JSON_VALUE *Json_NewObject(const ALLOCATOR *allocator);
JSON_VALUE *Json_NewArray(const ALLOCATOR *allocator);

// Returns a copy of text as a string, or null for a nullptr text.
JSON_VALUE *Json_NewString(const char *text, const ALLOCATOR *allocator);

// Returns number, with is_integer and integer set when it has no fraction
// and lies within +-2^53, where a double holds every integer exactly.
JSON_VALUE *Json_NewNumber(double number, const ALLOCATOR *allocator);

// Adds a member with a copy of key and value after the last member of
// object, and returns value. A key object already has is added again, as
// Json_Parse keeps duplicate keys.
JSON_VALUE *Json_Put(
    JSON_VALUE *object, const char *key, JSON_VALUE *value,
    const ALLOCATOR *allocator);

// Adds value after the last item of array. The array holds its items by
// value, so it takes a copy of *value, whose own nodes it shares.
void Json_Add(
    JSON_VALUE *array, const JSON_VALUE *value, const ALLOCATOR *allocator);

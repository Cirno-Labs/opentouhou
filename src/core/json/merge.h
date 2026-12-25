#pragma once

#include "core/base/memory.h"
#include "core/json/types.h"

// Merges JSON trees, one over another, so that later files override the
// members of earlier ones.

// Merges source into target, member by member. Objects under the same key
// merge in the same way, any other value under the same key replaces
// target's, and a new key is added at the end of target. For duplicate keys
// in target, the last member wins, as for Json_Get.
//
// What target takes from source is copied with allocator, meant to be the
// arena that holds target, so source can be released afterwards. When
// target or source is nullptr or not an object, nothing changes.
void Json_Merge(
    JSON_VALUE *target, const JSON_VALUE *source, const ALLOCATOR *allocator);

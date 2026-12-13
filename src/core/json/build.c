#include "core/json/build.h"

#include "core/base/string.h"

#include <string.h>

#define M_FIRST_CAPACITY 4
#define M_EXACT_INTEGER 9007199254740992.0 // 2^53

// Returns room for one more item after count items of size bytes: items
// while its capacity lasts, or a copy with twice the capacity. The
// capacity is M_FIRST_CAPACITY, then doubles each time count reaches it.
static void *M_Grow(
    void *const items, const int32_t count, const size_t size,
    const ALLOCATOR *const allocator)
{
    const bool full =
        count == 0 || (count >= M_FIRST_CAPACITY && (count & (count - 1)) == 0);
    if (!full) {
        return items;
    }
    const size_t capacity = count == 0 ? M_FIRST_CAPACITY : (size_t)count * 2;
    void *const grown = Allocator_AllocZ(allocator, capacity * size);
    if (count != 0) {
        memcpy(grown, items, (size_t)count * size);
    }
    return grown;
}

static JSON_VALUE *M_New(const JSON_TYPE type, const ALLOCATOR *const allocator)
{
    JSON_VALUE *const value = Allocator_AllocZ(allocator, sizeof(*value));
    value->type = type;
    return value;
}

JSON_VALUE *Json_NewObject(const ALLOCATOR *const allocator)
{
    return M_New(JSON_OBJECT, allocator);
}

JSON_VALUE *Json_NewArray(const ALLOCATOR *const allocator)
{
    return M_New(JSON_ARRAY, allocator);
}

JSON_VALUE *Json_NewString(
    const char *const text, const ALLOCATOR *const allocator)
{
    if (text == nullptr) {
        return M_New(JSON_NULL, allocator);
    }
    JSON_VALUE *const value = M_New(JSON_STRING, allocator);
    value->string.data = Str_DupWith(allocator, text);
    value->string.size = strlen(text);
    return value;
}

JSON_VALUE *Json_NewNumber(
    const double number, const ALLOCATOR *const allocator)
{
    JSON_VALUE *const value = M_New(JSON_NUMBER, allocator);
    value->number.value = number;
    value->number.is_integer = number >= -M_EXACT_INTEGER
        && number <= M_EXACT_INTEGER && number == (double)(int64_t)number;
    if (value->number.is_integer) {
        value->number.integer = (int64_t)number;
    }
    return value;
}

JSON_VALUE *Json_Put(
    JSON_VALUE *const object, const char *const key, JSON_VALUE *const value,
    const ALLOCATOR *const allocator)
{
    object->object.members = M_Grow(
        object->object.members, object->object.count, sizeof(JSON_MEMBER),
        allocator);
    object->object.members[object->object.count++] = (JSON_MEMBER) {
        .key = Str_DupWith(allocator, key),
        .value = value,
    };
    return value;
}

void Json_Add(
    JSON_VALUE *const array, const JSON_VALUE *const value,
    const ALLOCATOR *const allocator)
{
    array->array.items = M_Grow(
        array->array.items, array->array.count, sizeof(JSON_VALUE), allocator);
    array->array.items[array->array.count++] = *value;
}

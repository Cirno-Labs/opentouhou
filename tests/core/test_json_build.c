#include "tests/test.h"
#include "tests/test_json.h"

#include "core/base/arena.h"
#include "core/json.h"

#include <stdio.h>

static ARENA m_Arena;

[[gnu::destructor]] static void M_FreeArena(void)
{
    Arena_Free(&m_Arena);
}

static const ALLOCATOR *M_Arena(void)
{
    if (m_Arena.base == nullptr) {
        Arena_Create(&m_Arena, "json test", 1 << 20);
    }
    return Arena_Allocator(&m_Arena);
}

TEST(build_puts_members_in_order)
{
    const ALLOCATOR *const allocator = M_Arena();
    JSON_VALUE *const root = Json_NewObject(allocator);
    Json_Put(root, "b", Json_NewString("text", allocator), allocator);
    JSON_VALUE *const inner =
        Json_Put(root, "a", Json_NewObject(allocator), allocator);
    Json_Put(inner, "n", Json_NewNumber(3, allocator), allocator);
    Json_Put(root, "none", Json_NewString(nullptr, allocator), allocator);
    CHECK_EQ_STR(
        TestJson_Dump(root), "{\"b\":\"text\",\"a\":{\"n\":3},\"none\":null}");
}

TEST(build_copies_keys_and_strings)
{
    const ALLOCATOR *const allocator = M_Arena();
    char text[] = "first";
    JSON_VALUE *const root = Json_NewObject(allocator);
    Json_Put(root, text, Json_NewString(text, allocator), allocator);
    text[0] = 'x';
    CHECK_EQ_STR(TestJson_Dump(root), "{\"first\":\"first\"}");
}

TEST(build_grows_past_the_first_capacity)
{
    const ALLOCATOR *const allocator = M_Arena();
    JSON_VALUE *const object = Json_NewObject(allocator);
    JSON_VALUE *const array = Json_NewArray(allocator);
    for (int32_t i = 0; i < 100; i++) {
        char key[16];
        snprintf(key, sizeof(key), "%d", i);
        Json_Put(object, key, Json_NewNumber(i, allocator), allocator);
        Json_Add(array, Json_NewNumber(i, allocator), allocator);
    }
    CHECK_EQ_INT(object->object.count, 100);
    CHECK_EQ_INT(array->array.count, 100);
    for (int32_t i = 0; i < 100; i++) {
        char key[16];
        snprintf(key, sizeof(key), "%d", i);
        CHECK_EQ_STR(object->object.members[i].key, key);
        CHECK_EQ_INT(Json_GetInt(object->object.members[i].value, -1), i);
        CHECK_EQ_INT(Json_GetInt(Json_At(array, i), -1), i);
    }
}

TEST(build_marks_exact_integers)
{
    const ALLOCATOR *const allocator = M_Arena();
    const JSON_VALUE *const whole = Json_NewNumber(-42, allocator);
    CHECK(whole->number.is_integer);
    CHECK_EQ_INT(whole->number.integer, -42);
    CHECK(!Json_NewNumber(0.5, allocator)->number.is_integer);
    CHECK(!Json_NewNumber(1e300, allocator)->number.is_integer);
    CHECK(Json_NewNumber(9007199254740992.0, allocator)->number.is_integer);
}

#include "tests/test.h"
#include "tests/test_json.h"

#include "core/base/arena.h"
#include "core/base/memory.h"
#include "core/io/writer.h"
#include "core/json.h"

#include <string.h>

static ARENA m_Arena;

[[gnu::destructor]] static void M_FreeArena(void)
{
    Arena_Free(&m_Arena);
}

static const ALLOCATOR *M_Arena(void)
{
    if (m_Arena.base == nullptr) {
        Arena_Create(&m_Arena, "json test", 16 << 20);
    }
    return Arena_Allocator(&m_Arena);
}

// Returns whether a and b are the same tree, numbers by their integer when
// both have one.
static bool M_IsEqual(const JSON_VALUE *const a, const JSON_VALUE *const b)
{
    if (a->type != b->type) {
        return false;
    }
    switch (a->type) {
    case JSON_NULL:
        return true;
    case JSON_BOOL:
        return a->boolean == b->boolean;
    case JSON_NUMBER:
        if (a->number.is_integer != b->number.is_integer) {
            return false;
        }
        if (a->number.is_integer) {
            return a->number.integer == b->number.integer;
        }
        return a->number.value == b->number.value;
    case JSON_STRING:
        return a->string.size == b->string.size
            && memcmp(a->string.data, b->string.data, a->string.size) == 0;
    case JSON_ARRAY:
        if (a->array.count != b->array.count) {
            return false;
        }
        for (int32_t i = 0; i < a->array.count; i++) {
            if (!M_IsEqual(&a->array.items[i], &b->array.items[i])) {
                return false;
            }
        }
        return true;
    case JSON_OBJECT:
        if (a->object.count != b->object.count) {
            return false;
        }
        for (int32_t i = 0; i < a->object.count; i++) {
            const JSON_MEMBER *const first = &a->object.members[i];
            const JSON_MEMBER *const second = &b->object.members[i];
            if (strcmp(first->key, second->key) != 0
                || !M_IsEqual(first->value, second->value)) {
                return false;
            }
        }
        return true;
    }
    return false;
}

// Returns whether text, parsed, written and parsed again, gives the tree
// of the first parse.
static bool M_SurvivesWrite(const char *const text)
{
    const JSON_VALUE *const first = TestJson_Parse(M_Arena(), text);
    if (first == nullptr) {
        return false;
    }
    WRITER writer;
    Writer_OpenBuffer(&writer, &g_HeapAllocator, "json");
    Json_Write(first, &writer);
    size_t size = 0;
    uint8_t *const written = Writer_TakeBuffer(&writer, &size);
    JSON_VALUE *second = nullptr;
    const RESULT parsed =
        Json_Parse((const char *)written, size, M_Arena(), &second);
    const bool equal =
        Result_Log(parsed, LOG_LEVEL_ERROR) && M_IsEqual(first, second);
    Allocator_Free(&g_HeapAllocator, written, size);
    Result_Ignore(Writer_Close(&writer));
    return equal;
}

TEST(write_keeps_scalars_and_containers)
{
    CHECK(M_SurvivesWrite("null"));
    CHECK(M_SurvivesWrite("[true, false, null, {}, []]"));
    CHECK(
        M_SurvivesWrite("{\"a\": {\"b\": [1, 2, {\"c\": \"d\"}]}, \"e\": 0}"));
}

TEST(write_escapes_strings)
{
    CHECK(M_SurvivesWrite("\"quote \\\" slash \\\\ tab \\t line \\n\""));
    CHECK(M_SurvivesWrite("\"before\\u0000after\""));
    CHECK(M_SurvivesWrite("{\"key \\\"q\\\"\": \"\\u0001\\u001f\"}"));
    CHECK(M_SurvivesWrite("\"東方紅魔郷\""));
}

TEST(write_keeps_integers_above_2_pow_53)
{
    CHECK(M_SurvivesWrite("[9007199254740993, -9223372036854775808]"));
    CHECK(M_SurvivesWrite("[0, -1, 9223372036854775807]"));
}

TEST(write_keeps_fractions)
{
    CHECK(M_SurvivesWrite("[0.1, -2.5, 1e300, 3.0e-7, 0.30000000000000004]"));
}

#include "core/json/write.h"

#include <inttypes.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#define M_NUMBER_SIZE 64

static void M_WriteText(WRITER *const writer, const char *const text)
{
    Writer_WriteBytes(writer, text, strlen(text));
}

static void M_WriteString(
    WRITER *const writer, const char *const data, const size_t size)
{
    M_WriteText(writer, "\"");
    for (size_t i = 0; i < size; i++) {
        const unsigned char byte = (unsigned char)data[i];
        if (byte == '"' || byte == '\\') {
            const char escape[2] = { '\\', (char)byte };
            Writer_WriteBytes(writer, escape, sizeof(escape));
        } else if (byte < 0x20) {
            char escape[8];
            snprintf(escape, sizeof(escape), "\\u%04x", byte);
            M_WriteText(writer, escape);
        } else {
            Writer_WriteBytes(writer, &data[i], 1);
        }
    }
    M_WriteText(writer, "\"");
}

static void M_WriteNumber(WRITER *const writer, const JSON_VALUE *const value)
{
    char text[M_NUMBER_SIZE];
    if (value->number.is_integer) {
        snprintf(text, sizeof(text), "%" PRId64, value->number.integer);
    } else if (isfinite(value->number.value)) {
        snprintf(text, sizeof(text), "%.17g", value->number.value);
    } else {
        snprintf(text, sizeof(text), "null");
    }
    M_WriteText(writer, text);
}

void Json_Write(const JSON_VALUE *const value, WRITER *const writer)
{
    switch (value->type) {
    case JSON_NULL:
        M_WriteText(writer, "null");
        break;
    case JSON_BOOL:
        M_WriteText(writer, value->boolean ? "true" : "false");
        break;
    case JSON_NUMBER:
        M_WriteNumber(writer, value);
        break;
    case JSON_STRING:
        M_WriteString(writer, value->string.data, value->string.size);
        break;
    case JSON_ARRAY:
        M_WriteText(writer, "[");
        for (int32_t i = 0; i < value->array.count; i++) {
            M_WriteText(writer, i != 0 ? "," : "");
            Json_Write(&value->array.items[i], writer);
        }
        M_WriteText(writer, "]");
        break;
    case JSON_OBJECT:
        M_WriteText(writer, "{");
        for (int32_t i = 0; i < value->object.count; i++) {
            const JSON_MEMBER *const member = &value->object.members[i];
            M_WriteText(writer, i != 0 ? "," : "");
            M_WriteString(writer, member->key, strlen(member->key));
            M_WriteText(writer, ":");
            Json_Write(member->value, writer);
        }
        M_WriteText(writer, "}");
        break;
    }
}

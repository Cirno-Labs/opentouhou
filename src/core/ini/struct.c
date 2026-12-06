#include "core/ini/struct.h"

#include "core/base/string.h"

#include <string.h>

void IniStruct_FreeStr(const INI *const ini, char *const text)
{
    if (text != nullptr) {
        Allocator_Free(ini->allocator, text, strlen(text) + 1);
    }
}

void IniStruct_FreeLine(const INI *const ini, LINE *const line)
{
    IniStruct_FreeStr(ini, line->raw);
    IniStruct_FreeStr(ini, line->name);
    IniStruct_FreeStr(ini, line->key);
    IniStruct_FreeStr(ini, line->value);
}

bool IniStruct_NamesEqual(const char *const a, const char *const b)
{
    return Str_EqualIgnoreCase(a, b);
}

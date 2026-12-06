#include "core/ini/struct.h"

const char *Ini_Get(
    const INI *const ini, const char *const section, const char *const key)
{
    const char *value = nullptr;
    for (int32_t i = 0; i < ini->lines.count; i++) {
        const LINE *const line = &ini->lines.items[i];
        if (line->kind == LINE_KEY && IniStruct_NamesEqual(line->name, section)
            && IniStruct_NamesEqual(line->key, key)) {
            value = line->value;
        }
    }
    return value;
}

const char *Ini_GetKey(
    const INI *const ini, const char *const section, const size_t index)
{
    size_t seen = 0;
    for (int32_t i = 0; i < ini->lines.count; i++) {
        const LINE *const line = &ini->lines.items[i];
        if (line->kind == LINE_KEY && IniStruct_NamesEqual(line->name, section)
            && seen++ == index) {
            return line->key;
        }
    }
    return nullptr;
}

void Ini_Free(INI *const ini)
{
    if (ini == nullptr) {
        return;
    }
    for (int32_t i = 0; i < ini->lines.count; i++) {
        IniStruct_FreeLine(ini, &ini->lines.items[i]);
    }
    const ALLOCATOR *const allocator = ini->allocator;
    Array_Free(&ini->lines);
    Allocator_Free(allocator, ini, sizeof(*ini));
}

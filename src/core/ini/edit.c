#include "core/base/string.h"
#include "core/ini/struct.h"

#include <string.h>

static char *M_Format(const INI *const ini, const char *const fmt, ...)
{
    va_list args;
    va_start(args, fmt);
    char *const temp = Str_FormatV(fmt, args);
    va_end(args);
    char *const owned = Str_DupWith(ini->allocator, temp);
    Mem_Free(temp);
    return owned;
}

static char *M_FormatKey(
    const INI *const ini, const char *const key, const char *const value)
{
    return value[0] == '\0' //
        ? M_Format(ini, "%s =", key)
        : M_Format(ini, "%s = %s", key, value);
}

static LINE M_MakeKeyLine(
    const INI *const ini, const char *const section, const char *const key,
    const char *const value)
{
    return (LINE) {
        .kind = LINE_KEY,
        .newline = ini->default_newline,
        .raw = M_FormatKey(ini, key, value),
        .name = Str_DupWith(ini->allocator, section),
        .key = Str_DupWith(ini->allocator, key),
        .value = Str_DupWith(ini->allocator, value),
    };
}

static LINE M_MakeSectionLine(const INI *const ini, const char *const section)
{
    return (LINE) {
        .kind = LINE_SECTION,
        .newline = ini->default_newline,
        .raw = M_Format(ini, "[%s]", section),
        .name = Str_DupWith(ini->allocator, section),
    };
}

static LINE M_MakeBlankLine(const INI *const ini)
{
    return (LINE) {
        .kind = LINE_OTHER,
        .newline = ini->default_newline,
        .raw = Str_DupWith(ini->allocator, ""),
    };
}

// Returns whether a header before line names the section of line.
static bool M_IsRepeated(const INI *const ini, const int32_t line)
{
    for (int32_t i = 0; i < line; i++) {
        const LINE *const earlier = &ini->lines.items[i];
        if (earlier->kind == LINE_SECTION
            && IniStruct_NamesEqual(
                earlier->name, ini->lines.items[line].name)) {
            return true;
        }
    }
    return false;
}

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

const char *Ini_GetSection(const INI *const ini, const size_t index)
{
    size_t seen = 0;
    for (int32_t i = 0; i < ini->lines.count; i++) {
        const LINE *const line = &ini->lines.items[i];
        if (line->kind == LINE_SECTION && !M_IsRepeated(ini, i)
            && seen++ == index) {
            return line->name;
        }
    }
    return nullptr;
}

void Ini_Set(
    INI *const ini, const char *const section, const char *const key,
    const char *const value)
{
    int32_t last_match = -1;
    for (int32_t i = 0; i < ini->lines.count; i++) {
        const LINE *const line = &ini->lines.items[i];
        if (line->kind == LINE_KEY && IniStruct_NamesEqual(line->name, section)
            && IniStruct_NamesEqual(line->key, key)) {
            last_match = i;
        }
    }
    if (last_match != -1) {
        LINE *const line = &ini->lines.items[last_match];
        IniStruct_FreeStr(ini, line->raw);
        IniStruct_FreeStr(ini, line->key);
        IniStruct_FreeStr(ini, line->value);
        line->raw = M_FormatKey(ini, key, value);
        line->key = Str_DupWith(ini->allocator, key);
        line->value = Str_DupWith(ini->allocator, value);
        return;
    }

    int32_t section_header = -1;
    const bool implicit_section = section[0] == '\0';
    if (!implicit_section) {
        for (int32_t i = 0; i < ini->lines.count; i++) {
            const LINE *const line = &ini->lines.items[i];
            if (line->kind == LINE_SECTION
                && IniStruct_NamesEqual(line->name, section)) {
                section_header = i;
            }
        }
    }

    if (implicit_section || section_header != -1) {
        int32_t last_key = -1;
        for (int32_t i = 0; i < ini->lines.count; i++) {
            const LINE *const line = &ini->lines.items[i];
            if (line->kind == LINE_KEY
                && IniStruct_NamesEqual(line->name, section)) {
                last_key = i;
            }
        }
        int32_t insert_at;
        if (last_key != -1) {
            insert_at = last_key + 1;
        } else if (!implicit_section) {
            insert_at = section_header + 1;
        } else {
            insert_at = 0;
        }
        Array_Insert(
            &ini->lines, insert_at, M_MakeKeyLine(ini, section, key, value));
        return;
    }

    if (ini->lines.count > 0) {
        const LINE *const last = &ini->lines.items[ini->lines.count - 1];
        const bool last_is_blank =
            last->kind == LINE_OTHER && last->raw[0] == '\0';
        if (!last_is_blank) {
            Array_Append(&ini->lines, M_MakeBlankLine(ini));
        }
    }
    Array_Append(&ini->lines, M_MakeSectionLine(ini, section));
    Array_Append(&ini->lines, M_MakeKeyLine(ini, section, key, value));
}

void Ini_Remove(
    INI *const ini, const char *const section, const char *const key)
{
    for (int32_t i = ini->lines.count - 1; i >= 0; i--) {
        LINE *const line = &ini->lines.items[i];
        if (line->kind == LINE_KEY && IniStruct_NamesEqual(line->name, section)
            && IniStruct_NamesEqual(line->key, key)) {
            IniStruct_FreeLine(ini, line);
            Array_OrderedRemove(&ini->lines, i);
        }
    }
}

void Ini_MergeChanges(
    INI *const target, const INI *const base, const INI *const changed)
{
    for (int32_t i = 0; i < changed->lines.count; i++) {
        const LINE *const line = &changed->lines.items[i];
        if (line->kind != LINE_KEY) {
            continue;
        }
        const char *const value = Ini_Get(changed, line->name, line->key);
        const char *const old = Ini_Get(base, line->name, line->key);
        if (old == nullptr || strcmp(old, value) != 0
            || Ini_Get(target, line->name, line->key) == nullptr) {
            Ini_Set(target, line->name, line->key, value);
        }
    }
}

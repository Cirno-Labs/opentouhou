#include "stg/engine_text.h"

const char *EngineText_Get(
    const char *const *const entries, const int32_t count, const int32_t index,
    const char *const original)
{
    if (index < 0 || index >= count || entries[index] == nullptr) {
        return original;
    }
    return entries[index];
}

const char *EngineText_GetLine(
    const char *const *const entries, const int32_t count, const int32_t lines,
    const int32_t index, const int32_t line, const char *const original)
{
    if (index < 0 || index >= count || line < 0 || line >= lines) {
        return original;
    }
    const char *const text = entries[index * lines + line];
    return text != nullptr ? text : original;
}

#include "replay/retail/iat.h"

#include "tests/replay/fakes/iat.h"

#include <string.h>

uintptr_t g_IatOriginalCreate8;
uintptr_t g_IatHookCreate8;

bool Iat_Patch(
    const HMODULE module, const char *const dll, const char *const name,
    const uintptr_t hook, uintptr_t *const original)
{
    if (strcmp(dll, "d3d8.dll") != 0 || strcmp(name, "Direct3DCreate8") != 0) {
        return false;
    }
    *original = g_IatOriginalCreate8;
    g_IatHookCreate8 = hook;
    return true;
}

bool Iat_PatchOrdinal(
    const HMODULE module, const char *const dll, const uint16_t ordinal,
    const uintptr_t hook, uintptr_t *const original)
{
    return false;
}

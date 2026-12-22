#include "th10/strings.h"

#define M_TEXT(id_, text_) [STRING_##id_] = text_,
#define M_NAME(id_, text_) [STRING_##id_] = #id_,

const char *g_Strings[STRING_COUNT] = { STRINGS(M_TEXT) };
const char *const g_StringDefaults[STRING_COUNT] = { STRINGS(M_TEXT) };
const char *const g_StringNames[STRING_COUNT] = { STRINGS(M_NAME) };

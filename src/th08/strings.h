#pragma once

#include "stg/translation.h"

// Lists the text of the executable that the player sees, as
// STRING(id, address, text). address is the string's address in the retail
// 1.00d executable, or 0 where it is not known yet. text is the UTF-8
// default. A replacement of a format string keeps its conversions.
// stg/translation replaces the entries with the translations of patches.
#define STRINGS(STRING) STRING(PRESS_SHOT_BUTTON, 0x4b6628, "Press Shot Button")

#define M_STRING_ID(id_, address_, text_) STRING_##id_,

typedef enum {
    STRINGS(M_STRING_ID) STRING_COUNT,
} STRING;

#undef M_STRING_ID

extern const char *g_Strings[STRING_COUNT];

// Describes th08 to Translation_Init.
extern const TRANSLATION_GAME g_TranslationGame;

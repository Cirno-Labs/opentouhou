#pragma once

#include "stg/translation.h"

// Lists the text of the executable that the player sees, which
// stg/translation replaces with the translations of patches.

// STRING(id, address, text): address is the string's address in the retail
// 1.50a executable; text is the UTF-8 default. A replacement of a format
// string keeps its conversions.
#define STRINGS(STRING)                                                        \
    STRING(GUI_STAGE_TIME, 0x48ee88, "STAGE %d %.2d:%.2d")                     \
    STRING(MENU_REPLAY, 0x48f56c, "No.%.2d %8s %8s")                           \
    STRING(MENU_REPLAY_USER, 0x48f558, "%c%c%c%c  %8s %8s")                    \
    STRING(MENU_REPLAY_NO_NAME, 0x48f57c, "--------")                          \
    STRING(MENU_REPLAY_NO_DATE, 0x48f588, "--/--/--")                          \
    STRING(MENU_REPLAY_MODE, 0x48f53c, "%s  -%s-")                             \
    STRING(MENU_REPLAY_MATCH, 0x48f520, "%.8s vs %.8s")                        \
    STRING(REPLAY_SAVE_SLOT, 0x48f5b0, "No.%.2d %.8s %8s")                     \
    STRING(SCORES_EASY, 0x48f628, "Easy Ranking")                              \
    STRING(SCORES_NORMAL, 0x48f608, "Normal Ranking")                          \
    STRING(SCORES_HARD, 0x48f5f8, "Hard Ranking")                              \
    STRING(SCORES_LUNATIC, 0x48f5e8, "Lunatic Ranking")                        \
    STRING(SCORES_EXTRA, 0x48f5d8, "Extra Ranking")                            \
    STRING(SCORES_ENTRY, 0x48f618, "%s %.8s %.9d%d")                           \
    STRING(MUSIC_ROOM_LOCKED, 0x48f77c, "%5s ？？？？？？？？")

#define M_STRING_ID(id_, address_, text_) STRING_##id_,

typedef enum {
    STRINGS(M_STRING_ID) STRING_COUNT,
} STRING;

#undef M_STRING_ID

extern const char *g_Strings[STRING_COUNT];

// Describes th09 to Translation_Init.
extern const TRANSLATION_GAME g_TranslationGame;

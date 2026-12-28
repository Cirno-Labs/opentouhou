#pragma once

#include "core/text/translation.h"

// The text of the game that the player sees, by id. A mod replaces some of
// it with the strings.toml of its translation, whose keys are the
// ids below (core/text/translation.h).

// STRING(id, text): text is the UTF-8 default.
#define STRINGS(STRING)                                                        \
    STRING(LOADING_PROMPT, "Press Shot Button")                                \
    STRING(HUD_HIGH_SCORE, "HiScore %.7d")                                     \
    STRING(HUD_SCORE, "  Score %.7d")                                          \
    STRING(HUD_PHOTOS, "Photo %.2d/%.2d")                                      \
    STRING(HUD_SCENE, "%2d-%d")                                                \
    STRING(HUD_SCENE_EXTRA, "EX-%d")                                           \
    STRING(LEVEL_EXTRA, "EX")                                                  \
    STRING(SELECT_SUCCESSES, "%2d Scene Success\n")                            \
    STRING(SELECT_HIGH_SCORE, "High Score %.6d")                               \
    STRING(SELECT_SLOW_RATE, "Slow Rate  %2.0f%%")                             \
    STRING(SELECT_LOCKED, "L")                                                 \
    STRING(                                                                    \
        MENU_REPLAY, "No.%.2d %s %s-%s %.2d/%.2d/%.2d %.2d:%.2d %6d %2.0f%%")  \
    STRING(                                                                    \
        MENU_REPLAY_EMPTY, "No.%.2d --------  *-* --/--/-- --:-- ------ --%%") \
    STRING(                                                                    \
        MENU_REPLAY_USER,                                                      \
        "User%.4s %s %s-%s %.2d/%.2d/%.2d %.2d:%.2d %6d %2.0f%%")              \
    STRING(                                                                    \
        MENU_REPLAY_USER_EMPTY,                                                \
        "User---- --------  *-* --/--/-- --:-- ------ --.-%%")                 \
    STRING(RESULT_SCORE, "      Score  %.7d")                                  \
    STRING(RESULT_HIGH_SCORE, " High Score  %.7d")                             \
    STRING(RESULT_TOTAL_SCORE, "Total Score %.8d")                             \
    STRING(RESULT_SLOW_RATE, "  Slow Rate      %2.0f%%")                       \
    STRING(RESULT_SHOT, "       Shot   %.6d")                                  \
    STRING(RESULT_BEST_SHOT, "  Best Shot   %.6d")                             \
    STRING(RESULT_BEST_SHOT_SAVED, "BestShot was overwrited!")                 \
    STRING(REPLAY_SAVE_HEADER, "Select Replay Number")                         \
    STRING(REPLAY_SAVE_SLOT, "No.%.2d %s %s-%s %.2d/%.2d %.2d:%.2d %6d")       \
    STRING(REPLAY_SAVE_EMPTY, "No.%.2d %s %s-%s %s ------")                    \
    STRING(REPLAY_NAME_HEADER, "Replay Name Regist")

#define M_STRING_ID(id_, text_) STRING_##id_,

typedef enum {
    STRINGS(M_STRING_ID) STRING_COUNT,
} STRING;

#undef M_STRING_ID

// Holds the text of each id: its default, or a mod's while it is loaded.
extern const char *g_Strings[STRING_COUNT];

// Replaces the defaults with the strings of translation, as
// Translation_LoadStrings does. nullptr keeps the defaults.
void Strings_Load(const TRANSLATION *translation);

// Sets every entry of g_Strings back to its default.
void Strings_Free(void);

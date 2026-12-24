#pragma once

#include "core/text/translation.h"

// The text of the game that the player sees, by id. A mod replaces some of
// it with the [strings] section of its translation.txt, whose keys are the
// ids below (core/text/translation.h).

// STRING(id, text): text is the UTF-8 default. A replacement of a format
// string keeps its conversions.
#define STRINGS(STRING)                                                        \
    STRING(SPELL_BONUS_NOTICE, "Spell Card Bonus!")                            \
    STRING(ASCII_BONUS_FORMAT, "BONUS %8d")                                    \
    STRING(SHOT_NAME_REIMU_A, "博麗 霊夢 (霊)")                                \
    STRING(SHOT_NAME_REIMU_B, "博麗 霊夢 (夢)")                                \
    STRING(SHOT_NAME_MARISA_A, "霧雨 魔理沙 (魔)")                             \
    STRING(SHOT_NAME_MARISA_B, "霧雨 魔理沙 (恋)")                             \
    STRING(SHOT_TYPE_REIMU_A, "ReimuA ")                                       \
    STRING(SHOT_TYPE_REIMU_B, "ReimuB ")                                       \
    STRING(SHOT_TYPE_MARISA_A, "MarisaA")                                      \
    STRING(SHOT_TYPE_MARISA_B, "MarisaB")                                      \
    STRING(RESULT_DIFFICULTY_EASY, "     Easy")                                \
    STRING(RESULT_DIFFICULTY_NORMAL, "   Normal")                              \
    STRING(RESULT_DIFFICULTY_HARD, "     Hard")                                \
    STRING(RESULT_DIFFICULTY_LUNATIC, "  Lunatic")                             \
    STRING(RESULT_DIFFICULTY_EXTRA, "    Extra")                               \
    STRING(RESULT_RANK, "%2d")                                                 \
    STRING(RESULT_SCORE, "%8s %9d(%d)")                                        \
    STRING(RESULT_SCORE_EXTRA, "%8s %9d(1)")                                   \
    STRING(RESULT_SCORE_CLEAR, "%8s %9d(C)")                                   \
    STRING(RESULT_CLEAR_LABEL, "(C)")                                          \
    STRING(RESULT_UNKNOWN_SPELL_CARD, "？？？？？")                            \
    STRING(REPLAY_SAVE_HEADER, "No.   Name     Date     Player Score")         \
    STRING(REPLAY_SAVE_SLOT, "No.%.2d %8s %8s %7s %9d")                        \
    STRING(REPLAY_SAVE_EMPTY, "No.%.2d -------- --/--/-- -------         0")   \
    STRING(MENU_REPLAY_HEADER, "No.   Name      Date     Player   Rank")       \
    STRING(MENU_REPLAY, "%s %8s  %8s %7s  %7s")                                \
    STRING(MENU_STAGE_HEADER, "Stage  LastScore")                              \
    STRING(MENU_STAGE, "%s %9d")                                               \
    STRING(MENU_STAGE_EMPTY, "%s ---------")                                   \
    STRING(MENU_STAGE_1, "Stage1")                                             \
    STRING(MENU_STAGE_2, "Stage2")                                             \
    STRING(MENU_STAGE_3, "Stage3")                                             \
    STRING(MENU_STAGE_4, "Stage4")                                             \
    STRING(MENU_STAGE_5, "Stage5")                                             \
    STRING(MENU_STAGE_6, "Stage6")                                             \
    STRING(MENU_STAGE_EXTRA, "Extra ")                                         \
    STRING(MENU_SHOT_TYPE_REIMU_A, "ReimuA ")                                  \
    STRING(MENU_SHOT_TYPE_REIMU_B, "ReimuB ")                                  \
    STRING(MENU_SHOT_TYPE_MARISA_A, "MarisaA")                                 \
    STRING(MENU_SHOT_TYPE_MARISA_B, "MarisaB")                                 \
    STRING(MENU_DIFFICULTY_EASY, "Easy   ")                                    \
    STRING(MENU_DIFFICULTY_NORMAL, "Normal ")                                  \
    STRING(MENU_DIFFICULTY_HARD, "Hard   ")                                    \
    STRING(MENU_DIFFICULTY_LUNATIC, "Lunatic")                                 \
    STRING(MENU_DIFFICULTY_EXTRA, "Extra  ")                                   \
    STRING(MENU_PRACTICE_SCORE, "STAGE %d  %.9d")                              \
    STRING(SONG_NAME_FORMAT, "♪%s")                                            \
    STRING(STAGE_LABEL, "STAGE %d")                                            \
    STRING(STAGE_LABEL_FINAL, "FINAL STAGE")                                   \
    STRING(STAGE_LABEL_EXTRA, "EXTRA STAGE")                                   \
    STRING(STAGE_LABEL_DEMO, " DEMO PLAY")                                     \
    STRING(BOMB_NAME_REIMU_A, "霊符「夢想封印」")                              \
    STRING(BOMB_NAME_REIMU_B, "夢符「封魔陣」")                                \
    STRING(BOMB_NAME_MARISA_A, "魔符「スターダストレヴァリエ」")               \
    STRING(BOMB_NAME_MARISA_B, "恋符「マスタースパーク」")

#define M_STRING_ID(id_, text_) STRING_##id_,

typedef enum {
    STRINGS(M_STRING_ID) STRING_COUNT,
} STRING;

#undef M_STRING_ID

// Holds the text of each id: its default, or a mod's while it is loaded.
extern const char *g_Strings[STRING_COUNT];

// Replaces the defaults with the [strings] sections of translation, as
// Translation_LoadStrings does. nullptr keeps the defaults.
void Strings_Load(const TRANSLATION *translation);

// Sets every entry of g_Strings back to its default.
void Strings_Free(void);

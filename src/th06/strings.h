#pragma once

#include "stg/translation.h"

// Lists the text of the executable that the player sees, as
// STRING(id, address, text). address is the string's address in the retail
// 1.02h executable, or 0 where it is not known yet. text is the UTF-8
// default. A replacement of a format string keeps its conversions.
// stg/translation replaces the entries with the translations of patches.
#define STRINGS(STRING)                                                        \
    STRING(SPELL_BONUS_NOTICE, 0x46a7f8, "Spell Card Bonus!")                  \
    STRING(ASCII_BONUS_FORMAT, 0x46a828, "BONUS %8d")                          \
    STRING(SHOT_NAME_REIMU_A, 0x46bb98, "博麗 霊夢 (霊)")                      \
    STRING(SHOT_NAME_REIMU_B, 0x46bb88, "博麗 霊夢 (夢)")                      \
    STRING(SHOT_NAME_MARISA_A, 0x46bb74, "霧雨 魔理沙 (魔)")                   \
    STRING(SHOT_NAME_MARISA_B, 0x46bb60, "霧雨 魔理沙 (恋)")                   \
    STRING(SHOT_TYPE_REIMU_A, 0x46bd04, "ReimuA ")                             \
    STRING(SHOT_TYPE_REIMU_B, 0x46bcfc, "ReimuB ")                             \
    STRING(SHOT_TYPE_MARISA_A, 0x46bcf4, "MarisaA")                            \
    STRING(SHOT_TYPE_MARISA_B, 0x46bcec, "MarisaB")                            \
    STRING(RESULT_DIFFICULTY_EASY, 0x46bc70, "     Easy")                      \
    STRING(RESULT_DIFFICULTY_NORMAL, 0x46bc64, "   Normal")                    \
    STRING(RESULT_DIFFICULTY_HARD, 0x46bc58, "     Hard")                      \
    STRING(RESULT_DIFFICULTY_LUNATIC, 0x46bc4c, "  Lunatic")                   \
    STRING(RESULT_DIFFICULTY_EXTRA, 0x46bc40, "    Extra")                     \
    STRING(RESULT_RANK, 0x46bd94, "%2d")                                       \
    STRING(RESULT_SCORE, 0x46bdc0, "%8s %9d(%d)")                              \
    STRING(RESULT_SCORE_EXTRA, 0x46bdb4, "%8s %9d(1)")                         \
    STRING(RESULT_SCORE_CLEAR, 0x46bda8, "%8s %9d(C)")                         \
    STRING(RESULT_CLEAR_LABEL, 0, "(C)")                                       \
    STRING(RESULT_UNKNOWN_SPELL_CARD, 0, "？？？？？")                         \
    STRING(                                                                    \
        REPLAY_SAVE_HEADER, 0x46bd5c, "No.   Name     Date     Player Score")  \
    STRING(REPLAY_SAVE_SLOT, 0x46bd44, "No.%.2d %8s %8s %7s %9d")              \
    STRING(                                                                    \
        REPLAY_SAVE_EMPTY, 0x46bd0c,                                           \
        "No.%.2d -------- --/--/-- -------         0")                         \
    STRING(                                                                    \
        MENU_REPLAY_HEADER, 0x46c49c,                                          \
        "No.   Name      Date     Player   Rank")                              \
    STRING(MENU_REPLAY, 0x46c484, "%s %8s  %8s %7s  %7s")                      \
    STRING(MENU_STAGE_HEADER, 0x46c460, "Stage  LastScore")                    \
    STRING(MENU_STAGE, 0x46c458, "%s %9d")                                     \
    STRING(MENU_STAGE_EMPTY, 0x46c448, "%s ---------")                         \
    STRING(MENU_STAGE_1, 0x46c418, "Stage1")                                   \
    STRING(MENU_STAGE_2, 0x46c410, "Stage2")                                   \
    STRING(MENU_STAGE_3, 0x46c408, "Stage3")                                   \
    STRING(MENU_STAGE_4, 0x46c400, "Stage4")                                   \
    STRING(MENU_STAGE_5, 0x46c3f8, "Stage5")                                   \
    STRING(MENU_STAGE_6, 0x46c3f0, "Stage6")                                   \
    STRING(MENU_STAGE_EXTRA, 0x46c3e8, "Extra ")                               \
    STRING(MENU_SHOT_TYPE_REIMU_A, 0, "ReimuA ")                               \
    STRING(MENU_SHOT_TYPE_REIMU_B, 0, "ReimuB ")                               \
    STRING(MENU_SHOT_TYPE_MARISA_A, 0, "MarisaA")                              \
    STRING(MENU_SHOT_TYPE_MARISA_B, 0, "MarisaB")                              \
    STRING(MENU_DIFFICULTY_EASY, 0x46c440, "Easy   ")                          \
    STRING(MENU_DIFFICULTY_NORMAL, 0x46c438, "Normal ")                        \
    STRING(MENU_DIFFICULTY_HARD, 0x46c430, "Hard   ")                          \
    STRING(MENU_DIFFICULTY_LUNATIC, 0x46c428, "Lunatic")                       \
    STRING(MENU_DIFFICULTY_EXTRA, 0x46c420, "Extra  ")                         \
    STRING(MENU_PRACTICE_SCORE, 0x46c4c8, "STAGE %d  %.9d")                    \
    STRING(SONG_NAME_FORMAT, 0x46a98c, "♪%s")                                  \
    STRING(STAGE_LABEL, 0x46aca4, "STAGE %d")                                  \
    STRING(STAGE_LABEL_FINAL, 0x46ac94, "FINAL STAGE")                         \
    STRING(STAGE_LABEL_EXTRA, 0x46ac88, "EXTRA STAGE")                         \
    STRING(STAGE_LABEL_DEMO, 0x46ac7c, " DEMO PLAY")                           \
    STRING(BOMB_NAME_REIMU_A, 0x46a3f4, "霊符「夢想封印」")                    \
    STRING(BOMB_NAME_REIMU_B, 0x46a410, "夢符「封魔陣」")                      \
    STRING(BOMB_NAME_MARISA_A, 0x46a420, "魔符「スターダストレヴァリエ」")     \
    STRING(BOMB_NAME_MARISA_B, 0x46a450, "恋符「マスタースパーク」")

#define M_STRING_ID(id_, address_, text_) STRING_##id_,

typedef enum {
    STRINGS(M_STRING_ID) STRING_COUNT,
} STRING;

#undef M_STRING_ID

extern const char *g_Strings[STRING_COUNT];

// Describes th06 to Translation_Init.
extern const TRANSLATION_GAME g_TranslationGame;

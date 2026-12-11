#pragma once

#include "stg/translation.h"

// Lists the text of the executable that the player sees, as
// STRING(id, address, text). address is the string's address in the retail
// 1.00d executable, or 0 where it is not known yet. text is the UTF-8
// default. A replacement of a format string keeps its conversions.
// stg/translation replaces the entries with the translations of patches.
#define STRINGS(STRING)                                                        \
    STRING(PRESS_SHOT_BUTTON, 0x4b6628, "Press Shot Button")                   \
    STRING(                                                                    \
        MENU_REPLAY_HEADER, 0x4b9560, "No.   Name       Date  Player   Rank")  \
    STRING(MENU_REPLAY, 0x4b9548, "%s %8s  %6s %7s  %8s")                      \
    STRING(MENU_REPLAY_SPELL_CARD, 0x4b9528, "%s %8s  %6s %7s  Spell No.%3d")  \
    STRING(MENU_SLOWDOWN, 0x4b9518, "       %2.3f%%")                          \
    STRING(MENU_STAGE_HEADER, 0x4b9504, "Stage    LastScore")                  \
    STRING(MENU_STAGE, 0x4b94fc, "%s %9d0")                                    \
    STRING(MENU_STAGE_EMPTY, 0x4b94ec, "%s ----------")                        \
    STRING(MENU_SPELL_CARD_SCORE, 0x4b94dc, "No.%.3d %9d0")                    \
    STRING(HELP_MENU_START, 0x4b8f1c, "ゲームを開始します")                    \
    STRING(HELP_MENU_EXTRA_START, 0x4b8efc, "エキストラステージを開始します")  \
    STRING(                                                                    \
        HELP_MENU_SPELL_PRACTICE, 0x4b8ed8,                                    \
        "敵にスペルカード戦をお願いします")                                    \
    STRING(                                                                    \
        HELP_MENU_PRACTICE_START, 0x4b8eb4,                                    \
        "ステージを選択し、練習を開始します")                                  \
    STRING(HELP_MENU_REPLAY, 0x4b8e9c, "リプレイを鑑賞できます")               \
    STRING(                                                                    \
        HELP_MENU_RESULT, 0x4b8e6c,                                            \
        "過去のスコアやスペルカードの取得歴を見られます")                      \
    STRING(HELP_MENU_MUSIC_ROOM, 0x4b8e5c, "音楽を聴けます")                   \
    STRING(HELP_MENU_OPTION, 0x4b8e48, "各種設定できます")                     \
    STRING(HELP_MENU_QUIT, 0x4b8e30, "いろいろと終了します")

#define M_STRING_ID(id_, address_, text_) STRING_##id_,

typedef enum {
    STRINGS(M_STRING_ID) STRING_COUNT,
} STRING;

#undef M_STRING_ID

extern const char *g_Strings[STRING_COUNT];

// Describes th08 to Translation_Init.
extern const TRANSLATION_GAME g_TranslationGame;

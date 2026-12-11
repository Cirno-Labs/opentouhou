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
    STRING(PRACTICE_STAGE_HEADER, 0x4b9598, "Stage    HI-Score")               \
    STRING(PRACTICE_SCORE, 0x4b9588, "%s %9d0 (%3d)")                          \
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
    STRING(HELP_MENU_QUIT, 0x4b8e30, "いろいろと終了します")                   \
    STRING(                                                                    \
        HELP_OPTION_PLAYER, 0x4b90d0,                                          \
        "プレイヤーの初期数を変更します。（初期設定　３）")                    \
    STRING(                                                                    \
        HELP_OPTION_GRAPHIC, 0x4b9090,                                         \
        "画面の色数を変更します。３２ＢＩＴだと最も綺麗に表示されます。")      \
    STRING(                                                                    \
        HELP_OPTION_BGM, 0x4b905c,                                             \
        "ＢＧＭの再生方法を変更します。（初期設定　ＷＡＶ）")                  \
    STRING(HELP_OPTION_BGM_VOLUME, 0x4b9040, "ＢＧＭの音量を調整します")       \
    STRING(HELP_OPTION_SE_VOLUME, 0x4b9024, "効果音の音量を調整します")        \
    STRING(                                                                    \
        HELP_OPTION_WINDOW_MODE, 0x4b8ffc,                                     \
        "ウィンドウかフルスクリーンか選択します")                              \
    STRING(                                                                    \
        HELP_OPTION_SLOW_MODE, 0x4b8fbc,                                       \
        "弾が多い場面でわざと処理落ちさせます(スコア、リプレイ記録不可)")      \
    STRING(HELP_OPTION_RESET, 0x4b8fa4, "全て初期設定にします")                \
    STRING(                                                                    \
        HELP_OPTION_KEY_CONFIG, 0x4b8f80,                                      \
        "パッド操作のボタン配置を変更します")                                  \
    STRING(HELP_OPTION_QUIT, 0x4b8f68, "おいそれと終了します")                 \
    STRING(HELP_KEY_SHOT, 0x4b926c, "ショット、決定ボタンを設定します")        \
    STRING(HELP_KEY_BOMB, 0x4b9248, "ボム、キャンセルボタンを設定します")      \
    STRING(HELP_KEY_SLOW, 0x4b922c, "低速移動ボタンを設定します")              \
    STRING(HELP_KEY_SKIP, 0x4b9204, "メッセージスキップボタンを設定します")    \
    STRING(HELP_KEY_PAUSE, 0x4b91e8, "ポーズボタンを設定します")               \
    STRING(HELP_KEY_UP, 0x4b91cc, "上移動ボタンを設定します")                  \
    STRING(HELP_KEY_DOWN, 0x4b91b0, "下移動ボタンを設定します")                \
    STRING(HELP_KEY_LEFT, 0x4b9194, "左移動ボタンを設定します")                \
    STRING(HELP_KEY_RIGHT, 0x4b9178, "右移動ボタンを設定します")               \
    STRING(                                                                    \
        HELP_KEY_SHOTSLOW, 0x4b9144,                                           \
        "ショット押しっぱなしで低速移動になるようにします")                    \
    STRING(HELP_KEY_RESET, 0x4b9130, "初期設定に戻します")                     \
    STRING(HELP_KEY_QUIT, 0x4b911c, "おおよそ終了します")

#define M_STRING_ID(id_, address_, text_) STRING_##id_,

typedef enum {
    STRINGS(M_STRING_ID) STRING_COUNT,
} STRING;

#undef M_STRING_ID

extern const char *g_Strings[STRING_COUNT];

// Describes th08 to Translation_Init.
extern const TRANSLATION_GAME g_TranslationGame;

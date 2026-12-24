#pragma once

#include "core/text/translation.h"

// The text of the game that the player sees, by id. A mod replaces some of
// it with the [strings] section of its translation.txt, whose keys are the
// ids below (core/text/translation.h).

// STRING(id, text): text is the UTF-8 default. A replacement of a format
// string keeps its conversions.
#define STRINGS(STRING)                                                        \
    STRING(STAGE_CLEAR_TITLE, "Stage Clear")                                   \
    STRING(ALL_CLEAR_TITLE, "All Clear!")                                      \
    STRING(CLEAR_STAGE, "Clear  = %8d")                                        \
    STRING(CLEAR_POINT, "Point  = %8d")                                        \
    STRING(CLEAR_GRAZE, "Graze  = %8d")                                        \
    STRING(CLEAR_CHERRY, "Cherry = %8d")                                       \
    STRING(CLEAR_PLAYER, "Player =%9d")                                        \
    STRING(CLEAR_BOMB, "Bomb   = %8d")                                         \
    STRING(CLEAR_EASY, "Easy Rank    *0.5")                                    \
    STRING(CLEAR_NORMAL, "Normal Rank  *1.0")                                  \
    STRING(CLEAR_HARD, "Hard Rank    *1.2")                                    \
    STRING(CLEAR_LUNATIC, "Lunatic Rank *1.5")                                 \
    STRING(CLEAR_EXTRA, "Extra Rank   *2.0")                                   \
    STRING(CLEAR_PHANTASM, "Phantasm Rank*2.0")                                \
    STRING(CLEAR_PENALTY_HALF, "Player Penalty*0.5")                           \
    STRING(CLEAR_PENALTY_FIFTH, "Player Penalty*0.2")                          \
    STRING(CLEAR_TOTAL, "Total = %8d0")                                        \
    STRING(SPELL_BONUS_NOTICE, "Spell Card Bonus!")                            \
    STRING(SHOT_NAME_REIMU_A, "博麗 霊夢 (霊)　")                              \
    STRING(SHOT_NAME_REIMU_B, "博麗 霊夢 (夢)　")                              \
    STRING(SHOT_NAME_MARISA_A, "霧雨 魔理沙 (魔)")                             \
    STRING(SHOT_NAME_MARISA_B, "霧雨 魔理沙 (恋)")                             \
    STRING(SHOT_NAME_SAKUYA_A, "十六夜 咲夜 (幻)")                             \
    STRING(SHOT_NAME_SAKUYA_B, "十六夜 咲夜 (時)")                             \
    STRING(SHOT_NAME_TOTAL, "全主人公合計  　")                                \
    STRING(SHOT_TYPE_REIMU_A, "ReimuA ")                                       \
    STRING(SHOT_TYPE_REIMU_B, "ReimuB ")                                       \
    STRING(SHOT_TYPE_MARISA_A, "MarisaA")                                      \
    STRING(SHOT_TYPE_MARISA_B, "MarisaB")                                      \
    STRING(SHOT_TYPE_SAKUYA_A, "SakuyaA")                                      \
    STRING(SHOT_TYPE_SAKUYA_B, "SakuyaB")                                      \
    STRING(RESULT_DIFFICULTY_EASY, "      Easy")                               \
    STRING(RESULT_DIFFICULTY_NORMAL, "    Normal")                             \
    STRING(RESULT_DIFFICULTY_HARD, "      Hard")                               \
    STRING(RESULT_DIFFICULTY_LUNATIC, "   Lunatic")                            \
    STRING(RESULT_DIFFICULTY_EXTRA, "     Extra")                              \
    STRING(RESULT_DIFFICULTY_PHANTASM, "  Phantasm")                           \
    STRING(BOMB_REIMU_A_UNFOCUSED, "霊符「夢想封印　散」")                     \
    STRING(BOMB_REIMU_A_FOCUSED, "霊符「夢想封印　集」")                       \
    STRING(BOMB_REIMU_B_UNFOCUSED, "夢符「封魔陣」")                           \
    STRING(BOMB_REIMU_B_FOCUSED, "夢符「二重結界」")                           \
    STRING(BOMB_MARISA_A_UNFOCUSED, "魔符「スターダストレヴァリエ」")          \
    STRING(BOMB_MARISA_A_FOCUSED, "魔符「ミルキーウェイ」")                    \
    STRING(BOMB_MARISA_B_UNFOCUSED, "恋符「ノンディレクショナルレーザー」")    \
    STRING(BOMB_MARISA_B_FOCUSED, "恋符「マスタースパーク」")                  \
    STRING(BOMB_SAKUYA_A_UNFOCUSED, "幻符「インディスクリミネイト」")          \
    STRING(BOMB_SAKUYA_A_FOCUSED, "幻符「殺人ドール」")                        \
    STRING(BOMB_SAKUYA_B_UNFOCUSED, "時符「パーフェクトスクウェア」")          \
    STRING(BOMB_SAKUYA_B_FOCUSED, "時符「プライベートスクウェア」")            \
    STRING(RESULT_UNKNOWN_SPELL_CARD, "？？？？？")                            \
    STRING(RESULT_RANK, "%2d")                                                 \
    STRING(REPLAY_SAVE_HEADER, "No.   Name     Date   Player Score")           \
    STRING(REPLAY_SAVE_SLOT, "No.%.2d %8s %5s  %7s %9d0")                      \
    STRING(REPLAY_SAVE_EMPTY, "No.%.2d -------- --/--  -------          0")    \
    STRING(MENU_REPLAY_HEADER, "No.   Name       Date  Player   Rank")         \
    STRING(MENU_REPLAY, "%s %8s  %6s %7s  %8s")                                \
    STRING(MENU_STAGE_HEADER, "Stage    LastScore")                            \
    STRING(PRACTICE_STAGE_HEADER, "Stage    HI-Score")                         \
    STRING(MENU_STAGE, "%s %9d0")                                              \
    STRING(MENU_STAGE_EMPTY, "%s ----------")                                  \
    STRING(PRACTICE_SCORE, "%s %9d0 (%3d)")                                    \
    STRING(PRACTICE_STAGE_1, "Stage1")                                         \
    STRING(PRACTICE_STAGE_2, "Stage2")                                         \
    STRING(PRACTICE_STAGE_3, "Stage3")                                         \
    STRING(PRACTICE_STAGE_4, "Stage4")                                         \
    STRING(PRACTICE_STAGE_5, "Stage5")                                         \
    STRING(PRACTICE_STAGE_6, "Stage6")                                         \
    STRING(MAX_BONUS, "MaxBonus %8d")                                          \
    STRING(NOTICE_FULL_POWER, "Full Power Mode!")                              \
    STRING(NOTICE_BORDER_START, "Supernatural Border!!")                       \
    STRING(NOTICE_CHERRY_MAX, "CherryPoint Max!")                              \
    STRING(NOTICE_BORDER_BONUS, "Border Bonus %7d")                            \
    STRING(RESULTS_HEADER, "No  Name      Score(Stage)  Date   Slow")          \
    STRING(SPELL_RESULT_HEADER, "%s %3d枚中%3d枚取得（キャラ切り替え↓↑）")     \
    STRING(STATS_TIME_SINCE_STARTUP, "総起動時間   %.2d:%.2d:%.2d")            \
    STRING(STATS_TOTAL_PLAYTIME, "総プレイ時間 %.2d:%.2d:%.2d")                \
    STRING(                                                                    \
        STATS_PLAY_COUNT_HEADER,                                               \
        "プレイ回数　　　 　Easy 　Norm 　Hard 　Luna  Extra  Total")          \
    STRING(                                                                    \
        STATS_PLAY_COUNT_HEADER_PHANTASM,                                      \
        "プレイ回数　　　 　Easy 　Norm 　Hard 　Luna  Extra Phants  Total")   \
    STRING(                                                                    \
        STATS_CLEAR_COUNT_LABEL, "クリア回数  　　 %6d %6d %6d %6d %6d %6d")   \
    STRING(STATS_CONTINUE_LABEL, "コンティニュー   %6d %6d %6d %6d %6d %6d")   \
    STRING(STATS_PRACTICE_LABEL, "プラクティス　   %6d %6d %6d %6d %6d %6d")   \
    STRING(STATS_RETRIES_LABEL, "リトライ回数  　 %6d %6d %6d %6d %6d %6d")    \
    STRING(HELP_MENU_START, "ゲームを開始します")                              \
    STRING(HELP_MENU_EXTRA_START, "エキストラステージを開始します")            \
    STRING(HELP_MENU_PRACTICE_START, "ステージを選択し、練習を開始します")     \
    STRING(HELP_MENU_REPLAY, "リプレイを鑑賞できます")                         \
    STRING(HELP_MENU_RESULT, "過去のスコアやスペルカードの取得歴を見られます") \
    STRING(HELP_MENU_MUSIC_ROOM, "音楽を聴けます")                             \
    STRING(HELP_MENU_OPTION, "各種設定できます")                               \
    STRING(HELP_MENU_QUIT, "いろいろと終了します")                             \
    STRING(                                                                    \
        HELP_OPTION_PLAYER,                                                    \
        "プレイヤーの初期数を変更します。（初期設定　３）")                    \
    STRING(                                                                    \
        HELP_OPTION_GRAPHIC,                                                   \
        "画面の色数を変更します。３２ＢＩＴだと最も綺麗に表示されます。")      \
    STRING(                                                                    \
        HELP_OPTION_BGM, "ＢＧＭの再生方法を変更します。（初期設定　ＷＡＶ）") \
    STRING(HELP_OPTION_SOUND, "効果音を再生するか選択します")                  \
    STRING(HELP_OPTION_WINDOW_MODE, "ウィンドウかフルスクリーンか選択します")  \
    STRING(                                                                    \
        HELP_OPTION_SLOW_MODE,                                                 \
        "弾が多い場面でわざと処理落ちさせます(スコア、リプレイ記録不可)")      \
    STRING(HELP_OPTION_RESET, "全て初期設定にします")                          \
    STRING(HELP_OPTION_KEY_CONFIG, "パッド操作のボタン配置を変更します")       \
    STRING(HELP_OPTION_QUIT, "おいそれと終了します")                           \
    STRING(HELP_KEY_SHOT, "ショット、決定ボタンを設定します")                  \
    STRING(HELP_KEY_BOMB, "ボム、キャンセルボタンを設定します")                \
    STRING(HELP_KEY_SLOW, "低速移動ボタンを設定します")                        \
    STRING(HELP_KEY_SKIP, "メッセージスキップボタンを設定します")              \
    STRING(HELP_KEY_PAUSE, "ポーズボタンを設定します")                         \
    STRING(HELP_KEY_UP, "上移動ボタンを設定します")                            \
    STRING(HELP_KEY_DOWN, "下移動ボタンを設定します")                          \
    STRING(HELP_KEY_LEFT, "左移動ボタンを設定します")                          \
    STRING(HELP_KEY_RIGHT, "右移動ボタンを設定します")                         \
    STRING(                                                                    \
        HELP_KEY_SHOTSLOW, "ショット押しっぱなしで低速移動になるようにします") \
    STRING(HELP_KEY_RESET, "初期設定に戻します")                               \
    STRING(HELP_KEY_QUIT, "おおよそ終了します")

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

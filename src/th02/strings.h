#pragma once

#include "core/text/translation.h"

// The text of the game that the player sees, by id. A mod replaces some of
// it with the [strings] section of its translation.txt, whose keys are the
// ids below (core/text/translation.h).

// STRING(id, text): text is the UTF-8 default. A replacement of a format
// string keeps its conversions.
#define STRINGS(STRING)                                                        \
    STRING(TITLE_START, "START")                                               \
    STRING(TITLE_EXTRA_START, "EXTRA START")                                   \
    STRING(TITLE_HIGH_SCORES, "HISCORE")                                       \
    STRING(TITLE_OPTION, "OPTION")                                             \
    STRING(TITLE_MUSIC_ROOM, "MUSIC MODE")                                     \
    STRING(TITLE_QUIT, "QUIT")                                                 \
    STRING(TITLE_RANK, "RANK")                                                 \
    STRING(TITLE_DIFFICULTY_EASY, "  EASY ")                                   \
    STRING(TITLE_DIFFICULTY_NORMAL, " NORMAL")                                 \
    STRING(TITLE_DIFFICULTY_HARD, "  HARD ")                                   \
    STRING(TITLE_DIFFICULTY_LUNATIC, "LUNATIC")                                \
    STRING(OPTION_EFFECTS, "演出")                                             \
    STRING(OPTION_EFFECTS_NORMAL, "　通常  ")                                  \
    STRING(OPTION_EFFECTS_REDUCED, "一部軽減")                                 \
    STRING(OPTION_RANK, "RANK")                                                \
    STRING(OPTION_MUSIC, "MUSIC")                                              \
    STRING(OPTION_PLAYER, "PLAYER")                                            \
    STRING(OPTION_BOMB, "BOMB")                                                \
    STRING(OPTION_RESET, "RESET")                                              \
    STRING(OPTION_QUIT, "QUIT")                                                \
    STRING(OPTION_DIFFICULTY_EASY, "  EASY ")                                  \
    STRING(OPTION_DIFFICULTY_NORMAL, " NORMAL")                                \
    STRING(OPTION_DIFFICULTY_HARD, "  HARD ")                                  \
    STRING(OPTION_DIFFICULTY_LUNATIC, "LUNATIC")                               \
    STRING(OPTION_MUSIC_OFF, "OFF ")                                           \
    STRING(OPTION_MUSIC_FM, " FM ")                                            \
    STRING(OPTION_MUSIC_MIDI, "MIDI")                                          \
    STRING(SELECT_MOBILITY_1, " 陰陽玉の力を使わない ")                        \
    STRING(SELECT_MOBILITY_2, " 広範囲でかつ機動力に ")                        \
    STRING(SELECT_MOBILITY_3, "　強い高機動力タイプ　")                        \
    STRING(SELECT_DEFENSE_1, " 　靈撃が優れている 　")                         \
    STRING(SELECT_DEFENSE_2, "　 バランスの取れた　 ")                         \
    STRING(SELECT_DEFENSE_3, "　　防御重視タイプ　　")                         \
    STRING(SELECT_ATTACK_1, " 　陰陽玉の力で戦う   ")                          \
    STRING(SELECT_ATTACK_2, "　攻撃力が優れている　")                          \
    STRING(SELECT_ATTACK_3, "　　攻撃重視タイプ　　")                          \
    STRING(SELECT_PROMPT, "靈夢の戦闘スタイルを、下の３つからえらんでね")      \
    STRING(                                                                    \
        SELECT_EXTRA_NOTE_1,                                                   \
        "注）　エキストラステージでは、難易度、プレイヤー、ボム数は変更出来ま" \
        "せん")                                                                \
    STRING(                                                                    \
        SELECT_EXTRA_NOTE_2,                                                   \
        "　　　それぞれ、難易度ＥＸＴＲＡ、プレイヤー３人、ボム１個となります" \
        "    ")                                                                \
    STRING(SELECT_CLEARED, "  ☆☆ＣＬＥＡＲＥＤ☆☆  ")                           \
    STRING(MUSIC_ROOM_TRACK_1, "NO.1    東方封魔録　～浄土曼荼羅")             \
    STRING(MUSIC_ROOM_TRACK_2, "NO.2    　 博麗　～Eastern Wind ")             \
    STRING(MUSIC_ROOM_TRACK_3, "NO.3    　   End of Daylight　  ")             \
    STRING(MUSIC_ROOM_TRACK_4, "NO.4    　　　　　幻夢界　　　　")             \
    STRING(MUSIC_ROOM_TRACK_5, "NO.5    ひもろぎ、むらさきにもえ")             \
    STRING(MUSIC_ROOM_TRACK_6, "NO.6    　東方封魔録　～幽幻乱舞")             \
    STRING(MUSIC_ROOM_TRACK_7, "NO.7    　  She's in a temper!! ")             \
    STRING(MUSIC_ROOM_TRACK_8, "NO.8    　  　 やみのちから　　 ")             \
    STRING(MUSIC_ROOM_TRACK_9, "NO.9    　　　　死を賭して　　　")             \
    STRING(MUSIC_ROOM_TRACK_10, "NO.10    　  　 恋色マジック 　 ")            \
    STRING(MUSIC_ROOM_TRACK_11, "NO.11       Complete Darkness   ")            \
    STRING(MUSIC_ROOM_TRACK_12, "NO.12        　　遠野の森　　　 ")            \
    STRING(MUSIC_ROOM_TRACK_13, "NO.13       昔話わんだーらんど  ")            \
    STRING(MUSIC_ROOM_TRACK_14, "NO.14      　 エキストララブ    ")            \
    STRING(MUSIC_ROOM_TRACK_15, "NO.15      戦車むすめのみるゆめ ")            \
    STRING(MUSIC_ROOM_QUIT, "           　　Ｑｕｉｔ         ")                \
    STRING(STAGE_LABEL_EXTRA, "EXTRA  STAGE")                                  \
    STRING(STAGE_LABEL_DEMO, "DEMO PLAY")                                      \
    STRING(STAGE_TITLE_1, "紫野　～ Purple Dawn")                              \
    STRING(STAGE_TITLE_2, "雷獣　～Midnight Rainstorm")                        \
    STRING(STAGE_TITLE_3, "紅夢　～ Scarlet Dream")                            \
    STRING(STAGE_TITLE_4, "霊魔　～Revengeful Ghost")                          \
    STRING(STAGE_TITLE_5, "封魔　～東方封魔録 and ...")                        \
    STRING(STAGE_TITLE_EXTRA, "異空　～for Lunatic Gamers")                    \
    STRING(STAGE_MUSIC_1, "　 博麗　～Eastern Wind ")                          \
    STRING(STAGE_MUSIC_2, "　  She's in a temper!! ")                          \
    STRING(STAGE_MUSIC_3, "　   End of Daylight　  ")                          \
    STRING(STAGE_MUSIC_4, "   　 やみのちから　　  ")                          \
    STRING(STAGE_MUSIC_5, "　　　　　幻夢界　　　　")                          \
    STRING(STAGE_MUSIC_6, " 　　　死を賭して　　　 ")                          \
    STRING(STAGE_MUSIC_7, "ひもろぎ、むらさきにもえ")                          \
    STRING(STAGE_MUSIC_8, "   　 恋色マジック 　   ")                          \
    STRING(STAGE_MUSIC_9, "　東方封魔録　～幽幻乱舞")                          \
    STRING(STAGE_MUSIC_10, "   Complete Darkness    ")                         \
    STRING(STAGE_MUSIC_11, "   　 エキストララブ    ")                         \
    STRING(STAGE_MUSIC_12, "  戦車むすめのみるゆめ  ")                         \
    STRING(STAGE_LABEL, "STAGE")                                               \
    STRING(HUD_DIFFICULTY_EASY, "EASY   ")                                     \
    STRING(HUD_DIFFICULTY_NORMAL, "NORMAL ")                                   \
    STRING(HUD_DIFFICULTY_HARD, "HARD   ")                                     \
    STRING(HUD_DIFFICULTY_LUNATIC, "LUNATIC")                                  \
    STRING(HUD_DIFFICULTY_EXTRA, "EXTRA  ")                                    \
    STRING(PAUSE_RESUME, "ゲーム再開")                                         \
    STRING(PAUSE_QUIT, "ゲーム終了")                                           \
    STRING(PAUSE_QUIT_PROMPT, "ほんとに終了しちゃうの")                        \
    STRING(PAUSE_QUIT_NO, "うそです。すみません。")                            \
    STRING(PAUSE_QUIT_YES, "　　はい、やめます。　")                           \
    STRING(PAUSE_TITLE, "PAUSE MENU")                                          \
    STRING(GAME_OVER_TITLE, "GAMEOVER")                                        \
    STRING(GAME_OVER_CONTINUE, "CONTINUE")                                     \
    STRING(GAME_OVER_YES, "YES")                                               \
    STRING(GAME_OVER_NO, "NO")                                                 \
    STRING(GAME_OVER_CREDIT, "CREDIT")                                         \
    STRING(BONUS_TITLE, "BONUS")                                               \
    STRING(BONUS_DIFFICULTY, " 難易度")                                        \
    STRING(BONUS_STAGE, "ステージ")                                            \
    STRING(BONUS_BOMBS, "ボム")                                                \
    STRING(BONUS_MISSES, "ミス")                                               \
    STRING(BONUS_START_BOMBS, "靈撃初期数")                                    \
    STRING(BONUS_START_LIVES, "靈夢初期数")                                    \
    STRING(BONUS_CLEAR, "クリア")                                              \
    STRING(BONUS_MISS_COUNT, "ミス回数")                                       \
    STRING(BONUS_BOMB_COUNT, "ボム回数")                                       \
    STRING(BONUS_CLEAR_TIME, "クリアタイム")                                   \
    STRING(BONUS_POINTS, "点")                                                 \
    STRING(HIGH_SCORES_TITLE, "HI SCORE")                                      \
    STRING(HIGH_SCORES_DIFFICULTY_EASY, " EASY  ")                             \
    STRING(HIGH_SCORES_DIFFICULTY_NORMAL, "NORMAL ")                           \
    STRING(HIGH_SCORES_DIFFICULTY_HARD, " HARD  ")                             \
    STRING(HIGH_SCORES_DIFFICULTY_LUNATIC, "LUNATIC")                          \
    STRING(                                                                    \
        HIGH_SCORES_HEADER,                                                    \
        "      お名前　　　　　　得点　　　 STAGE  TYPE   日付")               \
    STRING(HIGH_SCORES_SHOT_MOBILITY, "高機動")                                \
    STRING(HIGH_SCORES_SHOT_DEFENSE, "防御")                                   \
    STRING(HIGH_SCORES_SHOT_ATTACK, "攻撃")                                    \
    STRING(NAME_ENTRY_TITLE, "HI SCORE")                                       \
    STRING(NAME_ENTRY_HEADER_NAME, "NAME")                                     \
    STRING(NAME_ENTRY_HEADER_POINT, "POINT")                                   \
    STRING(NAME_ENTRY_HEADER_STAGE, "ST")                                      \
    STRING(ENDING_VERSION, "ver 1.00")                                         \
    STRING(ENDING_CREDITS_TITLE, "封魔録　　ＳＴＡＦＦ")                       \
    STRING(ENDING_CREDITS_PROGRAM, "プログラム　　　ＺＵＮ")                   \
    STRING(ENDING_CREDITS_GRAPHICS_1, "グラフィック　ＺＵＮ")                  \
    STRING(ENDING_CREDITS_GRAPHICS_2, "　　　　　　　高附日向")                \
    STRING(ENDING_CREDITS_GRAPHICS_3, "　　　　（オールクリア画）")            \
    STRING(ENDING_CREDITS_MUSIC, "ＭＵＳＩＣ　　ＺＵＮ")                       \
    STRING(ENDING_CREDITS_TESTERS_1, "ＴＥＳＴ　ＰＬＡＹＥＲ")                 \
    STRING(ENDING_CREDITS_TESTERS_2, "　　　　かおる")                         \
    STRING(ENDING_CREDITS_TESTERS_3, "　　　　Ｃ－Ｗ")                         \
    STRING(ENDING_CREDITS_TESTERS_4, "　　 山田　恵一郎")                      \
    STRING(ENDING_CREDITS_TESTERS_5, " その他大勢のみなさん")                  \
    STRING(ENDING_THANKS, "Ｔｈａｎｋ　ｙｏｕ　ｆｏｒ　ｐｌａｙｉｎｇ")        \
    STRING(ENDING_RESULT_FINAL_SCORE, "　最終得点")                            \
    STRING(ENDING_RESULT_CONTINUES, "コンティニュー")                          \
    STRING(ENDING_RESULT_DIFFICULTY, "　 ランク")                              \
    STRING(ENDING_RESULT_START_LIVES, "プレイヤー初期")                        \
    STRING(ENDING_RESULT_START_BOMBS, " 霊撃初期数")                           \
    STRING(ENDING_RESULT_SKILL, "あなたの腕前")                                \
    STRING(ENDING_COPYRIGHT, "１９９７　ＺＵＮ  (Amusement Makers)")           \
    STRING(ENDING_DIFFICULTY_EASY, "  EASY ")                                  \
    STRING(ENDING_DIFFICULTY_NORMAL, " NORMAL")                                \
    STRING(ENDING_DIFFICULTY_HARD, "  HARD ")                                  \
    STRING(ENDING_DIFFICULTY_LUNATIC, "LUNATIC")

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

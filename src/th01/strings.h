#pragma once

#include "core/text/translation.h"

// The text of the game that the player sees, by id. A mod replaces some of
// it with the [strings] section of its translation.txt, whose keys are the
// ids below (core/text/translation.h).

// STRING(id, text): text is the UTF-8 default. A replacement of a format
// string keeps its conversions.
#define STRINGS(STRING)                                                        \
    STRING(TITLE_START, "   ＳＴＡＲＴ   ")                                    \
    STRING(TITLE_CONTINUE, "ＣＯＮＴＩＮＵＥ")                                 \
    STRING(TITLE_OPTION, "　ＯＰＴＩＯＮ　")                                   \
    STRING(TITLE_QUIT, "　　ＱＵＩＴ　　")                                     \
    STRING(TITLE_PROMPT, " ＨＩＴ　ＫＥＹ")                                    \
    STRING(OPTION_RANK, "　ＲＡＮＫ　 ")                                       \
    STRING(OPTION_MUSIC, " ＭＵＳＩＣ  ")                                      \
    STRING(OPTION_PLAYER, "ＰＬＡＹＥＲ ")                                     \
    STRING(OPTION_MUSIC_TEST, "Ｍ．ＴＥＳＴ ")                                 \
    STRING(OPTION_QUIT, "　ＱＵＩＴ　 ")                                       \
    STRING(OPTION_DIFFICULTY_EASY, " EASY ")                                   \
    STRING(OPTION_DIFFICULTY_NORMAL, "NORMAL")                                 \
    STRING(OPTION_DIFFICULTY_HARD, " HARD ")                                   \
    STRING(OPTION_DIFFICULTY_LUNATIC, "LUNATIC")                               \
    STRING(OPTION_MUSIC_OFF, "  OFF ")                                         \
    STRING(OPTION_MUSIC_FM, "  FM  ")                                          \
    STRING(MUSIC_ROOM_NUMBER, "ＭＵＳＩＣ　Ｎｏ．%.2d")                        \
    STRING(MUSIC_ROOM_QUIT, "　　Ｑｕｉｔ      ")                              \
    STRING(MUSIC_ROOM_TRACK_1, "    A Sacret Lot")                             \
    STRING(MUSIC_ROOM_TRACK_2, "      風の神社     ")                          \
    STRING(MUSIC_ROOM_TRACK_3, "     永遠の巫女    ")                          \
    STRING(MUSIC_ROOM_TRACK_4, "  Highly Responsive")                          \
    STRING(MUSIC_ROOM_TRACK_5, "     東方怪奇談    ")                          \
    STRING(MUSIC_ROOM_TRACK_6, "  Oriental Magician")                          \
    STRING(MUSIC_ROOM_TRACK_7, "　  破邪の小太刀　 ")                          \
    STRING(MUSIC_ROOM_TRACK_8, " The Legend of KAGE")                          \
    STRING(MUSIC_ROOM_TRACK_9, "Positive and Negative")                        \
    STRING(MUSIC_ROOM_TRACK_10, "　　  天使伝説　　 ")                         \
    STRING(MUSIC_ROOM_TRACK_11, "　　　  魔鏡　　　 ")                         \
    STRING(MUSIC_ROOM_TRACK_12, "いざ倒れ逝くその時まで")                      \
    STRING(MUSIC_ROOM_TRACK_13, "　　死なばもろとも　　")                      \
    STRING(MUSIC_ROOM_TRACK_14, "　　  星幽剣士")                              \
    STRING(MUSIC_ROOM_TRACK_15, "　　　アイリス")                              \
    STRING(STAGE_LABEL, "STAGE")                                               \
    STRING(HUD_DIFFICULTY_EASY, "EASY")                                        \
    STRING(HUD_DIFFICULTY_NORMAL, "NORMAL")                                    \
    STRING(HUD_DIFFICULTY_HARD, "HARD")                                        \
    STRING(HUD_DIFFICULTY_LUNATIC, "LUNATIC")                                  \
    STRING(HUD_HURRY, "HARRY")                                                 \
    STRING(HUD_HURRY_UP, "UP")                                                 \
    STRING(ITEM_BOMB, "Bomb")                                                  \
    STRING(ITEM_POINT, "１萬")                                                 \
    STRING(ITEM_EXTEND, "Extend!!")                                            \
    STRING(PAUSE_TITLE, "ＰＡＵＳＥ")                                          \
    STRING(PAUSE_MENU, "　再開　　終了")                                       \
    STRING(PAUSE_QUIT_PROMPT, "本当に終了しちゃうの？")                        \
    STRING(PAUSE_QUIT_MENU, "　うそですぅ　　はいっ")                          \
    STRING(GAME_OVER_CONTINUE, "ｃｏｎｔｉｎｕｅ？　　　  ")                   \
    STRING(GAME_OVER_YES, "Ｙｅｓ　　  　")                                    \
    STRING(GAME_OVER_NO, "Ｎｏ　　  　 ")                                      \
    STRING(GAME_OVER_YES_DIM, "Ｙｅｓ　　　  ")                                \
    STRING(GAME_OVER_NO_DIM, "Ｎｏ　　　   ")                                  \
    STRING(BONUS_STAGE_COMPLETE, "ＳＴＡＧＥ　%s　ＣＯＭＰＬＥＴＥ")           \
    STRING(BONUS_HEADER, "　　ＢＯＮＵＳ")                                     \
    STRING(BONUS_TIME, "   　Ｔｉｍｅ　")                                      \
    STRING(BONUS_CONTINUOUS, "Ｃｏｎｔｉｎｕｏｕｓ")                           \
    STRING(BONUS_BOMB_AND_PLAYER, "Ｂｏｍｂ＆Ｐｌａｙｅｒ")                    \
    STRING(BONUS_STAGE, "　　ＳＴＡＧＥ")                                      \
    STRING(BONUS_TOTAL, "ＢＯＮＵＳ　Ｐｏｉｎｔ")                              \
    STRING(BONUS_PROMPT, "Ｈｉｔ　Ｚ　Ｋｅｙ")                                 \
    STRING(ROUTE_SELECT_CLEAR, "ＲＯＵＮＤ　１　ＣＬＥＡＲ")                   \
    STRING(ROUTE_SELECT_CONGRATULATIONS, "Ｃｏｎｇｒａｔｕｌａｔｉｏｎ！！")   \
    STRING(ROUTE_SELECT_PROMPT, "Ｓｅｌｅｃｔ　ｎｅｘｔ　Ｒｏｕｎｄ")          \
    STRING(ROUTE_SELECT_MAKAI, "魔界へ")                                       \
    STRING(ROUTE_SELECT_JIGOKU, "地獄へ")                                      \
    STRING(NAME_ENTRY_TITLE, "東方靈異伝　強者の記録　")                       \
    STRING(NAME_ENTRY_DIFFICULTY_EASY, "　イージー　")                         \
    STRING(NAME_ENTRY_DIFFICULTY_NORMAL, "　ノーマル　")                       \
    STRING(NAME_ENTRY_DIFFICULTY_HARD, "　ハード　　")                         \
    STRING(NAME_ENTRY_DIFFICULTY_LUNATIC, "ルナティック")                      \
    STRING(NAME_ENTRY_HEADER_RANK, "　霊　位　")                               \
    STRING(NAME_ENTRY_HEADER_NAME, "　　名　　前　　")                         \
    STRING(NAME_ENTRY_HEADER_SCORE, "　　得　　点　　")                        \
    STRING(NAME_ENTRY_HEADER_STAGE, "ステージ・ルート")                        \
    STRING(NAME_ENTRY_RANK_1, "　靈　神　")                                    \
    STRING(NAME_ENTRY_RANK_2, "太元帥明王")                                    \
    STRING(NAME_ENTRY_RANK_3, "　天　仙　")                                    \
    STRING(NAME_ENTRY_RANK_4, "　神　仙　")                                    \
    STRING(NAME_ENTRY_RANK_5, "　地　仙　")                                    \
    STRING(NAME_ENTRY_RANK_6, "　人　仙　")                                    \
    STRING(NAME_ENTRY_RANK_7, "　仙　女　")                                    \
    STRING(NAME_ENTRY_RANK_8, "陰　陽　師")                                    \
    STRING(NAME_ENTRY_RANK_9, "靈　媒　師")                                    \
    STRING(NAME_ENTRY_RANK_10, "修　業　者")                                   \
    STRING(NAME_ENTRY_STAGE_MAKAI, "魔界")                                     \
    STRING(NAME_ENTRY_STAGE_JIGOKU, "地獄")                                    \
    STRING(NAME_ENTRY_ROUTE_SHRINE, "社")                                      \
    STRING(NAME_ENTRY_ROUTE_MAKAI, "魔")                                       \
    STRING(NAME_ENTRY_ROUTE_JIGOKU, "地")                                      \
    STRING(NAME_ENTRY_ROUTE_CLEAR, "完")                                       \
    STRING(NAME_ENTRY_ROUTE_NONE, "無")                                        \
    STRING(NAME_ENTRY_DEFAULT_NAME, "東方★靈異伝　　")                         \
    STRING(NAME_ENTRY_SPACE, "SP")                                             \
    STRING(NAME_ENTRY_END, "終")                                               \
    STRING(ENDING_BAD_CAPTION, "Try to 'No continue'!!")                       \
    STRING(ENDING_BAD_NAME_MAKAI, "      Bad Ending1     ")                    \
    STRING(ENDING_BAD_NAME_JIGOKU, "      Bad Ending2     ")                   \
    STRING(ENDING_GOOD_CAPTION, "Congratulations!")                            \
    STRING(ENDING_GOOD_NAME_MAKAI, "     Good Ending1     ")                   \
    STRING(ENDING_GOOD_NAME_JIGOKU, "     Good Ending2     ")                  \
    STRING(ENDING_BOSS_STAGE_5, "STAGE 5 BOSS")                                \
    STRING(ENDING_BOSS_STAGE_10, "STAGE 10 BOSS")                              \
    STRING(ENDING_BOSS_STAGE_15, "STAGE 15 BOSS")                              \
    STRING(ENDING_BOSS_STAGE_20, "STAGE 20 BOSS")                              \
    STRING(ENDING_BOSS_NAME_5, "Gatekeeper 'SinGyoku'")                        \
    STRING(ENDING_BOSS_NAME_10_MAKAI, "EvilEyes 'YuugenMagan'")                \
    STRING(ENDING_BOSS_NAME_10_JIGOKU, "Revengeful Ghost 'Mima'")              \
    STRING(ENDING_BOSS_NAME_15_MAKAI, "Innocence Devil 'Elis'")                \
    STRING(ENDING_BOSS_NAME_15_JIGOKU, "HellMoon 'Kikuri'")                    \
    STRING(ENDING_BOSS_NAME_20_MAKAI, "Angel of Death'Sariel'")                \
    STRING(ENDING_BOSS_NAME_20_JIGOKU, "Astral Knight 'Konngara'")             \
    STRING(ENDING_GAME_TITLE, "東方靈異伝")                                    \
    STRING(ENDING_VERSION_LABEL, "ver")                                        \
    STRING(ENDING_VERSION, "1.10")                                             \
    STRING(ENDING_RESULT_DIFFICULTY, "難易度　　　　　　　　　　  %s")         \
    STRING(ENDING_DIFFICULTY_EASY, " EASY ")                                   \
    STRING(ENDING_DIFFICULTY_NORMAL, "NORMAL")                                 \
    STRING(ENDING_DIFFICULTY_HARD, " HARD ")                                   \
    STRING(ENDING_DIFFICULTY_LUNATIC, "LUNATIC")                               \
    STRING(ENDING_RESULT_HIGH_SCORE, "今回の最高得点　　　　　　  %7u")        \
    STRING(ENDING_RESULT_FINAL_SCORE, "最終得点　　　　　　　　　  %7u")       \
    STRING(ENDING_RESULT_CONTINUES, "コンティニュー回数")                      \
    STRING(ENDING_RESULT_SHRINE, "　神社　　　　（１面～５面） 　 %3u")        \
    STRING(ENDING_RESULT_MAKAI_1, "　ゲート　　　（６面～１０面）  %3u")       \
    STRING(ENDING_RESULT_MAKAI_2, "  ヴィナの廃墟（１１面～１５面）%3u")       \
    STRING(ENDING_RESULT_MAKAI_3, "  堕ちたる神殿（１５面～２０面）%3u")       \
    STRING(ENDING_RESULT_JIGOKU_1, "　祠　　　　　（６面～１０面）  %3u")      \
    STRING(ENDING_RESULT_JIGOKU_2, "　炎の腐界　　（１１面～１５面）%3u")      \
    STRING(ENDING_RESULT_JIGOKU_3, "　静かなる神殿（１５面～２０面）%3u")      \
    STRING(ENDING_RESULT_MAKAI_TOTAL, "  魔界ルート総合　　　　　　  %5u")     \
    STRING(ENDING_RESULT_JIGOKU_TOTAL, "　地獄ルート総合　　　　　　　%5u")    \
    STRING(ENDING_THANKS, "    Thank you for Playing !! ")                     \
    STRING(ENDING_PLAYER_TITLE_HEADING, "★★★あなたの称号★★★")                  \
    STRING(ENDING_PLAYER_TITLE_1_1, "　モンキー　")                            \
    STRING(ENDING_PLAYER_TITLE_1_2, "　類人猿")                                \
    STRING(ENDING_PLAYER_TITLE_1_3, "ホモサピエンス")                          \
    STRING(ENDING_PLAYER_TITLE_1_4, "　超人")                                  \
    STRING(ENDING_PLAYER_TITLE_1_5, "　靈神　")                                \
    STRING(ENDING_PLAYER_TITLE_1_6, "　神を超越")                              \
    STRING(ENDING_PLAYER_TITLE_2_1, "お子様ゲーマー")                          \
    STRING(ENDING_PLAYER_TITLE_2_2, "似非スコアラー")                          \
    STRING(ENDING_PLAYER_TITLE_2_3, "ミドルスコアラー")                        \
    STRING(ENDING_PLAYER_TITLE_2_4, "ハイスコアラー")                          \
    STRING(ENDING_PLAYER_TITLE_2_5, "スーパーゲーマー")                        \
    STRING(ENDING_PLAYER_TITLE_2_6, "ゲーマーを超越")                          \
    STRING(ENDING_PLAYER_TITLE_3_1, "腐ったみかん")                            \
    STRING(ENDING_PLAYER_TITLE_3_2, "ザックームの実")                          \
    STRING(ENDING_PLAYER_TITLE_3_3, "禁断の林檎")                              \
    STRING(ENDING_PLAYER_TITLE_3_4, "世界樹の葉")                              \
    STRING(ENDING_PLAYER_TITLE_3_5, "黄帝九鼎神丹経")                          \
    STRING(ENDING_PLAYER_TITLE_3_6, "　アムリタ")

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

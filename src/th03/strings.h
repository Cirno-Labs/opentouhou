#pragma once

#include "core/text/translation.h"

// The text of the game that the player sees, by id. A mod replaces some of
// it with the strings.toml of its translation, whose keys are the
// ids below (core/text/translation.h).

// STRING(id, text): text is the UTF-8 default.
#define STRINGS(STRING)                                                        \
    STRING(BONUS_MAX_COMBO, "ＭＡＸ　Ｃｏｍｂｏ　　　×")                       \
    STRING(BONUS_GAUGE_ATTACKS, "ゲージアタック回数　　　×")                   \
    STRING(BONUS_BOSS_ATTACKS, "ボスアタック回数　　　　×")                    \
    STRING(BONUS_BOSS_REVERSALS, "ボスリバーサル回数　　　×")                  \
    STRING(BONUS_BOSS_PANICS, "ボスパニック回数　　　　×")                     \
    STRING(BONUS_TOTAL, "　　　ＴＯＴＡＬ　　　　　")                          \
    STRING(BONUS_WINNER, "　　ＷＩＮＮＥＲ　ＢＯＮＵＳ　　")                   \
    STRING(BONUS_ALL_CLEAR, "　　　ＡＬＬ　ＣＬＥＡＲ！！　　")                \
    STRING(BONUS_LIVES_LEFT, "残り人数　　　　　　　　×")                      \
    STRING(STAGE_INTRO_TITLE_REIMU, "   夢と伝統を保守する巫女   ")            \
    STRING(STAGE_INTRO_TITLE_MIMA, " 久遠の夢に運命を任せる精神 ")             \
    STRING(STAGE_INTRO_TITLE_MARISA, "   魔法と紅夢からなる存在   ")           \
    STRING(STAGE_INTRO_TITLE_ELLEN, "はたらきもので恋を夢見る魔女")            \
    STRING(STAGE_INTRO_TITLE_KOTOHIME, "     弾幕に美を夢みる姫     ")         \
    STRING(STAGE_INTRO_TITLE_KANA, "     夢を失った少女騒霊     ")             \
    STRING(STAGE_INTRO_TITLE_RIKAKO, "  　　　夢を探す科学        ")           \
    STRING(STAGE_INTRO_TITLE_CHIYURI, "　  時をかける夢幻の住人    ")          \
    STRING(STAGE_INTRO_TITLE_YUMEMI, "　  　　　夢幻伝説　　　    ")           \
    STRING(STAGE_INTRO_TITLE2_REIMU, "")                                       \
    STRING(STAGE_INTRO_TITLE2_MIMA, "")                                        \
    STRING(STAGE_INTRO_TITLE2_MARISA, "")                                      \
    STRING(STAGE_INTRO_TITLE2_ELLEN, "")                                       \
    STRING(STAGE_INTRO_TITLE2_KOTOHIME, "")                                    \
    STRING(STAGE_INTRO_TITLE2_KANA, "")                                        \
    STRING(STAGE_INTRO_TITLE2_RIKAKO, "")                                      \
    STRING(STAGE_INTRO_TITLE2_CHIYURI, "")                                     \
    STRING(STAGE_INTRO_TITLE2_YUMEMI, "")                                      \
    STRING(STAGE_INTRO_NAME_REIMU, "   博麗　靈夢")                            \
    STRING(STAGE_INTRO_NAME_MIMA, "     魅 魔")                                \
    STRING(STAGE_INTRO_NAME_MARISA, "  霧雨　魔理沙 ")                         \
    STRING(STAGE_INTRO_NAME_ELLEN, "　　エレン")                               \
    STRING(STAGE_INTRO_NAME_KOTOHIME, "    小兎姫")                            \
    STRING(STAGE_INTRO_NAME_KANA, "カナ・アナベラル")                          \
    STRING(STAGE_INTRO_NAME_RIKAKO, "　朝倉　理香子")                          \
    STRING(STAGE_INTRO_NAME_CHIYURI, " 北白河　ちゆり")                        \
    STRING(STAGE_INTRO_NAME_YUMEMI, " 　岡崎　夢美")                           \
    STRING(MUSIC_ROOM_TRACK_1, "NO.1     　夢は時空を越えて     ")             \
    STRING(MUSIC_ROOM_TRACK_2, "NO.2    　 　 Selection         ")             \
    STRING(MUSIC_ROOM_TRACK_3, "NO.3          東方妖恋談        ")             \
    STRING(MUSIC_ROOM_TRACK_4, "NO.4        Reincarnation       ")             \
    STRING(MUSIC_ROOM_TRACK_5, "NO.5          Dim. Dream        ")             \
    STRING(MUSIC_ROOM_TRACK_6, "NO.6   Tabula rasa　～空白少女  ")             \
    STRING(MUSIC_ROOM_TRACK_7, "NO.7   　  Maniacal Princess    ")             \
    STRING(MUSIC_ROOM_TRACK_8, "NO.8      夢消失  ～Lost Dream  ")             \
    STRING(MUSIC_ROOM_TRACK_9, "NO.9     夢幻遊戯  ～Dream War  ")             \
    STRING(MUSIC_ROOM_TRACK_10, "NO.10  魔法決戦！～Fight it out!")            \
    STRING(MUSIC_ROOM_TRACK_11, "NO.11    　 Sailor of Time      ")            \
    STRING(MUSIC_ROOM_TRACK_12, "NO.12     Strawberry Crisis!!   ")            \
    STRING(MUSIC_ROOM_TRACK_13, "NO.13      非統一魔法世界論     ")            \
    STRING(MUSIC_ROOM_TRACK_14, "NO.14        　魔法鐘愛         ")            \
    STRING(MUSIC_ROOM_TRACK_15, "NO.15        　久遠の夢         ")            \
    STRING(MUSIC_ROOM_TRACK_16, "NO.16        東方の青い空       ")            \
    STRING(MUSIC_ROOM_TRACK_17, "NO.17         永遠の満月        ")            \
    STRING(MUSIC_ROOM_TRACK_18, "NO.18       Maple Dream...      ")            \
    STRING(MUSIC_ROOM_TRACK_19, "NO.19         霊人の休日        ")            \
    STRING(MUSIC_ROOM_QUIT, "           　　Ｑｕｉｔ         ")                \
    STRING(HIGH_SCORES_NO_ENTRY, "  No Entry! ")                               \
    STRING(HIGH_SCORES_CHARACTER_REIMU, "　　靈夢　　")                        \
    STRING(HIGH_SCORES_CHARACTER_MIMA, "　　魅魔　　")                         \
    STRING(HIGH_SCORES_CHARACTER_MARISA, " 　魔理沙　 ")                       \
    STRING(HIGH_SCORES_CHARACTER_ELLEN, " 　エレン　 ")                        \
    STRING(HIGH_SCORES_CHARACTER_KOTOHIME, " 　小兎姫　 ")                     \
    STRING(HIGH_SCORES_CHARACTER_KANA, " 　 カナ    ")                         \
    STRING(HIGH_SCORES_CHARACTER_RIKAKO, " 　理香子   ")                       \
    STRING(HIGH_SCORES_CHARACTER_CHIYURI, " 　ちゆり　 ")                      \
    STRING(HIGH_SCORES_CHARACTER_YUMEMI, " 　 夢美　  ")                       \
    STRING(ENDING_NAME_REIMU, "   博麗　靈夢")                                 \
    STRING(ENDING_NAME_MIMA, "     魅 魔")                                     \
    STRING(ENDING_NAME_MARISA, "  霧雨　魔理沙 ")                              \
    STRING(ENDING_NAME_ELLEN, "　　エレン")                                    \
    STRING(ENDING_NAME_KOTOHIME, "    小兎姫")                                 \
    STRING(ENDING_NAME_KANA, "カナ・アナベラル")                               \
    STRING(ENDING_NAME_RIKAKO, "　朝倉　理香子")                               \
    STRING(ENDING_NAME_CHIYURI, " 北白河　ちゆり")                             \
    STRING(ENDING_NAME_YUMEMI, " 　岡崎　夢美")                                \
    STRING(ENDING_DIFFICULTY_EASY, "   Ｅａｓｙ")                              \
    STRING(ENDING_DIFFICULTY_NORMAL, " Ｎｏｒｍａｌ")                          \
    STRING(ENDING_DIFFICULTY_HARD, "   Ｈａｒｄ")                              \
    STRING(ENDING_DIFFICULTY_LUNATIC, "Ｌｕｎａｔｉｃ")

#define M_STRING_ID(id_, text_) STRING_##id_,

typedef enum {
    STRINGS(M_STRING_ID) STRING_COUNT,
} STRING;

#undef M_STRING_ID

// Holds the text of each id: its default, or a mod's while it is loaded.
extern const char *g_Strings[STRING_COUNT];

// Replaces the defaults with the strings of translation; nullptr keeps them.
void Strings_Load(const TRANSLATION *translation);

// Sets every entry of g_Strings back to its default.
void Strings_Free(void);

#pragma once

#include "core/text/translation.h"

// The text of the game that the player sees, by id. A mod replaces some of
// it with the [strings] section of its translation.txt, whose keys are the
// ids below (core/text/translation.h).

// STRING(id, text): text is the UTF-8 default. A replacement of a format
// string keeps its conversions.
#define STRINGS(STRING)                                                        \
    STRING(SHOT_TYPE_REIMU_A, "ReimuA ")                                       \
    STRING(SHOT_TYPE_REIMU_B, "ReimuB ")                                       \
    STRING(SHOT_TYPE_REIMU_C, "ReimuC ")                                       \
    STRING(SHOT_TYPE_MARISA_A, "MarisaA")                                      \
    STRING(SHOT_TYPE_MARISA_B, "MarisaB")                                      \
    STRING(SHOT_TYPE_MARISA_C, "MarisaC")                                      \
    STRING(DIFFICULTY_EASY, "Easy   ")                                         \
    STRING(DIFFICULTY_NORMAL, "Normal ")                                       \
    STRING(DIFFICULTY_HARD, "Hard   ")                                         \
    STRING(DIFFICULTY_LUNATIC, "Lunatic")                                      \
    STRING(DIFFICULTY_EXTRA, "Extra  ")                                        \
    STRING(DIFFICULTY_INITIAL_EASY, "E")                                       \
    STRING(DIFFICULTY_INITIAL_NORMAL, "N")                                     \
    STRING(DIFFICULTY_INITIAL_HARD, "H")                                       \
    STRING(DIFFICULTY_INITIAL_LUNATIC, "L")                                    \
    STRING(DIFFICULTY_INITIAL_EXTRA, "X")                                      \
    STRING(STAGE_TEST, "test   ")                                              \
    STRING(STAGE_1, "Stage 1")                                                 \
    STRING(STAGE_2, "Stage 2")                                                 \
    STRING(STAGE_3, "Stage 3")                                                 \
    STRING(STAGE_4, "Stage 4")                                                 \
    STRING(STAGE_5, "Stage 5")                                                 \
    STRING(STAGE_6, "Stage 6")                                                 \
    STRING(STAGE_CLEAR, "Clear  ")                                             \
    STRING(STAGE_EXTRA_CLEAR, "ExClear")                                       \
    STRING(STAGE_SHORT_TEST, "tst")                                            \
    STRING(STAGE_SHORT_1, "St1")                                               \
    STRING(STAGE_SHORT_2, "St2")                                               \
    STRING(STAGE_SHORT_3, "St3")                                               \
    STRING(STAGE_SHORT_4, "St4")                                               \
    STRING(STAGE_SHORT_5, "St5")                                               \
    STRING(STAGE_SHORT_6, "St6")                                               \
    STRING(STAGE_SHORT_EXTRA, "Ex ")                                           \
    STRING(STAGE_SHORT_ALL, "All")                                             \
    STRING(STAGE_SHORT_EXTRA_ALL, "ExA")                                       \
    STRING(SCORE_NO_NAME, "--------")                                          \
    STRING(NAME_ENTRY_HEADER, "            Score Ranking!!")                   \
    STRING(NAME_ENTRY, "%2d %s %.9ld%d %.2d/%.2d/%.2d %s")                     \
    STRING(NAME_ENTRY_EMPTY, "%2d %s %.9ld%d --/--/-- Stage -")                \
    STRING(REPLAY_SAVE_SLOT, "No.%.2d %s %.2d/%.2d/%.2d %s %s %s")             \
    STRING(REPLAY_SAVE_EMPTY, "No.%.2d -------- --/--/-- ------- - St-")       \
    STRING(REPLAY_SAVE_CURSOR, "No.%.2d          %.2d/%.2d/%.2d %s %s %s")     \
    STRING(REPLAY_COMMENT, "コメントを書けます")                               \
    STRING(                                                                    \
        MENU_REPLAY, "No.%.2d %s %.2d/%.2d/%.2d %.2d:%.2d %s %s %s %2.1f%%")   \
    STRING(                                                                    \
        MENU_REPLAY_EMPTY,                                                     \
        "No.%.2d -------- --/--/-- --:-- ------- ------- --- ---%%")           \
    STRING(PRACTICE_SCORE, "%s  %.8d0")                                        \
    STRING(PRACTICE_SCORE_EMPTY, "%s  ---------")                              \
    STRING(                                                                    \
        RESULT_ENTRY,                                                          \
        "%2d  %s  %9ld%d  %.4d/%.2d/%.2d %.2d:%.2d  %s  %2.1f%%")              \
    STRING(                                                                    \
        RESULT_ENTRY_EMPTY,                                                    \
        "%2d  %s  %9ld%d  ----/--/-- --:--  Stage -  ---%%")                   \
    STRING(RESULT_PRACTICE, "%s  %.8d%d")                                      \
    STRING(RESULT_SPELL, "No.%3d %s %4d/%4d")                                  \
    STRING(                                                                    \
        RESULT_SPELL_UNKNOWN,                                                  \
        "No.%3d ？？？？？？？？？？？？？？？？？？？？？ %4d/%4d")           \
    STRING(STATS_PLAY_TIME, "%3d:%.2d:%.2d")                                   \
    STRING(STATS_COUNT, "    %5d")                                             \
    STRING(MUSIC_ROOM_LOCKED, "No.%d  ？？？？？？？？？？？")                 \
    STRING(                                                                    \
        MUSIC_ROOM_UNHEARD_1,                                                  \
        "　　＊＊選択した曲はまだゲーム中で再生されていません＊＊")            \
    STRING(                                                                    \
        MUSIC_ROOM_UNHEARD_2,                                                  \
        "　　　　曲のコメントがネタバレになる恐れがあります。")                \
    STRING(MUSIC_ROOM_UNHEARD_3, "　　　　　　　　　それでも再生しますか？")   \
    STRING(                                                                    \
        MUSIC_ROOM_UNHEARD_4,                                                  \
        "　　　再生したい方はもう一度決定ボタンを押してください")              \
    STRING(                                                                    \
        MUSIC_ROOM_UNHEARD_5,                                                  \
        "　　　再生したくない方は、カーソルを移動してください")                \
    STRING(HINT_CAUTION, "Caution!")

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

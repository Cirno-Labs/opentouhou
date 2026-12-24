#pragma once

#include "core/text/translation.h"

// The text of the game that the player sees, by id. A mod replaces some of
// it with the [strings] section of its translation.txt, whose keys are the
// ids below (core/text/translation.h).

// STRING(id, text): text is the UTF-8 default. A replacement of a format
// string keeps its conversions.
#define STRINGS(STRING)                                                        \
    STRING(PRESS_SHOT_BUTTON, "Press Shot Button")                             \
    STRING(MENU_REPLAY, "No.%.2d %8s %8s")                                     \
    STRING(MENU_REPLAY_USER, "%c%c%c%c  %8s %8s")                              \
    STRING(MENU_REPLAY_NO_NAME, "--------")                                    \
    STRING(MENU_REPLAY_NO_DATE, "--/--/--")                                    \
    STRING(MENU_REPLAY_MODE, "%s  -%s-")                                       \
    STRING(MENU_REPLAY_MATCH, "%.8s vs %.8s")                                  \
    STRING(MENU_REPLAY_STORY_MODE, "Story Mode")                               \
    STRING(MENU_REPLAY_EXTRA_MODE, "Extra Mode")                               \
    STRING(MENU_REPLAY_HUMAN_VS_HUMAN, "Human vs Human")                       \
    STRING(MENU_REPLAY_HUMAN_VS_COM, "Human vs Com")                           \
    STRING(MENU_REPLAY_COM_VS_HUMAN, "Com vs Human")                           \
    STRING(MENU_REPLAY_COM_VS_COM, "Com vs Com")                               \
    STRING(MENU_REPLAY_DIFFICULTY_EASY, "Easy   ")                             \
    STRING(MENU_REPLAY_DIFFICULTY_NORMAL, "Normal ")                           \
    STRING(MENU_REPLAY_DIFFICULTY_HARD, "Hard   ")                             \
    STRING(MENU_REPLAY_DIFFICULTY_LUNATIC, "Lunatic")                          \
    STRING(MENU_REPLAY_DIFFICULTY_EXTRA, "Extra  ")                            \
    STRING(CHARACTER_REIMU, "Reimu   ")                                        \
    STRING(CHARACTER_MARISA, "Marisa  ")                                       \
    STRING(CHARACTER_SAKUYA, "Sakuya  ")                                       \
    STRING(CHARACTER_YOUMU, "Youmu   ")                                        \
    STRING(CHARACTER_REISEN, "Reisen  ")                                       \
    STRING(CHARACTER_CIRNO, "Cirno   ")                                        \
    STRING(CHARACTER_LYRICA, "Lyrica")                                         \
    STRING(CHARACTER_MYSTIA, "Mystia  ")                                       \
    STRING(CHARACTER_TEWI, "Tewi    ")                                         \
    STRING(CHARACTER_YUKA, "Yuka    ")                                         \
    STRING(CHARACTER_AYA, "Aya     ")                                          \
    STRING(CHARACTER_MEDICINE, "Medicine")                                     \
    STRING(CHARACTER_KOMACHI, "Komachi ")                                      \
    STRING(CHARACTER_SHIKIEIKI, "Sikieiki")                                    \
    STRING(CHARACTER_MERLIN, "Marlin  ")                                       \
    STRING(CHARACTER_LUNASA, "Lunasa  ")                                       \
    STRING(CHARACTER_NONE, "     ")                                            \
    STRING(RESULT_DIFFICULTY_EASY, "Easy Ranking")                             \
    STRING(RESULT_DIFFICULTY_NORMAL, "Normal Ranking")                         \
    STRING(RESULT_DIFFICULTY_HARD, "Hard Ranking")                             \
    STRING(RESULT_DIFFICULTY_LUNATIC, "Lunatic Ranking")                       \
    STRING(RESULT_DIFFICULTY_EXTRA, "Extra Ranking")                           \
    STRING(RESULT_RANK_1ST, "1st")                                             \
    STRING(RESULT_RANK_2ND, "2nd")                                             \
    STRING(RESULT_RANK_3RD, "3rd")                                             \
    STRING(RESULT_RANK_4TH, "4th")                                             \
    STRING(RESULT_RANK_5TH, "5th")                                             \
    STRING(RESULT_ENTRY, "%s %.8s %.9d%d")                                     \
    STRING(REPLAY_SAVE_SLOT, "No.%.2d %.8s %8s")                               \
    STRING(MUSIC_ROOM_LOCKED, "%5s ？？？？？？？？")                          \
    STRING(MUSIC_ROOM_UNHEARD_HEADER, " ***** 注意 ***** ")                    \
    STRING(                                                                    \
        MUSIC_ROOM_UNHEARD_1,                                                  \
        "  この曲はまだゲーム中で再生されたことがありません。")                \
    STRING(                                                                    \
        MUSIC_ROOM_UNHEARD_2,                                                  \
        "  一応聴くことは出来ますが、曲名とコメントは見ることが出来ません。")  \
    STRING(GUI_STAGE_TIME, "STAGE %d %.2d:%.2d")                               \
    STRING(HELP_MENU_START, "花映塚モードを開始します")                        \
    STRING(HELP_MENU_EXTRA_START, "エキストラモードを開始します")              \
    STRING(HELP_MENU_MATCH, "対人戦、対CPU戦、ウォッチモードを開始します")     \
    STRING(HELP_MENU_REPLAY, "リプレイを再生します")                           \
    STRING(HELP_MENU_RESULT, "記録を見ます")                                   \
    STRING(HELP_MENU_MUSIC_ROOM, "音楽室に入ります")                           \
    STRING(HELP_MENU_OPTION, "各種設定できます")                               \
    STRING(HELP_MENU_QUIT, "いろいろと終了します")                             \
    STRING(                                                                    \
        HELP_OPTION_PLAYER,                                                    \
        "プレイヤーの初期数を変更します。（初期設定　３）")                    \
    STRING(                                                                    \
        HELP_OPTION_GRAPHIC,                                                   \
        "画面の色数を変更します。３２ＢＩＴだと最も綺麗に表示されます。")      \
    STRING(                                                                    \
        HELP_OPTION_BGM,                                                       \
        "ＢＧＭの再生方法を変更します。＊現在まだMIDIは未対応です")            \
    STRING(HELP_OPTION_BGM_VOLUME, "ＢＧＭの音量を調整します")                 \
    STRING(HELP_OPTION_SE_VOLUME, "効果音の音量を調整します")                  \
    STRING(HELP_OPTION_WINDOW_MODE, "ウィンドウかフルスクリーンか選択します")  \
    STRING(HELP_OPTION_RESET, "全て初期設定にします")                          \
    STRING(HELP_OPTION_KEY_CONFIG, "操作系の設定をします")                     \
    STRING(HELP_OPTION_QUIT, "おいそれと終了します")                           \
    STRING(HELP_KEY_SIDE, "１Ｐ、２Ｐを選択します")                            \
    STRING(                                                                    \
        HELP_KEY_DEVICE, "PAD1,2:パッド使用、Full,Left,Right:キーボード使用")  \
    STRING(                                                                    \
        HELP_KEY_CHARGE_MODE,                                                  \
        "チャージボタンの動作、Slow:低速移動、Charge:チャージ")                \
    STRING(HELP_KEY_SHOT, "ショットボタンを設定します")                        \
    STRING(HELP_KEY_BOMB, "ボムボタンを設定します")                            \
    STRING(HELP_KEY_SLOW, "低速、及びチャージボタンを設定します")              \
    STRING(HELP_KEY_SKIP, "メッセージスキップボタンを設定します")              \
    STRING(HELP_KEY_PAUSE, "ポーズボタンを設定します")                         \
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

#pragma once

#include "stg/translation.h"

// Lists the text of the executable that the player sees, which
// stg/translation replaces with the translations of patches.

// STRING(id, address, text): address is the string's address in the retail
// 1.50a executable; text is the UTF-8 default. A replacement of a format
// string keeps its conversions.
#define STRINGS(STRING)                                                        \
    STRING(PRESS_SHOT_BUTTON, 0x490ae4, "Press Shot Button")                   \
    STRING(MENU_REPLAY, 0x48f56c, "No.%.2d %8s %8s")                           \
    STRING(MENU_REPLAY_USER, 0x48f558, "%c%c%c%c  %8s %8s")                    \
    STRING(MENU_REPLAY_NO_NAME, 0x48f57c, "--------")                          \
    STRING(MENU_REPLAY_NO_DATE, 0x48f588, "--/--/--")                          \
    STRING(MENU_REPLAY_MODE, 0x48f53c, "%s  -%s-")                             \
    STRING(MENU_REPLAY_MATCH, 0x48f520, "%.8s vs %.8s")                        \
    STRING(MENU_REPLAY_STORY_MODE, 0x48f380, "Story Mode")                     \
    STRING(MENU_REPLAY_EXTRA_MODE, 0x48f374, "Extra Mode")                     \
    STRING(MENU_REPLAY_HUMAN_VS_HUMAN, 0x48f364, "Human vs Human")             \
    STRING(MENU_REPLAY_HUMAN_VS_COM, 0x48f354, "Human vs Com")                 \
    STRING(MENU_REPLAY_COM_VS_HUMAN, 0x48f344, "Com vs Human")                 \
    STRING(MENU_REPLAY_COM_VS_COM, 0x48f338, "Com vs Com")                     \
    STRING(MENU_REPLAY_DIFFICULTY_EASY, 0x48f3a4, "Easy   ")                   \
    STRING(MENU_REPLAY_DIFFICULTY_NORMAL, 0x48f39c, "Normal ")                 \
    STRING(MENU_REPLAY_DIFFICULTY_HARD, 0x48f394, "Hard   ")                   \
    STRING(MENU_REPLAY_DIFFICULTY_LUNATIC, 0x48f0b0, "Lunatic")                \
    STRING(MENU_REPLAY_DIFFICULTY_EXTRA, 0x48f38c, "Extra  ")                  \
    STRING(CHARACTER_REIMU, 0x48f464, "Reimu   ")                              \
    STRING(CHARACTER_MARISA, 0x48f458, "Marisa  ")                             \
    STRING(CHARACTER_SAKUYA, 0x48f44c, "Sakuya  ")                             \
    STRING(CHARACTER_YOUMU, 0x48f440, "Youmu   ")                              \
    STRING(CHARACTER_REISEN, 0x48f434, "Reisen  ")                             \
    STRING(CHARACTER_CIRNO, 0x48f428, "Cirno   ")                              \
    STRING(CHARACTER_LYRICA, 0x48f420, "Lyrica")                               \
    STRING(CHARACTER_MYSTIA, 0x48f414, "Mystia  ")                             \
    STRING(CHARACTER_TEWI, 0x48f408, "Tewi    ")                               \
    STRING(CHARACTER_YUKA, 0x48f3fc, "Yuka    ")                               \
    STRING(CHARACTER_AYA, 0x48f3f0, "Aya     ")                                \
    STRING(CHARACTER_MEDICINE, 0x48f3e4, "Medicine")                           \
    STRING(CHARACTER_KOMACHI, 0x48f3d8, "Komachi ")                            \
    STRING(CHARACTER_SHIKIEIKI, 0x48f3cc, "Sikieiki")                          \
    STRING(CHARACTER_MERLIN, 0x48f3c0, "Marlin  ")                             \
    STRING(CHARACTER_LUNASA, 0x48f3b4, "Lunasa  ")                             \
    STRING(CHARACTER_NONE, 0x48f3ac, "     ")                                  \
    STRING(RESULT_DIFFICULTY_EASY, 0x48f628, "Easy Ranking")                   \
    STRING(RESULT_DIFFICULTY_NORMAL, 0x48f608, "Normal Ranking")               \
    STRING(RESULT_DIFFICULTY_HARD, 0x48f5f8, "Hard Ranking")                   \
    STRING(RESULT_DIFFICULTY_LUNATIC, 0x48f5e8, "Lunatic Ranking")             \
    STRING(RESULT_DIFFICULTY_EXTRA, 0x48f5d8, "Extra Ranking")                 \
    STRING(RESULT_RANK_1ST, 0x48f5d4, "1st")                                   \
    STRING(RESULT_RANK_2ND, 0x48f5d0, "2nd")                                   \
    STRING(RESULT_RANK_3RD, 0x48f5cc, "3rd")                                   \
    STRING(RESULT_RANK_4TH, 0x48f5c8, "4th")                                   \
    STRING(RESULT_RANK_5TH, 0x48f5c4, "5th")                                   \
    STRING(RESULT_ENTRY, 0x48f618, "%s %.8s %.9d%d")                           \
    STRING(REPLAY_SAVE_SLOT, 0x48f5b0, "No.%.2d %.8s %8s")                     \
    STRING(MUSIC_ROOM_LOCKED, 0x48f77c, "%5s ？？？？？？？？")                \
    STRING(MUSIC_ROOM_UNHEARD_HEADER, 0x48f764, " ***** 注意 ***** ")          \
    STRING(                                                                    \
        MUSIC_ROOM_UNHEARD_1, 0x48f72c,                                        \
        "  この曲はまだゲーム中で再生されたことがありません。")                \
    STRING(                                                                    \
        MUSIC_ROOM_UNHEARD_2, 0x48f6e8,                                        \
        "  一応聴くことは出来ますが、曲名とコメントは見ることが出来ません。")  \
    STRING(GUI_STAGE_TIME, 0x48ee88, "STAGE %d %.2d:%.2d")                     \
    STRING(HELP_MENU_START, 0x48fb4c, "花映塚モードを開始します")              \
    STRING(HELP_MENU_EXTRA_START, 0x48fb2c, "エキストラモードを開始します")    \
    STRING(                                                                    \
        HELP_MENU_MATCH, 0x48fb00,                                             \
        "対人戦、対CPU戦、ウォッチモードを開始します")                         \
    STRING(HELP_MENU_REPLAY, 0x48fae8, "リプレイを再生します")                 \
    STRING(HELP_MENU_RESULT, 0x48fad8, "記録を見ます")                         \
    STRING(HELP_MENU_MUSIC_ROOM, 0x48fac4, "音楽室に入ります")                 \
    STRING(HELP_MENU_OPTION, 0x48fab0, "各種設定できます")                     \
    STRING(HELP_MENU_QUIT, 0x48fa98, "いろいろと終了します")                   \
    STRING(                                                                    \
        HELP_OPTION_PLAYER, 0x48f8e8,                                          \
        "プレイヤーの初期数を変更します。（初期設定　３）")                    \
    STRING(                                                                    \
        HELP_OPTION_GRAPHIC, 0x48f8a8,                                         \
        "画面の色数を変更します。３２ＢＩＴだと最も綺麗に表示されます。")      \
    STRING(                                                                    \
        HELP_OPTION_BGM, 0x48f86c,                                             \
        "ＢＧＭの再生方法を変更します。＊現在まだMIDIは未対応です")            \
    STRING(HELP_OPTION_BGM_VOLUME, 0x48f850, "ＢＧＭの音量を調整します")       \
    STRING(HELP_OPTION_SE_VOLUME, 0x48f834, "効果音の音量を調整します")        \
    STRING(                                                                    \
        HELP_OPTION_WINDOW_MODE, 0x48f80c,                                     \
        "ウィンドウかフルスクリーンか選択します")                              \
    STRING(HELP_OPTION_RESET, 0x48f7f4, "全て初期設定にします")                \
    STRING(HELP_OPTION_KEY_CONFIG, 0x48f7dc, "操作系の設定をします")           \
    STRING(HELP_OPTION_QUIT, 0x48f7c4, "おいそれと終了します")                 \
    STRING(HELP_KEY_SIDE, 0x48fa50, "１Ｐ、２Ｐを選択します")                  \
    STRING(                                                                    \
        HELP_KEY_DEVICE, 0x48fa1c,                                             \
        "PAD1,2:パッド使用、Full,Left,Right:キーボード使用")                   \
    STRING(                                                                    \
        HELP_KEY_CHARGE_MODE, 0x48f9e4,                                        \
        "チャージボタンの動作、Slow:低速移動、Charge:チャージ")                \
    STRING(HELP_KEY_SHOT, 0x48f9c8, "ショットボタンを設定します")              \
    STRING(HELP_KEY_BOMB, 0x48f9b0, "ボムボタンを設定します")                  \
    STRING(HELP_KEY_SLOW, 0x48f988, "低速、及びチャージボタンを設定します")    \
    STRING(HELP_KEY_SKIP, 0x48f960, "メッセージスキップボタンを設定します")    \
    STRING(HELP_KEY_PAUSE, 0x48f944, "ポーズボタンを設定します")               \
    STRING(HELP_KEY_RESET, 0x48f930, "初期設定に戻します")                     \
    STRING(HELP_KEY_QUIT, 0x48f91c, "おおよそ終了します")

#define M_STRING_ID(id_, address_, text_) STRING_##id_,

typedef enum {
    STRINGS(M_STRING_ID) STRING_COUNT,
} STRING;

#undef M_STRING_ID

extern const char *g_Strings[STRING_COUNT];

// Describes th09 to Translation_Init.
extern const TRANSLATION_GAME g_TranslationGame;

#pragma once

#include "core/text/translation.h"

// The text of the game that the player sees, by id. A mod replaces some of
// it with the [strings] section of its translation.txt, whose keys are the
// ids below (core/text/translation.h).

// STRING(id, text): text is the UTF-8 default. A replacement of a format
// string keeps its conversions.
#define STRINGS(STRING)                                                        \
    STRING(PRESS_SHOT_BUTTON, "Press Shot Button")                             \
    STRING(MENU_REPLAY_HEADER, "No.   Name       Date  Player   Rank")         \
    STRING(MENU_REPLAY, "%s %8s  %6s %7s  %8s")                                \
    STRING(MENU_REPLAY_SPELL_CARD, "%s %8s  %6s %7s  Spell No.%3d")            \
    STRING(MENU_SLOWDOWN, "       %2.3f%%")                                    \
    STRING(MENU_STAGE_HEADER, "Stage    LastScore")                            \
    STRING(MENU_STAGE, "%s %9d0")                                              \
    STRING(MENU_STAGE_EMPTY, "%s ----------")                                  \
    STRING(MENU_SPELL_CARD_SCORE, "No.%.3d %9d0")                              \
    STRING(PRACTICE_STAGE_HEADER, "Stage    HI-Score")                         \
    STRING(PRACTICE_SCORE, "%s %9d0 (%3d)")                                    \
    STRING(                                                                    \
        SPELL_STAGE_HEADER,                                                    \
        "ステージ    取得/挑戦可能/総数（()内は全キャラ合計）")                \
    STRING(SPELL_RATE_HEADER, "取得率　（キャラ別／総合）")                    \
    STRING(SPELL_STAGE, "%s%s")                                                \
    STRING(SPELL_STAGE_COUNTS, "%3d(%3d)/%3d/%3d")                             \
    STRING(SPELL_STAGE_TOTAL, "%sTotal")                                       \
    STRING(SPELL_CARD_HEADER, "取得数/挑戦数（()内は本編での集計）")           \
    STRING(SPELL_CARD, "%sNo.%.3d")                                            \
    STRING(SPELL_CARD_COUNTS, "%3d/%3d(%3d/%3d)")                              \
    STRING(SPELL_CARD_UNKNOWN, "？？？？？？？？")                             \
    STRING(SPELL_CARD_WELCOME, "挑戦者歓迎中！")                               \
    STRING(SPELL_DETAIL_NAME, "Ｎｏ．%s　　%s")                                \
    STRING(SPELL_DETAIL_USER, "使用者  %s　　%s %s")                           \
    STRING(SPELL_DETAIL_LAST, "Last")                                          \
    STRING(                                                                    \
        SPELL_DETAIL_COUNTS_HEADER, "取得数/挑戦数[最高点]　%s　全主人公合計") \
    STRING(                                                                    \
        SPELL_DETAIL_NO_COUNTS,                                                \
        "　　---/---(---/---)[--------]　　---/---(---/---)[--------]")        \
    STRING(                                                                    \
        SPELL_DETAIL_COUNTS,                                                   \
        "　　%3d/%3d(%3d/%3d)[%.8d]　　%3d/%3d(%3d/%3d)[%.8d]")                \
    STRING(                                                                    \
        SPELL_DETAIL_PRACTICE_COUNTS,                                          \
        "　　%3d/%3d(---/---)[%.8d]　　%3d/%3d(---/---)[%.8d]")                \
    STRING(SPELL_DETAIL_NOTE_HEADER, "カードの補足")                           \
    STRING(SPELL_DETAIL_NO_NOTE, "？？？？？？？？？")                         \
    STRING(SPELL_BLANK, " ")                                                   \
    STRING(SPELL_RESURRECTION, "「リザレクション」")                           \
    STRING(BOMB_REIMU, "霊符「夢想妙珠」")                                     \
    STRING(BOMB_REIMU_LAST_WORD, "神霊「夢想封印　瞬」")                       \
    STRING(BOMB_DISSOLVE, "「ディゾルブスペル」")                              \
    STRING(BOMB_ALICE, "魔符「アーティフルサクリファイス」")                   \
    STRING(BOMB_ALICE_LAST_WORD, "魔操「リターンイナニメトネス」")             \
    STRING(BOMB_MARISA, "恋符「マスタースパーク」")                            \
    STRING(BOMB_MARISA_LAST_WORD, "魔砲「ファイナルスパーク」")                \
    STRING(BOMB_REMILIA, "紅符「不夜城レッド」")                               \
    STRING(BOMB_REMILIA_LAST_WORD, "紅魔「スカーレットデビル」")               \
    STRING(BOMB_SAKUYA, "幻符「殺人ドール」")                                  \
    STRING(BOMB_SAKUYA_LAST_WORD, "幻葬「夜霧の幻影殺人鬼」")                  \
    STRING(BOMB_YUKARI, "境符「四重結界」")                                    \
    STRING(BOMB_YUKARI_LAST_WORD, "境界「永夜四重結界」")                      \
    STRING(BOMB_YOUMU, "人符「現世斬」")                                       \
    STRING(BOMB_YOUMU_LAST_WORD, "人鬼「未来永劫斬」")                         \
    STRING(BOMB_YUYUKO, "死符「ギャストリドリーム」")                          \
    STRING(BOMB_YUYUKO_LAST_WORD, "死蝶「華胥の永眠」")                        \
    STRING(SPELL_DIFFICULTY_EASY, "初月（イージー）")                          \
    STRING(SPELL_DIFFICULTY_NORMAL, "三日月（ノーマル）")                      \
    STRING(SPELL_DIFFICULTY_HARD, "上つ弓張（ハード）")                        \
    STRING(SPELL_DIFFICULTY_LUNATIC, "待宵（ルナティック）")                   \
    STRING(SPELL_DIFFICULTY_EXTRA, "望月（エキストラ）")                       \
    STRING(SPELL_DIFFICULTY_LAST_WORD, "極意（ラストワード）")                 \
    STRING(SHOT_NAME_BARRIER_TEAM, "霊夢＆紫　　　　")                         \
    STRING(SHOT_NAME_MAGIC_TEAM, "魔理沙＆アリス　")                           \
    STRING(SHOT_NAME_SCARLET_TEAM, "咲夜＆レミリア　")                         \
    STRING(SHOT_NAME_GHOST_TEAM, "妖夢＆幽々子　　")                           \
    STRING(SHOT_NAME_REIMU, "博麗　霊夢　　　")                                \
    STRING(SHOT_NAME_YUKARI, "八雲　紫　　　　")                               \
    STRING(SHOT_NAME_MARISA, "霧雨　魔理沙　　")                               \
    STRING(SHOT_NAME_ALICE, "アリス・Ｍ　　　")                                \
    STRING(SHOT_NAME_SAKUYA, "十六夜　咲夜　　")                               \
    STRING(SHOT_NAME_REMILIA, "レミリア・Ｓ　　")                              \
    STRING(SHOT_NAME_YOUMU, "魂魄　妖夢　　　")                                \
    STRING(SHOT_NAME_YUYUKO, "西行寺　幽々子　")                               \
    STRING(SHOT_NAME_ALL_SHOTS, "全主人公合計　　")                            \
    STRING(SHOT_TYPE_BARRIER_TEAM, "Rm & Yk")                                  \
    STRING(SHOT_TYPE_MAGIC_TEAM, "Ms & Al")                                    \
    STRING(SHOT_TYPE_SCARLET_TEAM, "Sk & Rr")                                  \
    STRING(SHOT_TYPE_GHOST_TEAM, "Ym & Yy")                                    \
    STRING(SHOT_TYPE_REIMU, "Reimu  ")                                         \
    STRING(SHOT_TYPE_YUKARI, "Yukari ")                                        \
    STRING(SHOT_TYPE_MARISA, "Marisa ")                                        \
    STRING(SHOT_TYPE_ALICE, "Alice  ")                                         \
    STRING(SHOT_TYPE_SAKUYA, "Sakuya ")                                        \
    STRING(SHOT_TYPE_REMILIA, "Remilia")                                       \
    STRING(SHOT_TYPE_YOUMU, "Youmu  ")                                         \
    STRING(SHOT_TYPE_YUYUKO, "Yuyuko ")                                        \
    STRING(RESULT_HEADER, "No  Name       Score(Stage)   Date   Slow")         \
    STRING(RESULT_RANK, "%2d")                                                 \
    STRING(RESULT_ENTRY, "%8s %9d%1d(%d)")                                     \
    STRING(RESULT_ENTRY_CLEAR, "%8s %9d%1d(C)")                                \
    STRING(RESULT_DATE, " %5s   %3.2f")                                        \
    STRING(RESULT_SPELL_HEADER, "%3d/%3d（キャラ切り替え↓↑）")                 \
    STRING(RESULT_UNKNOWN_SPELL_CARD, "？？？？？")                            \
    STRING(RESULT_SPELL_NUMBER, "No.%.2d")                                     \
    STRING(RESULT_SPELL_COUNTS, "%3d/%3d(%s)")                                 \
    STRING(RESULT_SPELL_NO_COUNTS, "---/---(-)")                               \
    STRING(RESULT_MAX_BONUS, "MaxBonus %8d")                                   \
    STRING(RESULT_DIFFICULTY_EASY, "      Easy")                               \
    STRING(RESULT_DIFFICULTY_NORMAL, "    Normal")                             \
    STRING(RESULT_DIFFICULTY_HARD, "      Hard")                               \
    STRING(RESULT_DIFFICULTY_LUNATIC, "   Lunatic")                            \
    STRING(RESULT_DIFFICULTY_EXTRA, "     Extra")                              \
    STRING(REPLAY_SAVE_HEADER, "No.   Name     Date   Player Score")           \
    STRING(REPLAY_SAVE_SLOT, "No.%.2d %8s %5s  %7s %9d0")                      \
    STRING(REPLAY_SAVE_EMPTY, "No.%.2d -------- --/--  -------          0")    \
    STRING(REPLAY_SAVE_CURSOR, "      %8s")                                    \
    STRING(MUSIC_ROOM_UNHEARD_HEADER, "＊＊＊注意＊＊＊")                      \
    STRING(MUSIC_ROOM_UNHEARD_1, "　この曲はまだ、ゲーム中で流れておりません") \
    STRING(                                                                    \
        MUSIC_ROOM_UNHEARD_2,                                                  \
        "　自分でプレイする前に聴きたくない、コメントを見たくない、")          \
    STRING(                                                                    \
        MUSIC_ROOM_UNHEARD_3,                                                  \
        "　という方は一刻も早くここから立ち去る事をお奨めします。")            \
    STRING(MUSIC_ROOM_UNHEARD_4, "　")                                         \
    STRING(                                                                    \
        MUSIC_ROOM_UNHEARD_5,                                                  \
        "　（なお、ここで決定ボタンを押せば、他の曲と同様、")                  \
    STRING(                                                                    \
        MUSIC_ROOM_UNHEARD_6,                                                  \
        "　　曲の再生とコメント表示が行われますので、注意）")                  \
    STRING(STATS_RUN_TIME, "総起動時間   %.2d:%.2d:%.2d")                      \
    STRING(STATS_PLAY_TIME, "総プレイ時間 %.2d:%.2d:%.2d")                     \
    STRING(                                                                    \
        STATS_PLAYS_HEADER,                                                    \
        "プレイ回数　　　 　Easy 　Norm 　Hard 　Luna  Extra  Total")          \
    STRING(STATS_PLAYS, "%s %6d %6d %6d %6d %6d %6d")                          \
    STRING(STATS_CLEARS, "クリア回数  　　 %6d %6d %6d %6d %6d %6d")           \
    STRING(STATS_CONTINUES, "コンティニュー   %6d %6d %6d %6d %6d %6d")        \
    STRING(STATS_PRACTICES, "プラクティス　   %6d %6d %6d %6d %6d %6d")        \
    STRING(                                                                    \
        LAST_WORD_EXTRA_CAPTURES,                                              \
        "挑戦可能条件：望月（エキストラ）をスペルカード７枚以上取得して")      \
    STRING(                                                                    \
        LAST_WORD_FINAL_B_2,                                                   \
        "挑戦可能条件：通常モードFinalBを２キャラ以上クリアする。")            \
    STRING(                                                                    \
        LAST_WORD_FINAL_B_3,                                                   \
        "挑戦可能条件：通常モードFinalBを３キャラ以上クリアする。")            \
    STRING(                                                                    \
        LAST_WORD_PRACTICE_50,                                                 \
        "挑戦可能条件：スペルカードモードでスペルカードを50枚以上取得する。")  \
    STRING(                                                                    \
        LAST_WORD_FINAL_B_4,                                                   \
        "挑戦可能条件：通常モードFinalBを４キャラ以上クリアする。")            \
    STRING(LAST_WORD_CAPTURE_ONE, "挑戦可能条件：No.%.3dを取得する。")         \
    STRING(                                                                    \
        LAST_WORD_FINALS_15,                                                   \
        "挑戦可能条件：スペルカードモードでラストスペルを15枚以上取得する。")  \
    STRING(LAST_WORD_CAPTURE_TWO, "挑戦可能条件：No.%.3d,%.3dを取得し")        \
    STRING(                                                                    \
        LAST_WORD_MEET_THREE,                                                  \
        "挑戦可能条件：No.%.3d,%.3d,%.3dを一度でも見る。")                     \
    STRING(                                                                    \
        LAST_WORD_MEET_FOUR,                                                   \
        "挑戦可能条件：No.%.3d,%.3d,%.3d,%.3dを一度でも見る。")                \
    STRING(                                                                    \
        LAST_WORD_MARISA_NORMAL,                                               \
        "挑戦可能条件：魔理沙（単独使用）で三日月（ノーマル）の")              \
    STRING(                                                                    \
        LAST_WORD_REIMU_HARD,                                                  \
        "挑戦可能条件：霊夢（単独使用）で上つ弓張（ハード）以上をクリア。")    \
    STRING(                                                                    \
        LAST_WORD_PRACTICE_120,                                                \
        "挑戦可能条件：スペルカードモードでスペルカードを120枚以上取得する")   \
    STRING(                                                                    \
        LAST_WORD_FINAL_B_6,                                                   \
        "挑戦可能条件：通常モードFinalBを６キャラ以上クリアする。")            \
    STRING(                                                                    \
        LAST_WORD_EXTRA_3,                                                     \
        "挑戦可能条件：望月（エキストラ）を３キャラ以上クリアする。")          \
    STRING(                                                                    \
        LAST_WORD_FINALS_30,                                                   \
        "挑戦可能条件：スペルカードモードでラストスペルを30枚以上取得する。")  \
    STRING(                                                                    \
        LAST_WORD_LUNATIC, "挑戦可能条件：待宵（ルナティック）をクリアする。") \
    STRING(                                                                    \
        LAST_WORD_ALL_LAST_WORDS,                                              \
        "挑戦可能条件：これ以外のラストワードを全て一度見る。")                \
    STRING(LAST_WORD_AND_CLEAR, "　　　　　　　クリアする。")                  \
    STRING(LAST_WORD_ANY_DIFFICULTY, "　　　　　　　難易度不問。")             \
    STRING(LAST_WORD_ALL_SHOTS, "　　　　　　　全キャラ合計。")                \
    STRING(LAST_WORD_AND_MEET, "　　　　　　　かつ、No.%.3dを一度でも見る。")  \
    STRING(LAST_WORD_NO_CAPTURE, "　　　　　　　取得の必要はない。")           \
    STRING(LAST_WORD_ALL_CARDS, "　　　　　　　スペルカードを全て取得。")      \
    STRING(LAST_WORD_FINAL_B_ONLY, "　　　　　　　最終面はFinalBのみ。")       \
    STRING(LAST_WORD_INDENT, "　　　　　　　")                                 \
    STRING(                                                                    \
        LAST_WORD_CONTINUES_OK,                                                \
        "　　　　　　　コンティニュー可、使用キャラ不問。")                    \
    STRING(HELP_MENU_START, "ゲームを開始します")                              \
    STRING(HELP_MENU_EXTRA_START, "エキストラステージを開始します")            \
    STRING(HELP_MENU_SPELL_PRACTICE, "敵にスペルカード戦をお願いします")       \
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
    STRING(HELP_OPTION_BGM_VOLUME, "ＢＧＭの音量を調整します")                 \
    STRING(HELP_OPTION_SE_VOLUME, "効果音の音量を調整します")                  \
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
    STRING(HELP_KEY_QUIT, "おおよそ終了します")                                \
    STRING(STAGE_CLEAR_TITLE, "Stage Clear")                                   \
    STRING(STAGE_CLEAR_ALL_CLEAR, "All Clear!")                                \
    STRING(STAGE_CLEAR_BONUS, "Clear = %8d0")                                  \
    STRING(STAGE_CLEAR_POINT, "Point = %8d0")                                  \
    STRING(STAGE_CLEAR_GRAZE, "Graze = %8d0")                                  \
    STRING(STAGE_CLEAR_TIME_ORBS, "Time  = %8d0")                              \
    STRING(STAGE_CLEAR_LOW_GAUGE, "over-80%% = %3d.%.2d%%")                    \
    STRING(STAGE_CLEAR_HIGH_GAUGE, "over 80%% = %3d.%.2d%%")                   \
    STRING(STAGE_CLEAR_PLAYER, "Player =%8d0")                                 \
    STRING(STAGE_CLEAR_BOMB, "Bomb   = %7d0")                                  \
    STRING(STAGE_CLEAR_LAST_TIME, "Last Time = %2d:%.2d")                      \
    STRING(STAGE_CLEAR_NIGHT_BONUS, "Night Bonus")                             \
    STRING(STAGE_CLEAR_EASY, "Easy Rank    *0.5")                              \
    STRING(STAGE_CLEAR_NORMAL, "Normal Rank  *1.0")                            \
    STRING(STAGE_CLEAR_HARD, "Hard Rank    *1.2")                              \
    STRING(STAGE_CLEAR_LUNATIC, "Lunatic Rank *1.5")                           \
    STRING(STAGE_CLEAR_EXTRA, "Extra Rank   *2.0")                             \
    STRING(STAGE_CLEAR_PHANTASM, "Phantasm Rank*2.0")                          \
    STRING(STAGE_CLEAR_PENALTY_3, "Player Penalty*0.5")                        \
    STRING(STAGE_CLEAR_PENALTY_4, "Player Penalty*0.2")                        \
    STRING(STAGE_CLEAR_PENALTY_5, "Player Penalty*0.1")                        \
    STRING(STAGE_CLEAR_PENALTY_6, "Player Penalty*0.05")                       \
    STRING(STAGE_CLEAR_TOTAL, "Total = %8d0")                                  \
    STRING(STAGE_CLEAR_TIME, "%s%2d:%.2d")                                     \
    STRING(STAGE_CLEAR_AM, "AM")                                               \
    STRING(STAGE_CLEAR_PM, "PM")                                               \
    STRING(BONUS_POPUP, " BONUS %8d")                                          \
    STRING(NOTICE_FULL_POWER, "Full Power Mode!")                              \
    STRING(NOTICE_BORDER_START, "Supernatural Border!!")                       \
    STRING(NOTICE_CHERRY_MAX, "CherryPoint Max!")                              \
    STRING(NOTICE_BORDER_BONUS, "Border Bonus %7d")                            \
    STRING(NOTICE_SPELL_FAILED, "Spell Bonus Failed")                          \
    STRING(NOTICE_LAST_SPELL_FAILED, "Last Spell Failed")                      \
    STRING(SPELL_BONUS_NOTICE, "Spell Card Bonus!")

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

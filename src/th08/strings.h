#pragma once

#include "stg/translation.h"

// Lists the text of the executable that the player sees, which
// stg/translation replaces with the translations of patches.

// STRING(id, address, text): address is the string's address in the retail
// 1.00d executable, or 0 where it is not known yet; text is the UTF-8
// default. A replacement of a format string keeps its conversions.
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
    STRING(                                                                    \
        SPELL_STAGE_HEADER, 0x4b92c0,                                          \
        "ステージ    取得/挑戦可能/総数（()内は全キャラ合計）")                \
    STRING(SPELL_RATE_HEADER, 0x4b92a4, "取得率　（キャラ別／総合）")          \
    STRING(SPELL_STAGE, 0x4b95fc, "%s%s")                                      \
    STRING(SPELL_STAGE_COUNTS, 0x4b95e0, "%3d(%3d)/%3d/%3d")                   \
    STRING(SPELL_STAGE_TOTAL, 0x4b95d8, "%sTotal")                             \
    STRING(SPELL_CARD_HEADER, 0x4b92fc, "取得数/挑戦数（()内は本編での集計）") \
    STRING(SPELL_CARD, 0x4b962c, "%sNo.%.3d")                                  \
    STRING(SPELL_CARD_COUNTS, 0x4b9614, "%3d/%3d(%3d/%3d)")                    \
    STRING(SPELL_CARD_UNKNOWN, 0x4b9332, "？？？？？？？？")                   \
    STRING(SPELL_CARD_WELCOME, 0x4b9320, "挑戦者歓迎中！")                     \
    STRING(SPELL_DETAIL_NAME, 0x4b9448, "Ｎｏ．%s　　%s")                      \
    STRING(SPELL_DETAIL_USER, 0x4b942c, "使用者  %s　　%s %s")                 \
    STRING(SPELL_DETAIL_LAST, 0x4b9440, "Last")                                \
    STRING(                                                                    \
        SPELL_DETAIL_COUNTS_HEADER, 0x4b9404,                                  \
        "取得数/挑戦数[最高点]　%s　全主人公合計")                             \
    STRING(                                                                    \
        SPELL_DETAIL_NO_COUNTS, 0x4b93c4,                                      \
        "　　---/---(---/---)[--------]　　---/---(---/---)[--------]")        \
    STRING(                                                                    \
        SPELL_DETAIL_COUNTS, 0x4b938c,                                         \
        "　　%3d/%3d(%3d/%3d)[%.8d]　　%3d/%3d(%3d/%3d)[%.8d]")                \
    STRING(                                                                    \
        SPELL_DETAIL_PRACTICE_COUNTS, 0x4b9354,                                \
        "　　%3d/%3d(---/---)[%.8d]　　%3d/%3d(---/---)[%.8d]")                \
    STRING(SPELL_DETAIL_NOTE_HEADER, 0x4b9344, "カードの補足")                 \
    STRING(SPELL_DETAIL_NO_NOTE, 0x4b9330, "？？？？？？？？？")               \
    STRING(SPELL_BLANK, 0x4b4cbc, " ")                                         \
    STRING(SPELL_RESURRECTION, 0x4b495c, "「リザレクション」")                 \
    STRING(BOMB_REIMU, 0x4b43a0, "霊符「夢想妙珠」")                           \
    STRING(BOMB_REIMU_LAST_WORD, 0x4b43bc, "神霊「夢想封印　瞬」")             \
    STRING(BOMB_DISSOLVE, 0x4b43d4, "「ディゾルブスペル」")                    \
    STRING(BOMB_ALICE, 0x4b43f0, "魔符「アーティフルサクリファイス」")         \
    STRING(BOMB_ALICE_LAST_WORD, 0x4b4414, "魔操「リターンイナニメトネス」")   \
    STRING(BOMB_MARISA, 0x4b4444, "恋符「マスタースパーク」")                  \
    STRING(BOMB_MARISA_LAST_WORD, 0x4b446c, "魔砲「ファイナルスパーク」")      \
    STRING(BOMB_REMILIA, 0x4b4488, "紅符「不夜城レッド」")                     \
    STRING(BOMB_REMILIA_LAST_WORD, 0x4b44a0, "紅魔「スカーレットデビル」")     \
    STRING(BOMB_SAKUYA, 0x4b44c4, "幻符「殺人ドール」")                        \
    STRING(BOMB_SAKUYA_LAST_WORD, 0x4b44d8, "幻葬「夜霧の幻影殺人鬼」")        \
    STRING(BOMB_YUKARI, 0x4b44f4, "境符「四重結界」")                          \
    STRING(BOMB_YUKARI_LAST_WORD, 0x4b4508, "境界「永夜四重結界」")            \
    STRING(BOMB_YOUMU, 0x4b453c, "人符「現世斬」")                             \
    STRING(BOMB_YOUMU_LAST_WORD, 0x4b4558, "人鬼「未来永劫斬」")               \
    STRING(BOMB_YUYUKO, 0x4b4574, "死符「ギャストリドリーム」")                \
    STRING(BOMB_YUYUKO_LAST_WORD, 0x4b4590, "死蝶「華胥の永眠」")              \
    STRING(SPELL_DIFFICULTY_EASY, 0x4b86dc, "初月（イージー）")                \
    STRING(SPELL_DIFFICULTY_NORMAL, 0x4b86c8, "三日月（ノーマル）")            \
    STRING(SPELL_DIFFICULTY_HARD, 0x4b86b4, "上つ弓張（ハード）")              \
    STRING(SPELL_DIFFICULTY_LUNATIC, 0x4b869c, "待宵（ルナティック）")         \
    STRING(SPELL_DIFFICULTY_EXTRA, 0x4b8688, "望月（エキストラ）")             \
    STRING(SPELL_DIFFICULTY_LAST_WORD, 0x4b8670, "極意（ラストワード）")       \
    STRING(SHOT_NAME_BARRIER_TEAM, 0x4b732c, "霊夢＆紫　　　　")               \
    STRING(SHOT_NAME_MAGIC_TEAM, 0x4b7318, "魔理沙＆アリス　")                 \
    STRING(SHOT_NAME_SCARLET_TEAM, 0x4b7304, "咲夜＆レミリア　")               \
    STRING(SHOT_NAME_GHOST_TEAM, 0x4b72f0, "妖夢＆幽々子　　")                 \
    STRING(SHOT_NAME_REIMU, 0x4b72dc, "博麗　霊夢　　　")                      \
    STRING(SHOT_NAME_YUKARI, 0x4b72c8, "八雲　紫　　　　")                     \
    STRING(SHOT_NAME_MARISA, 0x4b72b4, "霧雨　魔理沙　　")                     \
    STRING(SHOT_NAME_ALICE, 0x4b72a0, "アリス・Ｍ　　　")                      \
    STRING(SHOT_NAME_SAKUYA, 0x4b728c, "十六夜　咲夜　　")                     \
    STRING(SHOT_NAME_REMILIA, 0x4b7278, "レミリア・Ｓ　　")                    \
    STRING(SHOT_NAME_YOUMU, 0x4b7264, "魂魄　妖夢　　　")                      \
    STRING(SHOT_NAME_YUYUKO, 0x4b7250, "西行寺　幽々子　")                     \
    STRING(SHOT_NAME_ALL_SHOTS, 0x4b723c, "全主人公合計　　")                  \
    STRING(SHOT_TYPE_BARRIER_TEAM, 0x4b7bc0, "Rm & Yk")                        \
    STRING(SHOT_TYPE_MAGIC_TEAM, 0x4b7bb8, "Ms & Al")                          \
    STRING(SHOT_TYPE_SCARLET_TEAM, 0x4b7bb0, "Sk & Rr")                        \
    STRING(SHOT_TYPE_GHOST_TEAM, 0x4b7ba8, "Ym & Yy")                          \
    STRING(SHOT_TYPE_REIMU, 0x4b7ba0, "Reimu  ")                               \
    STRING(SHOT_TYPE_YUKARI, 0x4b7b98, "Yukari ")                              \
    STRING(SHOT_TYPE_MARISA, 0x4b7b90, "Marisa ")                              \
    STRING(SHOT_TYPE_ALICE, 0x4b7b88, "Alice  ")                               \
    STRING(SHOT_TYPE_SAKUYA, 0x4b7b80, "Sakuya ")                              \
    STRING(SHOT_TYPE_REMILIA, 0x4b7b78, "Remilia")                             \
    STRING(SHOT_TYPE_YOUMU, 0x4b7b70, "Youmu  ")                               \
    STRING(SHOT_TYPE_YUYUKO, 0x4b7b68, "Yuyuko ")                              \
    STRING(                                                                    \
        RESULT_HEADER, 0x4b7cd4, "No  Name       Score(Stage)   Date   Slow")  \
    STRING(RESULT_RANK, 0x4b692c, "%2d")                                       \
    STRING(RESULT_ENTRY, 0x4b7cb8, "%8s %9d%1d(%d)")                           \
    STRING(RESULT_ENTRY_CLEAR, 0x4b7ca8, "%8s %9d%1d(C)")                      \
    STRING(RESULT_DATE, 0x4b7c98, " %5s   %3.2f")                              \
    STRING(RESULT_SPELL_HEADER, 0x4b795c, "%3d/%3d（キャラ切り替え↓↑）")       \
    STRING(RESULT_UNKNOWN_SPELL_CARD, 0x4b77d8, "？？？？？")                  \
    STRING(RESULT_SPELL_NUMBER, 0x4b7c78, "No.%.2d")                           \
    STRING(RESULT_SPELL_COUNTS, 0x4b7c58, "%3d/%3d(%s)")                       \
    STRING(RESULT_SPELL_NO_COUNTS, 0x4b7c64, "---/---(-)")                     \
    STRING(RESULT_MAX_BONUS, 0x4b7c44, "MaxBonus %8d")                         \
    STRING(RESULT_DIFFICULTY_EASY, 0x4b7ae8, "      Easy")                     \
    STRING(RESULT_DIFFICULTY_NORMAL, 0x4b7adc, "    Normal")                   \
    STRING(RESULT_DIFFICULTY_HARD, 0x4b7ad0, "      Hard")                     \
    STRING(RESULT_DIFFICULTY_LUNATIC, 0x4b7ac4, "   Lunatic")                  \
    STRING(RESULT_DIFFICULTY_EXTRA, 0x4b7ab8, "     Extra")                    \
    STRING(REPLAY_SAVE_HEADER, 0x4b7c1c, "No.   Name     Date   Player Score") \
    STRING(REPLAY_SAVE_SLOT, 0x4b7c00, "No.%.2d %8s %5s  %7s %9d0")            \
    STRING(                                                                    \
        REPLAY_SAVE_EMPTY, 0x4b7bc8,                                           \
        "No.%.2d -------- --/--  -------          0")                          \
    STRING(REPLAY_SAVE_CURSOR, 0x4b7bf4, "      %8s")                          \
    STRING(STATS_RUN_TIME, 0x4b7a9c, "総起動時間   %.2d:%.2d:%.2d")            \
    STRING(STATS_PLAY_TIME, 0x4b7a80, "総プレイ時間 %.2d:%.2d:%.2d")           \
    STRING(                                                                    \
        STATS_PLAYS_HEADER, 0x4b7a44,                                          \
        "プレイ回数　　　 　Easy 　Norm 　Hard 　Luna  Extra  Total")          \
    STRING(STATS_PLAYS, 0x4b7a28, "%s %6d %6d %6d %6d %6d %6d")                \
    STRING(STATS_CLEARS, 0x4b79fc, "クリア回数  　　 %6d %6d %6d %6d %6d %6d") \
    STRING(                                                                    \
        STATS_CONTINUES, 0x4b79d0, "コンティニュー   %6d %6d %6d %6d %6d %6d") \
    STRING(                                                                    \
        STATS_PRACTICES, 0x4b79a4, "プラクティス　   %6d %6d %6d %6d %6d %6d") \
    STRING(                                                                    \
        LAST_WORD_EXTRA_CAPTURES, 0x4b8c04,                                    \
        "挑戦可能条件：望月（エキストラ）をスペルカード７枚以上取得して")      \
    STRING(                                                                    \
        LAST_WORD_FINAL_B_2, 0x4b8bac,                                         \
        "挑戦可能条件：通常モードFinalBを２キャラ以上クリアする。")            \
    STRING(                                                                    \
        LAST_WORD_FINAL_B_3, 0x4b8b54,                                         \
        "挑戦可能条件：通常モードFinalBを３キャラ以上クリアする。")            \
    STRING(                                                                    \
        LAST_WORD_PRACTICE_50, 0x4b8b10,                                       \
        "挑戦可能条件：スペルカードモードでスペルカードを50枚以上取得する。")  \
    STRING(                                                                    \
        LAST_WORD_FINAL_B_4, 0x4b8ab0,                                         \
        "挑戦可能条件：通常モードFinalBを４キャラ以上クリアする。")            \
    STRING(                                                                    \
        LAST_WORD_CAPTURE_ONE, 0x4b8a8c, "挑戦可能条件：No.%.3dを取得する。")  \
    STRING(                                                                    \
        LAST_WORD_FINALS_15, 0x4b8a48,                                         \
        "挑戦可能条件：スペルカードモードでラストスペルを15枚以上取得する。")  \
    STRING(                                                                    \
        LAST_WORD_CAPTURE_TWO, 0x4b8a24, "挑戦可能条件：No.%.3d,%.3dを取得し") \
    STRING(                                                                    \
        LAST_WORD_MEET_THREE, 0x4b89c8,                                        \
        "挑戦可能条件：No.%.3d,%.3d,%.3dを一度でも見る。")                     \
    STRING(                                                                    \
        LAST_WORD_MEET_FOUR, 0x4b896c,                                         \
        "挑戦可能条件：No.%.3d,%.3d,%.3d,%.3dを一度でも見る。")                \
    STRING(                                                                    \
        LAST_WORD_MARISA_NORMAL, 0x4b8934,                                     \
        "挑戦可能条件：魔理沙（単独使用）で三日月（ノーマル）の")              \
    STRING(                                                                    \
        LAST_WORD_REIMU_HARD, 0x4b88c8,                                        \
        "挑戦可能条件：霊夢（単独使用）で上つ弓張（ハード）以上をクリア。")    \
    STRING(                                                                    \
        LAST_WORD_PRACTICE_120, 0x4b8860,                                      \
        "挑戦可能条件：スペルカードモードでスペルカードを120枚以上取得する")   \
    STRING(                                                                    \
        LAST_WORD_FINAL_B_6, 0x4b8820,                                         \
        "挑戦可能条件：通常モードFinalBを６キャラ以上クリアする。")            \
    STRING(                                                                    \
        LAST_WORD_EXTRA_3, 0x4b87d4,                                           \
        "挑戦可能条件：望月（エキストラ）を３キャラ以上クリアする。")          \
    STRING(                                                                    \
        LAST_WORD_FINALS_30, 0x4b8790,                                         \
        "挑戦可能条件：スペルカードモードでラストスペルを30枚以上取得する。")  \
    STRING(                                                                    \
        LAST_WORD_LUNATIC, 0x4b875c,                                           \
        "挑戦可能条件：待宵（ルナティック）をクリアする。")                    \
    STRING(                                                                    \
        LAST_WORD_ALL_LAST_WORDS, 0x4b86f0,                                    \
        "挑戦可能条件：これ以外のラストワードを全て一度見る。")                \
    STRING(LAST_WORD_AND_CLEAR, 0x4b8be8, "　　　　　　　クリアする。")        \
    STRING(LAST_WORD_ANY_DIFFICULTY, 0x4b8b90, "　　　　　　　難易度不問。")   \
    STRING(LAST_WORD_ALL_SHOTS, 0x4b8aec, "　　　　　　　全キャラ合計。")      \
    STRING(                                                                    \
        LAST_WORD_AND_MEET, 0x4b89f8,                                          \
        "　　　　　　　かつ、No.%.3dを一度でも見る。")                         \
    STRING(LAST_WORD_NO_CAPTURE, 0x4b89a4, "　　　　　　　取得の必要はない。") \
    STRING(                                                                    \
        LAST_WORD_ALL_CARDS, 0x4b890c,                                         \
        "　　　　　　　スペルカードを全て取得。")                              \
    STRING(                                                                    \
        LAST_WORD_FINAL_B_ONLY, 0x4b88a4,                                      \
        "　　　　　　　最終面はFinalBのみ。")                                  \
    STRING(LAST_WORD_INDENT, 0x4b8810, "　　　　　　　")                       \
    STRING(                                                                    \
        LAST_WORD_CONTINUES_OK, 0x4b8728,                                      \
        "　　　　　　　コンティニュー可、使用キャラ不問。")                    \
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
    STRING(HELP_KEY_QUIT, 0x4b911c, "おおよそ終了します")                      \
    STRING(STAGE_CLEAR_TITLE, 0x4b4f1c, "Stage Clear")                         \
    STRING(STAGE_CLEAR_ALL_CLEAR, 0x4b4f10, "All Clear!")                      \
    STRING(STAGE_CLEAR_BONUS, 0x4b4f00, "Clear = %8d0")                        \
    STRING(STAGE_CLEAR_POINT, 0x4b4ef0, "Point = %8d0")                        \
    STRING(STAGE_CLEAR_GRAZE, 0x4b4ee0, "Graze = %8d0")                        \
    STRING(STAGE_CLEAR_TIME_ORBS, 0x4b4ed0, "Time  = %8d0")                    \
    STRING(STAGE_CLEAR_PLAYER, 0x4b4e90, "Player =%8d0")                       \
    STRING(STAGE_CLEAR_BOMB, 0x4b4e80, "Bomb   = %7d0")                        \
    STRING(STAGE_CLEAR_LAST_TIME, 0x4b4e68, "Last Time = %2d:%.2d")            \
    STRING(STAGE_CLEAR_NIGHT_BONUS, 0x4b4e5c, "Night Bonus")                   \
    STRING(STAGE_CLEAR_EASY, 0x4b4e38, "Easy Rank    *0.5")                    \
    STRING(STAGE_CLEAR_NORMAL, 0x4b4e24, "Normal Rank  *1.0")                  \
    STRING(STAGE_CLEAR_HARD, 0x4b4e10, "Hard Rank    *1.2")                    \
    STRING(STAGE_CLEAR_LUNATIC, 0x4b4dfc, "Lunatic Rank *1.5")                 \
    STRING(STAGE_CLEAR_EXTRA, 0x4b4de8, "Extra Rank   *2.0")                   \
    STRING(STAGE_CLEAR_PHANTASM, 0x4b4dd4, "Phantasm Rank*2.0")                \
    STRING(STAGE_CLEAR_PENALTY_3, 0x4b4dc0, "Player Penalty*0.5")              \
    STRING(STAGE_CLEAR_PENALTY_4, 0x4b4dac, "Player Penalty*0.2")              \
    STRING(STAGE_CLEAR_PENALTY_5, 0x4b4d98, "Player Penalty*0.1")              \
    STRING(STAGE_CLEAR_PENALTY_6, 0x4b4d84, "Player Penalty*0.05")             \
    STRING(STAGE_CLEAR_TOTAL, 0x4b4d74, "Total = %8d0")                        \
    STRING(STAGE_CLEAR_TIME, 0x4b4d68, "%s%2d:%.2d")                           \
    STRING(STAGE_CLEAR_AM, 0x4b4d58, "AM")                                     \
    STRING(STAGE_CLEAR_PM, 0x4b4d54, "PM")                                     \
    STRING(BONUS_POPUP, 0x4b4fc8, " BONUS %8d")                                \
    STRING(NOTICE_FULL_POWER, 0x4b4fb4, "Full Power Mode!")                    \
    STRING(NOTICE_BORDER_START, 0x4b4f98, "Supernatural Border!!")             \
    STRING(NOTICE_CHERRY_MAX, 0x4b4f84, "CherryPoint Max!")                    \
    STRING(NOTICE_BORDER_BONUS, 0x4b4f70, "Border Bonus %7d")                  \
    STRING(NOTICE_SPELL_FAILED, 0x4b4f5c, "Spell Bonus Failed")                \
    STRING(NOTICE_LAST_SPELL_FAILED, 0x4b4f48, "Last Spell Failed")            \
    STRING(SPELL_BONUS_NOTICE, 0x4b4f30, "Spell Card Bonus!")

#define M_STRING_ID(id_, address_, text_) STRING_##id_,

typedef enum {
    STRINGS(M_STRING_ID) STRING_COUNT,
} STRING;

#undef M_STRING_ID

extern const char *g_Strings[STRING_COUNT];

// Describes th08 to Translation_Init.
extern const TRANSLATION_GAME g_TranslationGame;

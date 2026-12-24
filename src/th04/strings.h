#pragma once

#include "core/text/translation.h"

// The text of the game that the player sees, by id. A mod replaces some of
// it with the [strings] section of its translation.txt, whose keys are the
// ids below (core/text/translation.h).

// STRING(id, text): text is the UTF-8 default. A replacement of a format
// string keeps its conversions.
#define STRINGS(STRING)                                                        \
    STRING(MAIN_MENU_HELP_START, "ゲームを開始します")                         \
    STRING(MAIN_MENU_HELP_EXTRA_START, "エキストラステージを開始します")       \
    STRING(MAIN_MENU_HELP_HIGH_SCORES, "現在のハイスコアを表示します")         \
    STRING(MAIN_MENU_HELP_MUSIC_ROOM, "音楽室に入ります")                      \
    STRING(MAIN_MENU_HELP_OPTION, "各種設定を変更出来ます")                    \
    STRING(MAIN_MENU_HELP_QUIT, "ＤＯＳに戻ります")                            \
    STRING(                                                                    \
        MAIN_MENU_HELP_RANK_EASY,                                              \
        "難易度をやさしくします　（初心者向け、５面エンド）")                  \
    STRING(                                                                    \
        MAIN_MENU_HELP_RANK_NORMAL,                                            \
        "難易度を標準にします　　　（一般向け、全６面）　　")                  \
    STRING(                                                                    \
        MAIN_MENU_HELP_RANK_HARD,                                              \
        "難易度を難しくします　　　（アーケーダー向け）　　")                  \
    STRING(                                                                    \
        MAIN_MENU_HELP_RANK_LUNATIC,                                           \
        "難易度を非常に難しくします　（シューター向け）　　")                  \
    STRING(                                                                    \
        MAIN_MENU_HELP_LIVES,                                                  \
        "ゲームスタート時の人数を変更出来ます（除くエキストラ）")              \
    STRING(                                                                    \
        MAIN_MENU_HELP_BOMBS,                                                  \
        "ボムの使用回数を変更出来ます（除くエキストラ）")                      \
    STRING(MAIN_MENU_HELP_MUSIC_OFF, "ＢＧＭは流れません")                     \
    STRING(MAIN_MENU_HELP_MUSIC_26K, "ＢＧＭに２６Ｋ音源互換を使用します")     \
    STRING(MAIN_MENU_HELP_MUSIC_86, "ＢＧＭに８６音源互換を使用します")        \
    STRING(MAIN_MENU_HELP_EFFECTS_OFF, "効果音は流れません")                   \
    STRING(MAIN_MENU_HELP_EFFECTS_FM, "効果音にＦＭ音源を使用します")          \
    STRING(MAIN_MENU_HELP_EFFECTS_BEEP, "効果音にＢｅｅｐ音源を使用します")    \
    STRING(                                                                    \
        MAIN_MENU_HELP_SLOW_ON,                                                \
        "敵弾の多い場所で、わざと処理落ち（スロー）させます（初心者用）")      \
    STRING(                                                                    \
        MAIN_MENU_HELP_SLOW_OFF,                                               \
        "処理落ちをマシンのスピードに任せます（標準）")                        \
    STRING(MAIN_MENU_HELP_RESET, "このオプションを全て標準に戻します")         \
    STRING(MAIN_MENU_HELP_OPTION_QUIT, "オプションを終了します")               \
    STRING(MAIN_MENU_HELP_START_EASY, "ゲームを開始します（イージー）")        \
    STRING(MAIN_MENU_HELP_START_NORMAL, "ゲームを開始します（ノーマル）")      \
    STRING(MAIN_MENU_HELP_START_HARD, "ゲームを開始します（ハード）")          \
    STRING(MAIN_MENU_HELP_START_LUNATIC, "ゲームを開始します（ルナティック）") \
    STRING(SETUP_MUSIC_CAPTION, "　　　　　使用する音源を選択して下さいね☆")   \
    STRING(SETUP_EFFECTS_CAPTION, "　　　　効果音に使用する音源を選択してね☆") \
    STRING(SETUP_MUSIC_OFF, "　　音楽無し　　")                                \
    STRING(SETUP_MUSIC_26K, "　標準ＦＭ音源　")                                \
    STRING(SETUP_MUSIC_86, "ステレオＦＭ音源")                                 \
    STRING(SETUP_EFFECTS_OFF, "　 効果音無し 　")                              \
    STRING(SETUP_EFFECTS_FM, "　　ＦＭ音源　　")                               \
    STRING(SETUP_EFFECTS_BEEP, "　Ｂｅｅｐ音源　")                             \
    STRING(                                                                    \
        SETUP_MUSIC_HELP_1, "ステレオＦＭ音源：PC-9801-86(互換)ボード　　　")  \
    STRING(                                                                    \
        SETUP_MUSIC_HELP_2, "　　　　　　　　　CanBe内蔵音源など、         ")  \
    STRING(                                                                    \
        SETUP_MUSIC_HELP_3, "　　　　　　　ＦＭ６音＋ＳＳＧ３音＋リズム音源")  \
    STRING(                                                                    \
        SETUP_MUSIC_HELP_4, "　標準ＦＭ音源：  PC-9801-26K(互換)ボード     ")  \
    STRING(                                                                    \
        SETUP_MUSIC_HELP_5, "                  PC-9801DA等に内蔵の音源など ")  \
    STRING(                                                                    \
        SETUP_MUSIC_HELP_6, "　　　　　　　　　ＦＭ３音＋ＳＳＧ３音        ")  \
    STRING(                                                                    \
        SETUP_MUSIC_HELP_7, "　　音楽無し：　　ＦＭ音源が無い場合          ")  \
    STRING(                                                                    \
        SETUP_MUSIC_HELP_8, "                                              ")  \
    STRING(                                                                    \
        SETUP_MUSIC_HELP_9, "なお、これらの設定はＯｐｔｉｏｎで変更可能です")  \
    STRING(                                                                    \
        SETUP_EFFECTS_HELP_1,                                                  \
        "　ＦＭ音源　：効果音にＦＭ音源を使用します　　")                      \
    STRING(                                                                    \
        SETUP_EFFECTS_HELP_2,                                                  \
        "　　　　　　　ＢＧＭがステレオＦＭ音源時推奨　")                      \
    STRING(                                                                    \
        SETUP_EFFECTS_HELP_3,                                                  \
        "　 　 　　（標準ＦＭ音源では、3chを使用します ")                      \
    STRING(                                                                    \
        SETUP_EFFECTS_HELP_4,                                                  \
        "　 　　　　 ので、ＢＧＭが正常にきけないかも）")                      \
    STRING(                                                                    \
        SETUP_EFFECTS_HELP_5,                                                  \
        "Ｂｅｅｐ音源：効果音にＢｅｅｐ音源を使用します")                      \
    STRING(                                                                    \
        SETUP_EFFECTS_HELP_6,                                                  \
        "              ＦＭ音源が無い場合使用します　　")                      \
    STRING(                                                                    \
        SETUP_EFFECTS_HELP_7,                                                  \
        " 効果音無し ：何らかの事情で効果音を鳴らしたく")                      \
    STRING(                                                                    \
        SETUP_EFFECTS_HELP_8,                                                  \
        "　　　　　　　無い場合                        ")                      \
    STRING(                                                                    \
        SETUP_EFFECTS_HELP_9,                                                  \
        "なお、これらの設定はＯｐｔｉｏｎで変更可能です")                      \
    STRING(SELECT_REIMU_TITLE, "　博麗靈夢（巫女さん） ")                      \
    STRING(SELECT_REIMU_TYPE, "     広範囲攻撃型　    ")                       \
    STRING(SELECT_MARISA_TITLE, " 霧雨魔理沙（魔法使い）")                     \
    STRING(SELECT_MARISA_TYPE, "     攻撃力重視型      ")                      \
    STRING(SELECT_REIMU_SHOT_A, "　  サーチショット　  ")                      \
    STRING(SELECT_REIMU_SHOT_B, "    ワイドショット    ")                      \
    STRING(SELECT_MARISA_SHOT_A, "イリュージョンレーザー")                     \
    STRING(SELECT_MARISA_SHOT_B, "   ラピッドショット   ")                     \
    STRING(SELECT_PROMPT, "サブウェポンの選択")                                \
    STRING(SELECT_CLEARED, "☆")                                                \
    STRING(MUSIC_ROOM_TRACK_1, "No.1   幻想郷  ～ Lotus Land Story")           \
    STRING(MUSIC_ROOM_TRACK_2, "No.2         Witching Dream       ")           \
    STRING(MUSIC_ROOM_TRACK_3, "No.3         Selene's light       ")           \
    STRING(MUSIC_ROOM_TRACK_4, "No.4  装飾戦　～ Decoration Battle")           \
    STRING(MUSIC_ROOM_TRACK_5, "No.5        Break the Sabbath     ")           \
    STRING(MUSIC_ROOM_TRACK_6, "No.6   紅響曲  ～ Scarlet Phoneme ")           \
    STRING(MUSIC_ROOM_TRACK_7, "No.7           Bad Apple!!        ")           \
    STRING(MUSIC_ROOM_TRACK_8, "No.8    霊戦　～ Perdition crisis ")           \
    STRING(MUSIC_ROOM_TRACK_9, "No.9        アリスマエステラ      ")           \
    STRING(MUSIC_ROOM_TRACK_10, "No.10   少女綺想曲　～ Capriccio  ")          \
    STRING(MUSIC_ROOM_TRACK_11, "No.11  星の器　～ Casket of Star  ")          \
    STRING(MUSIC_ROOM_TRACK_12, "No.12          Lotus Love         ")          \
    STRING(MUSIC_ROOM_TRACK_13, "No.13 眠れる恐怖 ～Sleeping Terror")          \
    STRING(MUSIC_ROOM_TRACK_14, "No.14          Dream Land         ")          \
    STRING(MUSIC_ROOM_TRACK_15, "No.15   幽夢　～ Inanimate Dream  ")          \
    STRING(MUSIC_ROOM_TRACK_16, "No.16     禁じざるをえない遊戯    ")          \
    STRING(MUSIC_ROOM_TRACK_17, "No.17 メイド幻想　～ Icemilk Magic")          \
    STRING(MUSIC_ROOM_TRACK_18, "No.18  かわいい悪魔　～ Innocence ")          \
    STRING(MUSIC_ROOM_TRACK_19, "No.19             Days            ")          \
    STRING(MUSIC_ROOM_TRACK_20, "No.20           Peaceful          ")          \
    STRING(MUSIC_ROOM_TRACK_21, "No.21        Arcadian Dream       ")          \
    STRING(MUSIC_ROOM_TRACK_22, "No.22          幻想の住人         ")          \
    STRING(MUSIC_ROOM_QUIT, "            　　Ｑｕｉｔ          ")              \
    STRING(STAGE_TITLE_1_REIMU, "幻野　～ Phantom Land ")                      \
    STRING(STAGE_TITLE_1_MARISA, "幻夜　～ Phantom Night")                     \
    STRING(STAGE_TITLE_2, "枯渇　～ Lake of Blood")                            \
    STRING(STAGE_TITLE_3, "冥幽　～ Darkness ")                                \
    STRING(STAGE_TITLE_4, "夢幻　～ Dream of Frail Girl")                      \
    STRING(STAGE_TITLE_5, "幻想　～ Phantasmagoria ")                          \
    STRING(STAGE_TITLE_6, "追撃　～ Raspberry Trap ")                          \
    STRING(STAGE_TITLE_EXTRA, "すばらしい君に静かな暝りを　～ Puckish Angel")  \
    STRING(STAGE_MUSIC_1, "Witching Dream")                                    \
    STRING(STAGE_MUSIC_2, "Selene's light")                                    \
    STRING(STAGE_MUSIC_3, "装飾戦　～ Decoration Battle")                      \
    STRING(STAGE_MUSIC_4, "Break the Sabbath")                                 \
    STRING(STAGE_MUSIC_5, "紅響曲　～ Scarlet Phoneme")                        \
    STRING(STAGE_MUSIC_6, "BAD Apple!!")                                       \
    STRING(STAGE_MUSIC_7, "霊戦　～ Perdition crisis ")                        \
    STRING(STAGE_MUSIC_8, "アリスマエステラ")                                  \
    STRING(STAGE_MUSIC_9, "星の器　～ Casket of Star ")                        \
    STRING(STAGE_MUSIC_10, "Lotus Love")                                       \
    STRING(STAGE_MUSIC_11, "眠れる恐怖　～ Sleeping Terror")                   \
    STRING(STAGE_MUSIC_12, "Dream Land")                                       \
    STRING(STAGE_MUSIC_13, "幽夢　～ Inanimate Dream ")                        \
    STRING(STAGE_MUSIC_14, "禁じざるをえない遊戯 ")                            \
    STRING(STAGE_MUSIC_15, "メイド幻想　～ Icemilk Magic ")                    \
    STRING(STAGE_MUSIC_16, "かわいい悪魔　～ Innocence")                       \
    STRING(STAGE_MUSIC_17, "少女綺想曲　～ Capriccio ")                        \
    STRING(BONUS_STAGE, "ＳＴＡＧＥ　Ｂｏｎｕｓ")                              \
    STRING(BONUS_POWER, "ＰＯＷＥＲ　×　　５０")                               \
    STRING(BONUS_DREAM, "ＤＲＥＡＭ　Ｂｏｎｕｓ")                              \
    STRING(BONUS_GRAZE, "カスリ弾数　×　　５０")                               \
    STRING(BONUS_POINT, "ＰＯＩＮＴ　Ｂｏｎｕｓ　　　　　　×")                 \
    STRING(BONUS_TOTAL, "　　　ＴＯＴＡＬ")                                    \
    STRING(BONUS_BOMB_EXTEND, "　　　　　Ｂｏｍｂ　Ｅｘｔｅｎｄ！！")          \
    STRING(BONUS_ALL_CLEAR, "ＡＬＬ　Ｃｌｅａｒ　　")                          \
    STRING(BONUS_LIVES, "残り人数　×１００００")                               \
    STRING(BONUS_LIVES_EXTRA, "残り人数　×３００００")                         \
    STRING(BONUS_BOSS_FAILED, "悪霊ボス退治失敗！！　　　　　　　×　０．０")   \
    STRING(BONUS_PLAYERS_6, "プレイヤー数ペナルティ（初期６人）×　０．３")     \
    STRING(BONUS_PLAYERS_5, "プレイヤー数ペナルティ（初期５人）×　０．５")     \
    STRING(BONUS_PLAYERS_4, "プレイヤー数ペナルティ（初期４人）×　０．７")     \
    STRING(BONUS_CONTINUES_1, "コンティニューペナルティ（１回）　×　０．８")   \
    STRING(BONUS_CONTINUES_2, "コンティニューペナルティ（２回）　×　０．６")   \
    STRING(BONUS_CONTINUES_3, "コンティニューペナルティ（３回）　×　０．４")   \
    STRING(                                                                    \
        BONUS_DIFFICULTY_EASY, "難易度ボーナス（Ｅａｓｙ）　　　　×　０．５")  \
    STRING(                                                                    \
        BONUS_DIFFICULTY_NORMAL,                                               \
        "難易度ボーナス（Ｎｏｒｍａｌ）　　×　１．０")                         \
    STRING(                                                                    \
        BONUS_DIFFICULTY_HARD, "難易度ボーナス（Ｈａｒｄ）　　　　×　１．２")  \
    STRING(                                                                    \
        BONUS_DIFFICULTY_LUNATIC,                                              \
        "難易度ボーナス（Ｌｕｎａｔｉｃ）　×　１．４")                         \
    STRING(VERDICT_TITLE, "　　　　　　　 腕前判定")                           \
    STRING(VERDICT_RANK, "難易度")                                             \
    STRING(VERDICT_SCORE, "最終得点")                                          \
    STRING(VERDICT_MISSES, "ミス回数")                                         \
    STRING(VERDICT_BOMBS, "ボム使用回数")                                      \
    STRING(VERDICT_COMPLETION, "ゲーム達成率")                                 \
    STRING(VERDICT_ENEMIES, "悪霊退治率")                                      \
    STRING(VERDICT_ITEMS, "アイテム回収率")                                    \
    STRING(VERDICT_POINTS, "得点アイテム最高点率")                             \
    STRING(VERDICT_GUTS, "気合い")                                             \
    STRING(VERDICT_SLOW, "処理落ち率")                                         \
    STRING(VERDICT_SKILL, "あなたの腕前")                                      \
    STRING(VERDICT_TIMES, "回")                                                \
    STRING(VERDICT_POINT, "点")                                                \
    STRING(VERDICT_DOT, "．")                                                  \
    STRING(VERDICT_PERCENT, "％")                                              \
    STRING(VERDICT_UNKNOWN_SCORE, "？？？？？？点")                            \
    STRING(VERDICT_UNKNOWN_SKILL, "処理落ちによる判定不可")                    \
    STRING(                                                                    \
        NAME_ENTRY_SLOW_NOTICE,                                                \
        "スローモードでのプレイでは、スコアは記録されません")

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

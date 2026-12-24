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
        "難易度をやさしくします　     （初心者向け）　 ")                      \
    STRING(                                                                    \
        MAIN_MENU_HELP_RANK_NORMAL,                                            \
        "難易度を標準にします　　　    （一般向け）　　")                      \
    STRING(                                                                    \
        MAIN_MENU_HELP_RANK_HARD,                                              \
        "難易度を難しくします　　　（アーケーダー向け）")                      \
    STRING(                                                                    \
        MAIN_MENU_HELP_RANK_LUNATIC,                                           \
        "難易度を非常に難しくします　（シューター向け）")                      \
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
    STRING(MUSIC_ROOM_GAME_1, "   第１弾　東方靈異伝  Arrange ver  ")          \
    STRING(MUSIC_ROOM_GAME_2, "   第２弾　東方封魔録  Special MIX  ")          \
    STRING(MUSIC_ROOM_GAME_3, "   第３弾　東方夢時空  Special MIX  ")          \
    STRING(MUSIC_ROOM_GAME_4, "   第４弾　東方幻想郷  Special MIX  ")          \
    STRING(MUSIC_ROOM_GAME_5, "   第５弾　東方怪綺談 MysticSquare  ")          \
    STRING(MUSIC_ROOM_TRACK_1_1, "No.1           A Sacred Lot         ")       \
    STRING(MUSIC_ROOM_TRACK_1_2, "No.2            永遠の巫女          ")       \
    STRING(MUSIC_ROOM_TRACK_1_3, "No.3    The Positive and Negative   ")       \
    STRING(MUSIC_ROOM_TRACK_1_4, "No.4   Highly Responsive to Prayers ")       \
    STRING(MUSIC_ROOM_TRACK_1_5, "No.5            東方怪奇談          ")       \
    STRING(MUSIC_ROOM_TRACK_1_6, "No.6             天使伝説           ")       \
    STRING(MUSIC_ROOM_TRACK_1_7, "No.7        Oriental Magician       ")       \
    STRING(MUSIC_ROOM_TRACK_1_8, "No.8           破邪の小太刀         ")       \
    STRING(MUSIC_ROOM_TRACK_1_9, "No.9               魔鏡             ")       \
    STRING(MUSIC_ROOM_TRACK_1_10, "No.10       the Legend of KAGE      ")      \
    STRING(MUSIC_ROOM_TRACK_1_11, "No.11    いざ、倒れ逝くその時まで   ")      \
    STRING(MUSIC_ROOM_TRACK_1_12, "No.12      Civilization of Magic    ")      \
    STRING(MUSIC_ROOM_TRACK_1_13, "No.13            星幽天使           ")      \
    STRING(MUSIC_ROOM_TRACK_1_14, "No.14            アイリス           ")      \
    STRING(MUSIC_ROOM_QUIT_1, "            タイトルに戻る          ")          \
    STRING(MUSIC_ROOM_TRACK_2_1, "No.1      東方封魔録　～浄土曼荼羅  ")       \
    STRING(MUSIC_ROOM_TRACK_2_2, "No.2      　 博麗　～Eastern Wind   ")       \
    STRING(MUSIC_ROOM_TRACK_2_3, "No.3      　  She's in a temper!!   ")       \
    STRING(MUSIC_ROOM_TRACK_2_4, "No.4      　   End of Daylight　    ")       \
    STRING(MUSIC_ROOM_TRACK_2_5, "No.5      　  　 やみのちから　　   ")       \
    STRING(MUSIC_ROOM_TRACK_2_6, "No.6      　　　　　幻夢界　　　　  ")       \
    STRING(MUSIC_ROOM_TRACK_2_7, "No.7      　　　　死を賭して　　　  ")       \
    STRING(MUSIC_ROOM_TRACK_2_8, "No.8      ひもろぎ、むらさきにもえ  ")       \
    STRING(MUSIC_ROOM_TRACK_2_9, "No.9      　  　 恋色マジック 　    ")       \
    STRING(MUSIC_ROOM_TRACK_2_10, "No.10     　東方封魔録　～幽幻乱舞  ")      \
    STRING(MUSIC_ROOM_TRACK_2_11, "No.11         Complete Darkness     ")      \
    STRING(MUSIC_ROOM_TRACK_2_12, "No.12        　 エキストララブ      ")      \
    STRING(MUSIC_ROOM_TRACK_2_13, "No.13        戦車むすめのみるゆめ   ")      \
    STRING(MUSIC_ROOM_TRACK_2_14, "No.14          　　遠野の森　　　   ")      \
    STRING(MUSIC_ROOM_TRACK_2_15, "No.15         昔話わんだーらんど    ")      \
    STRING(MUSIC_ROOM_TRACK_2_16, "未使用.1         博麗神社境内       ")      \
    STRING(MUSIC_ROOM_TRACK_2_17, "未使用.2         　陽落ちて  　     ")      \
    STRING(MUSIC_ROOM_TRACK_2_18, "未使用.3         　封魔終演  　     ")      \
    STRING(MUSIC_ROOM_QUIT_2, "            タイトルに戻る          ")          \
    STRING(MUSIC_ROOM_TRACK_3_1, "No.1       　夢は時空を越えて       ")       \
    STRING(MUSIC_ROOM_TRACK_3_2, "No.2      　 　 Selection           ")       \
    STRING(MUSIC_ROOM_TRACK_3_3, "No.3            東方妖恋談          ")       \
    STRING(MUSIC_ROOM_TRACK_3_4, "No.4          Reincarnation         ")       \
    STRING(MUSIC_ROOM_TRACK_3_5, "No.5            Dim. Dream          ")       \
    STRING(MUSIC_ROOM_TRACK_3_6, "No.6     Tabula rasa　～空白少女    ")       \
    STRING(MUSIC_ROOM_TRACK_3_7, "No.7     　  Maniacal Princess      ")       \
    STRING(MUSIC_ROOM_TRACK_3_8, "No.8        夢消失  ～Lost Dream    ")       \
    STRING(MUSIC_ROOM_TRACK_3_9, "No.9       夢幻遊戯  ～Dream War    ")       \
    STRING(MUSIC_ROOM_TRACK_3_10, "No.10    魔法決戦！～Fight it out!  ")      \
    STRING(MUSIC_ROOM_TRACK_3_11, "No.11      　 Sailor of Time        ")      \
    STRING(MUSIC_ROOM_TRACK_3_12, "No.12       Strawberry Crisis!!     ")      \
    STRING(MUSIC_ROOM_TRACK_3_13, "No.13        非統一魔法世界論       ")      \
    STRING(MUSIC_ROOM_TRACK_3_14, "No.14          　魔法鐘愛           ")      \
    STRING(MUSIC_ROOM_TRACK_3_15, "No.15          　久遠の夢           ")      \
    STRING(MUSIC_ROOM_TRACK_3_16, "No.16          東方の青い空         ")      \
    STRING(MUSIC_ROOM_TRACK_3_17, "No.17           永遠の満月          ")      \
    STRING(MUSIC_ROOM_TRACK_3_18, "No.18         Maple Dream...        ")      \
    STRING(MUSIC_ROOM_TRACK_3_19, "No.19           霊人の休日          ")      \
    STRING(MUSIC_ROOM_TRACK_3_20, "No.20            勝利デモ           ")      \
    STRING(MUSIC_ROOM_TRACK_3_21, "No.21         ゲームオーバー        ")      \
    STRING(MUSIC_ROOM_TRACK_3_22, "未使用.1          時の風            ")      \
    STRING(MUSIC_ROOM_TRACK_3_23, "未使用.2     スターボウドリーム     ")      \
    STRING(MUSIC_ROOM_TRACK_3_24, "未使用.3       Phantasmagoria       ")      \
    STRING(MUSIC_ROOM_QUIT_3, "              タイトルに戻る        ")          \
    STRING(MUSIC_ROOM_TRACK_4_1, "No.1    幻想郷  ～ Lotus Land Story ")       \
    STRING(MUSIC_ROOM_TRACK_4_2, "No.2          Witching Dream        ")       \
    STRING(MUSIC_ROOM_TRACK_4_3, "No.3          Selene's light        ")       \
    STRING(MUSIC_ROOM_TRACK_4_4, "No.4   装飾戦　～ Decoration Battle ")       \
    STRING(MUSIC_ROOM_TRACK_4_5, "No.5         Break the Sabbath      ")       \
    STRING(MUSIC_ROOM_TRACK_4_6, "No.6    紅響曲  ～ Scarlet Phoneme  ")       \
    STRING(MUSIC_ROOM_TRACK_4_7, "No.7            Bad Apple!!         ")       \
    STRING(MUSIC_ROOM_TRACK_4_8, "No.8     霊戦　～ Perdition crisis  ")       \
    STRING(MUSIC_ROOM_TRACK_4_9, "No.9         アリスマエステラ       ")       \
    STRING(MUSIC_ROOM_TRACK_4_10, "No.10    少女綺想曲　～ Capriccio   ")      \
    STRING(MUSIC_ROOM_TRACK_4_11, "No.11   星の器　～ Casket of Star   ")      \
    STRING(MUSIC_ROOM_TRACK_4_12, "No.12           Lotus Love          ")      \
    STRING(MUSIC_ROOM_TRACK_4_13, "No.13  眠れる恐怖 ～Sleeping Terror ")      \
    STRING(MUSIC_ROOM_TRACK_4_14, "No.14           Dream Land          ")      \
    STRING(MUSIC_ROOM_TRACK_4_15, "No.15    幽夢　～ Inanimate Dream   ")      \
    STRING(MUSIC_ROOM_TRACK_4_16, "No.16      禁じざるをえない遊戯     ")      \
    STRING(MUSIC_ROOM_TRACK_4_17, "No.17  メイド幻想　～ Icemilk Magic ")      \
    STRING(MUSIC_ROOM_TRACK_4_18, "No.18   かわいい悪魔　～ Innocence  ")      \
    STRING(MUSIC_ROOM_TRACK_4_19, "No.19              Days             ")      \
    STRING(MUSIC_ROOM_TRACK_4_20, "No.20            Peaceful           ")      \
    STRING(MUSIC_ROOM_TRACK_4_21, "No.21         Arcadian Dream        ")      \
    STRING(MUSIC_ROOM_TRACK_4_22, "No.22           幻想の住人          ")      \
    STRING(MUSIC_ROOM_TRACK_4_23, "未使用.1        Lotus Road          ")      \
    STRING(MUSIC_ROOM_TRACK_4_24, "未使用.2       Dreamy pilot         ")      \
    STRING(MUSIC_ROOM_TRACK_4_25, "未使用.3      Incomplete Plot       ")      \
    STRING(MUSIC_ROOM_TRACK_4_26, "未使用.4        Border Land         ")      \
    STRING(MUSIC_ROOM_TRACK_4_27, "未使用.5   Magic Shop of Raspberry  ")      \
    STRING(MUSIC_ROOM_TRACK_4_28, "未使用.6       Crescent Dream       ")      \
    STRING(MUSIC_ROOM_QUIT_4, "            タイトルに戻る          ")          \
    STRING(MUSIC_ROOM_TRACK_5_1, "No.1     怪綺談　～ Mystic Square   ")       \
    STRING(MUSIC_ROOM_TRACK_5_2, "No.2           Dream Express        ")       \
    STRING(MUSIC_ROOM_TRACK_5_3, "No.3      魔法陣　～ Magic Square   ")       \
    STRING(MUSIC_ROOM_TRACK_5_4, "No.4             夢想時空           ")       \
    STRING(MUSIC_ROOM_TRACK_5_5, "No.5     霊天　～ Spiritual Heaven  ")       \
    STRING(MUSIC_ROOM_TRACK_5_6, "No.6         Romantic Children      ")       \
    STRING(MUSIC_ROOM_TRACK_5_7, "No.7       プラスチックマインド     ")       \
    STRING(MUSIC_ROOM_TRACK_5_8, "No.8          メイプルワイズ        ")       \
    STRING(MUSIC_ROOM_TRACK_5_9, "No.9  禁断の魔法  ～ Forbidden Magic")       \
    STRING(MUSIC_ROOM_TRACK_5_10, "No.10  真紅の少女　～ Crimson Dead!!")      \
    STRING(MUSIC_ROOM_TRACK_5_11, "No.11  裏切りの少女　～ Judas Kiss  ")      \
    STRING(MUSIC_ROOM_TRACK_5_12, "No.12       the Last Judgement      ")      \
    STRING(MUSIC_ROOM_TRACK_5_13, "No.13  悲しき人形　～ Doll of Misery")      \
    STRING(MUSIC_ROOM_TRACK_5_14, "No.14   世界の果て　～ World's End  ")      \
    STRING(MUSIC_ROOM_TRACK_5_15, "No.15   神話幻想　～ Infinite Being ")      \
    STRING(MUSIC_ROOM_TRACK_5_16, "No.16       不思議の国のアリス      ")      \
    STRING(MUSIC_ROOM_TRACK_5_17, "No.17     the Grimoire of Alice     ")      \
    STRING(MUSIC_ROOM_TRACK_5_18, "No.18              神社             ")      \
    STRING(MUSIC_ROOM_TRACK_5_19, "No.19            Endless            ")      \
    STRING(MUSIC_ROOM_TRACK_5_20, "No.20          久遠の楽園           ")      \
    STRING(MUSIC_ROOM_TRACK_5_21, "No.21         Mystic Dream          ")      \
    STRING(MUSIC_ROOM_TRACK_5_22, "No.22       Peaceful Romancer       ")      \
    STRING(MUSIC_ROOM_TRACK_5_23, "No.23         魂の休らむ所          ")      \
    STRING(MUSIC_ROOM_QUIT_5, "            タイトルに戻る          ")          \
    STRING(STAGE_MUSIC_MAI, "裏切りの少女　～ Judas Kiss")                     \
    STRING(STAGE_MUSIC_YUKI, "真紅の少女　～ Crimson Dead!!")                  \
    STRING(BONUS_STAGE, "ＳＴＡＧＥ　Ｂｏｎｕｓ")                              \
    STRING(BONUS_DREAM, "ＤＲＥＡＭ　Ｂｏｎｕｓ")                              \
    STRING(BONUS_GRAZE, "カスリ弾数　×　　５０")                               \
    STRING(BONUS_POINT_ITEMS, "　×　得点アイテム数　")                         \
    STRING(BONUS_NO_MISS, "　＋　ノーミスボーナス")                            \
    STRING(BONUS_NO_BOMB, "　＋　ノーボムボーナス")                            \
    STRING(BONUS_TOTAL, "　　　ＴＯＴＡＬ")                                    \
    STRING(BONUS_ALL_CLEAR, "ＡＬＬ　Ｃｌｅａｒ　　")                          \
    STRING(BONUS_LIVES, "残り人数　×１００００")                               \
    STRING(BONUS_POINT_TOTAL, "総得点アイテムボーナス")                        \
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
    STRING(VERDICT_STAGE_1, "　１面　")                                        \
    STRING(VERDICT_STAGE_2, "　２面　")                                        \
    STRING(VERDICT_STAGE_3, "　３面　")                                        \
    STRING(VERDICT_STAGE_4, "　４面　")                                        \
    STRING(VERDICT_STAGE_5, "　５面　")                                        \
    STRING(VERDICT_STAGE_6, "　６面　")                                        \
    STRING(VERDICT_FINAL_SCORE, "最終得点")                                    \
    STRING(                                                                    \
        NAME_ENTRY_SLOW_NOTICE,                                                \
        "スローモードでのプレイでは、スコアは記録されません")                  \
    STRING(ALL_CAST_1, "                  Project of TOUHOU    All Cast")      \
    STRING(                                                                    \
        ALL_CAST_2,                                                            \
        "No.1 「東方靈異伝」 ～ Highly Responsive to Prayers    1996,1997")    \
    STRING(                                                                    \
        ALL_CAST_3,                                                            \
        "      Reimu Hakurei                           ( Shaman )")            \
    STRING(                                                                    \
        ALL_CAST_4,                                                            \
        "No.2 「東方封魔録」 ～ The story of eastern wonderland 1997")         \
    STRING(                                                                    \
        ALL_CAST_5,                                                            \
        "      Reimu Hakurei                           ( Shaman )")            \
    STRING(                                                                    \
        ALL_CAST_6,                                                            \
        "         Rika                                ( Engineer )")           \
    STRING(                                                                    \
        ALL_CAST_7,                                                            \
        "         Meira                                ( Samurai )")           \
    STRING(                                                                    \
        ALL_CAST_8,                                                            \
        "     Marisa Kirisame                         ( Sorceress )")          \
    STRING(                                                                    \
        ALL_CAST_9, "         Mima                                 ( Ghost )") \
    STRING(                                                                    \
        ALL_CAST_10,                                                           \
        "No.3 「東方夢時空」 ～ The Phantasmagoria of Dim.Dream... 1997")      \
    STRING(                                                                    \
        ALL_CAST_11,                                                           \
        "      Reimu Hakurei                           ( Shaman )")            \
    STRING(                                                                    \
        ALL_CAST_12,                                                           \
        "     Marisa Kirisame                         ( Sorceress )")          \
    STRING(                                                                    \
        ALL_CAST_13,                                                           \
        "         Mima                                  ( Ghost )")            \
    STRING(                                                                    \
        ALL_CAST_14,                                                           \
        "        Ellen                                  ( Witch )")            \
    STRING(                                                                    \
        ALL_CAST_15,                                                           \
        "       Kotohime                               ( Princess )")          \
    STRING(                                                                    \
        ALL_CAST_16,                                                           \
        "     Kana Anaberal                           ( Poltergeist )")        \
    STRING(                                                                    \
        ALL_CAST_17,                                                           \
        "     Rikako Asakura                          ( Scientist )")          \
    STRING(                                                                    \
        ALL_CAST_18,                                                           \
        "   Tiyuri Kitashirakawa                  ( Assistant professor )")    \
    STRING(                                                                    \
        ALL_CAST_19,                                                           \
        "     Yumemi Okazaki                          ( Professor )")          \
    STRING(                                                                    \
        ALL_CAST_20,                                                           \
        "No.4 「東方幻想郷」 ～ Lotus Land Story                  1998")       \
    STRING(                                                                    \
        ALL_CAST_21,                                                           \
        "      Reimu Hakurei                           ( Shaman )")            \
    STRING(                                                                    \
        ALL_CAST_22,                                                           \
        "     Marisa Kirisame                         ( Sorceress )")          \
    STRING(                                                                    \
        ALL_CAST_23,                                                           \
        "        Orange                             ( Oriental demon )")       \
    STRING(                                                                    \
        ALL_CAST_24,                                                           \
        "        Kurumi                                ( Vampire )")           \
    STRING(                                                                    \
        ALL_CAST_25,                                                           \
        "        Elliy                                ( Gate keeper )")        \
    STRING(                                                                    \
        ALL_CAST_26,                                                           \
        "         Yuka                              ( Oriental demon )")       \
    STRING(                                                                    \
        ALL_CAST_27,                                                           \
        "        Mugetu                                 ( Maid )")             \
    STRING(                                                                    \
        ALL_CAST_28,                                                           \
        "        Gengetu                                ( Demon )")            \
    STRING(                                                                    \
        ALL_CAST_29,                                                           \
        "No.5 「東方怪綺談」 ～ Mystic Square                    1998")        \
    STRING(                                                                    \
        ALL_CAST_30,                                                           \
        "      Reimu Hakurei                           ( Shaman )")            \
    STRING(                                                                    \
        ALL_CAST_31,                                                           \
        "     Marisa Kirisame                         ( Sorceress )")          \
    STRING(                                                                    \
        ALL_CAST_32,                                                           \
        "         Mima                                  ( Ghost )")            \
    STRING(                                                                    \
        ALL_CAST_33,                                                           \
        "         Yuka                              ( Oriental demon )")       \
    STRING(                                                                    \
        ALL_CAST_34,                                                           \
        "         Sara                                ( Gate keeper )")        \
    STRING(                                                                    \
        ALL_CAST_35,                                                           \
        "        Luize                                  ( Demon )")            \
    STRING(                                                                    \
        ALL_CAST_36,                                                           \
        "        Alice                              ( Witch of death )")       \
    STRING(                                                                    \
        ALL_CAST_37,                                                           \
        "         Yuki                                ( Black witch )")        \
    STRING(                                                                    \
        ALL_CAST_38,                                                           \
        "         Mai                                 ( White witch )")        \
    STRING(                                                                    \
        ALL_CAST_39,                                                           \
        "        Yumeko                                 ( Maid )")             \
    STRING(                                                                    \
        ALL_CAST_40,                                                           \
        "        Shinki                         ( Goddess of devil's world )") \
    STRING(                                                                    \
        ALL_CAST_41,                                                           \
        "      Programer                                ZUN (Junya Ota)")      \
    STRING(                                                                    \
        ALL_CAST_42,                                                           \
        "      Graphics                                 ZUN (Junya Ota)")      \
    STRING(                                                                    \
        ALL_CAST_43,                                                           \
        "    Music Compose                              ZUN (Junya Ota)")      \
    STRING(                                                                    \
        ALL_CAST_44,                                                           \
        "    P.M.D. Program                             M.Kajihara(KAJA)")     \
    STRING(                                                                    \
        ALL_CAST_45, "    Special Thanks                             Aotaka")  \
    STRING(                                                                    \
        ALL_CAST_46,                                                           \
        "                                               Amusement Makers")     \
    STRING(ALL_CAST_47, "             and all test player and you ... ")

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

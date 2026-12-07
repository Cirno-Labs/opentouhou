#include "th04/assets/loaders/main_menu.h"

#include "th04/audio.h"
#include "th04/display/draw.h"
#include "th04/display/video.h"
#include "th04/input.h"

#include "core/base/assert.h"
#include "pc98/zun/palette.h"

#include <string.h>

static const char *const m_Descriptions[] = {
    "ゲームを開始します",
    "エキストラステージを開始します",
    "現在のハイスコアを表示します",
    "音楽室に入ります",
    "各種設定を変更出来ます",
    "ＤＯＳに戻ります",
    "難易度をやさしくします　（初心者向け、５面エンド）",
    "難易度を標準にします　　　（一般向け、全６面）　　",
    "難易度を難しくします　　　（アーケーダー向け）　　",
    "難易度を非常に難しくします　（シューター向け）　　",
    "ゲームスタート時の人数を変更出来ます（除くエキストラ）",
    "ボムの使用回数を変更出来ます（除くエキストラ）",
    "ＢＧＭは流れません",
    "ＢＧＭに２６Ｋ音源互換を使用します",
    "ＢＧＭに８６音源互換を使用します",
    "効果音は流れません",
    "効果音にＦＭ音源を使用します",
    "効果音にＢｅｅｐ音源を使用します",
    "敵弾の多い場所で、わざと処理落ち（スロー）させます（初心者用）",
    "処理落ちをマシンのスピードに任せます（標準）",
    "このオプションを全て標準に戻します",
    "オプションを終了します",
    "ゲームを開始します（イージー）",
    "ゲームを開始します（ノーマル）",
    "ゲームを開始します（ハード）",
    "ゲームを開始します（ルナティック）",
};

static RESULT M_LoadBank(
    VFS *const files, const char *const name, const ALLOCATOR *const allocator,
    const uint16_t width, const uint16_t height, const uint16_t count,
    const CDG_LAYOUT layout, SPRITE_BANK *const out)
{
    READER reader;
    MUST(Vfs_Open(files, name, VFS_STREAM, &reader));
    const RESULT result = SpriteAssets_LoadCdg(&reader, allocator, out);
    Reader_Close(&reader);
    MUST(result);
    FAIL_IF(
        out->width != width || out->height != height || out->count < count
            || out->layout != layout,
        "Invalid OP menu bank: %s", name);
    return OK;
}

RESULT MainMenuAssets_Load(
    VFS *const files, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, MAIN_MENU_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    MAIN_MENU_ASSETS assets = {};
    MUST(M_LoadBank(
        files, "op/sft1.cd2", allocator, 96, 16, 10, CDG_ALPHA,
        &assets.numerals));
    MUST(M_LoadBank(
        files, "op/sft2.cd2", allocator, 96, 16, 25, CDG_ALPHA,
        &assets.labels));
    MUST(M_LoadBank(
        files, "op/car.cd2", allocator, 32, 16, 2, CDG_ALPHA_COLORS,
        &assets.cursors));
    MUST(M_LoadBank(
        files, "op/sl.cd2", allocator, 256, 244, 2, CDG_COLORS,
        &assets.picture));
    for (size_t i = 0; i < ARRAY_SIZE(m_Descriptions); i++) {
        MUST(FontAssets_LoadText(
            font, m_Descriptions[i], allocator, &assets.descriptions[i]));
    }
    *out = assets;
    return OK;
}

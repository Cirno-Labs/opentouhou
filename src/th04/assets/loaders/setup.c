#include "th04/assets/loaders/setup.h"

#include "th04/assets/loaders/pictures.h"
#include "th04/display/draw.h"
#include "th04/display/video.h"

#include "core/base/assert.h"
#include "pc98/zun/palette.h"

#include <string.h>

static const char *const m_Captions[2] = {
    "　　　　　使用する音源を選択して下さいね☆",
    "　　　　効果音に使用する音源を選択してね☆",
};

static const char *const m_Choices[2][3] = {
    {
        "　　音楽無し　　",
        "　標準ＦＭ音源　",
        "ステレオＦＭ音源",
    },
    {
        "　 効果音無し 　",
        "　　ＦＭ音源　　",
        "　Ｂｅｅｐ音源　",
    },
};

static const char *const m_HelpText[2][9] = {
    {
        "ステレオＦＭ音源：PC-9801-86(互換)ボード　　　",
        "　　　　　　　　　CanBe内蔵音源など、         ",
        "　　　　　　　ＦＭ６音＋ＳＳＧ３音＋リズム音源",
        "　標準ＦＭ音源：  PC-9801-26K(互換)ボード     ",
        "                  PC-9801DA等に内蔵の音源など ",
        "　　　　　　　　　ＦＭ３音＋ＳＳＧ３音        ",
        "　　音楽無し：　　ＦＭ音源が無い場合          ",
        "                                              ",
        "なお、これらの設定はＯｐｔｉｏｎで変更可能です",
    },
    {
        "　ＦＭ音源　：効果音にＦＭ音源を使用します　　",
        "　　　　　　　ＢＧＭがステレオＦＭ音源時推奨　",
        "　 　 　　（標準ＦＭ音源では、3chを使用します ",
        "　 　　　　 ので、ＢＧＭが正常にきけないかも）",
        "Ｂｅｅｐ音源：効果音にＢｅｅｐ音源を使用します",
        "              ＦＭ音源が無い場合使用します　　",
        " 効果音無し ：何らかの事情で効果音を鳴らしたく",
        "　　　　　　　無い場合                        ",
        "なお、これらの設定はＯｐｔｉｏｎで変更可能です",
    },
};

RESULT SetupAssets_Load(
    VFS *const files, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, SETUP_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    SETUP_ASSETS assets = {};
    MUST(Pictures_Load(files, "op/ms.pi", allocator, &assets.picture));
    FAIL_IF(
        assets.picture.width != VIDEO_WIDTH
            || assets.picture.height != VIDEO_HEIGHT,
        "Setup background must be 640 by 400");
    READER reader;
    MUST(Vfs_Open(files, "op/mswin.bft", VFS_STREAM, &reader));
    const RESULT windows = Bfnt_Load(&reader, allocator, &assets.windows);
    Reader_Close(&reader);
    MUST(windows);
    FAIL_IF(
        assets.windows.width != 16 || assets.windows.height != 16
            || assets.windows.bits_per_pixel != 4 || assets.windows.count < 9,
        "Setup windows require nine four-bit 16 by 16 patterns");
    for (size_t submenu = 0; submenu < 2; submenu++) {
        MUST(FontAssets_LoadText(
            font, m_Captions[submenu], allocator, &assets.captions[submenu]));
        for (size_t choice = 0; choice < 3; choice++) {
            MUST(FontAssets_LoadText(
                font, m_Choices[submenu][choice], allocator,
                &assets.choices[submenu][choice]));
        }
        for (size_t line = 0; line < 9; line++) {
            MUST(FontAssets_LoadText(
                font, m_HelpText[submenu][line], allocator,
                &assets.help[submenu][line]));
        }
    }
    *out = assets;
    return OK;
}

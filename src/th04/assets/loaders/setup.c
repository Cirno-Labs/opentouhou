#include "th04/assets/loaders/setup.h"

#include "th04/display/draw.h"
#include "th04/display/video.h"
#include "th04/strings.h"

#include "core/base/assert.h"
#include "pc98/translator/pi.h"
#include "pc98/zun/palette.h"
#include "pc98/zun/pi.h"

#include <string.h>

static const STRING m_Captions[2] = {
    STRING_SETUP_MUSIC_CAPTION,
    STRING_SETUP_EFFECTS_CAPTION,
};

static const STRING m_Choices[2][3] = {
    {
        STRING_SETUP_MUSIC_OFF,
        STRING_SETUP_MUSIC_26K,
        STRING_SETUP_MUSIC_86,
    },
    {
        STRING_SETUP_EFFECTS_OFF,
        STRING_SETUP_EFFECTS_FM,
        STRING_SETUP_EFFECTS_BEEP,
    },
};

static const STRING m_HelpText[2][9] = {
    {
        STRING_SETUP_MUSIC_HELP_1,
        STRING_SETUP_MUSIC_HELP_2,
        STRING_SETUP_MUSIC_HELP_3,
        STRING_SETUP_MUSIC_HELP_4,
        STRING_SETUP_MUSIC_HELP_5,
        STRING_SETUP_MUSIC_HELP_6,
        STRING_SETUP_MUSIC_HELP_7,
        STRING_SETUP_MUSIC_HELP_8,
        STRING_SETUP_MUSIC_HELP_9,
    },
    {
        STRING_SETUP_EFFECTS_HELP_1,
        STRING_SETUP_EFFECTS_HELP_2,
        STRING_SETUP_EFFECTS_HELP_3,
        STRING_SETUP_EFFECTS_HELP_4,
        STRING_SETUP_EFFECTS_HELP_5,
        STRING_SETUP_EFFECTS_HELP_6,
        STRING_SETUP_EFFECTS_HELP_7,
        STRING_SETUP_EFFECTS_HELP_8,
        STRING_SETUP_EFFECTS_HELP_9,
    },
};

RESULT SetupAssets_Load(
    VFS *const files, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, SETUP_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    SETUP_ASSETS assets = {};
    MUST(Pi_LoadFile(files, "op/ms.pi", allocator, &assets.picture));
    TranslatorPi_Edits("op/ms.pi", &assets.picture);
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
            font, g_Strings[m_Captions[submenu]], allocator,
            &assets.captions[submenu]));
        for (size_t choice = 0; choice < 3; choice++) {
            MUST(FontAssets_LoadText(
                font, g_Strings[m_Choices[submenu][choice]], allocator,
                &assets.choices[submenu][choice]));
        }
        for (size_t line = 0; line < 9; line++) {
            MUST(FontAssets_LoadText(
                font, g_Strings[m_HelpText[submenu][line]], allocator,
                &assets.help[submenu][line]));
        }
    }
    *out = assets;
    return OK;
}

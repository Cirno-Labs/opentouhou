#include "th04/assets/loaders/main_menu.h"

#include "th04/audio.h"
#include "th04/display/draw.h"
#include "th04/display/video.h"
#include "th04/input.h"
#include "th04/strings.h"

#include "core/base/assert.h"
#include "pc98/zun/palette.h"

#include <string.h>

static const STRING m_Descriptions[] = {
    STRING_MAIN_MENU_HELP_START,       STRING_MAIN_MENU_HELP_EXTRA_START,
    STRING_MAIN_MENU_HELP_HIGH_SCORES, STRING_MAIN_MENU_HELP_MUSIC_ROOM,
    STRING_MAIN_MENU_HELP_OPTION,      STRING_MAIN_MENU_HELP_QUIT,
    STRING_MAIN_MENU_HELP_RANK_EASY,   STRING_MAIN_MENU_HELP_RANK_NORMAL,
    STRING_MAIN_MENU_HELP_RANK_HARD,   STRING_MAIN_MENU_HELP_RANK_LUNATIC,
    STRING_MAIN_MENU_HELP_LIVES,       STRING_MAIN_MENU_HELP_BOMBS,
    STRING_MAIN_MENU_HELP_MUSIC_OFF,   STRING_MAIN_MENU_HELP_MUSIC_26K,
    STRING_MAIN_MENU_HELP_MUSIC_86,    STRING_MAIN_MENU_HELP_EFFECTS_OFF,
    STRING_MAIN_MENU_HELP_EFFECTS_FM,  STRING_MAIN_MENU_HELP_EFFECTS_BEEP,
    STRING_MAIN_MENU_HELP_SLOW_ON,     STRING_MAIN_MENU_HELP_SLOW_OFF,
    STRING_MAIN_MENU_HELP_RESET,       STRING_MAIN_MENU_HELP_OPTION_QUIT,
    STRING_MAIN_MENU_HELP_START_EASY,  STRING_MAIN_MENU_HELP_START_NORMAL,
    STRING_MAIN_MENU_HELP_START_HARD,  STRING_MAIN_MENU_HELP_START_LUNATIC,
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
            font, g_Strings[m_Descriptions[i]], allocator,
            &assets.descriptions[i]));
    }
    *out = assets;
    return OK;
}

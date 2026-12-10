#include "th05/assets/loaders/all_cast.h"

#include "th05/display/video.h"

#include "core/base/assert.h"

#include <stdio.h>
#include <string.h>

// The credit lines in the order they appear, as MAINE.EXE holds them.
static const char *const m_Lines[ALL_CAST_LINES] = {
    "                  Project of TOUHOU    All Cast",
    "No.1 「東方靈異伝」 ～ Highly Responsive to Prayers    1996,1997",
    "      Reimu Hakurei                           ( Shaman )",
    "No.2 「東方封魔録」 ～ The story of eastern wonderland 1997",
    "      Reimu Hakurei                           ( Shaman )",
    "         Rika                                ( Engineer )",
    "         Meira                                ( Samurai )",
    "     Marisa Kirisame                         ( Sorceress )",
    "         Mima                                 ( Ghost )",
    "No.3 「東方夢時空」 ～ The Phantasmagoria of Dim.Dream... 1997",
    "      Reimu Hakurei                           ( Shaman )",
    "     Marisa Kirisame                         ( Sorceress )",
    "         Mima                                  ( Ghost )",
    "        Ellen                                  ( Witch )",
    "       Kotohime                               ( Princess )",
    "     Kana Anaberal                           ( Poltergeist )",
    "     Rikako Asakura                          ( Scientist )",
    "   Tiyuri Kitashirakawa                  ( Assistant professor )",
    "     Yumemi Okazaki                          ( Professor )",
    "No.4 「東方幻想郷」 ～ Lotus Land Story                  1998",
    "      Reimu Hakurei                           ( Shaman )",
    "     Marisa Kirisame                         ( Sorceress )",
    "        Orange                             ( Oriental demon )",
    "        Kurumi                                ( Vampire )",
    "        Elliy                                ( Gate keeper )",
    "         Yuka                              ( Oriental demon )",
    "        Mugetu                                 ( Maid )",
    "        Gengetu                                ( Demon )",
    "No.5 「東方怪綺談」 ～ Mystic Square                    1998",
    "      Reimu Hakurei                           ( Shaman )",
    "     Marisa Kirisame                         ( Sorceress )",
    "         Mima                                  ( Ghost )",
    "         Yuka                              ( Oriental demon )",
    "         Sara                                ( Gate keeper )",
    "        Luize                                  ( Demon )",
    "        Alice                              ( Witch of death )",
    "         Yuki                                ( Black witch )",
    "         Mai                                 ( White witch )",
    "        Yumeko                                 ( Maid )",
    "        Shinki                         ( Goddess of devil's world )",
    "      Programer                                ZUN (Junya Ota)",
    "      Graphics                                 ZUN (Junya Ota)",
    "    Music Compose                              ZUN (Junya Ota)",
    "    P.M.D. Program                             M.Kajihara(KAJA)",
    "    Special Thanks                             Aotaka",
    "                                               Amusement Makers",
    "             and all test player and you ... ",
};

// The EXED<nn>.PI number of each character's screens.
static const uint8_t m_Pictures[CHARACTER_COUNT][ALL_CAST_SCREENS] = {
    { 1, 7, 8, 9, 10, 16, 15 },
    { 1, 11, 11, 11, 3, 16, 15 },
    { 1, 12, 12, 13, 4, 16, 15 },
    { 1, 14, 5, 14, 6, 16, 15 },
};

static RESULT M_LoadPicture(
    VFS *const files, const ALLOCATOR *const allocator, const uint8_t number,
    ALL_CAST_ASSETS *const out)
{
    PI_IMAGE *const picture = &out->pictures[number - 1];
    if (picture->pixels != nullptr) {
        return OK;
    }
    char path[32];
    snprintf(path, sizeof(path), "op/EXED%02u.PI", (unsigned)number);
    MUST(Pi_LoadFile(files, path, allocator, picture));
    FAIL_IF(
        picture->width != VIDEO_WIDTH || picture->height != VIDEO_HEIGHT,
        "All-cast picture must be 640 by 400: %s", path);
    return OK;
}

RESULT AllCastAssets_Load(
    VFS *const files, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, ALL_CAST_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    for (size_t character = 0; character < CHARACTER_COUNT; character++) {
        for (size_t screen = 0; screen < ALL_CAST_SCREENS; screen++) {
            const uint8_t number = m_Pictures[character][screen];
            MUST(M_LoadPicture(files, allocator, number, out));
            out->screens[character][screen] = &out->pictures[number - 1];
        }
    }
    for (size_t i = 0; i < ALL_CAST_LINES; i++) {
        MUST(FontAssets_LoadText(font, m_Lines[i], allocator, &out->lines[i]));
    }
    return OK;
}

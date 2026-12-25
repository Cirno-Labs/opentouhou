#include "th05/assets/loaders/all_cast.h"

#include "th05/display/video.h"
#include "th05/strings.h"

#include "core/base/assert.h"
#include "pc98/translator/pi.h"

#include <stdio.h>
#include <string.h>

// The credit lines in the order they appear, as MAINE.EXE holds them.
static const STRING m_Lines[ALL_CAST_LINES] = {
    STRING_ALL_CAST_1,  STRING_ALL_CAST_2,  STRING_ALL_CAST_3,
    STRING_ALL_CAST_4,  STRING_ALL_CAST_5,  STRING_ALL_CAST_6,
    STRING_ALL_CAST_7,  STRING_ALL_CAST_8,  STRING_ALL_CAST_9,
    STRING_ALL_CAST_10, STRING_ALL_CAST_11, STRING_ALL_CAST_12,
    STRING_ALL_CAST_13, STRING_ALL_CAST_14, STRING_ALL_CAST_15,
    STRING_ALL_CAST_16, STRING_ALL_CAST_17, STRING_ALL_CAST_18,
    STRING_ALL_CAST_19, STRING_ALL_CAST_20, STRING_ALL_CAST_21,
    STRING_ALL_CAST_22, STRING_ALL_CAST_23, STRING_ALL_CAST_24,
    STRING_ALL_CAST_25, STRING_ALL_CAST_26, STRING_ALL_CAST_27,
    STRING_ALL_CAST_28, STRING_ALL_CAST_29, STRING_ALL_CAST_30,
    STRING_ALL_CAST_31, STRING_ALL_CAST_32, STRING_ALL_CAST_33,
    STRING_ALL_CAST_34, STRING_ALL_CAST_35, STRING_ALL_CAST_36,
    STRING_ALL_CAST_37, STRING_ALL_CAST_38, STRING_ALL_CAST_39,
    STRING_ALL_CAST_40, STRING_ALL_CAST_41, STRING_ALL_CAST_42,
    STRING_ALL_CAST_43, STRING_ALL_CAST_44, STRING_ALL_CAST_45,
    STRING_ALL_CAST_46, STRING_ALL_CAST_47,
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
    TranslatorPi_Edits(path, picture);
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
        MUST(FontAssets_LoadText(
            font, g_Strings[m_Lines[i]], allocator, &out->lines[i]));
    }
    return OK;
}

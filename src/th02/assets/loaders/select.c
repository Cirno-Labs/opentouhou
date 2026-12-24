#include "th02/assets/loaders/select.h"

#include "th02/display/video.h"
#include "th02/strings.h"

#include "core/base/utils.h"

static const char *const m_ShotSelectImages[] = {
    "ts1.pi",
    "ts2.pi",
    "ts3.pi",
};

// The descriptions, prompt, Extra note and cleared mark, in field order.
static const STRING m_Shots[] = {
    STRING_SELECT_MOBILITY_1,   STRING_SELECT_MOBILITY_2,
    STRING_SELECT_MOBILITY_3,   STRING_SELECT_DEFENSE_1,
    STRING_SELECT_DEFENSE_2,    STRING_SELECT_DEFENSE_3,
    STRING_SELECT_ATTACK_1,     STRING_SELECT_ATTACK_2,
    STRING_SELECT_ATTACK_3,     STRING_SELECT_PROMPT,
    STRING_SELECT_EXTRA_NOTE_1, STRING_SELECT_EXTRA_NOTE_2,
    STRING_SELECT_CLEARED,
};

RESULT SelectAssets_Load(
    VFS *const files, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, SELECT_ASSETS *const assets)
{
    MUST(Pictures_LoadPicture(
        files, "tselect.pi", allocator, &assets->background));
    FAIL_IF(
        assets->background.view.width != VIDEO_WIDTH
            || assets->background.view.height != VIDEO_HEIGHT,
        "TSELECT.pi must be 640 by 400 pixels");
    for (size_t i = 0; i < ARRAY_SIZE(m_ShotSelectImages); i++) {
        PICTURE image;
        MUST(Pictures_LoadPicture(
            files, m_ShotSelectImages[i], allocator, &image));
        FAIL_IF(
            image.view.width != 192 || image.view.height != 144,
            "%s must be 192 by 144 pixels", m_ShotSelectImages[i]);
        assets->portraits[i] = image.view;
    }
    FONTS_TEXT *const fields[] = {
        &assets->descriptions[0][0],
        &assets->descriptions[0][1],
        &assets->descriptions[0][2],
        &assets->descriptions[1][0],
        &assets->descriptions[1][1],
        &assets->descriptions[1][2],
        &assets->descriptions[2][0],
        &assets->descriptions[2][1],
        &assets->descriptions[2][2],
        &assets->choose,
        &assets->extra_note[0],
        &assets->extra_note[1],
        &assets->cleared,
    };
    for (size_t i = 0; i < ARRAY_SIZE(fields); i++) {
        const char *const text = g_Strings[m_Shots[i]];
        MUST(FontAssets_LoadText(font, text, allocator, fields[i]));
    }
    return OK;
}

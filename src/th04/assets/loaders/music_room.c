#include "th04/assets/loaders/music_room.h"

#include "th04/audio.h"
#include "th04/display/draw.h"
#include "th04/display/text.h"
#include "th04/display/video.h"
#include "th04/strings.h"

#include "core/base/assert.h"
#include "core/base/cp932.h"
#include "core/text/text_overlay.h"
#include "pc98/zun/palette.h"
#include "pc98/zun/pi.h"
#include "pc98/zun/random.h"

#include <stdio.h>
#include <string.h>

#define M_COMMENTS_PATH "op/_music.txt"
#define M_KEY_SIZE 32

static const STRING m_Tracks[MUSIC_ROOM_TRACK_COUNT] = {
    STRING_MUSIC_ROOM_TRACK_1,  STRING_MUSIC_ROOM_TRACK_2,
    STRING_MUSIC_ROOM_TRACK_3,  STRING_MUSIC_ROOM_TRACK_4,
    STRING_MUSIC_ROOM_TRACK_5,  STRING_MUSIC_ROOM_TRACK_6,
    STRING_MUSIC_ROOM_TRACK_7,  STRING_MUSIC_ROOM_TRACK_8,
    STRING_MUSIC_ROOM_TRACK_9,  STRING_MUSIC_ROOM_TRACK_10,
    STRING_MUSIC_ROOM_TRACK_11, STRING_MUSIC_ROOM_TRACK_12,
    STRING_MUSIC_ROOM_TRACK_13, STRING_MUSIC_ROOM_TRACK_14,
    STRING_MUSIC_ROOM_TRACK_15, STRING_MUSIC_ROOM_TRACK_16,
    STRING_MUSIC_ROOM_TRACK_17, STRING_MUSIC_ROOM_TRACK_18,
    STRING_MUSIC_ROOM_TRACK_19, STRING_MUSIC_ROOM_TRACK_20,
    STRING_MUSIC_ROOM_TRACK_21, STRING_MUSIC_ROOM_TRACK_22,
};

// The blank row between the tracks and the choice that leaves the room.
static const char m_Blank[] = "                                  ";

// Loads comment line of track from its 40-byte record text, or from the
// overlay text of op/_music.txt keyed "<track>.<line>", both from 0.
static RESULT M_Comment(
    const TEXT_FONT *const font, const TEXT_OVERLAY *const overlay,
    const size_t track, const size_t line, uint8_t *const text,
    const ALLOCATOR *const allocator, MUSIC_ROOM_ASSETS *const assets)
{
    FONTS_TEXT *const out = &assets->comments[track][line];
    char key[M_KEY_SIZE];
    snprintf(key, sizeof(key), "%zu.%zu", track, line);
    const char *const override = TextOverlay_Find(overlay, key);
    if (override != nullptr) {
        return FontAssets_LoadText(font, override, allocator, out);
    }
    text[38] = 0;
    if (text[0] == 0 || (line != 0 && text[0] == ';')) {
        return OK;
    }
    char *utf8;
    MUST(Cp932_Decode((const char *)text, strlen((const char *)text), &utf8));
    const RESULT loaded = FontAssets_LoadText(font, utf8, allocator, out);
    Mem_Free(utf8);
    return loaded;
}

static RESULT M_Comments(
    VFS *const files, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, MUSIC_ROOM_ASSETS *const assets)
{
    READER reader;
    MUST(Vfs_Open(files, M_COMMENTS_PATH, VFS_STREAM, &reader));
    uint8_t bytes[MUSIC_ROOM_TRACK_COUNT * MUSIC_ROOM_COMMENT_LINES * 40];
    Reader_ReadBytes(&reader, bytes, sizeof(bytes));
    const RESULT read = Reader_Result(&reader);
    Reader_Close(&reader);
    MUST(read);
    TEXT_OVERLAY *overlay = nullptr;
    MUST(TextOverlay_Load(files, M_COMMENTS_PATH, &g_HeapAllocator, &overlay));
    RESULT result = OK;
    for (size_t track = 0; IS_OK(result) && track < MUSIC_ROOM_TRACK_COUNT;
         track++) {
        for (size_t line = 0; IS_OK(result) && line < MUSIC_ROOM_COMMENT_LINES;
             line++) {
            uint8_t *const text =
                bytes + (track * MUSIC_ROOM_COMMENT_LINES + line) * 40;
            result =
                M_Comment(font, overlay, track, line, text, allocator, assets);
        }
    }
    TextOverlay_Free(overlay);
    return result;
}

RESULT MusicRoomAssets_Load(
    VFS *const files, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, MUSIC_ROOM_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    MUSIC_ROOM_ASSETS assets = {};
    MUST(Pi_LoadFile(files, "op/music.pi", allocator, &assets.background));
    FAIL_IF(
        assets.background.width != VIDEO_WIDTH
            || assets.background.height != VIDEO_HEIGHT,
        "Music Room background must be 640 by 400");
    for (size_t i = 0; i < ARRAY_SIZE(m_Tracks); i++) {
        MUST(FontAssets_LoadText(
            font, g_Strings[m_Tracks[i]], allocator, &assets.choices[i]));
    }
    FONTS_TEXT *const blank = &assets.choices[MUSIC_ROOM_TRACK_COUNT];
    MUST(FontAssets_LoadText(font, m_Blank, allocator, blank));
    const char *const quit = g_Strings[STRING_MUSIC_ROOM_QUIT];
    FONTS_TEXT *const quit_choice = &assets.choices[MUSIC_ROOM_QUIT];
    MUST(FontAssets_LoadText(font, quit, allocator, quit_choice));
    MUST(M_Comments(files, font, allocator, &assets));
    *out = assets;
    return OK;
}

#include "th03/assets/loaders/music_room.h"

#include "th03/assets/loaders/pictures.h"
#include "th03/strings.h"

#include "core/base/cp932.h"
#include "core/base/memory.h"
#include "core/base/utils.h"
#include "core/text/text_overlay.h"

#include <stdio.h>
#include <string.h>

#define M_COMMENTS_PATH "MUSIC.TXT"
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
    STRING_MUSIC_ROOM_TRACK_19,
};

// The blank row between the tracks and the choice that leaves the room.
static const char m_Blank[] = "           　　                 ";

// Loads comment line of track from its text bytes, or from the overlay
// text of MUSIC.TXT keyed "<track>.<line>", both from 0.
static RESULT M_Comment(
    const TEXT_FONT *const font, const TEXT_OVERLAY *const overlay,
    const size_t track, const size_t line, const char bytes[42],
    const ALLOCATOR *const allocator, MUSIC_ROOM_ASSETS *const out)
{
    FONTS_TEXT *const comment = &out->comments[track][line];
    char key[M_KEY_SIZE];
    snprintf(key, sizeof(key), "%zu.%zu", track, line);
    const char *const override = TextOverlay_Find(overlay, key);
    if (override != nullptr) {
        return FontAssets_LoadText(font, override, allocator, comment);
    }
    size_t length = 0;
    while (length < 40 && bytes[length] != '\0') {
        length++;
    }
    if (length == 0) {
        return OK;
    }
    char *text;
    MUST(Cp932_Decode(bytes, length, &text));
    const RESULT result = FontAssets_LoadText(font, text, allocator, comment);
    Mem_Free(text);
    return result;
}

static RESULT M_Comments(
    READER *const reader, const TEXT_FONT *const font,
    const TEXT_OVERLAY *const overlay, const ALLOCATOR *const allocator,
    MUSIC_ROOM_ASSETS *const out)
{
    for (size_t track = 0; track < MUSIC_ROOM_TRACK_COUNT; track++) {
        for (size_t line = 0; line < MUSIC_ROOM_COMMENT_LINES; line++) {
            char bytes[42];
            Reader_ReadBytes(reader, bytes, sizeof(bytes));
            MUST(Reader_Result(reader));
            MUST(M_Comment(font, overlay, track, line, bytes, allocator, out));
        }
    }
    return OK;
}

RESULT MusicRoomAssets_Load(
    VFS *const files, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, MUSIC_ROOM_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    MUST(Pictures_Load(files, "OP3.PI", allocator, &out->background));
    FAIL_IF(
        out->background.width != 640 || out->background.height != 400,
        "Invalid Music Room picture dimensions");
    for (size_t i = 0; i < ARRAY_SIZE(m_Tracks); i++) {
        MUST(FontAssets_LoadText(
            font, g_Strings[m_Tracks[i]], allocator, &out->choices[i]));
    }
    FONTS_TEXT *const blank = &out->choices[MUSIC_ROOM_TRACK_COUNT];
    MUST(FontAssets_LoadText(font, m_Blank, allocator, blank));
    const char *const quit = g_Strings[STRING_MUSIC_ROOM_QUIT];
    FONTS_TEXT *const quit_choice = &out->choices[MUSIC_ROOM_QUIT];
    MUST(FontAssets_LoadText(font, quit, allocator, quit_choice));
    TEXT_OVERLAY *overlay = nullptr;
    MUST(TextOverlay_Load(files, M_COMMENTS_PATH, &g_HeapAllocator, &overlay));
    READER reader;
    RESULT result = Vfs_Open(files, M_COMMENTS_PATH, VFS_STREAM, &reader);
    if (IS_OK(result)) {
        result = M_Comments(&reader, font, overlay, allocator, out);
        Reader_Close(&reader);
    }
    TextOverlay_Free(overlay);
    return result;
}

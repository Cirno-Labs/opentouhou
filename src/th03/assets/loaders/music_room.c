#include "th03/assets/loaders/music_room.h"

#include "th03/assets/loaders/pictures.h"
#include "th03/strings.h"

#include "core/base/cp932.h"
#include "core/base/memory.h"
#include "core/base/utils.h"

#include <string.h>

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

static RESULT M_Comments(
    READER *const reader, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, MUSIC_ROOM_ASSETS *const out)
{
    for (size_t track = 0; track < MUSIC_ROOM_TRACK_COUNT; track++) {
        for (size_t line = 0; line < MUSIC_ROOM_COMMENT_LINES; line++) {
            char bytes[42];
            Reader_ReadBytes(reader, bytes, sizeof(bytes));
            MUST(Reader_Result(reader));
            size_t length = 0;
            while (length < 40 && bytes[length] != '\0') {
                length++;
            }
            if (length == 0) {
                continue;
            }
            char *text;
            MUST(Cp932_Decode(bytes, length, &text));
            const RESULT result = FontAssets_LoadText(
                font, text, allocator, &out->comments[track][line]);
            Mem_Free(text);
            MUST(result);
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
    READER reader;
    MUST(Vfs_Open(files, "MUSIC.TXT", VFS_STREAM, &reader));
    const RESULT result = M_Comments(&reader, font, allocator, out);
    Reader_Close(&reader);
    return result;
}

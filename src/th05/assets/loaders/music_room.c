#include "th05/assets/loaders/music_room.h"

#include "th05/display/video.h"
#include "th05/strings.h"

#include "core/base/assert.h"
#include "core/base/cp932.h"
#include "core/text/text_overlay.h"

#include <stdio.h>
#include <string.h>

#define M_LINE_SIZE 40
#define M_KEY_SIZE 32

static const uint8_t m_TrackCounts[MUSIC_ROOM_GAMES] = { 14, 18, 24, 28, 23 };

static const char m_Up[] = "             ------ ▲ ------       ";
static const char m_Down[] = "             ------ ▼ ------       ";

static const STRING m_Games[MUSIC_ROOM_GAMES] = {
    STRING_MUSIC_ROOM_GAME_1, STRING_MUSIC_ROOM_GAME_2,
    STRING_MUSIC_ROOM_GAME_3, STRING_MUSIC_ROOM_GAME_4,
    STRING_MUSIC_ROOM_GAME_5,
};

static const STRING m_Choices[MUSIC_ROOM_GAMES][MUSIC_ROOM_TRACKS_MAX + 1] = {
    {
        STRING_MUSIC_ROOM_TRACK_1_1,
        STRING_MUSIC_ROOM_TRACK_1_2,
        STRING_MUSIC_ROOM_TRACK_1_3,
        STRING_MUSIC_ROOM_TRACK_1_4,
        STRING_MUSIC_ROOM_TRACK_1_5,
        STRING_MUSIC_ROOM_TRACK_1_6,
        STRING_MUSIC_ROOM_TRACK_1_7,
        STRING_MUSIC_ROOM_TRACK_1_8,
        STRING_MUSIC_ROOM_TRACK_1_9,
        STRING_MUSIC_ROOM_TRACK_1_10,
        STRING_MUSIC_ROOM_TRACK_1_11,
        STRING_MUSIC_ROOM_TRACK_1_12,
        STRING_MUSIC_ROOM_TRACK_1_13,
        STRING_MUSIC_ROOM_TRACK_1_14,
        STRING_MUSIC_ROOM_QUIT_1,
    },
    {
        STRING_MUSIC_ROOM_TRACK_2_1,  STRING_MUSIC_ROOM_TRACK_2_2,
        STRING_MUSIC_ROOM_TRACK_2_3,  STRING_MUSIC_ROOM_TRACK_2_4,
        STRING_MUSIC_ROOM_TRACK_2_5,  STRING_MUSIC_ROOM_TRACK_2_6,
        STRING_MUSIC_ROOM_TRACK_2_7,  STRING_MUSIC_ROOM_TRACK_2_8,
        STRING_MUSIC_ROOM_TRACK_2_9,  STRING_MUSIC_ROOM_TRACK_2_10,
        STRING_MUSIC_ROOM_TRACK_2_11, STRING_MUSIC_ROOM_TRACK_2_12,
        STRING_MUSIC_ROOM_TRACK_2_13, STRING_MUSIC_ROOM_TRACK_2_14,
        STRING_MUSIC_ROOM_TRACK_2_15, STRING_MUSIC_ROOM_TRACK_2_16,
        STRING_MUSIC_ROOM_TRACK_2_17, STRING_MUSIC_ROOM_TRACK_2_18,
        STRING_MUSIC_ROOM_QUIT_2,
    },
    {
        STRING_MUSIC_ROOM_TRACK_3_1,  STRING_MUSIC_ROOM_TRACK_3_2,
        STRING_MUSIC_ROOM_TRACK_3_3,  STRING_MUSIC_ROOM_TRACK_3_4,
        STRING_MUSIC_ROOM_TRACK_3_5,  STRING_MUSIC_ROOM_TRACK_3_6,
        STRING_MUSIC_ROOM_TRACK_3_7,  STRING_MUSIC_ROOM_TRACK_3_8,
        STRING_MUSIC_ROOM_TRACK_3_9,  STRING_MUSIC_ROOM_TRACK_3_10,
        STRING_MUSIC_ROOM_TRACK_3_11, STRING_MUSIC_ROOM_TRACK_3_12,
        STRING_MUSIC_ROOM_TRACK_3_13, STRING_MUSIC_ROOM_TRACK_3_14,
        STRING_MUSIC_ROOM_TRACK_3_15, STRING_MUSIC_ROOM_TRACK_3_16,
        STRING_MUSIC_ROOM_TRACK_3_17, STRING_MUSIC_ROOM_TRACK_3_18,
        STRING_MUSIC_ROOM_TRACK_3_19, STRING_MUSIC_ROOM_TRACK_3_20,
        STRING_MUSIC_ROOM_TRACK_3_21, STRING_MUSIC_ROOM_TRACK_3_22,
        STRING_MUSIC_ROOM_TRACK_3_23, STRING_MUSIC_ROOM_TRACK_3_24,
        STRING_MUSIC_ROOM_QUIT_3,
    },
    {
        STRING_MUSIC_ROOM_TRACK_4_1,  STRING_MUSIC_ROOM_TRACK_4_2,
        STRING_MUSIC_ROOM_TRACK_4_3,  STRING_MUSIC_ROOM_TRACK_4_4,
        STRING_MUSIC_ROOM_TRACK_4_5,  STRING_MUSIC_ROOM_TRACK_4_6,
        STRING_MUSIC_ROOM_TRACK_4_7,  STRING_MUSIC_ROOM_TRACK_4_8,
        STRING_MUSIC_ROOM_TRACK_4_9,  STRING_MUSIC_ROOM_TRACK_4_10,
        STRING_MUSIC_ROOM_TRACK_4_11, STRING_MUSIC_ROOM_TRACK_4_12,
        STRING_MUSIC_ROOM_TRACK_4_13, STRING_MUSIC_ROOM_TRACK_4_14,
        STRING_MUSIC_ROOM_TRACK_4_15, STRING_MUSIC_ROOM_TRACK_4_16,
        STRING_MUSIC_ROOM_TRACK_4_17, STRING_MUSIC_ROOM_TRACK_4_18,
        STRING_MUSIC_ROOM_TRACK_4_19, STRING_MUSIC_ROOM_TRACK_4_20,
        STRING_MUSIC_ROOM_TRACK_4_21, STRING_MUSIC_ROOM_TRACK_4_22,
        STRING_MUSIC_ROOM_TRACK_4_23, STRING_MUSIC_ROOM_TRACK_4_24,
        STRING_MUSIC_ROOM_TRACK_4_25, STRING_MUSIC_ROOM_TRACK_4_26,
        STRING_MUSIC_ROOM_TRACK_4_27, STRING_MUSIC_ROOM_TRACK_4_28,
        STRING_MUSIC_ROOM_QUIT_4,
    },
    {
        STRING_MUSIC_ROOM_TRACK_5_1,  STRING_MUSIC_ROOM_TRACK_5_2,
        STRING_MUSIC_ROOM_TRACK_5_3,  STRING_MUSIC_ROOM_TRACK_5_4,
        STRING_MUSIC_ROOM_TRACK_5_5,  STRING_MUSIC_ROOM_TRACK_5_6,
        STRING_MUSIC_ROOM_TRACK_5_7,  STRING_MUSIC_ROOM_TRACK_5_8,
        STRING_MUSIC_ROOM_TRACK_5_9,  STRING_MUSIC_ROOM_TRACK_5_10,
        STRING_MUSIC_ROOM_TRACK_5_11, STRING_MUSIC_ROOM_TRACK_5_12,
        STRING_MUSIC_ROOM_TRACK_5_13, STRING_MUSIC_ROOM_TRACK_5_14,
        STRING_MUSIC_ROOM_TRACK_5_15, STRING_MUSIC_ROOM_TRACK_5_16,
        STRING_MUSIC_ROOM_TRACK_5_17, STRING_MUSIC_ROOM_TRACK_5_18,
        STRING_MUSIC_ROOM_TRACK_5_19, STRING_MUSIC_ROOM_TRACK_5_20,
        STRING_MUSIC_ROOM_TRACK_5_21, STRING_MUSIC_ROOM_TRACK_5_22,
        STRING_MUSIC_ROOM_TRACK_5_23, STRING_MUSIC_ROOM_QUIT_5,
    },
};

// Loads comment line of track from its 40-byte record text into out, or
// from the overlay text keyed "<track>.<line>", both from 0.
static RESULT M_Comment(
    const TEXT_FONT *const font, const TEXT_OVERLAY *const overlay,
    const size_t track, const size_t line, uint8_t *const text,
    const ALLOCATOR *const allocator, FONTS_TEXT *const out)
{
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
    const ALLOCATOR *const allocator, const uint8_t game,
    MUSIC_ROOM_ASSETS *const assets)
{
    char path[24];
    snprintf(path, sizeof(path), "music/_music%u.txt", game);
    READER reader;
    MUST(Vfs_Open(files, path, VFS_STREAM, &reader));
    uint8_t
        bytes[MUSIC_ROOM_TRACKS_MAX * MUSIC_ROOM_COMMENT_LINES * M_LINE_SIZE];
    const size_t size =
        m_TrackCounts[game] * MUSIC_ROOM_COMMENT_LINES * M_LINE_SIZE;
    Reader_ReadBytes(&reader, bytes, size);
    const RESULT read = Reader_Result(&reader);
    Reader_Close(&reader);
    MUST(read, "%s", path);
    TEXT_OVERLAY *overlay = nullptr;
    MUST(TextOverlay_Load(files, path, &g_HeapAllocator, &overlay));
    RESULT result = OK;
    for (size_t track = 0; IS_OK(result) && track < m_TrackCounts[game];
         track++) {
        for (size_t line = 0; IS_OK(result) && line < MUSIC_ROOM_COMMENT_LINES;
             line++) {
            const size_t index = track * MUSIC_ROOM_COMMENT_LINES + line;
            uint8_t *const text = bytes + index * M_LINE_SIZE;
            FONTS_TEXT *const out = &assets->comments[game][track][line];
            result =
                M_Comment(font, overlay, track, line, text, allocator, out);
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
    MUST(FontAssets_LoadText(font, m_Up, allocator, &assets.up));
    MUST(FontAssets_LoadText(font, m_Down, allocator, &assets.down));
    for (uint8_t game = 0; game < MUSIC_ROOM_GAMES; game++) {
        assets.track_counts[game] = m_TrackCounts[game];
        MUST(FontAssets_LoadText(
            font, g_Strings[m_Games[game]], allocator, &assets.games[game]));
        for (size_t track = 0; track <= m_TrackCounts[game]; track++) {
            FONTS_TEXT *const choice = &assets.choices[game][track];
            const char *const text = g_Strings[m_Choices[game][track]];
            MUST(FontAssets_LoadText(font, text, allocator, choice));
        }
        MUST(M_Comments(files, font, allocator, game, &assets));
    }
    *out = assets;
    return OK;
}

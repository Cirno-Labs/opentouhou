#include "th02/assets/loaders/music_room.h"

#include "th02/assets/loaders/scripts.h"
#include "th02/display/video.h"
#include "th02/strings.h"

#include "core/base/utils.h"

static const STRING m_Tracks[MUSIC_ROOM_TRACK_COUNT] = {
    STRING_MUSIC_ROOM_TRACK_1,  STRING_MUSIC_ROOM_TRACK_2,
    STRING_MUSIC_ROOM_TRACK_3,  STRING_MUSIC_ROOM_TRACK_4,
    STRING_MUSIC_ROOM_TRACK_5,  STRING_MUSIC_ROOM_TRACK_6,
    STRING_MUSIC_ROOM_TRACK_7,  STRING_MUSIC_ROOM_TRACK_8,
    STRING_MUSIC_ROOM_TRACK_9,  STRING_MUSIC_ROOM_TRACK_10,
    STRING_MUSIC_ROOM_TRACK_11, STRING_MUSIC_ROOM_TRACK_12,
    STRING_MUSIC_ROOM_TRACK_13, STRING_MUSIC_ROOM_TRACK_14,
    STRING_MUSIC_ROOM_TRACK_15,
};

// The blank row between the tracks and the choice that leaves the room.
static const char m_Blank[] = "           　　                 ";

RESULT MusicRoomAssets_Load(
    VFS *const files, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, MUSIC_ROOM_ASSETS *const assets)
{
    MUST(Pictures_LoadPicture(files, "op3.pi", allocator, &assets->background));
    FAIL_IF(
        assets->background.view.width != VIDEO_WIDTH
            || assets->background.view.height != VIDEO_HEIGHT,
        "op3.pi must be 640 by 400 pixels");
    for (size_t i = 0; i < ARRAY_SIZE(m_Tracks); i++) {
        MUST(FontAssets_LoadText(
            font, g_Strings[m_Tracks[i]], allocator, &assets->choices[i]));
    }
    FONTS_TEXT *const blank = &assets->choices[MUSIC_ROOM_TRACK_COUNT];
    MUST(FontAssets_LoadText(font, m_Blank, allocator, blank));
    const char *const quit = g_Strings[STRING_MUSIC_ROOM_QUIT];
    FONTS_TEXT *const quit_choice = &assets->choices[MUSIC_ROOM_QUIT];
    MUST(FontAssets_LoadText(font, quit, allocator, quit_choice));
    return Scripts_LoadMusicComments(
        files, font, allocator, MUSIC_ROOM_TRACK_COUNT,
        MUSIC_ROOM_COMMENT_LINES, &assets->comments[0][0]);
}

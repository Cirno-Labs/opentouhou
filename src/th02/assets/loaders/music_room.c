#include "th02/assets/loaders/music_room.h"

#include "th02/assets/loaders/scripts.h"
#include "th02/display/video.h"

#include "core/base/utils.h"

static const char *const m_MusicChoices[] = {
    "NO.1    東方封魔録　～浄土曼荼羅",
    "NO.2    　 博麗　～Eastern Wind ",
    "NO.3    　   End of Daylight　  ",
    "NO.4    　　　　　幻夢界　　　　",
    "NO.5    ひもろぎ、むらさきにもえ",
    "NO.6    　東方封魔録　～幽幻乱舞",
    "NO.7    　  She's in a temper!! ",
    "NO.8    　  　 やみのちから　　 ",
    "NO.9    　　　　死を賭して　　　",
    "NO.10    　  　 恋色マジック 　 ",
    "NO.11       Complete Darkness   ",
    "NO.12        　　遠野の森　　　 ",
    "NO.13       昔話わんだーらんど  ",
    "NO.14      　 エキストララブ    ",
    "NO.15      戦車むすめのみるゆめ ",
    // A blank row, then the choice that leaves the room.
    "           　　                 ",
    "           　　Ｑｕｉｔ         ",
};

RESULT MusicRoomAssets_Load(
    VFS *const files, const FONTS_GLYPH_LOADER *const font,
    const ALLOCATOR *const allocator, MUSIC_ROOM_ASSETS *const assets)
{
    MUST(Pictures_LoadPicture(files, "op3.pi", allocator, &assets->background));
    FAIL_IF(
        assets->background.view.width != VIDEO_WIDTH
            || assets->background.view.height != VIDEO_HEIGHT,
        "op3.pi must be 640 by 400 pixels");
    for (size_t i = 0; i < ARRAY_SIZE(m_MusicChoices); i++) {
        MUST(Fonts_LoadText(
            font, m_MusicChoices[i], allocator, &assets->choices[i]));
    }
    return Scripts_LoadMusicComments(
        files, font, allocator, MUSIC_ROOM_TRACK_COUNT,
        MUSIC_ROOM_COMMENT_LINES, &assets->comments[0][0]);
}

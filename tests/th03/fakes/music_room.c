#include "th03/assets/music_room.h"

#include <string.h>

RESULT MusicRoom_LoadAssets(
    VFS *const files, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, MUSIC_ROOM_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    out->background.width = 640;
    out->background.height = 400;
    out->background.pixels = Allocator_Alloc(allocator, 640 * 400);
    memset(out->background.pixels, 8, 640 * 400);
    return OK;
}

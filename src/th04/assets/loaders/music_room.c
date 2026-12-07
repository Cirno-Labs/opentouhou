#include "th04/assets/loaders/music_room.h"

#include "th04/assets/loaders/pictures.h"
#include "th04/audio.h"
#include "th04/display/draw.h"
#include "th04/display/text.h"
#include "th04/display/video.h"

#include "core/base/assert.h"
#include "core/base/cp932.h"
#include "pc98/zun/palette.h"
#include "pc98/zun/random.h"

#include <string.h>

static const char *const m_Choices[] = {
    "No.1   幻想郷  ～ Lotus Land Story", "No.2         Witching Dream       ",
    "No.3         Selene's light       ", "No.4  装飾戦　～ Decoration Battle",
    "No.5        Break the Sabbath     ", "No.6   紅響曲  ～ Scarlet Phoneme ",
    "No.7           Bad Apple!!        ", "No.8    霊戦　～ Perdition crisis ",
    "No.9        アリスマエステラ      ", "No.10   少女綺想曲　～ Capriccio  ",
    "No.11  星の器　～ Casket of Star  ", "No.12          Lotus Love         ",
    "No.13 眠れる恐怖 ～Sleeping Terror", "No.14          Dream Land         ",
    "No.15   幽夢　～ Inanimate Dream  ", "No.16     禁じざるをえない遊戯    ",
    "No.17 メイド幻想　～ Icemilk Magic", "No.18  かわいい悪魔　～ Innocence ",
    "No.19             Days            ", "No.20           Peaceful          ",
    "No.21        Arcadian Dream       ", "No.22          幻想の住人         ",
    "                                  ", "            　　Ｑｕｉｔ          ",
};

static RESULT M_Comments(
    VFS *const files, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, MUSIC_ROOM_ASSETS *const assets)
{
    READER reader;
    MUST(Vfs_Open(files, "op/_music.txt", VFS_STREAM, &reader));
    uint8_t bytes[MUSIC_ROOM_TRACK_COUNT * MUSIC_ROOM_COMMENT_LINES * 40];
    Reader_ReadBytes(&reader, bytes, sizeof(bytes));
    const RESULT read = Reader_Result(&reader);
    Reader_Close(&reader);
    MUST(read);
    for (size_t track = 0; track < MUSIC_ROOM_TRACK_COUNT; track++) {
        for (size_t line = 0; line < MUSIC_ROOM_COMMENT_LINES; line++) {
            uint8_t *const text =
                bytes + (track * MUSIC_ROOM_COMMENT_LINES + line) * 40;
            text[38] = 0;
            if (text[0] == 0 || (line != 0 && text[0] == ';')) {
                continue;
            }
            char *utf8;
            MUST(Cp932_Decode(
                (const char *)text, strlen((const char *)text), &utf8));
            const RESULT loaded = FontAssets_LoadText(
                font, utf8, allocator, &assets->comments[track][line]);
            Mem_Free(utf8);
            MUST(loaded);
        }
    }
    return OK;
}

RESULT MusicRoomAssets_Load(
    VFS *const files, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, MUSIC_ROOM_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    MUSIC_ROOM_ASSETS assets = {};
    MUST(Pictures_Load(files, "op/music.pi", allocator, &assets.background));
    FAIL_IF(
        assets.background.width != VIDEO_WIDTH
            || assets.background.height != VIDEO_HEIGHT,
        "Music Room background must be 640 by 400");
    for (size_t i = 0; i < ARRAY_SIZE(m_Choices); i++) {
        MUST(FontAssets_LoadText(
            font, m_Choices[i], allocator, &assets.choices[i]));
    }
    MUST(M_Comments(files, font, allocator, &assets));
    *out = assets;
    return OK;
}

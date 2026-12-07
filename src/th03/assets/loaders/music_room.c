#include "th03/assets/loaders/music_room.h"

#include "th03/assets/loaders/pictures.h"

#include "core/base/cp932.h"
#include "core/base/memory.h"
#include "core/base/utils.h"

#include <string.h>

static const char *const m_Choices[] = {
    "NO.1     　夢は時空を越えて     ", "NO.2    　 　 Selection         ",
    "NO.3          東方妖恋談        ", "NO.4        Reincarnation       ",
    "NO.5          Dim. Dream        ", "NO.6   Tabula rasa　～空白少女  ",
    "NO.7   　  Maniacal Princess    ", "NO.8      夢消失  ～Lost Dream  ",
    "NO.9     夢幻遊戯  ～Dream War  ", "NO.10  魔法決戦！～Fight it out!",
    "NO.11    　 Sailor of Time      ", "NO.12     Strawberry Crisis!!   ",
    "NO.13      非統一魔法世界論     ", "NO.14        　魔法鐘愛         ",
    "NO.15        　久遠の夢         ", "NO.16        東方の青い空       ",
    "NO.17         永遠の満月        ", "NO.18       Maple Dream...      ",
    "NO.19         霊人の休日        ", "           　　                 ",
    "           　　Ｑｕｉｔ         ",
};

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
    for (size_t i = 0; i < ARRAY_SIZE(m_Choices); i++) {
        MUST(FontAssets_LoadText(
            font, m_Choices[i], allocator, &out->choices[i]));
    }
    READER reader;
    MUST(Vfs_Open(files, "MUSIC.TXT", VFS_STREAM, &reader));
    const RESULT result = M_Comments(&reader, font, allocator, out);
    Reader_Close(&reader);
    return result;
}

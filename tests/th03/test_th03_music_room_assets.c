#include "tests/test.h"
#include "tests/test_dir.h"
#include "th03/assets/loaders/pictures.h"
#include "th03/scenes/music_room.h"

#include "core/base/arena.h"

#include <string.h>

static size_t m_Texts;
static int32_t m_Width;
static bool m_Short;

RESULT Pictures_Load(
    VFS *const files, const char *const name, const ALLOCATOR *const allocator,
    PI_IMAGE *const out)
{
    CHECK_EQ_STR(name, "OP3.PI");
    memset(out, 0, sizeof(*out));
    out->width = m_Width;
    out->height = 400;
    return OK;
}

RESULT Fonts_LoadText(
    const TEXT_FONT *const font, const char *const text,
    const ALLOCATOR *const allocator, FONTS_TEXT *const out)
{
    if (m_Texts == 0) {
        CHECK(strstr(text, "夢は時空を越えて") != nullptr);
    } else if (m_Texts == MUSIC_ROOM_QUIT) {
        CHECK(strstr(text, "Ｑｕｉｔ") != nullptr);
    } else if (m_Texts > MUSIC_ROOM_QUIT) {
        CHECK_EQ_INT(strlen(text), m_Short ? 9 : 43);
        CHECK_EQ_INT(memcmp(text, "日本語", 9), 0);
        CHECK(strchr(text, '\r') == nullptr);
        CHECK(strchr(text, '\n') == nullptr);
    }
    memset(out, 0, sizeof(*out));
    m_Texts++;
    return OK;
}

static void M_Load(const uint8_t invalid)
{
    char *const directory = TestDir_Prepare("comments");
    char *const path = TestDir_Join(directory, "MUSIC.TXT");
    const size_t size = MUSIC_ROOM_TRACK_COUNT * MUSIC_ROOM_COMMENT_LINES * 42;
    uint8_t *const bytes = Mem_Alloc(size);
    memset(bytes, ' ', size);
    const uint8_t japanese[] = { 0x93, 0xfa, 0x96, 0x7b, 0x8c, 0xea };
    for (size_t at = 0; at < size; at += 42) {
        memcpy(bytes + at, japanese, sizeof(japanese));
        bytes[at + 40] = '\r';
        bytes[at + 41] = '\n';
        if (invalid == 3) {
            bytes[at + 6] = 0;
        }
    }
    if (invalid == 2) {
        bytes[39] = 0x81;
    }
    TestDir_Write(path, bytes, size - (invalid == 1 ? 1 : 0));
    Mem_Free(bytes);
    VFS *const files = Vfs_Create(&g_HeapAllocator);
    CHECK(Result_Ignore(Vfs_MountDir(files, "", directory, 0, false)));
    ARENA arena;
    Arena_Init(&arena, "Music Room assets", 2 * 1024 * 1024);
    MUSIC_ROOM_ASSETS assets;
    m_Texts = 0;
    m_Width = invalid == 4 ? 320 : 640;
    m_Short = invalid == 3;
    const bool loaded = Result_Ignore(
        MusicRoom_Load(files, nullptr, Arena_Allocator(&arena), &assets));
    CHECK_EQ_INT(loaded, invalid == 0 || invalid == 3);
    if (loaded) {
        CHECK_EQ_INT(m_Texts, 21 + 380);
    }
    Vfs_Destroy(files);
    Arena_Free(&arena);
    Mem_Free(path);
    Mem_Free(directory);
}

TEST(loads_unicode_choices_and_fixed_width_comment_records)
{
    M_Load(0);
    M_Load(3);
}

TEST(rejects_truncated_records_invalid_text_and_picture_geometry)
{
    M_Load(1);
    M_Load(2);
    M_Load(4);
}

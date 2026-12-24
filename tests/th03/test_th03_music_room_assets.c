#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th03/fakes/font_assets.h"
#include "tests/th03/fakes/pictures.h"
#include "th03/assets/loaders/music_room.h"

#include "core/base/arena.h"

#include <string.h>

// Checks the texts the load passed to the fonts: the title, the quit
// choice, then comment lines without line breaks.
static void M_CheckTexts(const bool short_lines)
{
    for (size_t i = 0; i < fake_Fonts.text_count && i < FAKE_MAX_TEXTS; i++) {
        const char *const text = fake_Fonts.texts[i];
        if (i == 0) {
            CHECK(strstr(text, "夢は時空を越えて") != nullptr);
        } else if (i == MUSIC_ROOM_QUIT) {
            CHECK(strstr(text, "Ｑｕｉｔ") != nullptr);
        } else if (i > MUSIC_ROOM_QUIT) {
            CHECK_EQ_INT(strlen(text), short_lines ? 9 : 43);
            CHECK_EQ_INT(memcmp(text, "日本語", 9), 0);
            CHECK(strchr(text, '\r') == nullptr);
            CHECK(strchr(text, '\n') == nullptr);
        }
    }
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
    Arena_Create(&arena, "Music Room assets", 2 * 1024 * 1024);
    MUSIC_ROOM_ASSETS assets;
    memset(&fake_Fonts, 0, sizeof(fake_Fonts));
    memset(&fake_Pictures, 0, sizeof(fake_Pictures));
    fake_Pictures.width = invalid == 4 ? 320 : 640;
    fake_Pictures.height = 400;
    const bool loaded = Result_Ignore(
        MusicRoomAssets_Load(files, nullptr, Arena_Allocator(&arena), &assets));
    CHECK_EQ_INT(loaded, invalid == 0 || invalid == 3);
    if (loaded) {
        CHECK_EQ_INT(fake_Fonts.text_count, 21 + 380);
    }
    M_CheckTexts(invalid == 3);
    if (fake_Pictures.loads > 0) {
        CHECK_EQ_STR(fake_Pictures.path, "OP3.PI");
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

TEST(overlay_replaces_a_comment_line_even_an_empty_one)
{
    char *const directory = TestDir_Prepare("comment-overlay");
    char *const path = TestDir_Join(directory, "MUSIC.TXT");
    char *const lines = TestDir_Join(directory, "MUSIC.TXT.lines");
    const size_t size = MUSIC_ROOM_TRACK_COUNT * MUSIC_ROOM_COMMENT_LINES * 42;
    uint8_t *const bytes = Mem_AllocZ(size);
    TestDir_Write(path, bytes, size);
    Mem_Free(bytes);
    static const char overlay[] = "0.1\tA dream\n";
    TestDir_Write(lines, overlay, strlen(overlay));
    VFS *const files = Vfs_Create(&g_HeapAllocator);
    CHECK(Result_Ignore(Vfs_MountDir(files, "", directory, 0, false)));
    ARENA arena;
    Arena_Create(&arena, "Music Room assets", 2 * 1024 * 1024);
    MUSIC_ROOM_ASSETS assets;
    memset(&fake_Fonts, 0, sizeof(fake_Fonts));
    memset(&fake_Pictures, 0, sizeof(fake_Pictures));
    fake_Pictures.width = 640;
    fake_Pictures.height = 400;
    CHECK(Result_Log(
        MusicRoomAssets_Load(files, nullptr, Arena_Allocator(&arena), &assets),
        LOG_LEVEL_ERROR));
    CHECK_EQ_INT(fake_Fonts.text_count, 22);
    CHECK_EQ_STR(fake_Fonts.texts[21], "A dream");
    Vfs_Destroy(files);
    Arena_Free(&arena);
    Mem_Free(lines);
    Mem_Free(path);
    Mem_Free(directory);
}

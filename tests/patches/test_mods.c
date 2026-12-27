#include "tests/patches/patch_builder.h"
#include "tests/stg/anm_builder.h"
#include "tests/test.h"

#include "core/base/memory.h"
#include "core/base/string.h"
#include "core/base/utils.h"
#include "core/image.h"
#include "core/ini.h"
#include "core/io/file.h"
#include "core/io/reader.h"
#include "core/mods.h"
#include "core/vfs.h"

#include <string.h>

// Holds a game folder with its own files below the mods: the test
// directory is the program folder of a portable installation, the game's
// files are in its "game" folder and the mods in its mods folder. Write
// the files before M_Mount.
typedef struct {
    char *dir;
    char *mods_dir;
    // Names the folder of the game's patches in the mods folder.
    char *game_dir;
    FOLDERS folders;
    INI *settings;
    VFS *files;
} M_GAME;

static void M_Begin(
    M_GAME *const game, const char *const name, const char *const game_id)
{
    game->dir = TestDir_Prepare(name);
    game->folders = (FOLDERS) {
        .mode = FOLDERS_PORTABLE,
        .program_dir = game->dir,
    };
    game->mods_dir = nullptr;
    CHECK(Result_Log(
        Mods_GetDir(&game->folders, &game->mods_dir), LOG_LEVEL_ERROR));
    game->game_dir = Str_Format("%s/%s", game->mods_dir, game_id);
    game->settings = nullptr;
    CHECK(Result_Log(
        Ini_Parse("", 0, &g_HeapAllocator, &game->settings), LOG_LEVEL_ERROR));
    char *const own = Str_Format("%s/game", game->dir);
    CHECK(Result_Log(File_MakeDir(own), LOG_LEVEL_ERROR));
    Mem_Free(own);
    game->files = Vfs_Create(&g_HeapAllocator);
}

// Mounts the game's own files, which are read here, opens the mods of
// game_id and mounts them over the files. Returns whether there are any.
static bool M_Mount(M_GAME *const game, const char *const game_id)
{
    char *const own = Str_Format("%s/game", game->dir);
    CHECK(Result_Log(
        Vfs_MountDir(game->files, "", own, 0, false), LOG_LEVEL_ERROR));
    Mem_Free(own);
    VFS_SOURCE *source = nullptr;
    CHECK(Result_Log(
        Mods_Open(
            game_id, &game->folders, game->settings, game->files, &source),
        LOG_LEVEL_ERROR));
    if (source == nullptr) {
        return false;
    }
    Vfs_MountSource(game->files, "", source, 1);
    return true;
}

static void M_End(M_GAME *const game)
{
    Vfs_Destroy(game->files);
    Ini_Free(game->settings);
    Mem_Free(game->game_dir);
    Mem_Free(game->mods_dir);
    Mem_Free(game->dir);
}

// Returns the bytes of the file at path of the game, with a NUL after them,
// and sets *size to their number. Mem_Free releases them.
static char *M_Read(
    const M_GAME *const game, const char *const path, size_t *const size)
{
    READER reader;
    if (!Result_Log(
            Vfs_Open(game->files, path, VFS_IN_MEMORY, &reader),
            LOG_LEVEL_ERROR)) {
        TEST_FAIL("cannot open %s", path);
    }
    *size = Reader_Remaining(&reader);
    char *const text = Mem_AllocZ(*size + 1);
    Reader_ReadBytes(&reader, text, *size);
    CHECK(Result_Log(Reader_Result(&reader), LOG_LEVEL_ERROR));
    Reader_Close(&reader);
    return text;
}

// Returns a PNG of width x height pixels, given as RGBA bytes, of *size
// bytes. Mem_Free releases it.
static uint8_t *M_EncodePng(
    const int32_t width, const int32_t height, const uint8_t *const pixels,
    size_t *const size)
{
    IMAGE image = Image_Create(width, height, &g_HeapAllocator);
    memcpy(image.pixels, pixels, (size_t)width * (size_t)height * 4);
    WRITER writer;
    Writer_OpenBuffer(&writer, &g_HeapAllocator, nullptr);
    Image_EncodePng(&image, &writer);
    Image_Free(&image);
    uint8_t *const bytes = Writer_TakeBuffer(&writer, size);
    Result_Ignore(Writer_Close(&writer));
    return bytes;
}

// Writes a PNG of width x height pixels, given as RGBA bytes, to path
// below the folder of the game in the mods folder.
static void M_WritePng(
    const M_GAME *const game, const char *const path, const int32_t width,
    const int32_t height, const uint8_t *const pixels)
{
    size_t size = 0;
    uint8_t *const bytes = M_EncodePng(width, height, pixels, &size);
    PatchBuilder_Write(game->game_dir, path, "");
    char *const full = Str_Format("%s/%s", game->game_dir, path);
    TestDir_Write(full, bytes, size);
    Mem_Free(full);
    Mem_Free(bytes);
}

TEST(a_game_without_patches_has_no_mods)
{
    M_GAME game;
    M_Begin(&game, "no_mods", "th06");
    CHECK(!M_Mount(&game, "th06"));
    M_End(&game);
}

TEST(the_font_files_of_the_patches_are_served_under_opentouhou_fonts)
{
    M_GAME game;
    M_Begin(&game, "fonts", "th06");
    PatchBuilder_AddPatch(game.game_dir, "one", "fonts = fonts/ui.ttf\n");
    PatchBuilder_Write(game.game_dir, "one/fonts/ui.ttf", "ttf");
    CHECK(M_Mount(&game, "th06"));
    size_t size = 0;
    char *const text = M_Read(&game, "opentouhou/fonts/ui.ttf", &size);
    CHECK_EQ_STR(text, "ttf");
    Mem_Free(text);
    CHECK(!Vfs_Exists(game.files, "opentouhou/fonts/gone.ttf"));
    M_End(&game);
}

// Checks that the file at path of the game holds text.
static void M_CheckFile(
    const M_GAME *const game, const char *const path, const char *const text)
{
    size_t size = 0;
    char *const read = M_Read(game, path, &size);
    CHECK_EQ_STR(read, text);
    Mem_Free(read);
}

// Writes the ANM file of one entry to root/path.
static void M_WriteAnm(
    const char *const root, const char *const path,
    const ANM_BUILDER_ENTRY *const entry)
{
    size_t size = 0;
    uint8_t *const bytes = AnmBuilder_Build(entry, 1, &size);
    PatchBuilder_Write(root, path, "");
    char *const full = Str_Format("%s/%s", root, path);
    TestDir_Write(full, bytes, size);
    Mem_Free(full);
    Mem_Free(bytes);
}

// Checks that the ANM file at path of the game is the one of entry, with
// expected as the pixels of its image.
static void M_CheckAnm(
    const M_GAME *const game, const char *const path,
    const ANM_BUILDER_ENTRY *const entry, const uint8_t *const expected)
{
    ANM_BUILDER_ENTRY patched = *entry;
    patched.pixels = expected;
    size_t expected_size = 0;
    uint8_t *const bytes = AnmBuilder_Build(&patched, 1, &expected_size);
    size_t size = 0;
    char *const served = M_Read(game, path, &size);
    CHECK_EQ_INT((int32_t)size, (int32_t)expected_size);
    const size_t at = AnmBuilder_GetPixelsOffset(entry);
    for (size_t i = 0; i < entry->pixels_size && size == expected_size; i++) {
        CHECK_EQ_INT((uint8_t)served[at + i], expected[i]);
    }
    CHECK(size == expected_size && memcmp(served, bytes, size) == 0);
    Mem_Free(served);
    Mem_Free(bytes);
}

static const ANM_BUILDER_SPRITE m_Sprites[] = {
    { 0.0f, 0.0f, 2.0f, 1.0f },
    { 2.0f, 0.0f, 2.0f, 1.0f },
};

static const uint8_t m_Pixels[4 * 4] = {};

// Describes an ANM file of two sprites of two pixels, in an image that is
// clear.
static const ANM_BUILDER_ENTRY m_Entry = {
    .sprites = m_Sprites,
    .sprite_count = ARRAY_SIZE(m_Sprites),
    .name = "data/ascii/ascii.png",
    .format = 1,
    .width = 4,
    .height = 1,
    .pixels = m_Pixels,
    .pixels_size = sizeof(m_Pixels),
};

TEST(the_images_of_the_patches_lie_over_an_embedded_image_in_needs_order)
{
    M_GAME game;
    M_Begin(&game, "images", "th08");
    M_WriteAnm(game.dir, "game/data/ascii/ascii.anm", &m_Entry);
    PatchBuilder_AddPatch(game.game_dir, "two", "");
    PatchBuilder_AddPatch(game.game_dir, "one", "needs = two\n");
    // The lower image: a faint shadow and white in the first sprite, red
    // and clear white in the second.
    static const uint8_t below[] = {
        0, 0, 0, 17, 255, 255, 255, 255, 255, 0, 0, 255, 255, 255, 255, 0,
    };
    // The upper one: clear blue and blue in the first sprite, and clear in
    // the second.
    static const uint8_t above[] = {
        0, 0, 255, 0, 0, 0, 255, 255, 0, 0, 0, 0, 0, 0, 0, 0,
    };
    M_WritePng(&game, "two/th08/data/ascii/ascii.png", 4, 1, below);
    M_WritePng(&game, "one/th08/data/ascii/ascii.png", 4, 1, above);
    CHECK(M_Mount(&game, "th08"));
    // The first sprite is the upper image's alone, without the shadow and
    // with blue under its clear pixel; the second stays the lower one's,
    // with white under its clear pixel. The pixels are B, G, R, A.
    static const uint8_t expected[] = {
        255, 0, 0, 0, 255, 0, 0, 255, 0, 0, 255, 255, 255, 255, 255, 0,
    };
    M_CheckAnm(&game, "data/ascii/ascii.anm", &m_Entry, expected);
    M_End(&game);
}

TEST(an_image_lies_over_the_embedded_image_by_its_archive_name)
{
    M_GAME game;
    M_Begin(&game, "image_name", "th08");
    M_WriteAnm(game.dir, "game/data/ascii/ascii.anm", &m_Entry);
    PatchBuilder_AddPatch(game.game_dir, "one", "");
    static const uint8_t image[] = {
        1, 2, 3, 255, 4, 5, 6, 255, 0, 0, 0, 0, 0, 0, 0, 0,
    };
    M_WritePng(&game, "one/th08/ascii.png", 4, 1, image);
    CHECK(M_Mount(&game, "th08"));
    static const uint8_t expected[] = {
        3, 2, 1, 255, 6, 5, 4, 255, 0, 0, 0, 0, 0, 0, 0, 0,
    };
    M_CheckAnm(&game, "data/ascii/ascii.anm", &m_Entry, expected);
    M_End(&game);
}

TEST(the_anm_file_of_a_patch_replaces_the_game_s)
{
    M_GAME game;
    M_Begin(&game, "image_anm", "th08");
    M_WriteAnm(game.dir, "game/data/title/title.anm", &m_Entry);
    PatchBuilder_AddPatch(game.game_dir, "one", "");
    static const uint8_t own[] = {
        7, 7, 7, 255, 8, 8, 8, 255, 0, 0, 0, 0, 0, 0, 0, 0,
    };
    ANM_BUILDER_ENTRY patched = m_Entry;
    patched.pixels = own;
    M_WriteAnm(game.game_dir, "one/th08/data/title/title.anm", &patched);
    static const uint8_t image[] = {
        0, 0, 0, 0, 0, 0, 0, 0, 1, 2, 3, 255, 4, 5, 6, 255,
    };
    M_WritePng(&game, "one/th08/data/ascii/ascii.png", 4, 1, image);
    CHECK(M_Mount(&game, "th08"));
    static const uint8_t expected[] = {
        7, 7, 7, 255, 8, 8, 8, 255, 3, 2, 1, 255, 6, 5, 4, 255,
    };
    M_CheckAnm(&game, "data/title/title.anm", &m_Entry, expected);
    M_End(&game);
}

TEST(the_edits_of_every_patch_apply_to_an_anm_file)
{
    M_GAME game;
    M_Begin(&game, "image_edits", "th08");
    M_WriteAnm(game.dir, "game/data/title/title.anm", &m_Entry);
    PatchBuilder_AddPatch(game.game_dir, "one", "");
    PatchBuilder_AddPatch(game.game_dir, "two", "needs = one");
    PatchBuilder_Write(
        game.game_dir, "one/th08/anm/title.toml",
        "[sprites]\n0 = [9, 9, 9, 9]\n1 = [0, 0, 4, 1]\n");
    PatchBuilder_Write(
        game.game_dir, "two/th08/anm/title.toml",
        "[sprites]\n0 = [1, 0, 1, 1]\n");
    CHECK(M_Mount(&game, "th08"));
    static const ANM_BUILDER_SPRITE sprites[] = {
        { 1.0f, 0.0f, 1.0f, 1.0f },
        { 0.0f, 0.0f, 4.0f, 1.0f },
    };
    ANM_BUILDER_ENTRY edited = m_Entry;
    edited.sprites = sprites;
    M_CheckAnm(&game, "data/title/title.anm", &edited, m_Pixels);
    M_End(&game);
}

TEST(an_anm_file_without_images_of_the_patches_is_the_game_s)
{
    M_GAME game;
    M_Begin(&game, "image_none", "th08");
    M_WriteAnm(game.dir, "game/data/ascii/ascii.anm", &m_Entry);
    PatchBuilder_Write(game.dir, "game/data/ascii/loading.anm", "no ANM file");
    PatchBuilder_AddPatch(game.game_dir, "one", "");
    CHECK(M_Mount(&game, "th08"));
    M_CheckAnm(&game, "data/ascii/ascii.anm", &m_Entry, m_Pixels);
    M_CheckFile(&game, "data/ascii/loading.anm", "no ANM file");
    CHECK(!Vfs_Exists(game.files, "data/ascii/none.anm"));
    M_End(&game);
}

// Mounts the game's own files and the patches ids of the mods folder over
// them. Returns whether the patches open.
static bool M_MountStack(M_GAME *const game, const char *const ids)
{
    char *const own = Str_Format("%s/game", game->dir);
    CHECK(Result_Log(
        Vfs_MountDir(game->files, "", own, 0, false), LOG_LEVEL_ERROR));
    Mem_Free(own);
    VFS_SOURCE *source = nullptr;
    const RESULT opened =
        Mods_OpenStack("th06", game->mods_dir, ids, game->files, &source);
    if (!Result_Log(opened, LOG_LEVEL_INFO)) {
        return false;
    }
    Vfs_MountSource(game->files, "", source, 1);
    return true;
}

TEST(a_stack_loads_the_named_patches_and_their_dependencies_only)
{
    M_GAME game;
    M_Begin(&game, "stack_only", "th06");
    PatchBuilder_AddPatch(game.game_dir, "base", "");
    PatchBuilder_AddPatch(game.game_dir, "tl", "needs = base\n");
    PatchBuilder_AddPatch(game.game_dir, "other", "");
    PatchBuilder_Write(game.game_dir, "base/th06/base.txt", "base");
    PatchBuilder_Write(game.game_dir, "tl/th06/tl.txt", "tl");
    PatchBuilder_Write(game.game_dir, "other/th06/other.txt", "other");
    CHECK(M_MountStack(&game, "tl"));
    M_CheckFile(&game, "tl.txt", "tl");
    M_CheckFile(&game, "base.txt", "base");
    CHECK(!Vfs_Exists(game.files, "other.txt"));
    M_End(&game);
}

// Appends the text of file to the string *user.
static RESULT M_AppendCopy(
    void *const user, [[maybe_unused]] const char *const source_name,
    READER *const file)
{
    char **const texts = user;
    const size_t size = Reader_Remaining(file);
    char *const longer = Str_Format(
        "%s%.*s;", *texts, (int)size, (const char *)Reader_Borrow(file, size));
    Mem_Free(*texts);
    *texts = longer;
    return Reader_Result(file);
}

TEST(each_patch_of_a_stack_gives_its_copy_of_a_file_from_the_lowest)
{
    M_GAME game;
    M_Begin(&game, "stack_copies", "th06");
    PatchBuilder_AddPatch(game.game_dir, "base", "");
    PatchBuilder_AddPatch(game.game_dir, "tl", "needs = base\n");
    PatchBuilder_Write(game.game_dir, "base/th06/strings.toml", "base");
    PatchBuilder_Write(game.game_dir, "tl/th06/strings.toml", "tl");
    CHECK(M_MountStack(&game, "tl"));
    char *texts = Str_Dup("");
    CHECK(Result_Log(
        Vfs_OpenEach(
            game.files, "strings.toml", VFS_IN_MEMORY, M_AppendCopy, &texts),
        LOG_LEVEL_ERROR));
    CHECK_EQ_STR(texts, "base;tl;");
    Mem_Free(texts);
    M_End(&game);
}

TEST(a_stack_with_a_missing_patch_fails)
{
    M_GAME game;
    M_Begin(&game, "stack_missing", "th06");
    PatchBuilder_AddPatch(game.game_dir, "tl", "");
    CHECK(!M_MountStack(&game, "tl,gone"));
    M_End(&game);
}

#include "tests/patches/patch_builder.h"
#include "tests/test.h"
#include "tests/thcrap/anm_builder.h"
#include "tests/thcrap/msg09_fixture.h"

#include "core/base/arena.h"
#include "core/base/memory.h"
#include "core/base/string.h"
#include "core/base/utils.h"
#include "core/engine_file.h"
#include "core/image.h"
#include "core/ini.h"
#include "core/io/file.h"
#include "core/io/reader.h"
#include "core/io/writer.h"
#include "core/json.h"
#include "core/mods.h"
#include "core/text/translation.h"
#include "core/vfs.h"
#include "stg/msg.h"

#include <string.h>

static const uint8_t m_Msg09Fixture[] = { MSG09_FIXTURE_BYTES };

// A th10 script of one text instruction, "a" in its encoding, a wait of
// 60 frames and the end: of a dialogue file, opcodes 16 and 10, and of an
// ending file, opcodes 3 and 5.
// clang-format off
#define M_TH10_SCRIPT(text_op, wait_op) \
    1, 0, 0, 0, 12, 0, 0, 0, 0, 0, 0, 0, \
    10, 0, text_op, 2, 0x16, 0x7e, \
    10, 0, wait_op, 4, 60, 0, 0, 0, \
    20, 0, 0, 0
// clang-format on

static const uint8_t m_Th10Dialogue[] = { M_TH10_SCRIPT(16, 10) };
static const uint8_t m_Th10Ending[] = { M_TH10_SCRIPT(3, 5) };

// Holds a game folder with its own files below the mods: the test
// directory is the program folder of a portable installation, the game's
// files are in its "game" folder and the mods in its mods folder. Write
// the files before M_Mount.
typedef struct {
    char *dir;
    char *mods_dir;
    FOLDERS folders;
    INI *settings;
    VFS *files;
} M_GAME;

static void M_Begin(M_GAME *const game, const char *const name)
{
    game->dir = TestDir_Prepare(name);
    game->folders = (FOLDERS) {
        .mode = FOLDERS_PORTABLE,
        .program_dir = game->dir,
    };
    game->mods_dir = nullptr;
    CHECK(Result_Log(
        Mods_GetDir(&game->folders, &game->mods_dir), LOG_LEVEL_ERROR));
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
// below the mods folder.
static void M_WritePng(
    const M_GAME *const game, const char *const path, const int32_t width,
    const int32_t height, const uint8_t *const pixels)
{
    size_t size = 0;
    uint8_t *const bytes = M_EncodePng(width, height, pixels, &size);
    PatchBuilder_Write(game->mods_dir, path, "");
    char *const full = Str_Format("%s/%s", game->mods_dir, path);
    TestDir_Write(full, bytes, size);
    Mem_Free(full);
    Mem_Free(bytes);
}

TEST(a_game_without_patches_has_no_mods)
{
    M_GAME game;
    M_Begin(&game, "no_mods");
    CHECK(!M_Mount(&game, "th06"));
    M_End(&game);
}

TEST(the_mods_give_the_engine_config_file)
{
    M_GAME game;
    M_Begin(&game, "engine_file");
    PatchBuilder_AddPatch(game.mods_dir, "one", "");
    CHECK(M_Mount(&game, "th06"));
    CHECK(Vfs_Exists(game.files, ENGINE_FILE_PATH));
    M_End(&game);
}

TEST(the_font_files_of_the_patches_are_served_under_opentouhou_fonts)
{
    M_GAME game;
    M_Begin(&game, "fonts");
    PatchBuilder_AddPatch(game.mods_dir, "one", "fonts = UI.ttf\n");
    PatchBuilder_Write(game.mods_dir, "one/ui.ttf", "ttf");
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

TEST(the_images_of_the_patches_lie_over_an_embedded_image_in_turn)
{
    M_GAME game;
    M_Begin(&game, "images");
    M_WriteAnm(game.dir, "game/data/ascii/ascii.anm", &m_Entry);
    PatchBuilder_AddPatch(game.mods_dir, "one", "");
    PatchBuilder_AddPatch(game.mods_dir, "two", "");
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
    M_WritePng(&game, "one/th08/data/ascii/ascii.png", 4, 1, below);
    M_WritePng(&game, "two/th08/data/ascii/ascii.png", 4, 1, above);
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
    M_Begin(&game, "image_name");
    M_WriteAnm(game.dir, "game/data/ascii/ascii.anm", &m_Entry);
    PatchBuilder_AddPatch(game.mods_dir, "one", "");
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

TEST(the_images_lie_over_the_anm_file_of_a_patch)
{
    M_GAME game;
    M_Begin(&game, "image_anm");
    PatchBuilder_Write(game.dir, "game/data/title/title.anm", "game");
    PatchBuilder_AddPatch(game.mods_dir, "one", "");
    M_WriteAnm(game.mods_dir, "one/th08/data/title/title.anm", &m_Entry);
    static const uint8_t image[] = {
        0, 0, 0, 0, 0, 0, 0, 0, 1, 2, 3, 255, 4, 5, 6, 255,
    };
    M_WritePng(&game, "one/th08/data/ascii/ascii.png", 4, 1, image);
    CHECK(M_Mount(&game, "th08"));
    static const uint8_t expected[] = {
        0, 0, 0, 0, 0, 0, 0, 0, 3, 2, 1, 255, 6, 5, 4, 255,
    };
    M_CheckAnm(&game, "data/title/title.anm", &m_Entry, expected);
    M_End(&game);
}

TEST(an_anm_file_without_images_of_the_patches_is_the_game_s)
{
    M_GAME game;
    M_Begin(&game, "image_none");
    M_WriteAnm(game.dir, "game/data/ascii/ascii.anm", &m_Entry);
    PatchBuilder_Write(game.dir, "game/data/ascii/loading.anm", "no ANM file");
    PatchBuilder_AddPatch(game.mods_dir, "one", "");
    CHECK(M_Mount(&game, "th08"));
    M_CheckAnm(&game, "data/ascii/ascii.anm", &m_Entry, m_Pixels);
    M_CheckFile(&game, "data/ascii/loading.anm", "no ANM file");
    CHECK(!Vfs_Exists(game.files, "data/ascii/none.anm"));
    M_End(&game);
}

TEST(an_ending_jdiff_replaces_the_lines_whole)
{
    M_GAME game;
    M_Begin(&game, "ending");
    PatchBuilder_Write(game.dir, "game/data/end00.end", "A1\r\nA2\r\n@z\r\n");
    PatchBuilder_AddPatch(game.mods_dir, "one", "");
    PatchBuilder_Write(
        game.mods_dir, "one/th06/end00.end.jdiff",
        "{'0': {lines: ['The quick brown fox jumps over the lazy dog']}}");
    CHECK(M_Mount(&game, "th06"));
    M_CheckFile(
        &game, "data/end00.end",
        "The quick brown fox jumps over the lazy dog\r\n@z\r\n");
    M_End(&game);
}

TEST(a_patch_file_replaces_the_game_s_file_unless_it_is_ignored)
{
    M_GAME game;
    M_Begin(&game, "replace");
    PatchBuilder_Write(game.dir, "game/data/end00.end", "game");
    PatchBuilder_Write(game.dir, "game/data/eff01.anm", "game");
    PatchBuilder_AddPatch(game.mods_dir, "one", "");
    PatchBuilder_Write(game.mods_dir, "one/th06/end00.end", "patched");
    PatchBuilder_Write(game.mods_dir, "one/th06/front.anm", "patched");
    PatchBuilder_Write(game.mods_dir, "one/th06/eff01.anm", "patched");
    CHECK(M_Mount(&game, "th06"));
    M_CheckFile(&game, "data/end00.end", "patched");
    M_CheckFile(&game, "data/front.anm", "patched");
    M_CheckFile(&game, "data/eff01.anm", "game");
    M_End(&game);
}

TEST(a_patch_file_replaces_the_game_s_file_by_its_path)
{
    M_GAME game;
    M_Begin(&game, "replace_path");
    PatchBuilder_Write(game.dir, "game/data/end00.end", "game");
    PatchBuilder_Write(game.dir, "game/data/eff01.anm", "game");
    PatchBuilder_AddPatch(game.mods_dir, "one", "");
    PatchBuilder_Write(game.mods_dir, "one/th07/data/end00.end", "patched");
    PatchBuilder_Write(game.mods_dir, "one/th07/data/eff01.anm", "patched");
    CHECK(M_Mount(&game, "th07"));
    M_CheckFile(&game, "data/end00.end", "patched");
    M_CheckFile(&game, "data/eff01.anm", "game");
    CHECK(!Vfs_Exists(game.files, "end00.end"));
    M_End(&game);
}

TEST(a_patch_file_replaces_a_nested_path_by_its_archive_name)
{
    // thcrap's lang_en ships data/title/th07logo.jpg flat, as "th07logo.jpg",
    // since that is the name th07.dat itself stores it by.
    M_GAME game;
    M_Begin(&game, "replace_nested");
    PatchBuilder_AddPatch(game.mods_dir, "one", "");
    PatchBuilder_Write(game.mods_dir, "one/th07/th07logo.jpg", "patched");
    PatchBuilder_Write(game.mods_dir, "one/th09/title00.png", "patched");
    CHECK(M_Mount(&game, "th07"));
    M_CheckFile(&game, "data/title/th07logo.jpg", "patched");
    M_End(&game);
    M_Begin(&game, "replace_nested_th09");
    PatchBuilder_AddPatch(game.mods_dir, "one", "");
    PatchBuilder_Write(game.mods_dir, "one/th09/title00.png", "patched");
    CHECK(M_Mount(&game, "th09"));
    M_CheckFile(&game, "title/title00.png", "patched");
    CHECK(!Vfs_Exists(game.files, "title/title01.png"));
    M_End(&game);
}

TEST(a_dialogue_jdiff_is_found_by_its_archive_name)
{
    M_GAME game;
    M_Begin(&game, "msg_jdiff");
    char line[] = "a";
    MSG_INSTR instrs[] = {
        { .time = 10, .opcode = MSG_OP_LINE, .text = line },
        { .time = 10, .opcode = MSG_OP_END },
    };
    MSG_SCRIPT script = { .instrs = instrs, .count = ARRAY_SIZE(instrs) };
    const MSG_FILE original = { .scripts = &script, .count = 1 };
    const MSG_LIMITS limits = {
        .last_op = UINT8_MAX,
        .song_count = INT32_MAX,
        .side_count = INT16_MAX,
        .interrupt_count = INT16_MAX,
    };
    WRITER writer;
    Writer_OpenBuffer(&writer, &g_HeapAllocator, "msg1.dat");
    Msg_Write(&original, &limits, &writer);
    size_t size = 0;
    uint8_t *const bytes = Writer_TakeBuffer(&writer, &size);
    Result_Ignore(Writer_Close(&writer));
    PatchBuilder_Write(game.dir, "game/data/msg1.dat", "");
    char *const path = Str_Format("%s/game/data/msg1.dat", game.dir);
    TestDir_Write(path, bytes, size);
    Mem_Free(path);
    Mem_Free(bytes);
    PatchBuilder_AddPatch(game.mods_dir, "one", "");
    PatchBuilder_Write(
        game.mods_dir, "one/th07/msg1.dat.jdiff", "{'0': {'10_0': ['One']}}");
    CHECK(M_Mount(&game, "th07"));
    READER reader;
    CHECK(Result_Log(
        Vfs_Open(game.files, "data/msg1.dat", VFS_IN_MEMORY, &reader),
        LOG_LEVEL_ERROR));
    MSG_FILE patched = {};
    CHECK(Result_Log(Msg_Load(&reader, &limits, &patched), LOG_LEVEL_ERROR));
    Reader_Close(&reader);
    CHECK(patched.count == 1 && patched.scripts[0].count > 0);
    CHECK_EQ_STR(patched.scripts[0].instrs[0].text, "One");
    Msg_Free(&patched);
    M_End(&game);
}

static ARENA m_Arena;
static const JSON_VALUE *m_Config;
static char *m_Strings; // TRANSLATION_STRINGS_FILE of the mods

// Parses the engine config file of the mounted mods of game into
// m_Config, and reads their TRANSLATION_STRINGS_FILE, if any, into
// m_Strings.
static void M_ParseConfig(const M_GAME *const game)
{
    size_t strings_size = 0;
    m_Strings = Vfs_Exists(game->files, TRANSLATION_STRINGS_FILE)
        ? M_Read(game, TRANSLATION_STRINGS_FILE, &strings_size)
        : nullptr;
    size_t size = 0;
    char *const text = M_Read(game, ENGINE_FILE_PATH, &size);
    Arena_Create(&m_Arena, "test config", 1 << 20);
    JSON_VALUE *config = nullptr;
    CHECK(Result_Log(
        Json_Parse(text, size, Arena_Allocator(&m_Arena), &config),
        LOG_LEVEL_ERROR));
    m_Config = config;
    Mem_Free(text);
}

// Writes the patches of a translation of game_id over base_tsa, then
// the count / 2 pairs of a path below the mods folder and its text, mounts
// the mods and parses their engine config file into m_Config.
static void M_ConvertGame(
    M_GAME *const game, const char *const game_id, const char *const name,
    const char *const *const files, const int32_t count)
{
    M_Begin(game, name);
    PatchBuilder_AddPatch(game->mods_dir, "base_tsa", "");
    PatchBuilder_AddPatch(game->mods_dir, "tl", "needs = base_tsa\n");
    for (int32_t i = 0; i < count; i += 2) {
        PatchBuilder_Write(game->mods_dir, files[i], files[i + 1]);
    }
    CHECK(M_Mount(game, game_id));
    M_ParseConfig(game);
}

// Converts the patches of a th06 translation as M_ConvertGame does.
static void M_Convert(
    M_GAME *const game, const char *const name, const char *const *const files,
    const int32_t count)
{
    M_ConvertGame(game, "th06", name, files, count);
}

static void M_EndConvert(M_GAME *const game)
{
    Arena_Free(&m_Arena);
    m_Config = nullptr;
    Mem_Free(m_Strings);
    m_Strings = nullptr;
    M_End(game);
}

// Returns the text of name in m_Strings, as escaped there, or nullptr. The
// text stays until the next call.
static const char *M_GetString(const char *const name)
{
    static char m_Text[256];
    char *const prefix = Str_Format("%s = ", name);
    const size_t prefix_size = strlen(prefix);
    const char *line = m_Strings;
    while (line != nullptr && strncmp(line, prefix, prefix_size) != 0) {
        line = strchr(line, '\n');
        line = line != nullptr ? line + 1 : nullptr;
    }
    Mem_Free(prefix);
    if (line == nullptr) {
        return nullptr;
    }
    const char *const text = line + prefix_size;
    const size_t size = strcspn(text, "\n");
    CHECK(size < sizeof(m_Text));
    memcpy(m_Text, text, size);
    m_Text[size] = '\0';
    return m_Text;
}

// Returns the text of key in the object section of m_Config, or nullptr.
static const char *M_Get(const char *const section, const char *const key)
{
    return Json_GetString(Json_Get(Json_Get(m_Config, section), key), nullptr);
}

// Returns row row of the array of key in section of m_Config, or nullptr.
static const char *M_GetRow(
    const char *const section, const char *const key, const int32_t row)
{
    const JSON_VALUE *const rows = Json_Get(Json_Get(m_Config, section), key);
    return Json_GetString(Json_At(rows, row), nullptr);
}

TEST(named_patch_strings_do_not_need_a_retail_address)
{
    const char *const files[] = {
        "tl/stringdefs.js",
        "{th06_ascii_result_clear: '(Clear)'}",
    };
    M_GAME game;
    M_Convert(&game, "named_string", files, 2);
    CHECK_EQ_STR(M_GetString("RESULT_CLEAR_LABEL"), "\"(Clear)\"");
    CHECK(M_GetString("SHOT_NAME_REIMU_A") == nullptr);
    M_EndConvert(&game);
}

TEST(no_translated_string_serves_no_strings_file)
{
    M_GAME game;
    M_Convert(&game, "no_strings", nullptr, 0);
    CHECK(m_Strings == nullptr);
    M_EndConvert(&game);
}

TEST(translated_strings_are_written_with_escapes)
{
    const char *const files[] = {
        "tl/stringdefs.js",
        "{th06_ascii_result_clear: 'A\\nB\\\\C #1 '}",
    };
    M_GAME game;
    M_Convert(&game, "escaped_string", files, 2);
    CHECK_EQ_STR(M_GetString("RESULT_CLEAR_LABEL"), "\"A\\nB\\\\C #1 \"");
    M_EndConvert(&game);
}

TEST(exe_strings_take_their_translation_by_address_as_plain_text)
{
    const char *const files[] = {
        "base_tsa/th06/stringlocs.v1.02h.js",
        "{Rx6a98c: 'th06 BGM', Rx6bb98: 'th06 Reimu A'}",
        "tl/stringdefs.js",
        ("{'th06 BGM': '  BGM: %s', "
         "'th06 Reimu A': 'Spirit Sign <b$\"Fantasy Seal\"$>'}"),
    };
    M_GAME game;
    M_Convert(&game, "address_strings", files, 4);
    CHECK_EQ_STR(M_GetString("SONG_NAME_FORMAT"), "\"  BGM: %s\"");
    CHECK_EQ_STR(
        M_GetString("SHOT_NAME_REIMU_A"),
        "\"Spirit Sign \\\"Fantasy Seal\\\"\"");
    M_EndConvert(&game);
}

TEST(spell_cards_stages_and_the_theme_are_converted)
{
    const char *const files[] = {
        "tl/th06/spells.js",
        "{'0': 'Moon Sign \"Moonlight Ray\"', '3': 'Last\\\\one\\n\\t'}",
        "tl/th06/stages.js",
        "{'1': 'Scroll of the Night', '2': ['Extra', 'second line']}",
        "tl/themes.js",
        "{th06_01: 'Title', th06_03: 'Boss 1'}",
    };
    M_GAME game;
    M_Convert(&game, "spells", files, 6);
    CHECK_EQ_STR(M_Get("spell_names", "0"), "Moon Sign \"Moonlight Ray\"");
    CHECK_EQ_STR(M_Get("spell_names", "3"), "Last\\one\n\t");
    CHECK(M_Get("spell_names", "1") == nullptr);
    CHECK_EQ_STR(M_Get("stage_names", "1"), "Scroll of the Night");
    CHECK_EQ_STR(M_Get("stage_names", "2"), "Extra");
    CHECK_EQ_STR(M_Get("music_titles", "0"), "Title");
    CHECK_EQ_STR(M_Get("music_titles", "2"), "Boss 1");
    CHECK(M_Get("music_titles", "1") == nullptr);
    M_EndConvert(&game);
}

TEST(spell_comments_give_the_owner_and_blank_lines_past_the_comment)
{
    const char *const files[] = {
        "tl/th06/spellcomments.js",
        ("{'0': {owner: 'Wriggle', comment_1: ['First', 'Second']}, "
         "'1': {owner: 'Rumia', comment_1: ['Only']}, "
         "'2': {owner: 'Mystia'}}"),
    };
    M_GAME game;
    M_Convert(&game, "spell_comments", files, 2);
    CHECK_EQ_STR(M_Get("spell_owners", "0"), "Wriggle");
    CHECK_EQ_STR(M_GetRow("spell_comments", "0", 0), "First");
    CHECK_EQ_STR(M_GetRow("spell_comments", "0", 1), "Second");
    CHECK_EQ_STR(M_GetRow("spell_comments", "1", 0), "Only");
    CHECK_EQ_STR(M_GetRow("spell_comments", "1", 1), "");
    CHECK_EQ_STR(M_Get("spell_owners", "2"), "Mystia");
    CHECK(M_GetRow("spell_comments", "2", 0) == nullptr);
    CHECK(M_Get("spell_owners", "3") == nullptr);
    M_EndConvert(&game);
}

TEST(music_comments_fill_every_row_and_keep_markup)
{
    const char *const files[] = {
        "tl/themes.js",
        "{th06_01: 'A Dream More Scarlet than Red'}",
        "base_tsa/stringdefs.js",
        "{'Music Room Numbered Title': 'No. <r$%2d$99>  %s'}",
        "tl/th06/musiccmt.js",
        "{'1': ['@', 'The title theme.', '<c$centered$x>']}",
    };
    M_GAME game;
    M_Convert(&game, "music_comments", files, 6);
    CHECK_EQ_STR(
        M_GetRow("music_comments", "0", 0),
        "No. <r$ 1$99>  A Dream More Scarlet than Red");
    CHECK_EQ_STR(M_GetRow("music_comments", "0", 1), "The title theme.");
    CHECK_EQ_STR(M_GetRow("music_comments", "0", 2), "<c$centered$x>");
    CHECK_EQ_STR(M_GetRow("music_comments", "0", 7), "");
    CHECK(M_GetRow("music_comments", "1", 0) == nullptr);
    M_EndConvert(&game);
}

TEST(th10_numbers_its_titles_and_marks_its_notes)
{
    const char *const files[] = {
        "a/tl/themes.js",
        "{th10_02: 'A God That Misses People'}",
        "nmlgc/base_tsa/stringdefs.js",
        ("{'Music Room Numbered Title': 'No. <r$%2d$99>  %s', "
         "'Music Room Note Title': '<t$♪><ls$%d> %s'}"),
        "a/tl/th10/musiccmt.js",
        "{'2': ['@', 'The first stage theme.']}",
    };
    M_GAME game;
    M_ConvertGame(&game, "th10", "th10_music", files, 6);
    CHECK_EQ_STR(
        M_Get("music_titles", "1"), "No. <r$ 2$99>  A God That Misses People");
    CHECK_EQ_STR(
        M_GetRow("music_comments", "1", 0),
        "<t$♪><ls$2> A God That Misses People");
    CHECK_EQ_STR(M_GetRow("music_comments", "1", 1), "The first stage theme.");
    M_EndConvert(&game);
}

TEST(the_font_and_notes_come_from_the_settings)
{
    const char *const files[] = {
        "base_tsa/global.js",
        "{font: 'Global', tlnotes: {fade_ms: 300}}",
        "tl/th06.js",
        "{font: 'Aroania'}",
    };
    M_GAME game;
    M_Convert(&game, "settings", files, 4);
    CHECK_EQ_STR(Json_GetString(Json_Get(m_Config, "font"), ""), "Aroania");
    CHECK(Json_Get(m_Config, "notes") != nullptr);
    M_EndConvert(&game);
}

TEST(base_tsa_gives_the_game_s_layout)
{
    M_GAME game;
    M_Convert(&game, "base_tsa", nullptr, 0);
    const JSON_VALUE *const layout = Json_Get(m_Config, "text_layout");
    CHECK(!Json_GetBool(Json_Get(layout, "byte_grid_advance"), true));
    const JSON_VALUE *const ending = Json_Get(m_Config, "ending_layout");
    CHECK(Json_GetBool(Json_Get(ending, "whole_lines"), false));
    M_EndConvert(&game);
    M_Begin(&game, "no_base_tsa");
    PatchBuilder_AddPatch(game.mods_dir, "tl", "");
    CHECK(M_Mount(&game, "th06"));
    size_t size = 0;
    char *const text = M_Read(&game, ENGINE_FILE_PATH, &size);
    CHECK(strstr(text, "text_layout") == nullptr);
    Mem_Free(text);
    M_End(&game);
}

TEST(the_data_folder_s_own_engine_config_overrides_the_mods)
{
    M_GAME game;
    M_Begin(&game, "own_config");
    char *const own = Str_Format("%s/game", game.dir);
    PatchBuilder_Write(
        own, ENGINE_FILE_PATH,
        "{font: 'Own', text_layout: {byte_grid_advance: true}}");
    Mem_Free(own);
    PatchBuilder_AddPatch(game.mods_dir, "base_tsa", "");
    PatchBuilder_AddPatch(game.mods_dir, "tl", "needs = base_tsa\n");
    PatchBuilder_Write(game.mods_dir, "tl/th06.js", "{font: 'Aroania'}");
    CHECK(M_Mount(&game, "th06"));
    M_ParseConfig(&game);
    CHECK_EQ_STR(Json_GetString(Json_Get(m_Config, "font"), ""), "Own");
    const JSON_VALUE *const layout = Json_Get(m_Config, "text_layout");
    CHECK(Json_GetBool(Json_Get(layout, "byte_grid_advance"), false));
    CHECK_EQ_INT(Json_GetInt(Json_Get(layout, "surface_width"), 0), 1024);
    const JSON_VALUE *const ending = Json_Get(m_Config, "ending_layout");
    CHECK(Json_GetBool(Json_Get(ending, "whole_lines"), false));
    M_EndConvert(&game);
}

TEST(markup_that_drops_a_conversion_is_written_as_its_plain_text)
{
    // Strings_Load then keeps the original: the plain text takes other
    // arguments.
    const char *const files[] = {
        "base_tsa/th06/stringlocs.v1.02h.js",
        "{Rx6a98c: 'th06 BGM'}",
        "tl/stringdefs.js",
        "{'th06 BGM': '<s$%s$> hidden'}",
    };
    M_GAME game;
    M_Convert(&game, "markup_drops", files, 4);
    CHECK_EQ_STR(M_GetString("SONG_NAME_FORMAT"), "\" hidden\"");
    M_EndConvert(&game);
}

TEST(th10_keeps_the_markup_of_its_strings)
{
    const char *const files[] = {
        "nmlgc/base_tsa/th10/stringlocs.v1.00a.js",
        "{Rx6edf8: 'th10 spoiler'}",
        "a/tl/stringdefs.js",
        "{'th10 spoiler': '<c$** Not yet played **$>'}",
    };
    M_GAME game;
    M_ConvertGame(&game, "th10", "th10_markup", files, 4);
    CHECK_EQ_STR(
        M_GetString("MUSIC_ROOM_UNHEARD_1"), "\"<c$** Not yet played **$>\"");
    M_EndConvert(&game);
}

TEST(a_numbered_title_without_its_format_is_the_title_alone)
{
    const char *const files[] = {
        "tl/themes.js",
        "{th06_02: 'Lunate Elf'}",
        "tl/th06/musiccmt.js",
        "{'2': ['@']}",
    };
    M_GAME game;
    M_Convert(&game, "music_plain", files, 4);
    CHECK_EQ_STR(M_GetRow("music_comments", "1", 0), "Lunate Elf");
    M_EndConvert(&game);
}

TEST(base_tsa_starts_th07_comments_after_the_empty_source_row)
{
    const char *const files[] = {
        "tl/th07/musiccmt.js",
        "{'1': ['Translated comment']}",
    };
    M_GAME game;
    M_ConvertGame(&game, "th07", "music_row", files, 2);
    const JSON_VALUE *const rows =
        Json_Get(Json_Get(m_Config, "music_comments"), "0");
    CHECK(Json_At(rows, 0) != nullptr);
    CHECK(Json_GetString(Json_At(rows, 0), nullptr) == nullptr);
    CHECK_EQ_STR(M_GetRow("music_comments", "0", 1), "Translated comment");
    M_EndConvert(&game);
    M_Begin(&game, "music_row_plain");
    PatchBuilder_AddPatch(game.mods_dir, "tl", "");
    PatchBuilder_Write(
        game.mods_dir, "tl/th07/musiccmt.js", "{'1': ['Translated comment']}");
    CHECK(M_Mount(&game, "th07"));
    M_ParseConfig(&game);
    CHECK_EQ_STR(M_GetRow("music_comments", "0", 0), "Translated comment");
    M_EndConvert(&game);
}

TEST(base_tsa_draws_the_notes_in_bold)
{
    M_GAME game;
    M_Convert(&game, "notes_bold", nullptr, 0);
    const JSON_VALUE *const notes = Json_Get(m_Config, "notes");
    CHECK(Json_GetBool(Json_Get(notes, "enabled"), false));
    CHECK(Json_GetInt(Json_Get(notes, "font_weight"), 0) == 700);
    M_EndConvert(&game);
}

// Opens the stack of ids from the game's mods folder and mounts it over
// the game's own files. Returns whether it opened.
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
    M_Begin(&game, "stack_only");
    PatchBuilder_AddPatch(game.mods_dir, "base", "");
    PatchBuilder_AddPatch(game.mods_dir, "tl", "needs = base\n");
    PatchBuilder_AddPatch(game.mods_dir, "other", "");
    PatchBuilder_Write(game.mods_dir, "base/th06/base.txt", "base");
    PatchBuilder_Write(game.mods_dir, "tl/th06/tl.txt", "tl");
    PatchBuilder_Write(game.mods_dir, "other/th06/other.txt", "other");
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
    M_Begin(&game, "stack_copies");
    PatchBuilder_AddPatch(game.mods_dir, "base", "");
    PatchBuilder_AddPatch(game.mods_dir, "tl", "needs = base\n");
    PatchBuilder_Write(game.mods_dir, "base/th06/strings.toml", "base");
    PatchBuilder_Write(game.mods_dir, "tl/th06/strings.toml", "tl");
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
    M_Begin(&game, "stack_missing");
    PatchBuilder_AddPatch(game.mods_dir, "tl", "");
    CHECK(!M_MountStack(&game, "tl,gone"));
    M_End(&game);
}

TEST(th09_character_dialogue_jdiff_is_mounted)
{
    M_GAME game;
    M_Begin(&game, "msg09_jdiff");
    char *const path = Str_Format("%s/game/pl00.msg", game.dir);
    TestDir_Write(path, m_Msg09Fixture, sizeof(m_Msg09Fixture));
    Mem_Free(path);
    PatchBuilder_AddPatch(game.mods_dir, "one", "");
    PatchBuilder_Write(
        game.mods_dir, "one/th09/pl00.msg.jdiff",
        "{'0': {'10_0': ['Translated']}}");
    CHECK(M_Mount(&game, "th09"));
    size_t size;
    char *const bytes = M_Read(&game, "pl00.msg", &size);
    CHECK(size > sizeof(m_Msg09Fixture));
    CHECK(memcmp(bytes, m_Msg09Fixture, 27) == 0);
    // The replacement starts with the translator-note removal marker.
    CHECK_EQ_INT((uint8_t)bytes[30], strlen("Translated") + 2);
    CHECK_EQ_INT((uint8_t)bytes[31] ^ 0x77, 0x15);
    CHECK_EQ_INT((uint8_t)bytes[32] ^ 0x7e, 'T');
    Mem_Free(bytes);
    M_End(&game);
}

// Writes the size bytes of data as the game file name of game.
static void M_WriteGameFile(
    const M_GAME *const game, const char *const name, const uint8_t *const data,
    const size_t size)
{
    char *const path = Str_Format("%s/game/%s", game->dir, name);
    TestDir_Write(path, data, size);
    Mem_Free(path);
}

// Checks that the file name of game holds the size bytes of expected.
static void M_CheckSame(
    M_GAME *const game, const char *const name, const uint8_t *const expected,
    const size_t size)
{
    size_t read_size;
    char *const bytes = M_Read(game, name, &read_size);
    CHECK(read_size == size);
    CHECK(memcmp(bytes, expected, size) == 0);
    Mem_Free(bytes);
}

// Checks that the file name of game replaces the text of the size bytes of
// original with "Translated", the instruction of opcode at byte 12.
static void M_CheckTranslated(
    M_GAME *const game, const char *const name, const uint8_t *const original,
    const size_t size, const uint8_t opcode)
{
    size_t read_size;
    char *const bytes = M_Read(game, name, &read_size);
    CHECK(read_size > size);
    CHECK(memcmp(bytes, original, 12) == 0);
    CHECK_EQ_INT((uint8_t)bytes[14], opcode);
    CHECK_EQ_INT((uint8_t)bytes[15], strlen("Translated") + 2);
    Mem_Free(bytes);
}

TEST(th10_dialogue_and_ending_jdiffs_patch_their_own_text_ops)
{
    M_GAME game;
    M_Begin(&game, "msg10_jdiff");
    M_WriteGameFile(
        &game, "st01_00.msg", m_Th10Dialogue, sizeof(m_Th10Dialogue));
    M_WriteGameFile(&game, "e00.msg", m_Th10Ending, sizeof(m_Th10Ending));
    // An ending's file takes the ending's opcodes, so that the text of a
    // dialogue's opcode is no line there.
    M_WriteGameFile(&game, "e01.msg", m_Th10Dialogue, sizeof(m_Th10Dialogue));
    PatchBuilder_AddPatch(game.mods_dir, "one", "");
    const char *const diff = "{'0': {'10_0': ['Translated']}}";
    PatchBuilder_Write(game.mods_dir, "one/th10/st01_00.msg.jdiff", diff);
    PatchBuilder_Write(game.mods_dir, "one/th10/e00.msg.jdiff", diff);
    PatchBuilder_Write(game.mods_dir, "one/th10/e01.msg.jdiff", diff);
    CHECK(M_Mount(&game, "th10"));
    M_CheckTranslated(
        &game, "st01_00.msg", m_Th10Dialogue, sizeof(m_Th10Dialogue), 16);
    M_CheckTranslated(&game, "e00.msg", m_Th10Ending, sizeof(m_Th10Ending), 3);
    M_CheckSame(&game, "e01.msg", m_Th10Dialogue, sizeof(m_Th10Dialogue));
    M_End(&game);
}

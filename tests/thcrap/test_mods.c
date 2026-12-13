#include "tests/test.h"
#include "tests/thcrap/patch_builder.h"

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
#include "core/vfs.h"
#include "stg/msg.h"

#include <string.h>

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

// Writes a PNG of width x height pixels, given as RGBA bytes, to path
// below the mods folder.
static void M_WritePng(
    const M_GAME *const game, const char *const path, const int32_t width,
    const int32_t height, const uint8_t *const pixels)
{
    IMAGE image = Image_Create(width, height, &g_HeapAllocator);
    memcpy(image.pixels, pixels, (size_t)width * (size_t)height * 4);
    WRITER writer;
    Writer_OpenBuffer(&writer, &g_HeapAllocator, path);
    Image_EncodePng(&image, &writer);
    Image_Free(&image);
    size_t size = 0;
    uint8_t *const bytes = Writer_TakeBuffer(&writer, &size);
    Result_Ignore(Writer_Close(&writer));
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
    PatchBuilder_AddPatch(game.mods_dir, "a/one", "{}");
    CHECK(M_Mount(&game, "th06"));
    CHECK(Vfs_Exists(game.files, ENGINE_FILE_PATH));
    M_End(&game);
}

TEST(the_font_files_of_the_patches_are_served_under_opentouhou_fonts)
{
    M_GAME game;
    M_Begin(&game, "fonts");
    PatchBuilder_AddPatch(game.mods_dir, "a/one", "{fonts: {'UI.ttf': true}}");
    PatchBuilder_Write(game.mods_dir, "a/one/ui.ttf", "ttf");
    CHECK(M_Mount(&game, "th06"));
    size_t size = 0;
    char *const text = M_Read(&game, "opentouhou/fonts/ui.ttf", &size);
    CHECK_EQ_STR(text, "ttf");
    Mem_Free(text);
    CHECK(!Vfs_Exists(game.files, "opentouhou/fonts/gone.ttf"));
    M_End(&game);
}

TEST(the_images_of_several_patches_lie_over_each_other)
{
    M_GAME game;
    M_Begin(&game, "images");
    PatchBuilder_AddPatch(game.mods_dir, "a/one", "{}");
    PatchBuilder_AddPatch(game.mods_dir, "a/two", "{}");
    // The lower image: red and green, one row.
    static const uint8_t below[] = {
        255, 0, 0, 255, 0, 255, 0, 255,
    };
    // The upper one, a row taller: clear, white at half alpha over the
    // green, then opaque blue and clear in the new row.
    static const uint8_t above[] = {
        0, 0, 255, 0, 255, 255, 255, 128, 0, 0, 255, 255, 9, 9, 9, 0,
    };
    M_WritePng(&game, "a/one/th09/face/x.png", 2, 1, below);
    M_WritePng(&game, "a/two/th09/face/x.png", 2, 2, above);
    CHECK(M_Mount(&game, "th09"));
    READER reader;
    CHECK(Result_Log(
        Vfs_Open(game.files, "face/x.png", VFS_IN_MEMORY, &reader),
        LOG_LEVEL_ERROR));
    IMAGE image = {};
    CHECK(Result_Log(
        Image_Decode(&reader, &g_HeapAllocator, &image), LOG_LEVEL_ERROR));
    Reader_Close(&reader);
    static const uint8_t expected[] = {
        255, 0, 0, 255, 128, 255, 128, 255, 0, 0, 255, 255, 0, 0, 0, 0,
    };
    CHECK_EQ_INT(image.width, 2);
    CHECK_EQ_INT(image.height, 2);
    CHECK(
        image.pixels != nullptr
        && memcmp(image.pixels, expected, sizeof(expected)) == 0);
    Image_Free(&image);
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

TEST(an_ending_jdiff_replaces_the_lines_whole)
{
    M_GAME game;
    M_Begin(&game, "ending");
    PatchBuilder_Write(game.dir, "game/data/end00.end", "A1\r\nA2\r\n@z\r\n");
    PatchBuilder_AddPatch(game.mods_dir, "a/one", "{}");
    PatchBuilder_Write(
        game.mods_dir, "a/one/th06/end00.end.jdiff",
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
    PatchBuilder_AddPatch(game.mods_dir, "a/one", "{}");
    PatchBuilder_Write(game.mods_dir, "a/one/th06/end00.end", "patched");
    PatchBuilder_Write(game.mods_dir, "a/one/th06/front.anm", "patched");
    PatchBuilder_Write(game.mods_dir, "a/one/th06/eff01.anm", "patched");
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
    PatchBuilder_AddPatch(game.mods_dir, "a/one", "{}");
    PatchBuilder_Write(game.mods_dir, "a/one/th07/data/end00.end", "patched");
    PatchBuilder_Write(game.mods_dir, "a/one/th07/data/eff01.anm", "patched");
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
    PatchBuilder_AddPatch(game.mods_dir, "a/one", "{}");
    PatchBuilder_Write(game.mods_dir, "a/one/th07/th07logo.jpg", "patched");
    PatchBuilder_Write(game.mods_dir, "a/one/th09/title00.png", "patched");
    CHECK(M_Mount(&game, "th07"));
    M_CheckFile(&game, "data/title/th07logo.jpg", "patched");
    M_End(&game);
    M_Begin(&game, "replace_nested_th09");
    PatchBuilder_AddPatch(game.mods_dir, "a/one", "{}");
    PatchBuilder_Write(game.mods_dir, "a/one/th09/title00.png", "patched");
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
    PatchBuilder_AddPatch(game.mods_dir, "a/one", "{}");
    PatchBuilder_Write(
        game.mods_dir, "a/one/th07/msg1.dat.jdiff", "{'0': {'10_0': ['One']}}");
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

// Parses the engine config file of the mounted mods of game into
// m_Config.
static void M_ParseConfig(const M_GAME *const game)
{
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

// Writes the patches of a translation of game_id over nmlgc/base_tsa, then
// the count / 2 pairs of a path below the mods folder and its text, mounts
// the mods and parses their engine config file into m_Config.
static void M_ConvertGame(
    M_GAME *const game, const char *const game_id, const char *const name,
    const char *const *const files, const int32_t count)
{
    M_Begin(game, name);
    PatchBuilder_AddPatch(game->mods_dir, "nmlgc/base_tsa", "{}");
    PatchBuilder_AddPatch(
        game->mods_dir, "a/tl", "{dependencies: ['nmlgc/base_tsa']}");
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
    M_End(game);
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
        "a/tl/stringdefs.js",
        "{th06_ascii_result_clear: '(Clear)'}",
    };
    M_GAME game;
    M_Convert(&game, "named_string", files, 2);
    CHECK_EQ_STR(M_Get("strings", "RESULT_CLEAR_LABEL"), "(Clear)");
    CHECK(M_Get("strings", "SHOT_NAME_REIMU_A") == nullptr);
    M_EndConvert(&game);
}

TEST(exe_strings_take_their_translation_by_address_as_plain_text)
{
    const char *const files[] = {
        "nmlgc/base_tsa/th06/stringlocs.v1.02h.js",
        "{Rx6a98c: 'th06 BGM', Rx6bb98: 'th06 Reimu A'}",
        "a/tl/stringdefs.js",
        ("{'th06 BGM': '  BGM: %s', "
         "'th06 Reimu A': 'Spirit Sign <b$\"Fantasy Seal\"$>'}"),
    };
    M_GAME game;
    M_Convert(&game, "address_strings", files, 4);
    CHECK_EQ_STR(M_Get("strings", "SONG_NAME_FORMAT"), "  BGM: %s");
    CHECK_EQ_STR(
        M_Get("strings", "SHOT_NAME_REIMU_A"), "Spirit Sign \"Fantasy Seal\"");
    M_EndConvert(&game);
}

TEST(spell_cards_stages_and_the_theme_are_converted)
{
    const char *const files[] = {
        "a/tl/th06/spells.js",
        "{'0': 'Moon Sign \"Moonlight Ray\"', '3': 'Last\\\\one\\n\\t'}",
        "a/tl/th06/stages.js",
        "{'1': 'Scroll of the Night', '2': ['Extra', 'second line']}",
        "a/tl/themes.js",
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
        "a/tl/th06/spellcomments.js",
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
        "a/tl/themes.js",
        "{th06_01: 'A Dream More Scarlet than Red'}",
        "nmlgc/base_tsa/stringdefs.js",
        "{'Music Room Numbered Title': 'No. <r$%2d$99>  %s'}",
        "a/tl/th06/musiccmt.js",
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

TEST(the_font_and_notes_come_from_the_settings)
{
    const char *const files[] = {
        "nmlgc/base_tsa/global.js",
        "{font: 'Global', tlnotes: {fade_ms: 300}}",
        "a/tl/th06.js",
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
    PatchBuilder_AddPatch(game.mods_dir, "a/tl", "{}");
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
    PatchBuilder_AddPatch(game.mods_dir, "nmlgc/base_tsa", "{}");
    PatchBuilder_AddPatch(
        game.mods_dir, "a/tl", "{dependencies: ['nmlgc/base_tsa']}");
    PatchBuilder_Write(game.mods_dir, "a/tl/th06.js", "{font: 'Aroania'}");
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
    // The engine config's loader then keeps the original: the plain text
    // takes other arguments.
    const char *const files[] = {
        "nmlgc/base_tsa/th06/stringlocs.v1.02h.js",
        "{Rx6a98c: 'th06 BGM'}",
        "a/tl/stringdefs.js",
        "{'th06 BGM': '<s$%s$> hidden'}",
    };
    M_GAME game;
    M_Convert(&game, "markup_drops", files, 4);
    CHECK_EQ_STR(M_Get("strings", "SONG_NAME_FORMAT"), " hidden");
    M_EndConvert(&game);
}

TEST(a_numbered_title_without_its_format_is_the_title_alone)
{
    const char *const files[] = {
        "a/tl/themes.js",
        "{th06_02: 'Lunate Elf'}",
        "a/tl/th06/musiccmt.js",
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
        "a/tl/th07/musiccmt.js",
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
    PatchBuilder_AddPatch(game.mods_dir, "a/tl", "{}");
    PatchBuilder_Write(
        game.mods_dir, "a/tl/th07/musiccmt.js",
        "{'1': ['Translated comment']}");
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

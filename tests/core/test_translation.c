#include "tests/test.h"
#include "tests/test_allocator.h"

#include "core/base/log.h"
#include "core/base/memory.h"
#include "core/base/string.h"
#include "core/io/reader.h"
#include "core/text/translation.h"
#include "core/vfs.h"

#include <stdio.h>
#include <string.h>

#define M_FILE_COUNT 6

typedef struct {
    const char *path;
    const char *text;
} M_FILE;

typedef struct {
    VFS_SOURCE base;
    M_FILE files[M_FILE_COUNT];
    const ALLOCATOR *allocator;
} M_SOURCE;

typedef struct {
    TEST_ALLOCATOR test;
    VFS *vfs;
    TRANSLATION *translation;
    FILE *log;
} M_CASE;

#define M_STRING_COUNT 3

static const char *const m_Keys[M_STRING_COUNT] = { "TITLE", "SCORE", "NOTE" };
static const char *const m_Defaults[M_STRING_COUNT] = {
    "Dream",
    "Score %8d",
    "note",
};

static const M_FILE *M_Find(const M_SOURCE *const source, const char *path)
{
    for (int32_t i = 0; i < M_FILE_COUNT; i++) {
        const M_FILE *const file = &source->files[i];
        if (file->path != nullptr && Str_EqualIgnoreCase(path, file->path)) {
            return file;
        }
    }
    return nullptr;
}

static bool M_Contains(const VFS_SOURCE *const source, const char *const path)
{
    return M_Find((const M_SOURCE *)source, path) != nullptr;
}

static RESULT M_Open(
    VFS_SOURCE *const source, const char *const path, const VFS_MODE mode,
    READER *const out)
{
    const M_FILE *const file = M_Find((const M_SOURCE *)source, path);
    Reader_OpenBuffer(out, file->text, strlen(file->text), path);
    return OK;
}

static void M_List(
    const VFS_SOURCE *const source, const char *const dir,
    void (*const visit)(void *user, const char *name), void *const user)
{
    const M_SOURCE *const mounted = (const M_SOURCE *)source;
    const size_t length = strlen(dir);
    for (int32_t i = 0; i < M_FILE_COUNT; i++) {
        const char *const path = mounted->files[i].path;
        if (path == nullptr) {
            continue;
        }
        const bool below = length == 0
            || (strncmp(path, dir, length) == 0 && path[length] == '/');
        const char *const name = length == 0 ? path : path + length + 1;
        if (below && strchr(name, '/') == nullptr) {
            visit(user, name);
        }
    }
}

static void M_Close(VFS_SOURCE *const source)
{
    const M_SOURCE *const mounted = (const M_SOURCE *)source;
    Allocator_Free(mounted->allocator, source, sizeof(M_SOURCE));
}

static const VFS_SOURCE_FUNCS m_Funcs = {
    .contains = M_Contains,
    .open = M_Open,
    .list = M_List,
    .close = M_Close,
};

static void M_Mount(
    M_CASE *const c, const char *const name, const int32_t priority,
    const M_FILE *const files, const int32_t count)
{
    M_SOURCE *const source =
        Allocator_AllocZ(&c->test.allocator, sizeof(*source));
    source->base.funcs = &m_Funcs;
    source->base.name = name;
    source->allocator = &c->test.allocator;
    memcpy(source->files, files, (size_t)count * sizeof(*files));
    Vfs_MountSource(c->vfs, "", &source->base, priority);
}

static void M_Begin(M_CASE *const c)
{
    TestAllocator_Init(&c->test);
    c->vfs = Vfs_Create(&c->test.allocator);
    c->translation = nullptr;
    c->log = tmpfile();
    Log_SetFile(c->log);
}

static void M_Load(M_CASE *const c)
{
    CHECK(Result_Log(
        Translation_Load(
            c->vfs, TRANSLATION_PATH, &c->test.allocator, &c->translation),
        LOG_LEVEL_ERROR));
}

// Returns the warnings so far, which the caller frees.
static char *M_Warnings(const M_CASE *const c)
{
    fflush(c->log);
    const long size = ftell(c->log);
    rewind(c->log);
    char *const text = Mem_AllocZ((size_t)size + 1);
    CHECK(fread(text, 1, (size_t)size, c->log) == (size_t)size);
    // The stream goes on to take writes, and C wants a seek between a read
    // and a write: Windows drops the writes without one.
    fseek(c->log, 0, SEEK_END);
    return text;
}

static void M_CheckWarned(const M_CASE *const c, const char *const part)
{
    char *const warnings = M_Warnings(c);
    CHECK(strstr(warnings, part) != nullptr);
    Mem_Free(warnings);
}

static void M_End(M_CASE *const c)
{
    Log_SetFile(nullptr);
    fclose(c->log);
    Translation_Free(c->translation);
    Vfs_Destroy(c->vfs);
    CHECK_EQ_INT(c->test.live_blocks, 0);
}

// Loads text as the one copy of the file at path.
static void M_LoadOne(
    M_CASE *const c, const char *const path, const char *const text)
{
    const M_FILE files[] = { { path, text } };
    M_Mount(c, "source", 0, files, 1);
    M_Load(c);
}

static void M_CheckNoWarning(const M_CASE *const c)
{
    char *const warnings = M_Warnings(c);
    CHECK_EQ_STR(warnings, "");
    Mem_Free(warnings);
}

// Loads low, unless nullptr, as a mod's copy and high, unless nullptr, as
// the copy of a mod above it, and takes the strings of m_Keys from them
// into strings, which start as m_Defaults.
static void M_LoadStrings(
    M_CASE *const c, const char *const low, const char *const high,
    const char **const strings)
{
    if (low != nullptr) {
        const M_FILE files[] = { { "strings.toml", low } };
        M_Mount(c, "low", 0, files, 1);
    }
    if (high != nullptr) {
        const M_FILE files[] = { { "strings.toml", high } };
        M_Mount(c, "mod", 1, files, 1);
    }
    M_Load(c);
    memcpy(strings, m_Defaults, sizeof(m_Defaults));
    Translation_LoadStrings(
        c->translation, m_Keys, m_Defaults, M_STRING_COUNT, strings);
}

TEST(files_give_strings_and_edits)
{
    M_CASE c;
    M_Begin(&c);
    const M_FILE files[] = {
        {
            "strings.toml",
            "\xEF\xBB\xBF# notes\n"
            "PAUSE_RESUME = \"Resume\"   # trailing comment\n"
            "TITLE = \" Two\\nlines # \\\\\"\r\n",
        },
        {
            "text/_music.toml",
            "[lines]\n"
            "\"0.2\" = [\"The title theme.\", { color = 3 }]\n"
            "\"3.4\" = false\n"
            "\"3.5\" = \"\"\n"
            "[after]\n"
            "4 = [{ box = true }, { color = 2 }, \"A whole new screen.\",\n"
            "     { key = true }]\n"
            "[before]\n"
            "0 = \"An added first line.\"\n",
        },
        {
            "images.toml",
            "\"OP\\\\TITLE.PI\" = [{ path = \"title.png\" },\n"
            "    { path = \"title.png\", x = 16, y = -8 }]\n",
        },
    };
    M_Mount(&c, "source", 0, files, 3);
    M_Load(&c);
    CHECK(c.translation != nullptr);
    const char *const keys[] = { "TITLE", "PAUSE_RESUME" };
    const char *const defaults[] = { "Title", "Go on" };
    const char *strings[2];
    memcpy(strings, defaults, sizeof(defaults));
    Translation_LoadStrings(c.translation, keys, defaults, 2, strings);
    CHECK_EQ_STR(strings[0], " Two\nlines # \\");
    CHECK_EQ_STR(strings[1], "Resume");
    Translation_FreeStrings(defaults, 2, strings);
    const TRANSLATION_FILE *const file =
        Translation_FindFile(c.translation, "op/_MUSIC.TXT");
    CHECK(file != nullptr);
    CHECK_EQ_STR(file->path, "_music");
    CHECK_EQ_INT(file->edits.count, 5);
    const TRANSLATION_EDIT *const edits = file->edits.items;
    CHECK(edits[0].kind == TRANSLATION_EDIT_REPLACE);
    CHECK_EQ_STR(edits[0].key, "0.2");
    CHECK_EQ_STR(edits[0].replace.text, "The title theme.");
    CHECK_EQ_INT(edits[0].replace.commands.count, 1);
    CHECK_EQ_INT(edits[0].replace.commands.items[0].number, 3);
    CHECK(edits[1].kind == TRANSLATION_EDIT_DELETE);
    CHECK_EQ_STR(edits[1].key, "3.4");
    CHECK(edits[2].kind == TRANSLATION_EDIT_REPLACE);
    CHECK_EQ_STR(edits[2].replace.text, "");
    CHECK_EQ_INT(edits[2].replace.commands.count, 0);
    CHECK(edits[3].kind == TRANSLATION_EDIT_INSERT_AFTER);
    CHECK_EQ_STR(edits[3].key, "4");
    CHECK_EQ_INT(edits[3].line, 6);
    CHECK_EQ_INT(edits[3].commands.count, 4);
    const TRANSLATION_COMMAND *const commands = edits[3].commands.items;
    CHECK(commands[0].kind == TRANSLATION_COMMAND_BOX);
    CHECK(commands[1].kind == TRANSLATION_COMMAND_COLOR);
    CHECK_EQ_INT(commands[1].number, 2);
    CHECK(commands[1].has_number);
    CHECK(commands[2].kind == TRANSLATION_COMMAND_TEXT);
    CHECK_EQ_STR(commands[2].text, "A whole new screen.");
    CHECK(commands[3].kind == TRANSLATION_COMMAND_KEY);
    CHECK(!commands[3].has_number);
    CHECK_EQ_INT(commands[3].line, 7);
    CHECK(edits[4].kind == TRANSLATION_EDIT_INSERT_BEFORE);
    CHECK_EQ_INT(edits[4].commands.count, 1);
    CHECK_EQ_STR(edits[4].commands.items[0].text, "An added first line.");
    const TRANSLATION_FILE *const images =
        Translation_FindFile(c.translation, "op/title.pi");
    CHECK(images != nullptr);
    CHECK_EQ_INT(images->edits.count, 2);
    const TRANSLATION_EDIT *const image = images->edits.items;
    CHECK(image[0].kind == TRANSLATION_EDIT_IMAGE);
    CHECK_EQ_STR(image[0].image.path, "title.png");
    CHECK_EQ_INT(image[0].image.x, 0);
    CHECK_EQ_INT(image[0].image.y, 0);
    CHECK_EQ_STR(image[1].image.path, "title.png");
    CHECK_EQ_INT(image[1].image.x, 16);
    CHECK_EQ_INT(image[1].image.y, -8);
    CHECK_EQ_INT(image[1].line, 2);
    CHECK(Translation_FindFile(c.translation, "op/_ED11.TXT") == nullptr);
    CHECK(Translation_FindFile(c.translation, "title.pi") == nullptr);
    M_CheckNoWarning(&c);
    M_End(&c);
}

TEST(no_copy_gives_no_translation)
{
    M_CASE c;
    M_Begin(&c);
    const M_FILE files[] = {
        { "translation.txt", "[strings]\n" },
        { "notes.md", "" },
        { "deep/msg/a.toml", "" },
    };
    M_Mount(&c, "source", 0, files, 3);
    M_Load(&c);
    CHECK(c.translation == nullptr);
    CHECK(Translation_FindFile(nullptr, "op/_music.txt") == nullptr);
    const char *strings[M_STRING_COUNT];
    memcpy(strings, m_Defaults, sizeof(m_Defaults));
    Translation_LoadStrings(
        nullptr, m_Keys, m_Defaults, M_STRING_COUNT, strings);
    CHECK(strings[0] == m_Defaults[0]);
    CHECK(TranslationFile_FindEdit(nullptr, "0") == nullptr);
    int32_t cursor = -1;
    const TRANSLATION_EDIT *const insert = TranslationFile_NextInsert(
        nullptr, "0", TRANSLATION_EDIT_INSERT_AFTER, &cursor);
    CHECK(insert == nullptr);
    Translation_WarnUnused(nullptr);
    M_End(&c);
}

TEST(text_files_in_each_folder_match_by_base_name)
{
    M_CASE c;
    M_Begin(&c);
    const M_FILE files[] = {
        { "msg/msg1.toml", "[lines]\n\"0.1\" = \"dialogue\"\n" },
        { "end/END00.TOML", "[lines]\n0 = \"ending\"\n" },
        { "text/@00TX.toml", "[lines]\n0 = \"text\"\n" },
        { "text/notes.txt", "not toml" },
    };
    M_Mount(&c, "source", 0, files, 4);
    M_Load(&c);
    const TRANSLATION_FILE *file =
        Translation_FindFile(c.translation, "data/MSG1.DAT");
    CHECK_EQ_STR(
        TranslationFile_FindEdit(file, "0.1")->replace.text, "dialogue");
    CHECK_EQ_STR(file->source, "msg/msg1.toml in source");
    file = Translation_FindFile(c.translation, "end00.end");
    CHECK_EQ_STR(TranslationFile_FindEdit(file, "0")->replace.text, "ending");
    file = Translation_FindFile(c.translation, "@00tx.txt");
    CHECK_EQ_STR(TranslationFile_FindEdit(file, "0")->replace.text, "text");
    Translation_WarnUnused(c.translation);
    M_CheckNoWarning(&c);
    M_End(&c);
}

TEST(unit_tables_give_a_title_and_rows)
{
    M_CASE c;
    M_Begin(&c);
    M_LoadOne(
        &c, "text/_music.toml",
        "[0]\n"
        "title = \"No.1\"\n"
        "rows.2 = \"<FM version>\"\n"
        "rows.3 = false\n"
        "[12]\n"
        "title = [\"First\", \"second\"]\n"
        "rows.x = \"bad\"\n"
        "name = \"bad\"\n"
        "[lines]\n"
        "\"0.4\" = \"as before\"\n");
    const TRANSLATION_FILE *const file =
        Translation_FindFile(c.translation, "op/_MUSIC.TXT");
    CHECK_EQ_INT(file->edits.count, 5);
    const TRANSLATION_EDIT *const edits = file->edits.items;
    CHECK_EQ_STR(edits[0].key, "0.0");
    CHECK_EQ_STR(edits[0].replace.text, "No.1");
    CHECK_EQ_STR(edits[1].key, "0.2");
    CHECK_EQ_STR(edits[1].replace.text, "<FM version>");
    CHECK(edits[2].kind == TRANSLATION_EDIT_DELETE);
    CHECK_EQ_STR(edits[2].key, "0.3");
    CHECK_EQ_STR(edits[3].key, "12.0");
    CHECK_EQ_STR(edits[3].replace.text, "First");
    CHECK_EQ_INT(edits[3].replace.commands.count, 1);
    CHECK_EQ_STR(edits[3].replace.commands.items[0].text, "second");
    CHECK_EQ_STR(edits[4].key, "0.4");
    M_CheckWarned(&c, "line 7: 12.rows.x skipped: a key that a unit's table");
    M_CheckWarned(&c, "line 8: 12.name skipped: a key that a unit's table");
    M_End(&c);
}

TEST(names_give_nameplate_edits)
{
    M_CASE c;
    M_Begin(&c);
    M_LoadOne(
        &c, "msg/msg1.toml",
        "[lines]\n"
        "\"0.1.0.0\" = \"Hello\"\n"
        "[names]\n"
        "\"0.1.0.0\" = \"Reimu\"\n"
        "\"0.1.0.1\" = \"Marisa\"\n");
    const TRANSLATION_FILE *const file =
        Translation_FindFile(c.translation, "data/msg1.dat");
    const TRANSLATION_EDIT *const line =
        TranslationFile_FindEdit(file, "0.1.0.0");
    CHECK_EQ_STR(line->replace.text, "Hello");
    const TRANSLATION_EDIT *const name =
        TranslationFile_FindName(file, "0.1.0.0");
    CHECK(name->kind == TRANSLATION_EDIT_NAME);
    CHECK_EQ_STR(name->replace.text, "Reimu");
    CHECK(TranslationFile_FindName(file, "0.1.0.2") == nullptr);
    M_End(&c);
}

TEST(table_files_give_their_whole_keys_as_text)
{
    M_CASE c;
    M_Begin(&c);
    M_LoadOne(
        &c, "music.toml",
        "[1]\n"
        "title = \"Ghostly Dream\"\n"
        "rows.2 = \"No. 1\"\n"
        "[layout]\n"
        "width = 0x20\n"
        "latin = true\n"
        "round = false\n");
    CHECK(Translation_FindFile(c.translation, "music.txt") == nullptr);
    const TRANSLATION_FILE *const file =
        Translation_FindFile(c.translation, "MUSIC");
    CHECK(file != nullptr);
    CHECK_EQ_INT(file->edits.count, 5);
    CHECK_EQ_STR(
        TranslationFile_FindEdit(file, "1.title")->replace.text,
        "Ghostly Dream");
    CHECK_EQ_STR(
        TranslationFile_FindEdit(file, "1.rows.2")->replace.text, "No. 1");
    CHECK_EQ_STR(
        TranslationFile_FindEdit(file, "layout.width")->replace.text, "32");
    CHECK_EQ_STR(
        TranslationFile_FindEdit(file, "layout.latin")->replace.text, "true");
    CHECK_EQ_STR(
        TranslationFile_FindEdit(file, "layout.round")->replace.text, "false");
    M_CheckNoWarning(&c);
    M_End(&c);
}

TEST(stacked_copies_let_the_last_line_win_and_inserts_add_up)
{
    M_CASE c;
    M_Begin(&c);
    const char *const low_text =
        "[lines]\n0 = \"low\"\n1 = \"kept\"\n[after]\n0 = \"low added\"\n";
    const char *const high_text =
        "[lines]\n0 = false\n[after]\n0 = [\"high added\"]\n";
    const M_FILE low[] = {
        { "msg/x.toml", low_text },
        { "images.toml", "\"op/a.pi\" = [{ path = \"low.png\" }]\n" },
    };
    const M_FILE high[] = {
        { "msg/x.toml", high_text },
        { "images.toml", "\"OP/A.PI\" = [{ path = \"high.png\" }]\n" },
    };
    M_Mount(&c, "low", 0, low, 2);
    M_Mount(&c, "high", 10, high, 2);
    M_Load(&c);
    const TRANSLATION_FILE *const file =
        Translation_FindFile(c.translation, "OP/X.TXT");
    const TRANSLATION_EDIT *const line = TranslationFile_FindEdit(file, "0");
    CHECK_EQ_INT(line->kind, TRANSLATION_EDIT_DELETE);
    const TRANSLATION_EDIT_KIND after = TRANSLATION_EDIT_INSERT_AFTER;
    int32_t cursor = -1;
    const TRANSLATION_EDIT *insert =
        TranslationFile_NextInsert(file, "0", after, &cursor);
    CHECK_EQ_STR(insert->commands.items[0].text, "low added");
    insert = TranslationFile_NextInsert(file, "0", after, &cursor);
    CHECK_EQ_STR(insert->commands.items[0].text, "high added");
    CHECK(TranslationFile_NextInsert(file, "0", after, &cursor) == nullptr);
    CHECK_EQ_STR(TranslationFile_FindEdit(file, "1")->replace.text, "kept");
    CHECK(TranslationFile_FindEdit(file, "2") == nullptr);
    const TRANSLATION_FILE *const images =
        Translation_FindFile(c.translation, "op/a.pi");
    CHECK_EQ_INT(images->edits.count, 2);
    CHECK_EQ_STR(images->edits.items[0].image.path, "low.png");
    CHECK_EQ_STR(images->edits.items[1].image.path, "high.png");
    M_CheckNoWarning(&c);
    M_End(&c);
}

TEST(files_the_game_never_asks_for_warn)
{
    M_CASE c;
    M_Begin(&c);
    const M_FILE files[] = {
        { "msg/x.toml", "[lines]\n0 = \"zero\"\n" },
        { "msg/typo.toml", "\n[lines]\n0 = \"one\"\n" },
        { "images.toml", "\"op/none.pi\" = [{ path = \"a.png\" }]\n" },
    };
    M_Mount(&c, "source", 0, files, 3);
    M_Load(&c);
    CHECK(Translation_FindFile(c.translation, "op/x.txt") != nullptr);
    CHECK(Translation_FindFile(c.translation, "op/none.txt") == nullptr);
    Translation_WarnUnused(c.translation);
    M_CheckWarned(
        &c,
        "msg/typo.toml in source, line 3: typo skipped: the game translates "
        "no");
    M_CheckWarned(&c, "images.toml in source, line 1: op/none.pi skipped");
    char *const warnings = M_Warnings(&c);
    CHECK(strstr(warnings, "msg/x.toml") == nullptr);
    Mem_Free(warnings);
    M_End(&c);
}

TEST(keys_parse_in_one_spelling)
{
    int32_t numbers[2] = { -1, -1 };
    CHECK(Translation_ParseKey("3.12", 2, numbers));
    CHECK_EQ_INT(numbers[0], 3);
    CHECK_EQ_INT(numbers[1], 12);
    CHECK(Translation_ParseKey("0", 1, numbers));
    CHECK_EQ_INT(numbers[0], 0);
    CHECK(!Translation_ParseKey("03", 1, numbers));
    CHECK(!Translation_ParseKey("3", 2, numbers));
    CHECK(!Translation_ParseKey("3.4", 1, numbers));
    CHECK(!Translation_ParseKey("3.", 2, numbers));
    CHECK(!Translation_ParseKey("a", 1, numbers));
    CHECK(!Translation_ParseKey("", 1, numbers));
    CHECK(!Translation_ParseKey("99999999999", 1, numbers));
}

TEST(edit_warnings_name_the_file_and_line)
{
    M_CASE c;
    M_Begin(&c);
    M_LoadOne(&c, "msg/x.toml", "[lines]\n\n9.9 = \"nowhere\"\n");
    const TRANSLATION_FILE *const file =
        Translation_FindFile(c.translation, "op/x.txt");
    TranslationEdit_Warn(&file->edits.items[0], "the file has no such line");
    M_CheckWarned(
        &c,
        "msg/x.toml in source, line 3: lines.9.9 skipped: the file has no "
        "such line");
    M_End(&c);
}

static bool M_IsZero(const void *const structure, const char *const key)
{
    CHECK(structure == nullptr);
    return strcmp(key, "0") == 0;
}

TEST(unknown_keys_and_images_warn)
{
    M_CASE c;
    M_Begin(&c);
    const M_FILE files[] = {
        { "msg/x.toml", "[lines]\n0 = \"zero\"\n1 = false\n" },
        { "images.toml", "\"x.txt\" = [{ path = \"x.png\" }]\n" },
    };
    M_Mount(&c, "source", 0, files, 2);
    M_Load(&c);
    const TRANSLATION_FILE *const file =
        Translation_FindFile(c.translation, "op/x.txt");
    TranslationFile_WarnUnknown(file, nullptr, M_IsZero);
    TranslationFile_WarnUnknown(nullptr, nullptr, M_IsZero);
    M_CheckWarned(&c, "line 3: lines.1 skipped: the data file has no such");
    const TRANSLATION_FILE *const images =
        Translation_FindFile(c.translation, "x.txt");
    TranslationFile_WarnUnknown(images, nullptr, M_IsZero);
    M_CheckWarned(&c, "images.toml in source, line 1: image x.png skipped");
    M_CheckWarned(&c, "skipped: the game takes no image here");
    char *const warnings = M_Warnings(&c);
    CHECK(strstr(warnings, "line 2:") == nullptr);
    Mem_Free(warnings);
    M_End(&c);
}

TEST(block_commands_check_their_values)
{
    M_CASE c;
    M_Begin(&c);
    M_LoadOne(
        &c, "msg/x.toml",
        "[after]\n"
        "0 = [\n"
        "  { gaiji = 0x10 },\n"
        "  { delay = -3 },\n"
        "  { key = 30 },\n"
        "  { key = true },\n"
        "  { text = \"said\" },\n"
        "  { color = \"red\" },\n"
        "  { delay = true },\n"
        "  { key = false },\n"
        "  { box = 1 },\n"
        "  { frown = 1 },\n"
        "  { color = { of = 1 } },\n"
        "  { gaiji = 0x100000000 },\n"
        "  7,\n"
        "]\n");
    const TRANSLATION_FILE *const file =
        Translation_FindFile(c.translation, "op/x.txt");
    const TRANSLATION_COMMANDS *const commands = &file->edits.items[0].commands;
    CHECK_EQ_INT(commands->count, 5);
    CHECK(commands->items[0].kind == TRANSLATION_COMMAND_GAIJI);
    CHECK_EQ_INT(commands->items[0].number, 16);
    CHECK(commands->items[1].kind == TRANSLATION_COMMAND_DELAY);
    CHECK_EQ_INT(commands->items[1].number, -3);
    CHECK(commands->items[2].kind == TRANSLATION_COMMAND_KEY);
    CHECK_EQ_INT(commands->items[2].number, 30);
    CHECK(commands->items[2].has_number);
    CHECK(commands->items[3].kind == TRANSLATION_COMMAND_KEY);
    CHECK(!commands->items[3].has_number);
    CHECK_EQ_STR(commands->items[3].text, "");
    CHECK(commands->items[4].kind == TRANSLATION_COMMAND_TEXT);
    CHECK_EQ_STR(commands->items[4].text, "said");
    M_CheckWarned(&c, "line 8: after.0.color skipped: it takes a number");
    M_CheckWarned(&c, "line 9: after.0.delay skipped: it takes a number");
    M_CheckWarned(&c, "line 10: after.0.key skipped: key takes a number or");
    M_CheckWarned(&c, "line 11: after.0.box skipped: box takes true");
    M_CheckWarned(&c, "line 12: after.0.frown skipped: a command that the");
    M_CheckWarned(&c, "line 13: after.0.color.of skipped: a command that");
    M_CheckWarned(&c, "line 14: after.0.gaiji skipped: it takes a number");
    M_CheckWarned(&c, "line 15: after.0 skipped: a command that is not a");
    M_End(&c);
}

TEST(bad_values_warn_and_are_skipped)
{
    M_CASE c;
    M_Begin(&c);
    const M_FILE files[] = {
        {
            "msg/x.toml",
            "title = \"x\"\n"
            "before = [\"no key\"]\n"
            "[lines]\n"
            "0 = 3\n"
            "1 = true\n"
            "[after]\n"
            "2 = false\n"
            "[say]\n"
            "3 = \"x\"\n",
        },
        {
            "images.toml",
            "\"a.pi\" = \"a.png\"\n"
            "\"b.pi\" = [{ x = 1 }, { path = \"b.png\", x = \"1\" }]\n"
            "\"c.pi\" = [{ path = \"c.png\", size = 2 }]\n",
        },
        {
            "strings.toml",
            "KEY = 1\n"
            "LIST = [\"a\"]\n"
            "[menu.page]\n"
            "KEY = \"two tables deep\"\n",
        },
        { "end/bad.toml", "[lines]\n0 = 01\n" },
        { "music.toml", "1 = [\"a\"]\n2 = []\n" },
    };
    M_Mount(&c, "source", 0, files, 5);
    M_Load(&c);
    M_CheckWarned(&c, "msg/x.toml in source, line 1: title skipped: a table");
    M_CheckWarned(&c, "line 2: before skipped: no key");
    M_CheckWarned(&c, "line 4: lines.0 skipped: a line that is not a string");
    M_CheckWarned(&c, "line 5: lines.1 skipped: a line that is not");
    M_CheckWarned(&c, "line 7: after.2 skipped: a line that is not");
    M_CheckWarned(&c, "line 9: say.3 skipped: a table that the format lacks");
    M_CheckWarned(&c, "images.toml in source, line 1: a.pi skipped: an image");
    M_CheckWarned(&c, "line 2: b.pi skipped: an image with no path");
    M_CheckWarned(&c, "line 2: b.pi.x skipped: a position that is not a");
    M_CheckWarned(&c, "line 3: c.pi.size skipped: a field that an image");
    M_CheckWarned(&c, "strings.toml in source, line 1: KEY skipped: a value");
    M_CheckWarned(&c, "line 2: LIST skipped: a list, which this file");
    M_CheckWarned(&c, "line 4: menu.page.KEY skipped: a key more than one");
    M_CheckWarned(&c, "end/bad.toml in source skipped: line 2: a number with");
    M_CheckWarned(&c, "music.toml in source, line 1: 1 skipped: a list");
    M_CheckWarned(&c, "music.toml in source, line 2: 2 skipped: a list");
    const char *const keys[] = { "KEY" };
    const char *const defaults[] = { "default" };
    const char *strings[1];
    memcpy(strings, defaults, sizeof(defaults));
    Translation_LoadStrings(c.translation, keys, defaults, 1, strings);
    CHECK(strings[0] == defaults[0]);
    CHECK(Translation_FindFile(c.translation, "bad.txt") == nullptr);
    const TRANSLATION_FILE *const file =
        Translation_FindFile(c.translation, "op/x.txt");
    CHECK_EQ_INT(file->edits.count, 0);
    const TRANSLATION_FILE *const b =
        Translation_FindFile(c.translation, "b.pi");
    CHECK_EQ_INT(b->edits.count, 1);
    CHECK_EQ_STR(b->edits.items[0].image.path, "b.png");
    CHECK_EQ_INT(b->edits.items[0].image.x, 0);
    M_End(&c);
}

TEST(a_copy_replaces_the_strings_it_gives)
{
    M_CASE c;
    M_Begin(&c);
    const char *strings[M_STRING_COUNT];
    const char *const text =
        "# The title\n"
        "TITLE = 'Eastern \\ Dream'\n"
        "\n"
        "NOTE  = \"line one\\nline\\ttwo\"\r\n";
    M_LoadStrings(&c, text, nullptr, strings);
    CHECK_EQ_STR(strings[0], "Eastern \\ Dream");
    CHECK(strings[1] == m_Defaults[1]);
    CHECK_EQ_STR(strings[2], "line one\nline\ttwo");
    Translation_FreeStrings(m_Defaults, M_STRING_COUNT, strings);
    M_End(&c);
}

TEST(the_highest_copy_wins_over_the_copies_below)
{
    M_CASE c;
    M_Begin(&c);
    const char *strings[M_STRING_COUNT];
    const char *const low = "TITLE = \"A\"\nNOTE = \"N\"\n";
    const char *const high = "TITLE = \"B\"\n";
    M_LoadStrings(&c, low, high, strings);
    CHECK_EQ_STR(strings[0], "B");
    CHECK_EQ_STR(strings[2], "N");
    M_CheckNoWarning(&c);
    Translation_FreeStrings(m_Defaults, M_STRING_COUNT, strings);
    M_End(&c);
}

TEST(a_copy_skips_unknown_keys_and_other_conversions)
{
    M_CASE c;
    M_Begin(&c);
    const char *strings[M_STRING_COUNT];
    const char *const text =
        "LIVES = \"Lives\"\n"
        "SCORE = \"Points %s\"\n";
    M_LoadStrings(&c, text, nullptr, strings);
    CHECK(strings[0] == m_Defaults[0]);
    CHECK(strings[1] == m_Defaults[1]);
    M_CheckWarned(&c, "strings.toml in low, line 1: LIVES skipped: a key");
    M_CheckWarned(&c, "line 2: SCORE skipped: other printf conversions");
    M_End(&c);
}

TEST(strings_outlive_the_translation_until_freed)
{
    M_CASE c;
    M_Begin(&c);
    const char *strings[M_STRING_COUNT];
    M_LoadStrings(&c, "TITLE = \"Moon\"\n", nullptr, strings);
    Translation_Free(c.translation);
    c.translation = nullptr;
    CHECK_EQ_STR(strings[0], "Moon");
    Translation_FreeStrings(m_Defaults, M_STRING_COUNT, strings);
    CHECK(strings[0] == m_Defaults[0]);
    M_End(&c);
}

TEST(string_keys_match_in_any_case)
{
    M_CASE c;
    M_Begin(&c);
    const char *strings[M_STRING_COUNT];
    M_LoadStrings(&c, "title = \"Moon\"\nNote = \"Sun\"\n", nullptr, strings);
    CHECK_EQ_STR(strings[0], "Moon");
    CHECK_EQ_STR(strings[2], "Sun");
    M_CheckNoWarning(&c);
    Translation_FreeStrings(m_Defaults, M_STRING_COUNT, strings);
    M_End(&c);
}

TEST(string_tables_join_their_name_and_key)
{
    M_CASE c;
    M_Begin(&c);
    M_LoadOne(
        &c, "strings.toml",
        "pause = \"Pause\"\n"
        "\n"
        "[title]\n"
        "start = \"Start\"\n"
        "QUIT  = \"Quit\"\n"
        "\n"
        "[title.menu]\n"
        "music = \"Music\"\n");
    const char *const keys[] = { "TITLE_START", "TITLE_QUIT", "PAUSE" };
    const char *const defaults[] = { "start", "quit", "pause" };
    const char *strings[3];
    memcpy(strings, defaults, sizeof(defaults));
    Translation_LoadStrings(c.translation, keys, defaults, 3, strings);
    CHECK_EQ_STR(strings[0], "Start");
    CHECK_EQ_STR(strings[1], "Quit");
    CHECK_EQ_STR(strings[2], "Pause");
    M_CheckWarned(
        &c, "strings.toml in source, line 8: title.menu.music skipped: a key");
    Translation_FreeStrings(defaults, 3, strings);
    M_End(&c);
}

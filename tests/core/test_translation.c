#include "tests/test.h"
#include "tests/test_allocator.h"

#include "core/base/log.h"
#include "core/base/memory.h"
#include "core/io/reader.h"
#include "core/text/translation.h"
#include "core/vfs.h"

#include <stdio.h>
#include <string.h>

#define M_FILE_COUNT 4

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
        if (file->path != nullptr && strcmp(path, file->path) == 0) {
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
            c->vfs, "translation.txt", &c->test.allocator, &c->translation),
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

static void M_LoadOne(M_CASE *const c, const char *const text)
{
    const M_FILE files[] = { { "translation.txt", text } };
    M_Mount(c, "source", 0, files, 1);
    M_Load(c);
}

// Loads low, unless nullptr, as a mod's copy and high, unless nullptr, as
// the copy of a mod above it, and takes the strings of m_Keys from them
// into strings, which start as m_Defaults.
static void M_LoadStrings(
    M_CASE *const c, const char *const low, const char *const high,
    const char **const strings)
{
    if (low != nullptr) {
        const M_FILE files[] = { { "translation.txt", low } };
        M_Mount(c, "low", 0, files, 1);
    }
    if (high != nullptr) {
        const M_FILE files[] = { { "translation.txt", high } };
        M_Mount(c, "mod", 1, files, 1);
    }
    M_Load(c);
    memcpy(strings, m_Defaults, sizeof(m_Defaults));
    Translation_LoadStrings(
        c->translation, m_Keys, m_Defaults, M_STRING_COUNT, strings);
}

TEST(sections_give_strings_and_edits)
{
    M_CASE c;
    M_Begin(&c);
    M_LoadOne(
        &c,
        "\xEF\xBB\xBF# notes\n"
        "game th04\n"
        "language en\n"
        "\n"
        "[strings]\n"
        "PAUSE_RESUME = Resume   # trailing comment\n"
        "TITLE=\\sTwo\\nlines \\# \\\\\r\n"
        "[OP\\_MUSIC.TXT]\n"
        "line 0.2    The title theme.\n"
        "  color 3\n"
        "delete 3.4\n"
        "after 4\n"
        "  box\n"
        "\n"
        "\tcolor 2\n"
        "  text  A whole new screen.\n"
        "  key\n"
        "before 0\n"
        "  text An added first line.\n"
        "image   title.png\n"
        "image title.png 16 -8\n");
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
        Translation_FindFile(c.translation, "op/_music.txt");
    CHECK(file != nullptr);
    CHECK_EQ_INT(file->edits.count, 6);
    const TRANSLATION_EDIT *const edits = file->edits.items;
    CHECK(edits[0].kind == TRANSLATION_EDIT_REPLACE);
    CHECK_EQ_STR(edits[0].key, "0.2");
    CHECK_EQ_STR(edits[0].replace.text, "The title theme.");
    CHECK_EQ_INT(edits[0].replace.commands.count, 1);
    CHECK_EQ_INT(edits[0].replace.commands.items[0].number, 3);
    CHECK(edits[1].kind == TRANSLATION_EDIT_DELETE);
    CHECK(edits[2].kind == TRANSLATION_EDIT_INSERT_AFTER);
    CHECK_EQ_INT(edits[2].commands.count, 4);
    const TRANSLATION_COMMAND *const commands = edits[2].commands.items;
    CHECK(commands[0].kind == TRANSLATION_COMMAND_BOX);
    CHECK(commands[1].kind == TRANSLATION_COMMAND_COLOR);
    CHECK_EQ_INT(commands[1].number, 2);
    CHECK(commands[1].has_number);
    CHECK(commands[2].kind == TRANSLATION_COMMAND_TEXT);
    CHECK_EQ_STR(commands[2].text, "A whole new screen.");
    CHECK(commands[3].kind == TRANSLATION_COMMAND_KEY);
    CHECK(!commands[3].has_number);
    CHECK(edits[3].kind == TRANSLATION_EDIT_INSERT_BEFORE);
    CHECK(edits[4].kind == TRANSLATION_EDIT_IMAGE);
    CHECK_EQ_STR(edits[4].image.path, "title.png");
    CHECK_EQ_INT(edits[4].image.x, 0);
    CHECK_EQ_INT(edits[4].image.y, 0);
    CHECK_EQ_STR(edits[5].image.path, "title.png");
    CHECK_EQ_INT(edits[5].image.x, 16);
    CHECK_EQ_INT(edits[5].image.y, -8);
    CHECK(Translation_FindFile(c.translation, "op/_ED11.TXT") == nullptr);
    char *const warnings = M_Warnings(&c);
    CHECK_EQ_STR(warnings, "");
    Mem_Free(warnings);
    M_End(&c);
}

TEST(no_copy_gives_no_translation)
{
    M_CASE c;
    M_Begin(&c);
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

TEST(includes_read_from_the_same_source)
{
    M_CASE c;
    M_Begin(&c);
    const M_FILE low[] = {
        { "translation.txt", "include text/a.txt\n" },
        { "text/a.txt", "[op/x.txt]\nline 0\tlow\ninclude b.txt\n" },
        { "text/b.txt", "line 1\tlow b\n" },
    };
    const M_FILE high[] = {
        { "translation.txt", "[op/x.txt]\nline 0\thigh\n" },
        { "text/b.txt", "line 1\thigh b\n" },
    };
    M_Mount(&c, "low", 0, low, 3);
    M_Mount(&c, "high", 10, high, 2);
    M_Load(&c);
    const TRANSLATION_FILE *const file =
        Translation_FindFile(c.translation, "op/x.txt");
    CHECK_EQ_INT(file->edits.count, 3);
    CHECK_EQ_STR(file->edits.items[1].replace.text, "low b");
    CHECK_EQ_STR(TranslationFile_FindEdit(file, "0")->replace.text, "high");
    CHECK_EQ_STR(TranslationFile_FindEdit(file, "1")->replace.text, "low b");
    M_End(&c);
}

TEST(include_cycles_and_missing_includes_warn)
{
    M_CASE c;
    M_Begin(&c);
    const M_FILE files[] = {
        { "translation.txt", "include a.txt\ninclude none.txt\n" },
        { "a.txt", "include translation.txt\n[op/x.txt]\nline 0\ta\n" },
    };
    M_Mount(&c, "source", 0, files, 2);
    M_Load(&c);
    M_CheckWarned(&c, "a.txt in source, line 1: translation.txt");
    M_CheckWarned(&c, "an include of a file being read");
    M_CheckWarned(&c, "line 2: none.txt skipped: a missing include");
    CHECK(Translation_FindFile(c.translation, "op/x.txt") != nullptr);
    M_End(&c);
}

TEST(stacked_copies_let_the_last_line_win_and_inserts_add_up)
{
    M_CASE c;
    M_Begin(&c);
    const char *const low_text =
        "[op/x.txt]\nline 0\tlow\nafter 0\n text low added\nline 1\tkept\n";
    const char *const high_text =
        "[op/x.txt]\ndelete 0\nafter 0\n text high added\n";
    const M_FILE low[] = { { "translation.txt", low_text } };
    const M_FILE high[] = { { "translation.txt", high_text } };
    M_Mount(&c, "low", 0, low, 1);
    M_Mount(&c, "high", 10, high, 1);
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
    char *const warnings = M_Warnings(&c);
    CHECK_EQ_STR(warnings, "");
    Mem_Free(warnings);
    M_End(&c);
}

TEST(sections_the_game_never_asks_for_warn)
{
    M_CASE c;
    M_Begin(&c);
    M_LoadOne(&c, "[op/x.txt]\nline 0\tzero\n[op/typo.txt]\nline 0\tone\n");
    CHECK(Translation_FindFile(c.translation, "op/x.txt") != nullptr);
    CHECK(Translation_FindFile(c.translation, "op/none.txt") == nullptr);
    Translation_WarnUnused(c.translation);
    M_CheckWarned(&c, "line 3: [op/typo.txt] skipped: the game translates no");
    char *const warnings = M_Warnings(&c);
    CHECK(strstr(warnings, "[op/x.txt]") == nullptr);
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
    M_LoadOne(&c, "[op/x.txt]\n\nline 9.9\tnowhere\n");
    const TRANSLATION_FILE *const file =
        Translation_FindFile(c.translation, "op/x.txt");
    TranslationEdit_Warn(&file->edits.items[0], "the file has no such line");
    M_CheckWarned(&c, "line 3: line 9.9 skipped: the file has no such line");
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
    M_LoadOne(&c, "[op/x.txt]\nline 0\tzero\ndelete 1\nimage\tx.png\n");
    const TRANSLATION_FILE *const file =
        Translation_FindFile(c.translation, "op/x.txt");
    TranslationFile_WarnUnknown(file, nullptr, M_IsZero);
    TranslationFile_WarnUnknown(nullptr, nullptr, M_IsZero);
    M_CheckWarned(&c, "line 3: delete 1 skipped: the data file has no such");
    M_CheckWarned(&c, "line 4: image");
    M_CheckWarned(&c, "skipped: the game takes no image here");
    char *const warnings = M_Warnings(&c);
    CHECK(strstr(warnings, "line 2:") == nullptr);
    Mem_Free(warnings);
    M_End(&c);
}

TEST(block_commands_parse_their_numbers)
{
    M_CASE c;
    M_Begin(&c);
    M_LoadOne(
        &c,
        "[op/x.txt]\n"
        "after 0\n"
        "  gaiji 0x10\n"
        "  delay -3\n"
        "  key 30\n"
        "  key\n"
        "  color\n"
        "  delay two\n"
        "  gaiji 1 2\n"
        "  key 1 2\n"
        "  frown 1\n");
    const TRANSLATION_FILE *const file =
        Translation_FindFile(c.translation, "op/x.txt");
    const TRANSLATION_COMMANDS *const commands = &file->edits.items[0].commands;
    CHECK_EQ_INT(commands->count, 4);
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
    M_CheckWarned(&c, "line 7: color skipped: it needs one number");
    M_CheckWarned(&c, "line 8: delay skipped: it needs one number");
    M_CheckWarned(&c, "line 9: gaiji skipped: it needs one number");
    M_CheckWarned(&c, "line 10: key skipped: it takes at most one number");
    M_CheckWarned(&c, "line 11: frown skipped: a command that the format");
    M_End(&c);
}

TEST(bad_lines_warn_and_are_skipped)
{
    M_CASE c;
    M_Begin(&c);
    M_LoadOne(
        &c,
        "line 0\toutside\n"
        "  indented\n"
        "[op/x.txt\n"
        "line 0\tin a skipped section\n"
        "[op/x.txt]\n"
        "line 0\tbad \\q\n"
        "line\n"
        "delete 1 extra\n"
        "replace 2\n"
        "image\n"
        "image x.png 1\n"
        "image x.png 1 2 3\n"
        "image x.png a b\n"
        "after 3\n"
        "  box now\n"
        "  text \\q\n"
        "[strings]\n"
        "KEY = \\q\n"
        "KEY text\n"
        "= text\n"
        "language\n");
    M_CheckWarned(&c, "translation.txt in source, line 1: line skipped: a ");
    M_CheckWarned(&c, "line 2: indented skipped: an indented line outside");
    M_CheckWarned(&c, "line 3: [op/x.txt skipped: a section with no name");
    M_CheckWarned(&c, "line 6: 0 skipped: an escape that the format lacks");
    M_CheckWarned(&c, "line 7: line skipped: no key");
    M_CheckWarned(&c, "line 8: 1 skipped: text after the key");
    M_CheckWarned(&c, "line 9: replace skipped: a statement that the format");
    M_CheckWarned(&c, "line 10: image skipped: no path");
    M_CheckWarned(&c, "line 11: 1 skipped: a position that is not two");
    M_CheckWarned(&c, "line 12: 1 2 3 skipped: a position that is not two");
    M_CheckWarned(&c, "line 13: a b skipped: a position that is not two");
    M_CheckWarned(&c, "line 15: box skipped: box takes no argument");
    M_CheckWarned(&c, "line 16: text skipped: an escape");
    M_CheckWarned(&c, "line 18: KEY skipped: an escape");
    M_CheckWarned(&c, "line 19: KEY text skipped: no '='");
    M_CheckWarned(&c, "line 20: = skipped: no key");
    M_CheckWarned(&c, "line 21: language skipped: no value");
    const char *const keys[] = { "KEY" };
    const char *const defaults[] = { "default" };
    const char *strings[1];
    memcpy(strings, defaults, sizeof(defaults));
    Translation_LoadStrings(c.translation, keys, defaults, 1, strings);
    CHECK(strings[0] == defaults[0]);
    char *const warnings = M_Warnings(&c);
    CHECK(strstr(warnings, "line 4") == nullptr);
    Mem_Free(warnings);
    const TRANSLATION_FILE *const file =
        Translation_FindFile(c.translation, "op/x.txt");
    CHECK_EQ_INT(file->edits.count, 1);
    CHECK_EQ_INT(file->edits.items[0].commands.count, 0);
    M_End(&c);
}

TEST(a_copy_replaces_the_strings_it_gives)
{
    M_CASE c;
    M_Begin(&c);
    const char *strings[M_STRING_COUNT];
    const char *const text =
        "[strings]\n"
        "# The title\n"
        "TITLE = Eastern \\\\ Dream\n"
        "\n"
        "NOTE  = line one\\nline\\ttwo\r\n";
    M_LoadStrings(&c, text, nullptr, strings);
    CHECK_EQ_STR(strings[0], "Eastern \\ Dream");
    CHECK(strings[1] == m_Defaults[1]);
    CHECK_EQ_STR(strings[2], "line one\nline\ttwo");
    Translation_FreeStrings(m_Defaults, M_STRING_COUNT, strings);
    M_End(&c);
}

TEST(a_copy_keeps_the_first_line_of_a_repeated_key)
{
    M_CASE c;
    M_Begin(&c);
    const char *strings[M_STRING_COUNT];
    const char *const text = "[strings]\nSCORE = Points %d\nSCORE = Top %d\n";
    M_LoadStrings(&c, text, nullptr, strings);
    CHECK_EQ_STR(strings[1], "Points %d");
    M_CheckWarned(
        &c,
        "translation.txt in low, line 3: SCORE skipped: a key that this "
        "copy gave before");
    Translation_FreeStrings(m_Defaults, M_STRING_COUNT, strings);
    M_End(&c);
}

TEST(the_highest_copy_wins_over_the_copies_below)
{
    M_CASE c;
    M_Begin(&c);
    const char *strings[M_STRING_COUNT];
    const char *const low = "[strings]\nTITLE = A\nNOTE = N\n";
    const char *const high = "[strings]\nTITLE = B\n";
    M_LoadStrings(&c, low, high, strings);
    CHECK_EQ_STR(strings[0], "B");
    CHECK_EQ_STR(strings[2], "N");
    char *const warnings = M_Warnings(&c);
    CHECK_EQ_STR(warnings, "");
    Mem_Free(warnings);
    Translation_FreeStrings(m_Defaults, M_STRING_COUNT, strings);
    M_End(&c);
}

TEST(a_copy_skips_unknown_keys_and_other_conversions)
{
    M_CASE c;
    M_Begin(&c);
    const char *strings[M_STRING_COUNT];
    const char *const text =
        "[strings]\n"
        "LIVES = Lives\n"
        "SCORE = Points %s\n"
        "TITLE = bad \\q escape\n";
    M_LoadStrings(&c, text, nullptr, strings);
    CHECK(strings[0] == m_Defaults[0]);
    CHECK(strings[1] == m_Defaults[1]);
    M_CheckWarned(&c, "translation.txt in low, line 2: LIVES skipped: a key");
    M_CheckWarned(&c, "line 3: SCORE skipped: other printf conversions");
    M_CheckWarned(&c, "line 4: TITLE skipped: an escape");
    M_End(&c);
}

TEST(strings_outlive_the_translation_until_freed)
{
    M_CASE c;
    M_Begin(&c);
    const char *strings[M_STRING_COUNT];
    M_LoadStrings(&c, "[strings]\nTITLE = Moon\n", nullptr, strings);
    Translation_Free(c.translation);
    c.translation = nullptr;
    CHECK_EQ_STR(strings[0], "Moon");
    Translation_FreeStrings(m_Defaults, M_STRING_COUNT, strings);
    CHECK(strings[0] == m_Defaults[0]);
    M_End(&c);
}

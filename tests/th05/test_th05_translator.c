#include "tests/test.h"
#include "tests/test_strings.h"
#include "th05/assets/translator/apply.h"

#include "core/base/arena.h"
#include "core/base/log.h"
#include "core/base/memory.h"
#include "core/text/font_registry.h"

#include <stdio.h>
#include <string.h>

static ARENA m_Memory;
static PROGRAM_ASSETS m_Assets;
static VERDICT_DATA m_Verdict;
static DIALOGUE_COMMAND m_DialogueCommands[CHARACTER_COUNT][8];
static FILE *m_Log;

static void M_Begin(void)
{
    FontRegistry_Reset(false);
    uint8_t *const rom = Mem_AllocZ(288768);
    for (uint8_t code = 'A'; code <= 'D'; code++) {
        rom[0x800 + code * 16] = 0x80;
    }
    FontRegistry_AddFile("FONT.ROM", "translation test font", rom, 288768);
    Mem_Free(rom);
    memset(&m_Assets, 0, sizeof(m_Assets));
    CHECK(Result_Ignore(FontAssets_Load(&m_Assets.font)));
    Arena_Create(&m_Memory, "TH05 translator test", 4 * 1024 * 1024);
    memset(&m_Verdict, 0, sizeof(m_Verdict));
    m_Assets.verdict.data = &m_Verdict;
    m_Log = tmpfile();
    Log_SetFile(m_Log);
}

static void M_End(void)
{
    Log_SetFile(nullptr);
    fclose(m_Log);
    Arena_Free(&m_Memory);
    FontAssets_Free(&m_Assets.font);
    FontRegistry_Reset(false);
}

// Returns the warnings so far, which the caller frees.
static char *M_Warnings(void)
{
    fflush(m_Log);
    const long size = ftell(m_Log);
    rewind(m_Log);
    char *const text = Mem_AllocZ((size_t)size + 1);
    CHECK(fread(text, 1, (size_t)size, m_Log) == (size_t)size);
    return text;
}

static void M_CheckWarned(const char *const part)
{
    char *const warnings = M_Warnings();
    CHECK(strstr(warnings, part) != nullptr);
    Mem_Free(warnings);
}

static void M_Apply(const char *const text)
{
    TRANSLATION *const translation = TestStrings_ReadTranslation(text);
    const ALLOCATOR *const allocator = Arena_Allocator(&m_Memory);
    CHECK(Result_Ignore(Translator_Apply(translation, allocator, &m_Assets)));
    Translation_WarnUnused(translation);
    Translation_Free(translation);
}

static void M_AddCut(CUT_SCRIPT *const script, const CUT_COMMAND_KIND kind)
{
    const CUT_COMMAND command = { .kind = kind, .values = { 7 } };
    Array_Append(&script->commands, command);
}

// Gives character's script of _DM00.TX2 the commands of kinds.
static DIALOGUE_SCRIPT *M_SetDialogue(
    const int32_t character, const DIALOGUE_COMMAND_KIND *const kinds,
    const int32_t count)
{
    DIALOGUE_COMMAND *const commands = m_DialogueCommands[character];
    for (int32_t i = 0; i < count; i++) {
        commands[i] = (DIALOGUE_COMMAND) { .command.kind = kinds[i] };
    }
    DIALOGUE_SCRIPT *const script = &m_Assets.dialogue.scripts[character][0];
    script->commands = commands;
    script->count = count;
    return script;
}

TEST(cutscene_spans_take_replaces_deletes_and_inserts)
{
    M_Begin();
    CUT_SCRIPT *const script = &m_Assets.cutscene.scripts[0][0];
    Array_Create(&script->commands, Arena_Allocator(&m_Memory));
    const CUT_COMMAND_KIND kinds[] = {
        CUT_TEXT, CUT_TEXT, CUT_LINE, CUT_TEXT, CUT_COLOR, CUT_TEXT, CUT_STOP,
    };
    for (size_t i = 0; i < ARRAY_SIZE(kinds); i++) {
        M_AddCut(script, kinds[i]);
    }
    M_Apply(
        "[op/_ED00.TXT]\n"
        "line 0  DC\n"
        "delete 1\n"
        "after 0\n"
        "  color 3\n"
        "  text A\n"
        "  picture_load x.pi\n"
        "before 1\n"
        "  box\n"
        "line 9  nowhere\n"
        "[op/none.txt]\n");
    const CUT_COMMAND_KIND expected[] = {
        CUT_TEXT, CUT_TEXT, CUT_COLOR, CUT_TEXT,
        CUT_LINE, CUT_BOX,  CUT_COLOR, CUT_STOP,
    };
    CHECK_EQ_INT(script->commands.count, (int32_t)ARRAY_SIZE(expected));
    for (int32_t i = 0; i < script->commands.count; i++) {
        CHECK_EQ_INT(script->commands.items[i].kind, expected[i]);
    }
    CHECK_EQ_INT(script->commands.items[0].text.count, 1);
    CHECK_EQ_INT(script->commands.items[2].values[0], 3);
    CHECK(script->commands.items[5].box);
    CHECK_EQ_INT(script->commands.items[6].values[0], 7);
    M_CheckWarned("line 7: picture_load skipped");
    M_CheckWarned("line 10: line 9 skipped: the data file has no such unit");
    M_CheckWarned(
        "[op/none.txt] skipped: the game translates no data file by that name");
    M_End();
}

TEST(a_long_cutscene_line_opens_a_new_box)
{
    M_Begin();
    CUT_SCRIPT *const script = &m_Assets.cutscene.scripts[1][0];
    Array_Create(&script->commands, Arena_Allocator(&m_Memory));
    M_AddCut(script, CUT_TEXT);
    M_AddCut(script, CUT_STOP);
    // The pen wraps at glyphs 29, 55, 81 and 107; the last wrap is past
    // the box.
    char text[160];
    char line[111];
    memset(line, 'A', 110);
    line[110] = '\0';
    snprintf(text, sizeof(text), "[op/_ED10.TXT]\nline 0  %s\n", line);
    M_Apply(text);
    CHECK_EQ_INT(script->commands.count, 111);
    int32_t boxes = 0;
    for (int32_t i = 0; i < script->commands.count; i++) {
        boxes += script->commands.items[i].box ? 1 : 0;
    }
    CHECK_EQ_INT(boxes, 1);
    CHECK(script->commands.items[107].box);
    M_End();
}

TEST(dialogue_lines_are_keyed_by_character_box_and_line)
{
    M_Begin();
    const DIALOGUE_COMMAND_KIND reimu[] = {
        DIALOGUE_BOX, DIALOGUE_TEXT, DIALOGUE_LINE, DIALOGUE_TEXT,
        DIALOGUE_KEY, DIALOGUE_BOX,  DIALOGUE_TEXT, DIALOGUE_STOP,
    };
    const DIALOGUE_COMMAND_KIND marisa[] = {
        DIALOGUE_BOX,
        DIALOGUE_TEXT,
        DIALOGUE_KEY,
    };
    const DIALOGUE_SCRIPT *const first =
        M_SetDialogue(0, reimu, (int32_t)ARRAY_SIZE(reimu));
    const DIALOGUE_SCRIPT *const second =
        M_SetDialogue(1, marisa, (int32_t)ARRAY_SIZE(marisa));
    M_Apply(
        "[main/_DM00.TX2]\n"
        "line 0.0.1  C\n"
        "before 0.0.0\n"
        "  gaiji 2\n"
        "  bogus 1\n"
        "  gaiji 300\n"
        "after 0.1.0\n"
        "  box\n"
        "  text D\n"
        "  sprite 5 16 32\n"
        "line 1.0.0  AB\n"
        "line 2.0.0  nowhere\n");
    const DIALOGUE_COMMAND_KIND expected[] = {
        DIALOGUE_BOX,  DIALOGUE_GAIJI, DIALOGUE_TEXT, DIALOGUE_LINE,
        DIALOGUE_TEXT, DIALOGUE_KEY,   DIALOGUE_BOX,  DIALOGUE_TEXT,
        DIALOGUE_KEY,  DIALOGUE_BOX,   DIALOGUE_TEXT, DIALOGUE_STOP,
    };
    CHECK_EQ_INT(first->count, (int32_t)ARRAY_SIZE(expected));
    for (int32_t i = 0; i < first->count; i++) {
        CHECK_EQ_INT(first->commands[i].command.kind, expected[i]);
    }
    CHECK_EQ_INT(first->commands[1].command.value, 2);
    CHECK_EQ_INT(first->commands[4].glyph.selector, 'C');
    CHECK_EQ_INT(second->count, 4);
    CHECK_EQ_INT(second->commands[2].glyph.selector, 'B');
    M_CheckWarned("line 5: bogus skipped");
    M_CheckWarned("line 6: gaiji skipped: a number outside 0 to 255");
    M_CheckWarned("line 10: sprite skipped: a command that the format");
    M_CheckWarned("line 12: line 2.0.0 skipped");
    M_End();
}

TEST(music_room_comments_keep_their_size)
{
    M_Begin();
    m_Assets.music.track_counts[2] = 4;
    M_Apply(
        "[music/_music2.txt]\n"
        "line 3.1  ABC\n"
        "after 3.9\n"
        "  text D\n"
        "line 4.0  past the tracks\n");
    CHECK_EQ_INT(m_Assets.music.comments[2][3][1].count, 3);
    M_CheckWarned("track 3 keeps its first 10 comment lines of 11");
    M_CheckWarned("line 5: line 4.0 skipped");
    M_End();
}

TEST(verdict_edits_keep_its_entry_count)
{
    M_Begin();
    M_Apply("[op/_UDE.TXT]\nline 3  AB\n");
    CHECK_EQ_INT(m_Verdict.commentary[3].count, 2);
    M_Apply("[op/_UDE.TXT]\ndelete 4\n");
    CHECK_EQ_INT(m_Verdict.commentary[3].count, 2);
    M_CheckWarned("leave 34 commentary entries instead of 35");
    M_End();
}

TEST(no_translation_changes_nothing)
{
    M_Begin();
    const PROGRAM_ASSETS before = m_Assets;
    CHECK(Result_Ignore(
        Translator_Apply(nullptr, Arena_Allocator(&m_Memory), &m_Assets)));
    CHECK(memcmp(&before, &m_Assets, sizeof(before)) == 0);
    M_End();
}

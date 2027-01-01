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
    // The stream goes on to take writes, and C wants a seek between a read
    // and a write: Windows drops the writes without one.
    fseek(m_Log, 0, SEEK_END);
    return text;
}

static void M_CheckWarned(const char *const part)
{
    char *const warnings = M_Warnings();
    CHECK(strstr(warnings, part) != nullptr);
    Mem_Free(warnings);
}

static void M_Apply(const char *const path, const char *const text)
{
    TRANSLATION *const translation = TestStrings_ReadFile(path, text);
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
    script->untranslated = nullptr;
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
        "end/_ED00.toml",
        "[lines]\n"
        "0 = 'DC'\n"
        "1 = false\n"
        "9 = 'nowhere'\n"
        "\n"
        "[before]\n"
        "1 = [{box = true}]\n"
        "\n"
        "[after]\n"
        "0 = [{color = 3}, 'A', {picture_load = 'x.pi'}]\n");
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
    M_CheckWarned("line 10: after.0.picture_load skipped");
    M_CheckWarned("line 4: lines.9 skipped: the data file has no such unit");
    M_Apply("text/none.toml", "[lines]\n0 = 'A'\n");
    M_CheckWarned(
        "line 2: none skipped: the game translates no data file by that name");
    M_End();
}

TEST(a_replacement_with_a_block_places_its_own_colors)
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
    // The block's color takes the place of the span's color 7, which
    // would otherwise follow the new text.
    M_Apply(
        "end/_ED00.toml",
        "[lines]\n"
        "1 = ['B', {color = 2}, 'C']\n");
    const CUT_COMMAND_KIND expected[] = {
        CUT_TEXT, CUT_TEXT, CUT_LINE, CUT_TEXT, CUT_COLOR, CUT_TEXT, CUT_STOP,
    };
    CHECK_EQ_INT(script->commands.count, (int32_t)ARRAY_SIZE(expected));
    for (int32_t i = 0; i < script->commands.count; i++) {
        CHECK_EQ_INT(script->commands.items[i].kind, expected[i]);
    }
    CHECK_EQ_INT(script->commands.items[4].values[0], 2);
    M_End();
}

// Replaces the one span of an ending script with line, which holds count
// glyphs, and returns the script.
static CUT_SCRIPT *M_LayOutLine(const char *const line, const int32_t count)
{
    CUT_SCRIPT *const script = &m_Assets.cutscene.scripts[1][0];
    Array_Create(&script->commands, Arena_Allocator(&m_Memory));
    M_AddCut(script, CUT_TEXT);
    M_AddCut(script, CUT_STOP);
    char text[512];
    snprintf(text, sizeof(text), "[lines]\n0 = '%s'\n", line);
    M_Apply("end/_ED10.toml", text);
    CHECK_EQ_INT(script->commands.count, count + 1);
    return script;
}

// Returns the number of commands in script that open a new box.
static int32_t M_Boxes(const CUT_SCRIPT *const script)
{
    int32_t boxes = 0;
    for (int32_t i = 0; i < script->commands.count; i++) {
        boxes += script->commands.items[i].box ? 1 : 0;
    }
    return boxes;
}

TEST(a_long_ascii_cutscene_line_opens_a_new_box)
{
    M_Begin();
    // ASCII moves the pen 8 pixels: the pen wraps at glyphs 59, 111, 163
    // and 215, and the last wrap is past the box.
    char line[221];
    memset(line, 'A', 220);
    line[220] = '\0';
    const CUT_SCRIPT *const script = M_LayOutLine(line, 220);
    CHECK_EQ_INT(M_Boxes(script), 1);
    CHECK(script->commands.items[215].box);
    M_End();
}

TEST(a_long_japanese_cutscene_line_opens_a_new_box)
{
    M_Begin();
    // The pen wraps at glyphs 29, 55, 81 and 107; the last wrap is past
    // the box.
    char line[110 * 3 + 1] = "";
    for (int32_t i = 0; i < 110; i++) {
        strcat(line, "あ");
    }
    const CUT_SCRIPT *const script = M_LayOutLine(line, 110);
    CHECK_EQ_INT(M_Boxes(script), 1);
    CHECK(script->commands.items[107].box);
    M_End();
}

TEST(a_cutscene_word_that_crosses_the_edge_moves_to_the_next_row)
{
    M_Begin();
    // The space after 58 letters ends at 552, where the three letters after
    // it do not fit, and the row after it starts one glyph earlier than
    // without the wrap: the long word that follows breaks at glyphs 110 and
    // 162 and runs past the box at 214, not 215.
    char line[221];
    memset(line, 'A', 220);
    line[58] = ' ';
    line[62] = ' ';
    line[220] = '\0';
    const CUT_SCRIPT *const script = M_LayOutLine(line, 220);
    CHECK_EQ_INT(CutsceneAssets_GetWordWidth(script, 0), 58 * 8);
    CHECK_EQ_INT(CutsceneAssets_GetWordWidth(script, 58), 0);
    CHECK_EQ_INT(M_Boxes(script), 1);
    CHECK(script->commands.items[214].box);
    M_End();
}

TEST(a_cutscene_word_after_japanese_text_moves_to_the_next_row)
{
    M_Begin();
    // 29 kana end at 544, where three letters do not fit. The row after
    // them starts at glyph 29, and the long word that follows runs past the
    // box at 184, not 186.
    char line[29 * 3 + 4 + 160 + 1] = "";
    for (int32_t i = 0; i < 29; i++) {
        strcat(line, "あ");
    }
    strcat(line, "AAA ");
    memset(line + strlen(line), 'A', 160);
    const CUT_SCRIPT *const script = M_LayOutLine(line, 193);
    CHECK_EQ_INT(CutsceneAssets_GetWordWidth(script, 29), 24);
    CHECK_EQ_INT(M_Boxes(script), 1);
    CHECK(script->commands.items[184].box);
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
        "msg/_DM00.toml",
        "[lines]\n"
        "'0.0.1' = 'C'\n"
        "'1.0.0' = 'AB'\n"
        "'2.0.0' = 'nowhere'\n"
        "\n"
        "[before]\n"
        "'0.0.0' = [{gaiji = 2}, {bogus = '1'}, {gaiji = 300}]\n"
        "\n"
        "[after]\n"
        "'0.1.0' = [{box = true}, 'D', {sprite = '5 16 32'}]\n");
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
    CHECK(first->untranslated->commands == m_DialogueCommands[0]);
    CHECK_EQ_INT(first->untranslated->count, (int32_t)ARRAY_SIZE(reimu));
    CHECK(first->untranslated->untranslated == nullptr);
    M_CheckWarned("line 7: before.0.0.0.bogus skipped");
    M_CheckWarned("line 7: gaiji skipped: a number outside 0 to 255");
    M_CheckWarned("line 10: after.0.1.0.sprite skipped: a command that");
    M_CheckWarned("line 4: lines.2.0.0 skipped");
    M_End();
}

TEST(music_room_comments_keep_their_size)
{
    M_Begin();
    m_Assets.music.track_counts[2] = 4;
    M_Apply(
        "text/_music2.toml",
        "[lines]\n"
        "'3.1' = 'ABC'\n"
        "'4.0' = 'past the tracks'\n"
        "\n"
        "[after]\n"
        "'3.9' = 'D'\n");
    CHECK_EQ_INT(m_Assets.music.comments[2][3][1].count, 3);
    M_CheckWarned("track 3 keeps its first 10 comment lines of 11");
    M_CheckWarned("line 3: lines.4.0 skipped");
    M_End();
}

TEST(verdict_edits_keep_its_entry_count)
{
    M_Begin();
    M_Apply(
        "text/_UDE.toml",
        "[lines]\n"
        "3 = 'AB'\n");
    CHECK_EQ_INT(m_Verdict.commentary[3].count, 2);
    M_Apply(
        "text/_UDE.toml",
        "[lines]\n"
        "4 = false\n");
    CHECK_EQ_INT(m_Verdict.commentary[3].count, 2);
    M_CheckWarned("leave 34 commentary entries instead of 35");
    M_End();
}

TEST(stage_titles_take_lines_and_deletes)
{
    M_Begin();
    GAMEPLAY_STAGE_ASSETS *const stage = &m_Assets.gameplay.stages[0];
    stage->script.stage_title = "A";
    stage->script.stage_song_title = "B";
    stage->script.boss_song_title = "C";
    M_Apply(
        "text/ST00.toml",
        "[lines]\n"
        "2 = 'ABCD'\n"
        "1 = false\n"
        "3 = 'past the titles'\n"
        "\n"
        "[after]\n"
        "0 = 'D'\n");
    CHECK_EQ_STR(stage->script.stage_title, "A");
    CHECK_EQ_STR(stage->script.stage_song_title, "");
    CHECK_EQ_STR(stage->script.boss_song_title, "ABCD");
    CHECK_EQ_INT(stage->titles.stage.count, 1);
    CHECK_EQ_INT(stage->titles.stage_song.count, 0);
    CHECK_EQ_INT(stage->titles.boss_song.count, 4);
    CHECK_EQ_INT(stage->titles.boss_song_width, 4);
    M_CheckWarned("a stage title takes no inserts");
    M_CheckWarned("line 4: lines.3 skipped");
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

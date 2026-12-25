#include "tests/test.h"
#include "tests/test_strings.h"
#include "tests/th03/fakes/font_assets.h"
#include "th03/assets/translator/apply.h"

#include "core/base/arena.h"
#include "core/base/log.h"
#include "core/base/memory.h"
#include "core/base/utils.h"

#include <stdio.h>
#include <string.h>

// A line as the loaders left it, told apart from new text, which the fake
// font loads with no glyphs.
#define M_LOADED 7

static ARENA m_Memory;
static PROGRAM_ASSETS m_Assets;
static FILE *m_Log;

static void M_Begin(void)
{
    memset(&m_Assets, 0, sizeof(m_Assets));
    memset(&fake_Fonts, 0, sizeof(fake_Fonts));
    Arena_Create(&m_Memory, "TH03 translator test", 1024 * 1024);
    m_Log = tmpfile();
    Log_SetFile(m_Log);
}

static void M_End(void)
{
    Log_SetFile(nullptr);
    fclose(m_Log);
    Arena_Free(&m_Memory);
}

static void M_CheckWarned(const char *const part)
{
    fflush(m_Log);
    const long size = ftell(m_Log);
    rewind(m_Log);
    char *const text = Mem_AllocZ((size_t)size + 1);
    CHECK(fread(text, 1, (size_t)size, m_Log) == (size_t)size);
    // The stream goes on to take writes, and C wants a seek between a read
    // and a write: Windows drops the writes without one.
    fseek(m_Log, 0, SEEK_END);
    CHECK(strstr(text, part) != nullptr);
    Mem_Free(text);
}

static void M_Apply(const char *const path, const char *const text)
{
    TRANSLATION *const translation = TestStrings_ReadFile(path, text);
    const ALLOCATOR *const allocator = Arena_Allocator(&m_Memory);
    CHECK(Result_Ignore(Translator_Apply(translation, allocator, &m_Assets)));
    Translation_WarnUnused(translation);
    Translation_Free(translation);
}

// Marks every line of count at lines as loaded.
static void M_Load(FONTS_TEXT *const lines, const size_t count)
{
    for (size_t i = 0; i < count; i++) {
        lines[i].count = M_LOADED;
    }
}

TEST(script_spans_take_replaces_deletes_and_inserts)
{
    M_Begin();
    static const CUTSCENE_COMMAND loaded[] = {
        { .kind = CUTSCENE_GLYPH },
        { .kind = CUTSCENE_GLYPH },
        { .kind = CUTSCENE_LINE },
        { .kind = CUTSCENE_GLYPH },
        { .kind = CUTSCENE_COLOR, .value = 7 },
        { .kind = CUTSCENE_GLYPH },
        { .kind = CUTSCENE_END },
    };
    CUTSCENE_SCRIPT *const script = &m_Assets.cutscenes.endings[8];
    script->commands = loaded;
    script->count = ARRAY_SIZE(loaded);
    M_Apply(
        "end/@08ED.toml",
        "[lines]\n"
        "0 = 'AB'\n"
        "1 = false\n"
        "9 = 'nowhere'\n"
        "\n"
        "[before]\n"
        "1 = [{box = true}]\n"
        "\n"
        "[after]\n"
        "0 = [{color = 3}, 'C', {picture_select = 'x.pi'}]\n");
    const CUTSCENE_COMMAND_KIND expected[] = {
        CUTSCENE_GLYPH, CUTSCENE_GLYPH, CUTSCENE_COLOR, CUTSCENE_GLYPH,
        CUTSCENE_LINE,  CUTSCENE_PAGE,  CUTSCENE_COLOR, CUTSCENE_END,
    };
    CHECK_EQ_INT(script->count, (int32_t)ARRAY_SIZE(expected));
    for (int32_t i = 0; i < script->count; i++) {
        CHECK_EQ_INT(script->commands[i].kind, expected[i]);
    }
    CHECK_EQ_INT(script->commands[0].data.glyph.rows[0], 'A' << 8);
    CHECK_EQ_INT(script->commands[1].data.glyph.rows[0], 'B' << 8);
    CHECK_EQ_INT(script->commands[2].value, 3);
    CHECK_EQ_INT(script->commands[3].data.glyph.rows[0], 'C' << 8);
    CHECK_EQ_INT(script->commands[6].value, 7);
    CHECK_EQ_INT(loaded[0].kind, CUTSCENE_GLYPH);
    M_CheckWarned("line 10: after.0.picture_select skipped");
    M_CheckWarned("line 4: lines.9 skipped: the data file has no such unit");
    M_End();
}

TEST(a_replacement_with_a_block_places_its_own_colors)
{
    M_Begin();
    static const CUTSCENE_COMMAND loaded[] = {
        { .kind = CUTSCENE_GLYPH },
        { .kind = CUTSCENE_COLOR, .value = 2 },
        { .kind = CUTSCENE_WEIGHT, .value = 3 },
        { .kind = CUTSCENE_GLYPH },
        { .kind = CUTSCENE_COLOR, .value = 1 },
        { .kind = CUTSCENE_WEIGHT, .value = 2 },
        { .kind = CUTSCENE_GLYPH },
        { .kind = CUTSCENE_LINE },
        { .kind = CUTSCENE_GLYPH },
        { .kind = CUTSCENE_COLOR, .value = 4 },
        { .kind = CUTSCENE_GLYPH },
        { .kind = CUTSCENE_END },
    };
    CUTSCENE_SCRIPT *const script = &m_Assets.cutscenes.dialogue[0][0];
    script->commands = loaded;
    script->count = ARRAY_SIZE(loaded);
    M_Apply(
        "msg/@00DM0.toml",
        "[lines]\n"
        "0 = ['A', {color = 2}, 'B', {color = 1}]\n"
        "1 = 'C'\n");
    const CUTSCENE_COMMAND_KIND expected[] = {
        CUTSCENE_GLYPH,  CUTSCENE_COLOR,  CUTSCENE_GLYPH, CUTSCENE_COLOR,
        CUTSCENE_WEIGHT, CUTSCENE_WEIGHT, CUTSCENE_LINE,  CUTSCENE_GLYPH,
        CUTSCENE_COLOR,  CUTSCENE_END,
    };
    CHECK_EQ_INT(script->count, (int32_t)ARRAY_SIZE(expected));
    for (int32_t i = 0; i < script->count; i++) {
        CHECK_EQ_INT(script->commands[i].kind, expected[i]);
    }
    CHECK_EQ_INT(script->commands[0].data.glyph.rows[0], 'A' << 8);
    CHECK_EQ_INT(script->commands[1].value, 2);
    CHECK_EQ_INT(script->commands[2].data.glyph.rows[0], 'B' << 8);
    CHECK_EQ_INT(script->commands[3].value, 1);
    CHECK_EQ_INT(script->commands[4].value, 3);
    CHECK_EQ_INT(script->commands[5].value, 2);
    CHECK_EQ_INT(script->commands[7].data.glyph.rows[0], 'C' << 8);
    CHECK_EQ_INT(script->commands[8].value, 4);
    M_End();
}

TEST(a_dialogue_script_takes_game_commands_by_name)
{
    M_Begin();
    static const CUTSCENE_COMMAND loaded[] = {
        { .kind = CUTSCENE_GLYPH },
        { .kind = CUTSCENE_END },
    };
    CUTSCENE_SCRIPT *const script = &m_Assets.cutscenes.dialogue[2][1];
    script->commands = loaded;
    script->count = ARRAY_SIZE(loaded);
    M_Apply(
        "msg/@02DM1.toml",
        "[before]\n"
        "0 = [{color = 3}, {delay = 70000}, {music_switch = 'ed.m'}, {bogus = "
        "'1'}, {gaiji = 1}, {key = 5}]\n");
    CHECK_EQ_INT(script->count, 3);
    CHECK_EQ_INT(script->commands[0].kind, CUTSCENE_COLOR);
    CHECK_EQ_INT(script->commands[0].value, 3);
    CHECK_EQ_INT(script->commands[1].kind, CUTSCENE_GLYPH);
    M_CheckWarned("line 2: delay skipped: a number outside 0 to 65535");
    M_CheckWarned("line 2: before.0.music_switch skipped: a command that");
    M_CheckWarned("line 2: before.0.bogus skipped");
    M_CheckWarned("line 2: gaiji skipped: a command that this file does not");
    M_CheckWarned("line 2: key skipped: key takes no number in this file");
    M_End();
}

TEST(music_room_comments_keep_their_size)
{
    M_Begin();
    M_Load(m_Assets.music_room.comments[3], MUSIC_ROOM_COMMENT_LINES);
    M_Apply(
        "text/MUSIC.toml",
        "[lines]\n"
        "'3.1' = 'A dream'\n"
        "'19.0' = 'past the tracks'\n"
        "\n"
        "[after]\n"
        "'3.19' = 'Awake'\n");
    const FONTS_TEXT *const comment = m_Assets.music_room.comments[3];
    CHECK_EQ_INT(comment[0].count, M_LOADED);
    CHECK_EQ_INT(comment[1].count, 0);
    CHECK_EQ_INT(comment[19].count, M_LOADED);
    CHECK_EQ_INT(fake_Fonts.text_count, 2);
    CHECK_EQ_STR(fake_Fonts.texts[0], "A dream");
    M_CheckWarned("track 3 keeps its first 20 lines of 21");
    M_CheckWarned("line 3: lines.19.0 skipped");
    M_End();
}

TEST(winner_message_lines_take_replaces_deletes_and_inserts)
{
    M_Begin();
    M_Load(m_Assets.winner.messages[0][0], 3);
    M_Apply(
        "text/@00TX.toml",
        "[lines]\n"
        "'0.0' = 'I win'\n"
        "'0.2' = false\n"
        "'11.0' = 'past the messages'\n"
        "\n"
        "[after]\n"
        "'0.0' = 'Again'\n");
    const FONTS_TEXT *const message = m_Assets.winner.messages[0][0];
    CHECK_EQ_INT(message[0].count, 0);
    CHECK_EQ_INT(message[1].count, 0);
    CHECK_EQ_INT(message[2].count, M_LOADED);
    CHECK_EQ_INT(fake_Fonts.text_count, 2);
    CHECK_EQ_STR(fake_Fonts.texts[0], "I win");
    CHECK_EQ_STR(fake_Fonts.texts[1], "Again");
    M_CheckWarned("line 4: lines.11.0 skipped");
    M_End();
}

TEST(a_replacement_block_adds_lines_to_a_message)
{
    M_Begin();
    M_Load(m_Assets.winner.messages[1][0], 3);
    M_Apply(
        "text/@01TX.toml",
        "[lines]\n"
        "'0.1' = ['I win', 'Again', {color = 2}]\n");
    const FONTS_TEXT *const message = m_Assets.winner.messages[1][0];
    CHECK_EQ_INT(message[0].count, M_LOADED);
    CHECK_EQ_INT(message[1].count, 0);
    CHECK_EQ_INT(message[2].count, 0);
    CHECK_EQ_INT(fake_Fonts.text_count, 2);
    CHECK_EQ_STR(fake_Fonts.texts[0], "I win");
    CHECK_EQ_STR(fake_Fonts.texts[1], "Again");
    M_CheckWarned("line 2: color skipped: this file takes only text");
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

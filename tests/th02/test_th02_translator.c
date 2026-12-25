#include "tests/test.h"
#include "tests/test_allocator.h"
#include "tests/test_strings.h"
#include "tests/th02/th02_tram.h"
#include "th02/assets/translator/apply.h"

#include "core/base/arena.h"
#include "core/base/log.h"
#include "core/base/memory.h"
#include "core/text/font_rom.h"

#include <stdio.h>
#include <string.h>

// A line as the loaders left it, told apart from new text, which the font
// loads with glyphs.
#define M_LOADED 7

static ARENA m_Memory;
static PROGRAM_ASSETS m_Assets;
static FILE *m_Log;

static void M_Begin(void)
{
    memset(&m_Assets, 0, sizeof(m_Assets));
    m_Assets.font = TestTram_OpenFont();
    Arena_Create(&m_Memory, "TH02 translator test", 1024 * 1024);
    m_Log = tmpfile();
    Log_SetFile(m_Log);
}

static void M_End(void)
{
    Log_SetFile(nullptr);
    fclose(m_Log);
    Arena_Free(&m_Memory);
    FontRom_Free(m_Assets.font.rom);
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

// Loads one CP932 line of a box through the font, as Scripts_LoadDialogue
// does.
static void M_LoadLine(
    const char *const bytes, const ALLOCATOR *const allocator,
    FONTS_TRAM_TEXT *const out)
{
    READER reader;
    const size_t size = strlen(bytes);
    Reader_OpenBuffer(&reader, (const uint8_t *)bytes, size, nullptr);
    CHECK(Result_Ignore(FontAssets_ReadTramText(
        &reader, size, &m_Assets.font, allocator, out)));
    Reader_Close(&reader);
}

// Frees the count lines at loaded through memory, as the loader kept them.
static void M_FreeLoaded(
    TEST_ALLOCATOR *const memory, const FONTS_TRAM_TEXT *const loaded,
    const size_t count)
{
    CHECK_EQ_INT(memory->live_blocks, (int)count);
    for (size_t i = 0; i < count; i++) {
        const size_t size = (size_t)loaded[i].count * sizeof(*loaded[i].glyphs);
        Allocator_Free(&memory->allocator, (void *)loaded[i].glyphs, size);
    }
    CHECK_EQ_INT(memory->live_blocks, 0);
    CHECK_EQ_INT(memory->size_errors, 0);
}

TEST(dialogue_lines_take_replaces_deletes_and_inserts)
{
    M_Begin();
    TEST_ALLOCATOR memory;
    TestAllocator_Init(&memory);
    DIALOGUE_BOX boxes[2] = {};
    DIALOGUE_ASSETS *const dialogue = &m_Assets.gameplay.bosses.stages[3];
    *dialogue = (DIALOGUE_ASSETS) {
        .allocator = memory.allocator,
        .boxes = boxes,
        .count = 2,
    };
    static const char *const texts[4] = { "A", "B", "C", "D" };
    FONTS_TRAM_TEXT loaded[4];
    for (size_t i = 0; i < 4; i++) {
        M_LoadLine(texts[i], &memory.allocator, &loaded[i]);
        boxes[i / 2].lines[i % 2] = loaded[i];
    }
    M_Apply(
        "msg/stage3.toml",
        "[lines]\n"
        "'0.0' = 'XY'\n"
        "'1.1' = false\n"
        "'1.5' = 'W'\n"
        "\n"
        "[after]\n"
        "'1.0' = 'Z'\n");
    CHECK_EQ_INT(boxes[0].lines[0].count, 2);
    CHECK_EQ_INT(boxes[0].lines[0].glyphs[0].full.rows[0], 'X' << 8);
    CHECK_EQ_INT(boxes[0].lines[0].glyphs[1].full.rows[0], 'Y' << 8);
    CHECK_EQ_INT(boxes[0].lines[1].glyphs[0].full.rows[0], 'B' << 8);
    CHECK_EQ_INT(boxes[1].lines[0].glyphs[0].full.rows[0], 'C' << 8);
    CHECK_EQ_INT(boxes[1].lines[1].count, 1);
    CHECK_EQ_INT(boxes[1].lines[1].glyphs[0].full.rows[0], 'Z' << 8);
    M_CheckWarned("1.5");
    M_FreeLoaded(&memory, loaded, 4);
    M_End();
}

TEST(dialogue_lines_keep_two_per_box_and_36_bytes)
{
    M_Begin();
    TEST_ALLOCATOR memory;
    TestAllocator_Init(&memory);
    DIALOGUE_BOX boxes[1] = {};
    DIALOGUE_ASSETS *const dialogue = &m_Assets.gameplay.bosses.stages[0];
    *dialogue = (DIALOGUE_ASSETS) {
        .allocator = memory.allocator,
        .boxes = boxes,
        .count = 1,
    };
    FONTS_TRAM_TEXT loaded[2];
    M_LoadLine("A", &memory.allocator, &loaded[0]);
    M_LoadLine("B", &memory.allocator, &loaded[1]);
    boxes[0].lines[0] = loaded[0];
    boxes[0].lines[1] = loaded[1];
    M_Apply(
        "msg/stage0.toml",
        "[lines]\n"
        "'0.0' = '0123456789012345678901234567890123456789'\n"
        "\n"
        "[after]\n"
        "'0.0' = 'P'\n");
    CHECK_EQ_INT(boxes[0].lines[0].count, 36);
    CHECK_EQ_INT(boxes[0].lines[1].glyphs[0].full.rows[0], 'P' << 8);
    M_CheckWarned("36 bytes");
    M_CheckWarned("box 0 keeps its first 2 lines of 3");
    M_FreeLoaded(&memory, loaded, 2);
    M_End();
}

TEST(text_that_cp932_lacks_shows_a_blank_cell)
{
    M_Begin();
    DIALOGUE_BOX boxes[1] = {};
    DIALOGUE_ASSETS *const dialogue = &m_Assets.gameplay.bosses.stages[1];
    *dialogue = (DIALOGUE_ASSETS) { .boxes = boxes, .count = 1 };
    M_Apply(
        "msg/stage1.toml",
        "[lines]\n"
        "'0.0' = 'A\xf0\x9f\x98\x80"
        "B'\n");
    M_Apply(
        "text/music.toml",
        "[lines]\n"
        "'0.0' = '\xf0\x9f\x98\x80'\n");
    const FONTS_TRAM_TEXT *const line = &boxes[0].lines[0];
    CHECK_EQ_INT(line->count, 3);
    CHECK_EQ_INT(line->glyphs[0].full.rows[0], 'A' << 8);
    CHECK_EQ_INT(line->glyphs[1].full.advance, 16);
    CHECK_EQ_INT(line->glyphs[2].full.rows[0], 'B' << 8);
    const FONTS_TEXT *const comment = &m_Assets.music_room.comments[0][0];
    CHECK_EQ_INT(comment->count, 1);
    CHECK_EQ_INT(comment->glyphs[0].advance, 16);
    M_End();
}

TEST(music_room_comments_keep_their_size)
{
    M_Begin();
    FONTS_TEXT *const comment = m_Assets.music_room.comments[2];
    M_Load(comment, MUSIC_ROOM_COMMENT_LINES);
    M_Apply(
        "text/music.toml",
        "[lines]\n"
        "'2.1' = 'A'\n"
        "'2.0' = false\n"
        "\n"
        "[after]\n"
        "'2.19' = 'B'\n");
    CHECK_EQ_INT(comment[0].count, 1);
    CHECK_EQ_INT(comment[0].tram.glyphs[0].full.rows[0], 'A' << 8);
    CHECK_EQ_INT(comment[18].count, M_LOADED);
    CHECK_EQ_INT(comment[19].count, 1);
    CHECK_EQ_INT(comment[19].tram.glyphs[0].full.rows[0], 'B' << 8);
    CHECK_EQ_INT(m_Assets.music_room.comments[1][0].count, 0);
    M_End();
}

TEST(dialogue_line_blocks_add_lines)
{
    M_Begin();
    TEST_ALLOCATOR memory;
    TestAllocator_Init(&memory);
    DIALOGUE_BOX boxes[2] = {};
    DIALOGUE_ASSETS *const dialogue = &m_Assets.gameplay.bosses.stages[3];
    *dialogue = (DIALOGUE_ASSETS) {
        .allocator = memory.allocator,
        .boxes = boxes,
        .count = 2,
    };
    static const char *const texts[4] = { "A", "B", "C", "D" };
    FONTS_TRAM_TEXT loaded[4];
    for (size_t i = 0; i < 4; i++) {
        M_LoadLine(texts[i], &memory.allocator, &loaded[i]);
        boxes[i / 2].lines[i % 2] = loaded[i];
    }
    M_Apply(
        "msg/stage3.toml",
        "[lines]\n"
        "'1.0' = ['X', {color = 2}, 'Z']\n"
        "'1.1' = false\n");
    CHECK_EQ_INT(boxes[1].lines[0].count, 1);
    CHECK_EQ_INT(boxes[1].lines[0].glyphs[0].full.rows[0], 'X' << 8);
    CHECK_EQ_INT(boxes[1].lines[1].count, 1);
    CHECK_EQ_INT(boxes[1].lines[1].glyphs[0].full.rows[0], 'Z' << 8);
    M_CheckWarned("line 2: color skipped: this file takes only text");
    M_FreeLoaded(&memory, loaded, 4);
    M_End();
}

TEST(music_room_line_blocks_add_lines)
{
    M_Begin();
    FONTS_TEXT *const comment = m_Assets.music_room.comments[2];
    M_Load(comment, MUSIC_ROOM_COMMENT_LINES);
    M_Apply(
        "text/music.toml",
        "[lines]\n"
        "'2.0' = ['A', 'B']\n");
    CHECK_EQ_INT(comment[0].count, 1);
    CHECK_EQ_INT(comment[0].tram.glyphs[0].full.rows[0], 'A' << 8);
    CHECK_EQ_INT(comment[1].count, 1);
    CHECK_EQ_INT(comment[1].tram.glyphs[0].full.rows[0], 'B' << 8);
    M_End();
}

TEST(ending_entries_keep_their_count)
{
    M_Begin();
    FONTS_TEXT story[3] = {};
    M_Load(story, 3);
    m_Assets.ending.story[1] = (ENDING_TEXT_SCRIPT) { story, 3 };
    FONTS_TEXT verdicts[2][12] = {};
    for (size_t i = 0; i < 2; i++) {
        M_Load(verdicts[i], 12);
        m_Assets.ending.verdict[i] = (ENDING_TEXT_SCRIPT) { verdicts[i], 12 };
    }
    FONTS_TEXT first[2] = {};
    M_Load(first, 2);
    m_Assets.ending.story[0] = (ENDING_TEXT_SCRIPT) { first, 2 };
    M_Apply(
        "end/end2.toml",
        "[lines]\n"
        "1 = 'A'\n");
    M_Apply(
        "end/end3.toml",
        "[lines]\n"
        "11 = 'T'\n");
    M_Apply(
        "end/end1.toml",
        "[lines]\n"
        "0 = false\n");
    const ENDING_TEXT_SCRIPT *const edited = &m_Assets.ending.story[1];
    CHECK_EQ_INT(edited->count, 3);
    CHECK_EQ_INT(edited->lines[0].count, M_LOADED);
    CHECK_EQ_INT(edited->lines[1].tram.glyphs[0].full.rows[0], 'A' << 8);
    CHECK_EQ_INT(story[1].count, M_LOADED);
    for (size_t i = 0; i < 2; i++) {
        const ENDING_TEXT_SCRIPT *const verdict = &m_Assets.ending.verdict[i];
        CHECK_EQ_INT(verdict->lines[10].count, M_LOADED);
        CHECK_EQ_INT(verdict->lines[11].tram.glyphs[0].full.rows[0], 'T' << 8);
    }
    CHECK(m_Assets.ending.story[0].lines == first);
    M_CheckWarned("end1: the edits leave 1 entries instead of 2");
    M_End();
}

TEST(no_translation_changes_nothing)
{
    M_Begin();
    M_Load(m_Assets.music_room.comments[0], MUSIC_ROOM_COMMENT_LINES);
    PROGRAM_ASSETS before;
    memcpy(&before, &m_Assets, sizeof(before));
    CHECK(Result_Ignore(
        Translator_Apply(nullptr, Arena_Allocator(&m_Memory), &m_Assets)));
    CHECK(memcmp(&before, &m_Assets, sizeof(before)) == 0);
    M_End();
}

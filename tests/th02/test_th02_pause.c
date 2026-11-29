#include "tests/test.h"
#include "tests/test_allocator.h"
#include "tests/th02/th02_palette.h"
#include "tests/th02/th02_tram.h"
#include "th02/display/video.h"
#include "th02/input.h"
#include "th02/screens/pause.h"

#include "core/base/arena.h"

#include <string.h>

typedef struct {
    ARENA arena;
    TEXT_CHARACTER characters[5];
    PAUSE_ASSETS assets;
} FIXTURE;

static void M_Init(FIXTURE *const fixture)
{
    memset(fixture, 0, sizeof(*fixture));
    static const uint16_t codes[5] = { 'R', 'Q', '?', 'N', 'Y' };
    for (size_t i = 0; i < 5; i++) {
        fixture->characters[i] =
            (TEXT_CHARACTER) { .code = codes[i], .source_end = 1 };
        fixture->assets.labels[i] = (TEXT_STRING) {
            .text = "",
            .characters = &fixture->characters[i],
            .count = 1,
            .source_size = 1,
        };
    }
    Arena_Init(&fixture->arena, "TH02 pause test", 1024 * 1024);
    Video_Init(Arena_Allocator(&fixture->arena));
    memset(g_Video->pages[0], 3, VIDEO_PAGE_SIZE);
    memset(g_Video->pages[1], 12, VIDEO_PAGE_SIZE);
    Video_AccessPage(1);
    Video_ShowPage(1);
    Video_SetSplit(123, 456, 789);
    TestPalette_Zero();
    TestPalette_FillColors(255);
    TestTram_Fill(0xa5, 0xa5);
    Pause_Init();
}

static PAUSE_RESULT M_Poll(const uint16_t keys)
{
    CHECK_EQ_INT(Pause_Update(UINT16_MAX).result, PAUSE_INPUT);
    return Pause_Update(keys).result;
}

TEST(pause_draws_cached_labels_and_distinct_heading_and_blank_widths)
{
    FIXTURE fixture;
    M_Init(&fixture);
    Pause_Begin(&fixture.assets, 0);
    CHECK_EQ_INT(TestTram_Code(15 * 80 + 23), 'R');
    CHECK_EQ_INT(TestTram_Attribute(15 * 80 + 23), 0xe9);
    CHECK_EQ_INT(TestTram_Code(16 * 80 + 23), 'Q');
    CHECK_EQ_INT(TestTram_Attribute(16 * 80 + 23), 0x61);
    CHECK_EQ_INT(g_Palette->tone, 70);
    CHECK_EQ_INT(g_Video->palette[15].red, 170);
    CHECK_EQ_INT(Pause_Update(0).result, PAUSE_INPUT);
    CHECK_EQ_INT(TestTram_Code(12 * 80 + 18), 0x3957);
    CHECK_EQ_INT(TestTram_Code(12 * 80 + 30), 0x3757);
    CHECK_EQ_INT(TestTram_Code(12 * 80 + 34), 0x3657);
    CHECK_EQ_INT(TestTram_Code(12 * 80 + 38), 0xa5);
    CHECK_EQ_INT(Pause_Update(0).result, PAUSE_FRAME);
    for (int frame = 1; frame < 50; frame++) {
        CHECK_EQ_INT(M_Poll(0), PAUSE_FRAME);
    }
    CHECK_EQ_INT(Pause_Update(0).result, PAUSE_INPUT);
    CHECK_EQ_INT(TestTram_Code(12 * 80 + 38), 0x4f57);
    CHECK_EQ_INT(TestTram_Code(12 * 80 + 39), 0xcf57);
    CHECK_EQ_INT(TestTram_Code(12 * 80 + 40), 0xa5);
    CHECK_EQ_INT(Pause_Update(GAME_KEY_CANCEL).result, PAUSE_FRAME);
    CHECK_EQ_INT(M_Poll(0), PAUSE_RESUME);
    CHECK_EQ_INT(g_Palette->tone, 100);
    CHECK_EQ_INT(g_Video->palette[15].red, 255);
    CHECK_EQ_INT(TestTram_Code(15 * 80 + 23), 0x4f57);
    CHECK_EQ_INT(TestTram_Code(16 * 80 + 23), 0x4f57);
    CHECK_EQ_INT(TestTram_Code(2000), 0xa5);
    CHECK_EQ_INT(TestTram_Attribute(4095), 0xa5);
    CHECK_EQ_INT(g_Video->drawing_page, 1);
    CHECK_EQ_INT(g_Video->visible_page, 1);
    CHECK_EQ_INT(g_Video->first_lines, 123);
    CHECK_EQ_INT(g_Video->first_address, 456);
    CHECK_EQ_INT(g_Video->second_address, 789);
    for (size_t pixel = 0; pixel < VIDEO_PAGE_SIZE; pixel++) {
        CHECK_EQ_INT(g_Video->pages[0][pixel], 3);
        CHECK_EQ_INT(g_Video->pages[1][pixel], 12);
    }
    for (size_t color = 0; color < 16; color++) {
        for (size_t channel = 0; channel < 3; channel++) {
            CHECK_EQ_INT(g_Palette->colors[color][channel], 255);
        }
    }
    Arena_Free(&fixture.arena);
}

TEST(selection_persists_between_pauses_and_yes_precedes_cancel)
{
    FIXTURE fixture;
    M_Init(&fixture);
    Pause_Begin(&fixture.assets, 0);
    CHECK_EQ_INT(M_Poll(0), PAUSE_FRAME);
    CHECK_EQ_INT(M_Poll(GAME_KEY_DOWN), PAUSE_FRAME);
    CHECK_EQ_INT(TestTram_Attribute(15 * 80 + 23), 0x61);
    CHECK_EQ_INT(TestTram_Attribute(16 * 80 + 23), 0xe9);
    CHECK_EQ_INT(M_Poll(0), PAUSE_FRAME);
    CHECK_EQ_INT(M_Poll(GAME_KEY_OK), PAUSE_FRAME);
    CHECK_EQ_INT(TestTram_Code(14 * 80 + 17), '?');
    CHECK_EQ_INT(TestTram_Code(15 * 80 + 17), 'N');
    CHECK_EQ_INT(TestTram_Code(16 * 80 + 17), 'Y');
    CHECK_EQ_INT(TestTram_Attribute(16 * 80 + 17), 0x61);
    CHECK_EQ_INT(M_Poll(0), PAUSE_FRAME);
    CHECK_EQ_INT(
        M_Poll(GAME_KEY_UP | GAME_KEY_DOWN | GAME_KEY_OK | GAME_KEY_CANCEL),
        PAUSE_QUIT);
    CHECK_EQ_INT(g_Palette->tone, 70);
    CHECK_EQ_INT(Pause_Update(0).result, PAUSE_QUIT);
    TestTram_Fill(0xa5, 0xa5);
    Pause_Begin(&fixture.assets, 0);
    CHECK_EQ_INT(TestTram_Attribute(15 * 80 + 23), 0xe9);
    CHECK_EQ_INT(M_Poll(0), PAUSE_FRAME);
    CHECK_EQ_INT(M_Poll(GAME_KEY_OK), PAUSE_FRAME);
    CHECK_EQ_INT(TestTram_Code(14 * 80 + 17), '?');
    Arena_Free(&fixture.arena);
}

TEST(resume_waits_for_release_and_clears_the_prompt)
{
    FIXTURE fixture;
    M_Init(&fixture);
    Pause_Begin(&fixture.assets, 0);
    CHECK_EQ_INT(M_Poll(0), PAUSE_FRAME);
    CHECK_EQ_INT(M_Poll(GAME_KEY_CANCEL), PAUSE_FRAME);
    CHECK_EQ_INT(g_Palette->tone, 70);
    CHECK_EQ_INT(TestTram_Code(15 * 80 + 23), 'R');
    CHECK_EQ_INT(M_Poll(0), PAUSE_RESUME);
    CHECK_EQ_INT(g_Palette->tone, 100);
    CHECK_EQ_INT(TestTram_Code(15 * 80 + 23), 0x4f57);
    CHECK_EQ_INT(TestTram_Code(16 * 80 + 23), 0x4f57);
    CHECK_EQ_INT(TestTram_Code(2000), 0xa5);
    Arena_Free(&fixture.arena);
}

TEST(pause_returns_retained_keys_until_the_input_sample_and_after_completion)
{
    Pause_Init();
    Pause_Begin(nullptr, GAME_KEY_CANCEL);
    PAUSE_EVENTS events = Pause_Update(GAME_KEY_UP);
    CHECK_EQ_INT(events.result, PAUSE_INPUT);
    CHECK_EQ_INT(events.keys, GAME_KEY_CANCEL);
    events = Pause_Update(GAME_KEY_LEFT);
    CHECK_EQ_INT(events.result, PAUSE_FRAME);
    CHECK_EQ_INT(events.keys, GAME_KEY_LEFT);
    events = Pause_Update(0);
    CHECK_EQ_INT(events.result, PAUSE_INPUT);
    CHECK_EQ_INT(events.keys, GAME_KEY_LEFT);
    events = Pause_Update(0);
    CHECK_EQ_INT(events.result, PAUSE_FRAME);
    CHECK_EQ_INT(events.keys, 0);
    CHECK_EQ_INT(Pause_Update(0).result, PAUSE_INPUT);
    events = Pause_Update(GAME_KEY_CANCEL);
    CHECK_EQ_INT(events.result, PAUSE_FRAME);
    CHECK_EQ_INT(events.keys, GAME_KEY_CANCEL);
    CHECK_EQ_INT(Pause_Update(0).result, PAUSE_INPUT);
    events = Pause_Update(0);
    CHECK_EQ_INT(events.result, PAUSE_RESUME);
    CHECK_EQ_INT(events.keys, 0);
    events = Pause_Update(GAME_KEY_UP);
    CHECK_EQ_INT(events.result, PAUSE_RESUME);
    CHECK_EQ_INT(events.keys, 0);
}

TEST(pause_labels_decode_the_built_in_text_and_free_cleanly)
{
    TEST_ALLOCATOR allocator;
    TestAllocator_Init(&allocator);
    PAUSE_ASSETS assets;
    CHECK(
        Result_Ignore(Scripts_LoadPauseLabels(&allocator.allocator, &assets)));
    CHECK_EQ_STR(assets.labels[4].text, "　　はい、やめます。　");
    for (size_t i = 0; i < ARRAY_SIZE(assets.labels); i++) {
        CHECK(assets.labels[i].count > 0);
    }
    Scripts_FreePauseLabels(&assets);
    CHECK_EQ_INT(allocator.live_blocks, 0);
    CHECK_EQ_INT(allocator.size_errors, 0);
    Scripts_FreePauseLabels(&assets);
}

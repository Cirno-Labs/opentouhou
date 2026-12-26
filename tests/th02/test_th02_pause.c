#include "tests/test.h"
#include "tests/th02/fakes/fake.h"
#include "tests/th02/fakes/program.h"
#include "tests/th02/fakes/stage.h"
#include "tests/th02/th02_palette.h"
#include "tests/th02/th02_tram.h"
#include "tests/th02/th02_video.h"
#include "tests/th02/th02_vsync.h"
#include "th02/display/video.h"
#include "th02/input.h"
#include "th02/program.h"
#include "th02/scenes/pause.h"
#include "th02/strings.h"

#include "core/base/arena.h"

#include <string.h>

typedef enum {
    M_OPEN,
    M_RESUMED,
    M_QUIT,
} M_OUTCOME;

typedef struct {
    ARENA arena;
    FONTS_TRAM_GLYPH glyphs[5];
} FIXTURE;

static INPUT_SAMPLE m_Sample;

static void M_Init(FIXTURE *const fixture)
{
    memset(fixture, 0, sizeof(*fixture));
    Fake_Reset();
    memset(&fake_Stage, 0, sizeof(fake_Stage));
    PAUSE_ASSETS *const assets = &fake_Assets.gameplay.pause;
    static const uint16_t codes[5] = { 'R', 'Q', '?', 'N', 'Y' };
    for (size_t i = 0; i < 5; i++) {
        const TEXT_GLYPH glyph = TestTram_Glyph(codes[i], false);
        fixture->glyphs[i] = (FONTS_TRAM_GLYPH) { glyph, glyph, 1 };
        assets->labels[i] = (FONTS_TRAM_TEXT) { &fixture->glyphs[i], 1 };
    }
    Arena_Create(&fixture->arena, "TH02 pause test", 1024 * 1024);
    Video_Init(Arena_Allocator(&fixture->arena));
    TestVideo_Fill(0, 3);
    TestVideo_Fill(1, 12);
    Video_AccessPage(1);
    Video_ShowPage(1);
    Video_SetSplit(123, 456, 789);
    TestPalette_Zero();
    TestPalette_FillColors(255);
    TestTram_Fill(0xa5, 0xa5);
    Pause_Init();
}

static void M_Sense(const uint16_t keys)
{
    memset(&m_Sample, 0, sizeof(m_Sample));
    m_Sample.up = (keys & GAME_KEY_UP) != 0;
    m_Sample.down = (keys & GAME_KEY_DOWN) != 0;
    m_Sample.left = (keys & GAME_KEY_LEFT) != 0;
    m_Sample.shot = (keys & GAME_KEY_SHOT) != 0;
    m_Sample.cancel = (keys & GAME_KEY_CANCEL) != 0;
    m_Sample.ok = (keys & GAME_KEY_OK) != 0;
    Input_Store(&m_Sample);
}

static M_OUTCOME M_Outcome(void)
{
    if (Fake_CallCount("Scene_Notify") == 0) {
        return M_OPEN;
    }
    CHECK_EQ_INT(Fake_CallCount("Gameplay_Resume"), 1);
    return Fake_GetReturn("Gameplay_Resume.quit", 0) != 0 ? M_QUIT : M_RESUMED;
}

// Opens the menu over the stage's keys; the first frame reads keys.
static M_OUTCOME M_Open(const uint16_t keys)
{
    M_Sense(keys);
    Fake_Reset();
    CHECK(Result_Log(g_ScenePause.begin(SCENE_GAMEPLAY), LOG_LEVEL_ERROR));
    return M_Outcome();
}

// Runs one frame that reads keys.
static M_OUTCOME M_Poll(const uint16_t keys)
{
    M_Sense(keys);
    TestVSync_SetFrame(1);
    g_ScenePause.update();
    return M_Outcome();
}

TEST(pause_waits_for_a_vsync_before_its_next_frame)
{
    FIXTURE fixture;
    M_Init(&fixture);
    CHECK_EQ_INT(M_Open(0), M_OPEN);
    M_Sense(GAME_KEY_CANCEL);
    TestVSync_SetFrame(0);
    g_ScenePause.update();
    CHECK_EQ_INT(TestTram_Code(15 * 80 + 23), 'R');
    CHECK_EQ_INT(M_Poll(GAME_KEY_CANCEL), M_OPEN);
    CHECK_EQ_INT(M_Poll(0), M_RESUMED);
    Arena_Free(&fixture.arena);
}

TEST(pause_draws_cached_labels_and_distinct_heading_and_blank_widths)
{
    FIXTURE fixture;
    M_Init(&fixture);
    CHECK_EQ_INT(M_Open(0), M_OPEN);
    CHECK_EQ_INT(TestTram_Code(15 * 80 + 23), 'R');
    CHECK_EQ_INT(TestTram_Attribute(15 * 80 + 23), 0xe9);
    CHECK_EQ_INT(TestTram_Code(16 * 80 + 23), 'Q');
    CHECK_EQ_INT(TestTram_Attribute(16 * 80 + 23), 0x61);
    CHECK_EQ_INT(g_Palette->tone, 70);
    CHECK_EQ_INT(g_Video->palette[15].red, 170);
    CHECK_EQ_INT(TestTram_Code(12 * 80 + 18), 0x3957);
    CHECK_EQ_INT(TestTram_Code(12 * 80 + 30), 0x3757);
    CHECK_EQ_INT(TestTram_Code(12 * 80 + 34), 0x3657);
    CHECK_EQ_INT(TestTram_Code(12 * 80 + 38), 0xa5);
    for (int frame = 1; frame < 50; frame++) {
        CHECK_EQ_INT(M_Poll(0), M_OPEN);
    }
    CHECK_EQ_INT(M_Poll(GAME_KEY_CANCEL), M_OPEN);
    CHECK_EQ_INT(TestTram_Code(12 * 80 + 38), 0x4f57);
    CHECK_EQ_INT(TestTram_Code(12 * 80 + 39), 0xcf57);
    CHECK_EQ_INT(TestTram_Code(12 * 80 + 40), 0xa5);
    CHECK_EQ_INT(M_Poll(0), M_RESUMED);
    CHECK_EQ_INT(Fake_GetReturn("Gameplay_Resume.keys", -1), 0);
    CHECK_EQ_INT(g_Palette->tone, 100);
    CHECK_EQ_INT(g_Video->palette[15].red, 255);
    CHECK_EQ_INT(TestTram_Code(15 * 80 + 23), 0x4f57);
    CHECK_EQ_INT(TestTram_Code(16 * 80 + 23), 0x4f57);
    CHECK_EQ_INT(TestTram_Code(1999), 0xa5);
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

TEST(a_longer_heading_is_centred_and_erased_in_full)
{
    FIXTURE fixture;
    M_Init(&fixture);
    const char *const heading = g_Strings[STRING_PAUSE_TITLE];
    g_Strings[STRING_PAUSE_TITLE] = "PAUSE MENU ééé";
    CHECK_EQ_INT(M_Open(0), M_OPEN);
    CHECK_EQ_INT(TestTram_Code(12 * 80 + 13), 0xa5);
    CHECK_EQ_INT(TestTram_Code(12 * 80 + 14), 0x3957);
    for (int frame = 1; frame < 50; frame++) {
        CHECK_EQ_INT(M_Poll(0), M_OPEN);
    }
    CHECK_EQ_INT(M_Poll(GAME_KEY_CANCEL), M_OPEN);
    CHECK_EQ_INT(TestTram_Code(12 * 80 + 13), 0xa5);
    CHECK_EQ_INT(TestTram_Code(12 * 80 + 14), 0x4f57);
    CHECK_EQ_INT(TestTram_Code(12 * 80 + 41), 0xcf57);
    CHECK_EQ_INT(TestTram_Code(12 * 80 + 42), 0xa5);
    g_Strings[STRING_PAUSE_TITLE] = heading;
    Arena_Free(&fixture.arena);
}

TEST(selection_persists_between_pauses_and_yes_precedes_cancel)
{
    FIXTURE fixture;
    M_Init(&fixture);
    CHECK_EQ_INT(M_Open(0), M_OPEN);
    CHECK_EQ_INT(M_Poll(GAME_KEY_DOWN), M_OPEN);
    CHECK_EQ_INT(TestTram_Attribute(15 * 80 + 23), 0x61);
    CHECK_EQ_INT(TestTram_Attribute(16 * 80 + 23), 0xe9);
    CHECK_EQ_INT(M_Poll(0), M_OPEN);
    CHECK_EQ_INT(M_Poll(GAME_KEY_OK), M_OPEN);
    CHECK_EQ_INT(TestTram_Code(14 * 80 + 17), '?');
    CHECK_EQ_INT(TestTram_Code(15 * 80 + 17), 'N');
    CHECK_EQ_INT(TestTram_Code(16 * 80 + 17), 'Y');
    CHECK_EQ_INT(TestTram_Attribute(16 * 80 + 17), 0x61);
    CHECK_EQ_INT(M_Poll(0), M_OPEN);
    const uint16_t keys =
        GAME_KEY_UP | GAME_KEY_DOWN | GAME_KEY_OK | GAME_KEY_CANCEL;
    CHECK_EQ_INT(M_Poll(keys), M_QUIT);
    CHECK_EQ_INT(Fake_GetReturn("Gameplay_Resume.keys", -1), keys);
    CHECK_EQ_INT(g_Palette->tone, 70);
    TestTram_Fill(0xa5, 0xa5);
    CHECK_EQ_INT(M_Open(0), M_OPEN);
    CHECK_EQ_INT(TestTram_Attribute(15 * 80 + 23), 0xe9);
    CHECK_EQ_INT(M_Poll(GAME_KEY_OK), M_OPEN);
    CHECK_EQ_INT(TestTram_Code(14 * 80 + 17), '?');
    Arena_Free(&fixture.arena);
}

TEST(resume_waits_for_release_and_clears_the_prompt)
{
    FIXTURE fixture;
    M_Init(&fixture);
    CHECK_EQ_INT(M_Open(0), M_OPEN);
    CHECK_EQ_INT(M_Poll(GAME_KEY_CANCEL), M_OPEN);
    CHECK_EQ_INT(g_Palette->tone, 70);
    CHECK_EQ_INT(TestTram_Code(15 * 80 + 23), 'R');
    CHECK_EQ_INT(M_Poll(0), M_RESUMED);
    CHECK_EQ_INT(g_Palette->tone, 100);
    CHECK_EQ_INT(TestTram_Code(15 * 80 + 23), 0x4f57);
    CHECK_EQ_INT(TestTram_Code(16 * 80 + 23), 0x4f57);
    CHECK_EQ_INT(TestTram_Code(1999), 0xa5);
    Arena_Free(&fixture.arena);
}

TEST(held_keys_must_be_released_before_the_menu_reads_them)
{
    FIXTURE fixture;
    M_Init(&fixture);
    fake_Stage.world.keys = GAME_KEY_CANCEL;
    CHECK_EQ_INT(M_Open(GAME_KEY_CANCEL), M_OPEN);
    CHECK_EQ_INT(M_Poll(GAME_KEY_CANCEL), M_OPEN);
    CHECK_EQ_INT(M_Poll(0), M_OPEN);
    CHECK_EQ_INT(M_Poll(GAME_KEY_CANCEL), M_OPEN);
    CHECK_EQ_INT(M_Poll(0), M_RESUMED);
    Arena_Free(&fixture.arena);
}

TEST(pause_labels_decode_the_built_in_text)
{
    ARENA arena;
    Arena_Create(&arena, "pause labels", 4 * 1024 * 1024);
    PAUSE_ASSETS assets;
    TEXT_FONT font = TestTram_OpenFont();
    CHECK(Result_Ignore(
        Scripts_LoadPauseLabels(&font, Arena_Allocator(&arena), &assets)));
    FontRom_Free(font.rom);
    CHECK_EQ_INT(assets.labels[4].count, 11);
    CHECK_EQ_INT(assets.labels[4].glyphs[10].source_end, 22);
    for (size_t i = 0; i < ARRAY_SIZE(assets.labels); i++) {
        CHECK(assets.labels[i].count > 0);
    }
    Arena_Free(&arena);
}

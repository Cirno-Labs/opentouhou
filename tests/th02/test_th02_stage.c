#include "tests/test.h"
#include "tests/test_allocator.h"
#include "tests/th02/fakes/background.h"
#include "tests/th02/fakes/enemy_pool.h"
#include "tests/th02/fakes/fake.h"
#include "tests/th02/fakes/playfield.h"
#include "tests/th02/th02_palette.h"
#include "tests/th02/th02_stage.h"
#include "tests/th02/th02_tram.h"
#include "th02/display/text.h"
#include "th02/display/video.h"
#include "th02/stage.h"

#include "core/base/arena.h"
#include "core/base/memory.h"
#include "core/io/reader.h"
#include "pc98/zun/palette.h"

#include <string.h>

typedef struct {
    SESSION session;
} FIXTURE;

static void M_Init(FIXTURE *const f, const uint8_t stage, const bool reduced)
{
    TestPalette_Zero();
    memset(f, 0, sizeof(*f));
    Fake_Reset();
    Stage_Init();
    Stage_Begin(nullptr, stage, false, reduced);
    f->session.stage = stage;
    Palette_Bind(Video_SetDac);
    EnemyPool_Init();
    Palette_SetColor(0, 0x70, 0x70, 0x70);
    fake_Enemies.count = 3;
    TestStage_SetFrame(159);
    fake_Background.page_scroll.rows = 123;
    fake_Background.page_scroll.cycle = 7;
}

TEST(stage_flow_selects_rules_and_does_not_start_a_boss_early)
{
    static const int16_t rows[] = { 116, 80, 103, 944, -1, 200 };
    for (uint8_t stage = 0; stage < 6; stage++) {
        for (unsigned reduced = 0; reduced < 2; reduced++) {
            FIXTURE f;
            M_Init(&f, stage, reduced != 0);
            CHECK_EQ_INT(g_Stage->world.midboss_row, rows[stage]);
            CHECK_EQ_INT(g_Background->page_scroll.speed, stage == 3 ? 2 : 1);
            CHECK_EQ_INT(
                g_Background->page_scroll.interval,
                stage == 3 || stage == 4 //
                    ? 1
                    : stage == 5 //
                        ? 2
                        : 4);
            CHECK_EQ_INT(g_Stage->world.frame, 159);
            CHECK_EQ_INT(g_Background->page_scroll.rows, 123);
            CHECK_EQ_INT(g_Background->page_scroll.cycle, 7);
            CHECK(!Stage_EnterBoss());
            CHECK_EQ_INT(g_Stage->phase, STAGE_PHASE_SCROLL);
            CHECK_EQ_INT(g_Stage->world.progression, 0);
            fake_Background.page_scroll.done = 2;
            CHECK(!Stage_EnterBoss());
            Stage_SetProgression(2);
            Stage_LeaveBoss();
            CHECK_EQ_INT(g_Stage->phase, STAGE_PHASE_SCROLL);
        }
    }
}

TEST(stage_phases_apply_entry_and_exit_effects_once)
{
    for (uint8_t stage = 0; stage < 6; stage++) {
        FIXTURE f;
        M_Init(&f, stage, false);
        fake_Background.page_scroll.done = 1;
        CHECK(Stage_EnterBoss());
        CHECK_EQ_INT(g_Stage->phase, STAGE_PHASE_ENTER);
        CHECK_EQ_INT(g_Stage->world.progression, 1);
        CHECK_EQ_INT(fake_Enemies.count, 3);
        CHECK_EQ_INT(g_Background->page_scroll.cycle, 7);
        CHECK_EQ_INT(g_Palette->colors[0][0], stage == 2 ? 0 : 0x70);
        CHECK_EQ_INT(g_Stage->world.frame, 159);
        Palette_SetColor(0, 0x80, 0x80, 0x80);
        CHECK(!Stage_EnterBoss());
        CHECK_EQ_INT(g_Palette->colors[0][0], 0x80);
        Stage_FightBoss();
        CHECK_EQ_INT(g_Stage->phase, STAGE_PHASE_FIGHT);
        CHECK_EQ_INT(Fake_CallCount("EnemyPool_RemoveAll"), 1);
        CHECK_EQ_INT(fake_Enemies.count, 0);
        CHECK_EQ_INT(g_Background->page_scroll.cycle, 255);
        CHECK(!Stage_EnterBoss());
        CHECK_EQ_INT(g_Stage->phase, STAGE_PHASE_FIGHT);
        Stage_SetProgression(1);
        Stage_LeaveBoss();
        CHECK_EQ_INT(g_Stage->phase, STAGE_PHASE_FIGHT);
        Stage_SetProgression(2);
        Palette_SetColor(0, 0x90, 0x90, 0x90);
        Stage_LeaveBoss();
        CHECK_EQ_INT(g_Stage->phase, STAGE_PHASE_LEAVE);
        CHECK_EQ_INT(g_Palette->colors[0][0], stage == 2 ? 0 : 0x90);
        Palette_SetColor(0, 0x90, 0x90, 0x90);
        Stage_LeaveBoss();
        CHECK_EQ_INT(g_Palette->colors[0][0], 0x90);
        Stage_ClearBoss();
        CHECK_EQ_INT(g_Stage->phase, STAGE_PHASE_DONE);
        CHECK_EQ_INT(g_Stage->world.frame, 159);
    }
}

TEST(world_setters_and_reset_store_their_fields)
{
    Fake_Reset();
    Stage_Init();
    Stage_Begin(nullptr, 3, false, true);
    CHECK_EQ_INT(g_Stage->index, 3);
    CHECK(g_Stage->reduce_effects);
    Stage_SetKeys(0x1234);
    Stage_SetSlowdown(5);
    Stage_SetMidbossActive(true);
    Stage_Quit();
    TestStage_SetFrame(42);
    TestStage_CountExtraBossFrames(9);
    CHECK_EQ_INT(g_Stage->world.keys, 0x1234);
    CHECK_EQ_INT(g_Stage->world.slowdown, 5);
    CHECK_EQ_INT(g_Stage->world.midboss_active, 1);
    CHECK_EQ_INT(g_Stage->world.quit, 1);
    CHECK_EQ_INT(g_Stage->world.frame, 42);
    CHECK_EQ_INT(g_Stage->world.extra_boss_frames, 9);
    Stage_ClearQuit();
    CHECK_EQ_INT(g_Stage->world.quit, 0);
    fake_Playfield.scroll = 50;
    Stage_Begin(nullptr, 3, false, true);
    CHECK_EQ_INT(g_Stage->world.frame, 0);
    CHECK_EQ_INT(g_Stage->world.keys, 0);
    CHECK_EQ_INT(g_Stage->world.slowdown, 1);
    CHECK_EQ_INT(Fake_CallCount("Background_ClearPages"), 2);
    CHECK_EQ_INT(g_PlayfieldPages->scroll, 0);
}

static void M_MakeText(
    const uint8_t *const bytes, const size_t size,
    const ALLOCATOR *const allocator, FONTS_TRAM_TEXT *const out)
{
    TEXT_FONT font = TestTram_OpenFont();
    READER reader;
    Reader_OpenBuffer(&reader, bytes, size, nullptr);
    CHECK(Result_Ignore(
        FontAssets_ReadTramText(&reader, size, &font, allocator, out)));
    Reader_Close(&reader);
    FontRom_Free(font.rom);
}

static void M_Assets(
    const ALLOCATOR *const allocator, STAGE_TITLE_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    out->allocator = *allocator;
    memset(out->halfwidths, 10, sizeof(out->halfwidths));
    memset(out->music_widths, 24, sizeof(out->music_widths));
    uint8_t blank[48];
    memset(blank, ' ', sizeof(blank));
    for (unsigned i = 0; i < 6; i++) {
        const uint8_t letter = (uint8_t)('A' + i);
        M_MakeText(&letter, 1, allocator, &out->stages[i]);
    }
    for (unsigned i = 0; i < 12; i++) {
        const uint8_t letter = (uint8_t)('G' + i);
        M_MakeText(&letter, 1, allocator, &out->music[i]);
    }
    M_MakeText(blank, sizeof(blank), allocator, &out->blank);
}

TEST(stage_and_music_titles_follow_separate_world_boundaries)
{
    ARENA arena;
    Arena_Create(&arena, "stage titles", 4 * 1024 * 1024);
    STAGE_TITLE_ASSETS assets;
    M_Assets(Arena_Allocator(&arena), &assets);
    for (uint8_t stage = 0; stage < 6; stage++) {
        TestTram_Init();
        Stage_Begin(&assets, stage, false, false);
        CHECK_EQ_INT(TestTram_Code(12 * 80 + 22), 0);
        Stage_RevealTitle();
        CHECK_EQ_INT(
            TestTram_Attribute(12 * 80 + (stage == 5 ? 16 : 22)), 0xc1);
        CHECK_EQ_INT(TestTram_Code(13 * 80 + 18), 'A' + stage);
        Stage_UpdateTitle(159);
        CHECK_EQ_INT(TestTram_Code(13 * 80 + 18), 'A' + stage);
        Stage_UpdateMusicTitle();
        CHECK_EQ_INT(TestTram_Code(23 * 80 + 26), 'G' + stage * 2);
        for (unsigned i = 0; i < 157; i++) {
            Stage_UpdateMusicTitle();
        }
        CHECK_EQ_INT(TestTram_Code(23 * 80 + 26), 'G' + stage * 2);
        Stage_UpdateMusicTitle();
        CHECK_EQ_INT(TestTram_Code(23 * 80 + 26), ' ');
        Stage_UpdateTitle(160);
        CHECK_EQ_INT(TestTram_Code(13 * 80 + 18), ' ');
        const TEXT_GLYPH z = TestTram_Glyph('Z', false);
        Text_PutGlyph(18, 13, &z, TestTram_Attribute(13 * 80 + 18));
        Stage_UpdateTitle(160);
        CHECK_EQ_INT(TestTram_Code(13 * 80 + 18), 'Z');
        Stage_BeginBossTitle();
        Stage_UpdateMusicTitle();
        CHECK_EQ_INT(TestTram_Code(23 * 80 + 26), 'H' + stage * 2);
    }
    Arena_Free(&arena);
}

TEST(demo_keeps_blinking_banner_and_boss_entry_restarts_music_title)
{
    ARENA arena;
    Arena_Create(&arena, "stage titles", 4 * 1024 * 1024);
    STAGE_TITLE_ASSETS assets;
    M_Assets(Arena_Allocator(&arena), &assets);

    TestTram_Init();
    Stage_Begin(&assets, 2, true, false);
    Stage_RevealTitle();
    static TEST_TRAM before;
    TestTram_Read(&before);
    Stage_UpdateMusicTitle();
    Stage_UpdateTitle(160);
    CHECK(TestTram_Equals(&before));
    CHECK_EQ_INT(TestTram_Attribute(12 * 80 + 18), 0xc3);
    Stage_BeginBossTitle();
    Stage_UpdateMusicTitle();
    CHECK_EQ_INT(TestTram_Code(23 * 80 + 26), 'L');
    Arena_Free(&arena);
}

TEST(music_title_centres_on_its_field_and_clears_its_width)
{
    ARENA arena;
    Arena_Create(&arena, "stage titles", 4 * 1024 * 1024);
    STAGE_TITLE_ASSETS assets;
    M_Assets(Arena_Allocator(&arena), &assets);
    assets.music_widths[0] = STAGE_MUSIC_TITLE_MAX;

    TestTram_Init();
    const TEXT_GLYPH z = TestTram_Glyph('Z', false);
    Text_PutGlyph(21, 23, &z, 0xe1);
    Text_PutGlyph(52, 23, &z, 0xe1);
    Stage_Begin(&assets, 0, false, false);
    Stage_UpdateMusicTitle();
    CHECK_EQ_INT(TestTram_Code(23 * 80 + 24), 'G');
    Text_PutGlyph(51, 23, &z, 0xe1);
    for (unsigned i = 0; i < 159; i++) {
        Stage_UpdateMusicTitle();
    }
    CHECK_EQ_INT(TestTram_Code(23 * 80 + 22), ' ');
    CHECK_EQ_INT(TestTram_Code(23 * 80 + 24), ' ');
    CHECK_EQ_INT(TestTram_Code(23 * 80 + 51), ' ');
    CHECK_EQ_INT(TestTram_Code(23 * 80 + 21), 'Z');
    CHECK_EQ_INT(TestTram_Code(23 * 80 + 52), 'Z');
    Arena_Free(&arena);
}

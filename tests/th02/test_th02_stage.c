#include "tests/test.h"
#include "tests/test_allocator.h"
#include "tests/th02/fakes/background.h"
#include "tests/th02/fakes/boss.h"
#include "tests/th02/fakes/enemies.h"
#include "tests/th02/fakes/fake.h"
#include "tests/th02/fakes/tram.h"
#include "tests/th02/th02_palette.h"
#include "tests/th02/th02_stage.h"
#include "th02/assets/fields.h"
#include "th02/display/palette.h"
#include "th02/display/text.h"
#include "th02/stage.h"

#include "core/base/memory.h"
#include "core/io/reader.h"

#include <string.h>

typedef struct {
    SESSION session;
    INPUT_SAMPLE input;
} FIXTURE;

static void M_Init(FIXTURE *const f, const uint8_t stage, const bool reduced)
{
    TestPalette_Zero();
    memset(f, 0, sizeof(*f));
    Fake_Reset();
    Stage_Init();
    Stage_Begin(stage, reduced);
    f->session.stage = stage;
    Palette_Init();
    Enemies_Init();
    Palette_SetColor(0, 0x70, 0x70, 0x70);
    fake_Enemies.count = 3;
    TestStage_SetFrame(159);
    fake_Background.pages.rows = 123;
    fake_Background.pages.cycle = 7;
    Stage_BeginFlow(stage, reduced);
}

TEST(stage_flow_selects_rules_and_does_not_start_a_boss_early)
{
    static const int16_t rows[] = { 116, 80, 103, 944, -1, 200 };
    for (uint8_t stage = 0; stage < 6; stage++) {
        for (unsigned reduced = 0; reduced < 2; reduced++) {
            FIXTURE f;
            M_Init(&f, stage, reduced != 0);
            CHECK_EQ_INT(g_Stage->world.midboss_row, rows[stage]);
            CHECK_EQ_INT(g_Background->pages.speed, stage == 3 ? 2 : 1);
            CHECK_EQ_INT(
                g_Background->pages.interval,
                stage == 3 || stage == 4 ? 1
                    : stage == 5         ? 2
                                         : 4);
            CHECK_EQ_INT(g_Stage->world.frame, 159);
            CHECK_EQ_INT(g_Background->pages.rows, 123);
            CHECK_EQ_INT(g_Background->pages.cycle, 7);
            CHECK_EQ_INT(
                Stage_EnterBoss(
                    nullptr, nullptr, nullptr, &f.session, &f.input),
                STAGE_FLOW_RUNNING);
            CHECK_EQ_INT(g_Stage->world.progression, 0);
            fake_Background.pages.done = 2;
            CHECK_EQ_INT(
                Stage_EnterBoss(
                    nullptr, nullptr, nullptr, &f.session, &f.input),
                STAGE_FLOW_RUNNING);
            CHECK_EQ_INT(Fake_CallCount("Boss_BeginFight"), 0);
            CHECK_EQ_INT(
                Stage_UpdateBoss(
                    nullptr, nullptr, nullptr, &f.session, &f.input),
                STAGE_FLOW_RUNNING);
            CHECK_EQ_INT(g_Stage->world.progression, 0);
            CHECK_EQ_INT(
                Stage_EndBoss(nullptr, nullptr, nullptr, &f.session, &f.input),
                STAGE_FLOW_RUNNING);
            CHECK_EQ_INT(Fake_CallCount("Boss_BeginFight"), 0);
            CHECK_EQ_INT(Fake_CallCount("Boss_Update"), 0);
            CHECK_EQ_INT(Fake_CallCount("Boss_EndFight"), 0);
        }
    }
}

TEST(stage_flow_preserves_entry_and_exit_order_across_nested_waits)
{
    for (uint8_t stage = 0; stage < 6; stage++) {
        FIXTURE f;
        M_Init(&f, stage, false);
        fake_Background.pages.done = 1;
        Fake_Return(Boss_BeginFight, 0);
        CHECK_EQ_INT(
            Stage_EnterBoss(nullptr, nullptr, nullptr, &f.session, &f.input),
            STAGE_FLOW_WAIT);
        CHECK_EQ_INT(g_Stage->world.progression, 1);
        CHECK_EQ_INT(fake_Enemies.count, 3);
        CHECK_EQ_INT(g_Background->pages.cycle, 7);
        CHECK_EQ_INT(g_Palette->colors[0][0], stage == 2 ? 0 : 0x70);
        CHECK_EQ_INT(g_Stage->world.frame, 159);
        Fake_Return(Boss_BeginFight, 1);
        CHECK_EQ_INT(
            Stage_EnterBoss(nullptr, nullptr, nullptr, &f.session, &f.input),
            STAGE_FLOW_BOSS_STARTED);
        CHECK_EQ_INT(Fake_CallCount("Enemies_RemoveAll"), 1);
        CHECK_EQ_INT(fake_Enemies.count, 0);
        CHECK_EQ_INT(g_Background->pages.cycle, 255);
        CHECK_EQ_INT(
            Stage_EnterBoss(nullptr, nullptr, nullptr, &f.session, &f.input),
            STAGE_FLOW_RUNNING);
        CHECK_EQ_INT(Fake_CallCount("Boss_BeginFight"), 2);
        Stage_InvalidateBoss(f.session.stage, false);
        CHECK_EQ_INT(Fake_CallCount("Boss_InvalidateFight"), 1);
        Stage_UpdateEnemies(nullptr, nullptr, 0);
        Stage_InvalidateEnemies();
        CHECK_EQ_INT(Fake_CallCount("Enemies_Update"), 0);
        CHECK_EQ_INT(Fake_CallCount("Enemies_Invalidate"), 0);
        Fake_Return(Boss_Update, BOSS_RUNNING);
        CHECK_EQ_INT(
            Stage_UpdateBoss(nullptr, nullptr, nullptr, &f.session, &f.input),
            STAGE_FLOW_RUNNING);
        CHECK_EQ_INT(g_Stage->world.progression, 1);
        CHECK_EQ_INT(
            Stage_EndBoss(nullptr, nullptr, nullptr, &f.session, &f.input),
            STAGE_FLOW_RUNNING);
        Fake_Return(Boss_Update, BOSS_FINISHED);
        CHECK_EQ_INT(
            Stage_UpdateBoss(nullptr, nullptr, nullptr, &f.session, &f.input),
            STAGE_FLOW_RUNNING);
        Palette_SetColor(0, 0x90, 0x90, 0x90);
        Fake_Return(Boss_EndFight, 0);
        CHECK_EQ_INT(
            Stage_EndBoss(nullptr, nullptr, nullptr, &f.session, &f.input),
            STAGE_FLOW_WAIT);
        CHECK_EQ_INT(g_Palette->colors[0][0], stage == 2 ? 0 : 0x90);
        Fake_Return(Boss_EndFight, 1);
        CHECK_EQ_INT(
            Stage_EndBoss(nullptr, nullptr, nullptr, &f.session, &f.input),
            STAGE_FLOW_CLEARED);
        CHECK_EQ_INT(
            Stage_EndBoss(nullptr, nullptr, nullptr, &f.session, &f.input),
            STAGE_FLOW_CLEARED);
        CHECK_EQ_INT(Fake_CallCount("Boss_EndFight"), 2);
        CHECK_EQ_INT(g_Stage->world.frame, 159);
    }
}

TEST(stage_flow_runs_enemies_until_the_boss_and_the_boss_until_a_clear)
{
    FIXTURE f;
    M_Init(&f, 5, false);
    Stage_UpdateEnemies(nullptr, nullptr, 0);
    Stage_InvalidateEnemies();
    CHECK_EQ_INT(Fake_CallCount("Enemies_Update"), 1);
    CHECK_EQ_INT(Fake_CallCount("Enemies_Invalidate"), 1);
    fake_Background.pages.done = 1;
    CHECK_EQ_INT(
        Stage_EnterBoss(nullptr, nullptr, nullptr, &f.session, &f.input),
        STAGE_FLOW_BOSS_STARTED);
    for (unsigned i = 0; i < 20; i++) {
        CHECK_EQ_INT(
            Stage_UpdateBoss(nullptr, nullptr, nullptr, &f.session, &f.input),
            STAGE_FLOW_RUNNING);
        CHECK_EQ_INT(g_Stage->world.progression, 1);
        CHECK_EQ_INT(
            Stage_EndBoss(nullptr, nullptr, nullptr, &f.session, &f.input),
            STAGE_FLOW_RUNNING);
    }
    CHECK_EQ_INT(Fake_CallCount("Boss_Update"), 20);
    Fake_Return(Boss_Update, BOSS_FINISHED);
    CHECK_EQ_INT(
        Stage_UpdateBoss(nullptr, nullptr, nullptr, &f.session, &f.input),
        STAGE_FLOW_RUNNING);
    CHECK_EQ_INT(
        Stage_EndBoss(nullptr, nullptr, nullptr, &f.session, &f.input),
        STAGE_FLOW_CLEARED);
    CHECK_EQ_INT(Fake_CallCount("Boss_EndFight"), 1);
}

TEST(world_setters_and_reset_store_their_fields)
{
    Stage_Init();
    Stage_Begin(3, true);
    CHECK_EQ_INT(g_Stage->index, 3);
    CHECK(g_Stage->reduce_effects);
    Stage_SetKeys(0x1234);
    Stage_SetSlowdown(5);
    Stage_SetVSyncCount(77);
    Stage_SetMidbossActive(true);
    Stage_Quit();
    TestStage_SetFrame(42);
    TestStage_CountExtraBossFrames(9);
    CHECK_EQ_INT(g_Stage->world.keys, 0x1234);
    CHECK_EQ_INT(g_Stage->world.slowdown, 5);
    CHECK_EQ_INT(g_Stage->world.vsync_count, 77);
    CHECK_EQ_INT(g_Stage->world.midboss_active, 1);
    CHECK_EQ_INT(g_Stage->world.quit, 1);
    CHECK_EQ_INT(g_Stage->world.frame, 42);
    CHECK_EQ_INT(g_Stage->world.extra_boss_frames, 9);
    Stage_ClearQuit();
    CHECK_EQ_INT(g_Stage->world.quit, 0);
    fake_Background.pages.line = 50;
    Stage_Reset();
    CHECK_EQ_INT(g_Stage->world.frame, 0);
    CHECK_EQ_INT(g_Stage->world.keys, 0);
    CHECK_EQ_INT(g_Stage->index, 3);
    CHECK_EQ_INT(Fake_CallCount("Background_ClearPages"), 1);
    CHECK_EQ_INT(g_Background->pages.line, 0);
}

static void M_MakeText(
    const uint8_t *const bytes, const size_t size,
    const ALLOCATOR *const allocator, TRAM_TEXT *const out)
{
    READER reader;
    Reader_OpenBuffer(&reader, bytes, size, nullptr);
    CHECK(Result_Ignore(Fields_ReadTram(&reader, size, allocator, out)));
    Reader_Close(&reader);
}

static void M_Assets(
    const ALLOCATOR *const allocator, STAGE_TITLE_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    out->allocator = *allocator;
    out->stage_label[0] = 0xbc;
    out->extra_label[0] = 0xae;
    out->demo_label[0] = 0xad;
    memset(out->halfwidths, 10, sizeof(out->halfwidths));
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
    M_MakeText(blank, 26, allocator, &out->music_blank);
}

TEST(stage_and_music_titles_follow_separate_world_boundaries)
{
    STAGE_TITLE_ASSETS assets;
    M_Assets(&g_HeapAllocator, &assets);
    for (uint8_t stage = 0; stage < 6; stage++) {
        Text_InitRam();
        Stage_BeginTitle(&assets, stage, false);
        CHECK_EQ_INT(fake_Tram.codes[12 * 80 + 22], 0);
        Stage_RevealTitle();
        CHECK_EQ_INT(
            fake_Tram.attributes[12 * 80 + (stage == 5 ? 16 : 22)], 0xc1);
        CHECK_EQ_INT(fake_Tram.codes[13 * 80 + 18], 'A' + stage);
        Stage_UpdateTitle(159);
        CHECK_EQ_INT(fake_Tram.codes[13 * 80 + 18], 'A' + stage);
        Stage_UpdateMusicTitle();
        CHECK_EQ_INT(fake_Tram.codes[23 * 80 + 26], 'G' + stage * 2);
        for (unsigned i = 0; i < 157; i++) {
            Stage_UpdateMusicTitle();
        }
        CHECK_EQ_INT(fake_Tram.codes[23 * 80 + 26], 'G' + stage * 2);
        Stage_UpdateMusicTitle();
        CHECK_EQ_INT(fake_Tram.codes[23 * 80 + 26], ' ');
        Stage_UpdateTitle(160);
        CHECK_EQ_INT(fake_Tram.codes[13 * 80 + 18], ' ');
        fake_Tram.codes[13 * 80 + 18] = 'Z';
        Stage_UpdateTitle(160);
        CHECK_EQ_INT(fake_Tram.codes[13 * 80 + 18], 'Z');
        Stage_BeginBossTitle();
        Stage_UpdateMusicTitle();
        CHECK_EQ_INT(fake_Tram.codes[23 * 80 + 26], 'H' + stage * 2);
    }
    Scripts_FreeStageTitles(&assets);
}

TEST(demo_keeps_blinking_banner_and_boss_entry_restarts_music_title)
{
    STAGE_TITLE_ASSETS assets;
    M_Assets(&g_HeapAllocator, &assets);

    Text_InitRam();
    Stage_BeginTitle(&assets, 2, true);
    Stage_RevealTitle();
    const TRAM before = fake_Tram;
    Stage_UpdateMusicTitle();
    Stage_UpdateTitle(160);
    CHECK(memcmp(&fake_Tram, &before, sizeof(fake_Tram)) == 0);
    CHECK_EQ_INT(fake_Tram.attributes[12 * 80 + 18], 0xc3);
    Stage_BeginBossTitle();
    Stage_UpdateMusicTitle();
    CHECK_EQ_INT(fake_Tram.codes[23 * 80 + 26], 'L');
    Scripts_FreeStageTitles(&assets);
}

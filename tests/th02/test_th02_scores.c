#include "tests/test.h"
#include "tests/th02/fakes/tram.h"
#include "tests/th02/th02_palette.h"
#include "tests/th02/th02_saves.h"
#include "th02/screens/scores.h"
#include "th02/wait.h"

#include "core/base/memory.h"
#include "core/base/utils.h"

#include <string.h>

typedef struct {
    HIGH_SCORES scores;
} FIXTURE;

static void M_BeginEntry(
    FIXTURE *const f, const int32_t score, const bool ending,
    const INPUT_SAMPLE *const input)
{
    Text_InitRam();
    memset(&g_VSync, 0, sizeof(g_VSync));
    memset(f, 0, sizeof(*f));
    TestSaves_Defaults(&f->scores);
    g_VSync.count2 = 65530;
    const SCORE_RUN run = { .score = score,
                            .stage = ending ? 127 : 2,
                            .shot_type = 2,
                            .year = 2026,
                            .day = 22,
                            .month = 11 };
    Scores_BeginEntry(&f->scores.sections[1], &run, ending, input);
}

static HIGH_SCORE_ENTRY_EVENTS M_Frame(const INPUT_SAMPLE *const input)
{
    Wait_VSync();
    return Scores_UpdateEntry(input);
}

TEST(qualified_entry_binds_text_and_date_and_requests_save_only_once)
{
    for (size_t ending = 0; ending < 2; ending++) {
        FIXTURE f;
        INPUT_SAMPLE input = { .shot = true };
        M_BeginEntry(&f, 123456, ending != 0, &input);
        HIGH_SCORE_RECORD *const record = &f.scores.sections[1].records[0];
        CHECK_EQ_INT(record->score, 123456);
        CHECK_EQ_INT(record->stage, ending != 0 ? 127 : 2);
        CHECK_EQ_INT(record->year, 2026);
        CHECK_EQ_INT(record->month, 11);
        CHECK_EQ_INT(record->day, 22);
        CHECK_EQ_INT(record->shot_type, 2);
        HIGH_SCORE_ENTRY_EVENTS event = Scores_UpdateEntry(&input);
        CHECK_EQ_INT(event.result, HIGH_SCORE_ENTRY_FRAME);
        CHECK_EQ_INT(Scores_UpdateEntry(&input).result, HIGH_SCORE_ENTRY_FRAME);
        input.shot = false;
        CHECK_EQ_INT(M_Frame(&input).result, HIGH_SCORE_ENTRY_FRAME);
        CHECK_EQ_INT(M_Frame(&input).result, HIGH_SCORE_ENTRY_FRAME);
        input.shot = true;
        event = M_Frame(&input);
        CHECK_EQ_INT(event.result, HIGH_SCORE_ENTRY_FRAME);
        CHECK_EQ_INT(record->name_glyphs[0], 0xaa);
        input.shot = false;
        M_Frame(&input);
        M_Frame(&input);
        input.cancel = true;
        event = M_Frame(&input);
        CHECK_EQ_INT(event.result, HIGH_SCORE_ENTRY_COMPLETE);
        CHECK(event.save_section);
        CHECK_EQ_INT(g_VSync.count2, 0);
        CHECK(!Scores_UpdateEntry(nullptr).save_section);
        CHECK_EQ_INT(
            Scores_UpdateEntry(nullptr).result, HIGH_SCORE_ENTRY_COMPLETE);
        CHECK_EQ_INT(f.scores.sections[0].records[0].score, 10000);
        CHECK_EQ_INT(f.scores.sections[2].records[0].score, 10000);
    }
}

TEST(nonqualifying_wait_ignores_space_and_requires_release_then_held_key)
{
    FIXTURE f;
    INPUT_SAMPLE input = { .shot = true };
    M_BeginEntry(&f, 999, false, &input);
    const HIGH_SCORES saved = f.scores;
    for (size_t frame = 0; frame < 8; frame++) {
        CHECK_EQ_INT(M_Frame(&input).result, HIGH_SCORE_ENTRY_WAIT_KEY);
    }
    input.shot = false;
    input.space = true;
    for (size_t frame = 0; frame < 4; frame++) {
        CHECK_EQ_INT(M_Frame(&input).result, HIGH_SCORE_ENTRY_WAIT_KEY);
    }
    input.space = false;
    input.shot = true;
    bool done = false;
    for (size_t frame = 0; frame < 4 && !done; frame++) {
        const HIGH_SCORE_ENTRY_EVENTS event = M_Frame(&input);
        CHECK(!event.save_section);
        done = event.result == HIGH_SCORE_ENTRY_COMPLETE;
    }
    CHECK(done);
    CHECK(memcmp(&saved, &f.scores, sizeof(saved)) == 0);
    CHECK(!Scores_UpdateEntry(nullptr).save_section);
}

TEST(main_registration_score_uses_modulo_arithmetic_and_full_continue_word)
{
    CHECK_EQ_INT(Scores_MainScore(12345, 7), 123457);
    CHECK_EQ_INT(Scores_MainScore(INT32_MIN, UINT16_MAX), 65535);
    CHECK_EQ_INT(Scores_MainScore(INT32_MAX, 0), -10);
    CHECK_EQ_INT(Scores_MainScore(-1, UINT16_MAX), 65525);
}

TEST(view_opening_key_must_be_released_before_a_later_press_exits)
{
    Scores_InitView();
    Scores_BeginView(nullptr, nullptr, nullptr, 2000);
    for (int frame = 1; frame <= 3; frame++) {
        CHECK_EQ_INT(Scores_UpdateView(0x80).wait_frames, 1);
    }
    CHECK_EQ_INT(Scores_UpdateView(0).wait_frames, 1);
    const HIGH_SCORE_VIEW_EVENTS exit = Scores_UpdateView(0x1);
    CHECK_EQ_INT(exit.wait_frames, 20);
    CHECK(!exit.done);
    CHECK(Scores_UpdateView(0xffff).done);
    CHECK(Scores_UpdateView(0).done);
}

TEST(view_timeout_runs_duration_plus_one_frames_before_the_final_hold)
{
    const uint16_t durations[] = { 0, 1, 2, 350, 2000, 32766 };
    for (size_t i = 0; i < ARRAY_SIZE(durations); i++) {
        Scores_BeginView(nullptr, nullptr, nullptr, durations[i]);
        for (uint16_t frame = 1; frame <= durations[i] + 1; frame++) {
            CHECK_EQ_INT(Scores_UpdateView(0).wait_frames, 1);
        }
        CHECK_EQ_INT(Scores_UpdateView(0).wait_frames, 20);
        CHECK(Scores_UpdateView(0).done);
    }
}

TEST(view_any_nonzero_gameplay_mask_exits_after_a_clear_poll)
{
    for (uint16_t bit = 0; bit < 16; bit++) {
        Scores_BeginView(nullptr, nullptr, nullptr, 2000);
        CHECK_EQ_INT(Scores_UpdateView(0).wait_frames, 1);
        CHECK_EQ_INT(Scores_UpdateView((uint16_t)(1u << bit)).wait_frames, 20);
        CHECK(Scores_UpdateView(0xffff).done);
    }
}

typedef struct {
    HIGH_SCORES scores;
    SETTINGS settings;
    HIGH_SCORE_VIEW_ASSETS assets;
    uint8_t logo[160];
} VIEW_FIXTURE;

static void M_InitView(VIEW_FIXTURE *const fixture)
{
    TestPalette_Zero();
    Text_InitRam();
    memset(fixture, 0, sizeof(*fixture));
    Video_Init(&g_HeapAllocator);
    memset(g_Video->pages[0], 7, VIDEO_PAGE_SIZE);
    memset(g_Video->pages[1], 7, VIDEO_PAGE_SIZE);
    memset(&fake_Tram, 0x5a, sizeof(fake_Tram));
    Draw_ClipReset();
    Draw_ChargerInit();
    Palette_Init();
    Palette_SetToneQuiet(50);
    TestSaves_Defaults(&fixture->scores);
    for (int i = 0; i < 16; i++) {
        fixture->assets.palette[i] = (GFX_COLOR) { i * 17, 0, 0, 255 };
    }
    for (int i = 0; i < 2; i++) {
        fixture->assets.logo[i] = (PATTERN) { .size = 0x0210,
                                              .data = fixture->logo,
                                              .storage_size = 160 };
    }
    Scores_InitView();
}

TEST(view_begin_preserves_hidden_memory_and_shows_the_purple_rectangle)
{
    VIEW_FIXTURE fixture;
    M_InitView(&fixture);
    Scores_BeginView(&fixture.scores, &fixture.settings, &fixture.assets, 2000);
    CHECK_EQ_INT(g_Video->drawing_page, 0);
    CHECK_EQ_INT(g_Video->visible_page, 1);
    CHECK_EQ_INT(g_Palette->tone, 50);
    CHECK_EQ_INT(g_Clip->left, 128);
    CHECK_EQ_INT(g_Clip->right, 512);
    CHECK_EQ_INT(g_Clip->top, 96);
    CHECK_EQ_INT(g_Clip->bottom, 304);
    for (size_t page = 0; page < 2; page++) {
        for (size_t index = 0; index < VIDEO_PAGE_SIZE; index++) {
            const size_t x = index % VIDEO_WIDTH;
            const size_t y = index / VIDEO_WIDTH;
            const uint8_t expected = index >= VIDEO_VISIBLE_SIZE           ? 7
                : page == 1 && x >= 128 && x <= 512 && y >= 96 && y <= 304 ? 10
                                                                           : 0;
            CHECK_EQ_INT(g_Video->pages[page][index], expected);
        }
    }
    CHECK_EQ_INT(fake_Tram.codes[2000], 0x5a5a);
    CHECK_EQ_INT(fake_Tram.attributes[2000], 0x5a5a);
    CHECK_EQ_INT(g_Grcg->mode, 0);
    CHECK_EQ_INT(Scores_UpdateView(0).wait_frames, 1);
    CHECK_EQ_INT(Scores_UpdateView(0).wait_frames, 1);
    CHECK_EQ_INT(g_Video->drawing_page, 1);
    CHECK_EQ_INT(g_Video->visible_page, 0);
    CHECK_EQ_INT(Scores_UpdateView(1).wait_frames, 20);
    CHECK(Scores_UpdateView(0).done);
    CHECK_EQ_INT(g_Clip->left, 0);
    CHECK_EQ_INT(g_Clip->right, 639);
    CHECK_EQ_INT(g_Clip->bottom, 399);
    Mem_Free(g_Video->pages[0]);
}

TEST(view_table_uses_live_rank_and_preserves_blank_digits_and_raw_dates)
{
    VIEW_FIXTURE fixture;
    M_InitView(&fixture);
    fixture.settings.difficulty = 2;
    HIGH_SCORE_SECTION *const section = &fixture.scores.sections[2];
    section->records[0].score = 0;
    section->records[1].score = -1;
    section->records[2].stage = 127;
    section->records[0].year = 2026;
    section->records[0].month = 255;
    section->records[0].day = 31;
    const HIGH_SCORES before = fixture.scores;
    Scores_BeginView(&fixture.scores, &fixture.settings, &fixture.assets, 2000);
    for (size_t x = 26; x < 42; x++) {
        CHECK_EQ_INT(fake_Tram.codes[7 * 80 + x], 0x5a5a);
    }
    CHECK_EQ_INT(fake_Tram.codes[8 * 80 + 40], 0x1f57);
    CHECK_EQ_INT(fake_Tram.codes[9 * 80 + 44], 0x7057);
    CHECK_EQ_INT(fake_Tram.codes[7 * 80 + 56], '2');
    CHECK_EQ_INT(fake_Tram.codes[7 * 80 + 59], '6');
    CHECK_EQ_INT(fake_Tram.codes[7 * 80 + 60], '/');
    CHECK_EQ_INT(fake_Tram.codes[7 * 80 + 61], '0');
    CHECK_EQ_INT(fake_Tram.codes[7 * 80 + 62], '/');
    CHECK_EQ_INT(fake_Tram.codes[7 * 80 + 64], '3');
    CHECK_EQ_INT(fake_Tram.codes[7 * 80 + 65], '1');
    CHECK_EQ_INT(fake_Tram.codes[16 * 80 + 8], 0x2157);
    CHECK_EQ_INT(fake_Tram.codes[16 * 80 + 10], 0x2057);
    CHECK(memcmp(&before, &fixture.scores, sizeof(before)) == 0);
    Mem_Free(g_Video->pages[0]);
}

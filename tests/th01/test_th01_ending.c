#include "tests/test.h"
#include "tests/th01/th01_session.h"
#include "th01/music.h"
#include "th01/scenes/ending.c"
#include "th01/session.h"
#include "th01/wait.c"

#include "core/base/arena.h"

#include <string.h>

typedef struct {
    ARENA arena;
    ENDING *ending;
    int32_t audio[4];
} FIXTURE;

static FIXTURE *m_Fixture;
static PROGRAM_ASSETS m_ProgramAssets;
const PROGRAM_ASSETS *const g_Assets = &m_ProgramAssets;

static PROGRAM_TICK m_Tick;
const PROGRAM_TICK *const g_Tick = &m_Tick;

// Takes the edge as the program does before the scenes update.
static bool M_TickAt(const INPUT_SAMPLE *const raw, const bool reference_edge)
{
    if (reference_edge) {
        Wait_VSync();
    }
    return M_Tick(raw);
}

void Music_Play(const size_t song)
{
    CHECK(song == 17 || song == 1);
    m_Fixture->audio[song == 17 ? ENDING_AUDIO_IRIS : ENDING_AUDIO_STAGE1]++;
}

void Music_Fade(void)
{
    m_Fixture->audio[ENDING_AUDIO_FADE]++;
}

void Music_Stop(void)
{
    m_Fixture->audio[ENDING_AUDIO_STOP]++;
}

void Music_Effect(const int16_t number)
{
    CHECK(false);
}

static void M_Setup(FIXTURE *const f)
{
    *f = (FIXTURE) {};
    m_Fixture = f;
    Wait_BeginApplication();
    GameInput_Init();
    Arena_Init(&f->arena, "ending", 2 * 1024 * 1024);
    const ALLOCATOR *const a = Arena_Allocator(&f->arena);
    Video_Init(a);
    uint8_t *const pixels = Allocator_Alloc(a, VIDEO_PAGE_SIZE);
    for (int32_t y = 0; y < 400; y++) {
        for (int32_t x = 0; x < 640; x++) {
            pixels[y * 640 + x] = (uint8_t)(1 + x / 320 + (y / 200) * 2);
        }
    }
    for (int32_t i = 0; i < ENDING_SHEET_COUNT; i++) {
        m_ProgramAssets.ending.sheets[i].pixels = pixels;
        for (int32_t c = 0; c < 16; c++) {
            m_ProgramAssets.ending.sheets[i].palette[c] =
                (GFX_COLOR) { 255, 170, 85, 255 };
        }
    }
    CHECK(Result_Ignore(M_Init()));
    f->ending = &m_Ending;
    f->arena.capacity = f->arena.used;
    Session_Init();
    TestSession_Edit()->score = 2345678;
    TestSession_Edit()->highest_score = 3000000;
    TestSession_Edit()->exit_rand = 123;
    TestSession_Edit()->settings.difficulty = 1;
    TestSession_Edit()->settings.lives_extra = 2;
}

TEST(snapshot_copies_bits_recomputes_total_and_clears_history)
{
    Session_Init();
    TestSession_Edit()->score = 0xffffffff;
    TestSession_Edit()->highest_score = 0x80000000;
    TestSession_Edit()->frame_rand = 999;
    TestSession_Edit()->exit_rand = 1234;
    TestSession_Edit()->ending = SESSION_END_JIGOKU;
    TestSession_Edit()->continues_total = -100;
    TestSession_Edit()->continues_per_group[0] = 65535;
    TestSession_Edit()->continues_per_group[1] = 32768;
    TestSession_Edit()->continues_per_group[2] = 7;
    TestSession_Edit()->continues_per_group[3] = 9;
    TestSession_Edit()->stage_id = 19;
    TestSession_Edit()->high_score = 888;
    TestSession_Edit()->table_high_score = 999;
    TestSession_Edit()->settings.difficulty = 3;
    TestSession_Edit()->settings.lives_extra = 4;
    TestSession_Edit()->lives = 7;
    END_RESULT r;
    M_Snapshot(&r);
    CHECK_EQ_INT(r.score, 0xffffffff);
    CHECK_EQ_INT(r.highest_score, 0x80000000);
    CHECK_EQ_INT(r.random, 1234);
    CHECK_EQ_INT(r.total, 98319);
    CHECK_EQ_INT(r.continues[0], 65535);
    CHECK_EQ_INT(g_Session->score, 0);
    CHECK_EQ_INT(g_Session->highest_score, 0);
    CHECK_EQ_INT(g_Session->continues_total, 0);
    CHECK_EQ_INT(g_Session->continues_per_group[1], 0);
    CHECK_EQ_INT(g_Session->ending, SESSION_END_JIGOKU);
    CHECK_EQ_INT(g_Session->stage_id, 19);
    Ending_Clear();
    CHECK_EQ_INT(g_Session->ending, SESSION_END_NONE);
    CHECK_EQ_INT(g_Session->stage_id, 0);
    CHECK_EQ_INT(g_Session->high_score, 888);
    CHECK_EQ_INT(g_Session->table_high_score, 999);
    CHECK_EQ_INT(g_Session->frame_rand, 999);
    CHECK_EQ_INT(g_Session->exit_rand, 1234);
    CHECK_EQ_INT(g_Session->lives, 7);
}

TEST(results_use_signed_scores_and_all_source_levels)
{
    const int32_t scores[] = {
        -1,      499999,  500000,  999999,  1000000, 1499999,
        1500000, 1999999, 2000000, 2499999, 2500000,
    };
    const int32_t expected[] = { 0, 0, 2, 2, 4, 4, 6, 6, 8, 8, 10 };
    for (int32_t i = 0; i < 11; i++) {
        END_RESULT r = { .total = 12, .rank = 1, .extra_lives = 2 };
        memcpy(&r.score, &scores[i], 4);
        M_CalculateTitle(&r);
        CHECK_EQ_INT(r.skill, expected[i] + 10);
        CHECK_EQ_INT(r.random, 1);
    }
    int32_t levels = 0;
    int32_t groups = 0;
    for (uint8_t rank = 0; rank < 4; rank++) {
        for (uint32_t total = 0; total <= 24; total++) {
            END_RESULT r = {
                .rank = rank,
                .total = total,
                .random = total * 123456789u,
                .extra_lives = 0,
            };
            M_CalculateTitle(&r);
            CHECK(r.level >= 0 && r.level < 6);
            CHECK(r.group >= 0 && r.group < 3);
            levels |= 1 << r.level;
            groups |= 1 << r.group;
        }
    }
    CHECK_EQ_INT(levels, 63);
    CHECK_EQ_INT(groups, 7);
}

TEST(all_four_stories_preserve_source_wait_totals_and_complete)
{
    for (int32_t route = 1; route <= 2; route++) {
        for (int32_t bad = 0; bad < 2; bad++) {
            FIXTURE f;
            M_Setup(&f);
            TestSession_Edit()->ending = (SESSION_END)route;
            TestSession_Edit()->continues_per_group[2] = (uint16_t)bad;
            TestSession_Edit()->continues_total = 100;
            M_Start();
            int32_t duration = 0;
            int32_t stage5_nuls = 0;
            int32_t story_end = 0;
            for (int32_t i = 0; i < f.ending->count; i++) {
                const ENDING_OPERATION *const op = &f.ending->operations[i];
                if (op->kind == END_RESULT_LINES) {
                    story_end = i - 40;
                    break;
                }
                if (op->kind == END_TEXT && op->text[0] == '\0') {
                    stage5_nuls++;
                }
            }
            for (int32_t i = 0; i < story_end; i++) {
                const ENDING_OPERATION *const op = &f.ending->operations[i];
                if (op->kind == END_WAIT) {
                    duration += op->value;
                }
            }
            CHECK_EQ_INT(
                duration,
                route == 1 //
                    ? (bad != 0 ? 3202 : 6174)
                    : (bad != 0 ? 2910 : 5528));
            CHECK_EQ_INT(stage5_nuls, bad != 0 ? 0 : 2);
            CHECK(!M_TickAt(&(INPUT_SAMPLE) {}, false));
            CHECK_EQ_INT(g_Video->pages[0][100 * 640 + 160], 1);
            CHECK_EQ_INT(g_Video->pages[0][0], 0);
            CHECK_EQ_INT(g_Video->drawing_page, 0);
            CHECK_EQ_INT(f.audio[ENDING_AUDIO_IRIS], 1);
            const int32_t next = f.ending->next;
            for (int32_t i = 0; i < 100; i++) {
                CHECK(!M_TickAt(&(INPUT_SAMPLE) {}, false));
            }
            CHECK_EQ_INT(f.ending->next, next);
            bool done = false;
            for (int32_t i = 0; i < 12000 && !done; i++) {
                done = M_TickAt(&(INPUT_SAMPLE) { .ok = true }, true);
            }
            CHECK(done);
            CHECK_EQ_INT(f.audio[ENDING_AUDIO_FADE], 1);
            CHECK_EQ_INT(f.audio[ENDING_AUDIO_STOP], 1);
            CHECK_EQ_INT(f.audio[ENDING_AUDIO_STAGE1], 1);
            CHECK_EQ_INT(g_Video->palette[3].green, 255);
            CHECK_EQ_INT(g_Video->palette[3].red, 119);
            CHECK_EQ_INT(g_Video->palette[7].red, 255);
            CHECK_EQ_INT(g_Video->scroll_top, 0);
            CHECK_EQ_INT(g_Session->score, 0);
            Arena_Free(&f.arena);
        }
    }
}

TEST(entry_wait_resets_at_start_and_retains_elapsed_count)
{
    FIXTURE f;
    M_Setup(&f);
    TestSession_Edit()->ending = SESSION_END_MAKAI;
    M_Start();
    m_VSync.count1 = 300;
    m_VSync.count2 = g_WaitVSync->count2;
    CHECK(!M_TickAt(&(INPUT_SAMPLE) {}, false));
    CHECK_EQ_INT(g_WaitVSync->count1, 0);
    for (int32_t i = 0; i < 5; i++) {
        CHECK(!M_TickAt(&(INPUT_SAMPLE) {}, true));
    }
    CHECK_EQ_INT(g_WaitVSync->count1, 5);
    CHECK(!M_TickAt(&(INPUT_SAMPLE) {}, true));
    CHECK_EQ_INT(g_WaitVSync->count1, 0);
    f.ending->operations[0] =
        (ENDING_OPERATION) { .kind = END_WAIT, .value = 0 };
    f.ending->count = 1;
    f.ending->next = 0;
    f.ending->waiting = false;
    m_VSync.count1 = 999;
    m_VSync.count2 = g_WaitVSync->count2;
    CHECK(M_TickAt(&(INPUT_SAMPLE) {}, false));
    CHECK_EQ_INT(g_WaitVSync->count1, 0);
    Arena_Free(&f.arena);
}

TEST(results_confirmation_is_sensed_inside_its_first_wait)
{
    FIXTURE f;
    M_Setup(&f);
    TestSession_Edit()->ending = SESSION_END_MAKAI;
    M_Start();
    f.ending->operations[0] = (ENDING_OPERATION) { .kind = END_INPUT };
    f.ending->count = 1;
    CHECK(!M_TickAt(&(INPUT_SAMPLE) { .ok = true }, false));
    CHECK_EQ_INT(f.ending->timeout, 1);
    CHECK_EQ_INT(g_WaitVSync->count1, 0);
    CHECK(!M_TickAt(&(INPUT_SAMPLE) { .ok = true }, false));
    CHECK(M_TickAt(&(INPUT_SAMPLE) { .ok = true }, true));
    CHECK_EQ_INT(g_WaitVSync->count1, 1);
    Arena_Free(&f.arena);
}

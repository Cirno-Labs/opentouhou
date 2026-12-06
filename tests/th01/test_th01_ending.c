#include "tests/test.h"
#include "tests/th01/fakes/audio.h"
#include "tests/th01/fakes/fake.h"
#include "tests/th01/fakes/program.h"
#include "tests/th01/fakes/scene.h"
#include "tests/th01/fakes/tick.h"
#include "tests/th01/th01_session.h"
#include "tests/th01/th01_wait.h"
#include "th01/input.h"
#include "th01/scenes/ending.h"
#include "th01/session.h"
#include "th01/wait.h"

#include "core/base/arena.h"

#include <string.h>

typedef struct {
    ARENA arena;
} FIXTURE;

static void M_Setup(FIXTURE *const f)
{
    *f = (FIXTURE) {};
    Fake_Reset();
    fake_Audio = (FAKE_AUDIO) {};
    Wait_BeginApplication();
    Input_Init();
    Arena_Init(&f->arena, "ending", 2 * 1024 * 1024);
    const ALLOCATOR *const a = Arena_Allocator(&f->arena);
    Video_Init(a);
    uint8_t *const pixels = Allocator_Alloc(a, VIDEO_PAGE_SIZE);
    for (int32_t y = 0; y < 400; y++) {
        for (int32_t x = 0; x < 640; x++) {
            pixels[y * 640 + x] = (uint8_t)(1 + x / 320 + (y / 200) * 2);
        }
    }
    fake_Assets.ending = (ENDING_ASSETS) {};
    for (int32_t i = 0; i < ENDING_SHEET_COUNT; i++) {
        fake_Assets.ending.sheets[i].pixels = pixels;
        for (int32_t c = 0; c < 16; c++) {
            fake_Assets.ending.sheets[i].palette[c] =
                (GFX_COLOR) { 255, 170, 85, 255 };
        }
    }
    CHECK(Result_Ignore(g_SceneEnding.init()));
    Session_Init();
    TestSession_Edit()->score = 2345678;
    TestSession_Edit()->highest_score = 3000000;
    TestSession_Edit()->exit_rand = 123;
    TestSession_Edit()->settings.difficulty = 1;
    TestSession_Edit()->settings.lives_extra = 2;
}

// Begins the ending, which runs its first tick with nothing held.
static void M_Begin(void)
{
    static const INPUT_SAMPLE none = {};
    fake_Tick.raw = &none;
    fake_Scene.event = FAKE_SCENE_NO_EVENT;
    CHECK(Result_Ignore(g_SceneEnding.begin(SCENE_GAMEPLAY)));
    CHECK_EQ_INT(fake_Scene.event, FAKE_SCENE_NO_EVENT);
}

// Runs one update with raw held, after a reference VSync when edge is set;
// returns whether the ending asked for the score entry.
static bool M_Update(const INPUT_SAMPLE raw, const bool edge)
{
    if (edge) {
        Wait_VSync();
    }
    fake_Tick.raw = &raw;
    g_SceneEnding.update();
    return fake_Scene.event == SCENE_EVENT_ENTER_SCORE;
}

// Holds ok on every VSync until the ending is done; returns the VSyncs it
// took, or -1 if it never ended.
static int32_t M_RunToEnd(void)
{
    for (int32_t i = 1; i <= 12000; i++) {
        if (M_Update((INPUT_SAMPLE) { .ok = true }, true)) {
            return i;
        }
    }
    return -1;
}

TEST(snapshot_copies_bits_recomputes_total_and_clears_history)
{
    FIXTURE f;
    M_Setup(&f);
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
    M_Begin();
    CHECK_EQ_INT(g_EndResult->score, 0xffffffff);
    CHECK_EQ_INT(g_EndResult->highest_score, 0x80000000);
    CHECK_EQ_INT(g_EndResult->random, 1234);
    CHECK_EQ_INT(g_EndResult->total, 98319);
    CHECK_EQ_INT(g_EndResult->continues[0], 65535);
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
    Arena_Free(&f.arena);
}

TEST(results_use_signed_scores)
{
    const uint32_t scores[] = {
        0xffffffff, 499999,  500000,  999999,  1000000, 1499999,
        1500000,    1999999, 2000000, 2499999, 2500000,
    };
    const int32_t expected[] = { 0, 0, 2, 2, 4, 4, 6, 6, 8, 8, 10 };
    for (int32_t i = 0; i < 11; i++) {
        FIXTURE f;
        M_Setup(&f);
        TestSession_Edit()->ending = SESSION_END_MAKAI;
        TestSession_Edit()->score = scores[i];
        TestSession_Edit()->highest_score = 0;
        TestSession_Edit()->exit_rand = 0;
        TestSession_Edit()->continues_per_group[0] = 12;
        M_Begin();
        CHECK(M_RunToEnd() > 0);
        CHECK_EQ_INT(g_EndResult->skill, expected[i] + 10);
        CHECK_EQ_INT(g_EndResult->random, 1);
        Arena_Free(&f.arena);
    }
}

TEST(all_four_stories_keep_their_length_and_complete)
{
    for (int32_t route = 1; route <= 2; route++) {
        for (int32_t bad = 0; bad < 2; bad++) {
            FIXTURE f;
            M_Setup(&f);
            TestSession_Edit()->ending = (SESSION_END)route;
            TestSession_Edit()->continues_per_group[2] = (uint16_t)bad;
            TestSession_Edit()->continues_total = 100;
            M_Begin();
            CHECK_EQ_INT(g_Video->pages[0][100 * 640 + 160], 1);
            CHECK_EQ_INT(g_Video->pages[0][0], 0);
            CHECK_EQ_INT(g_Video->drawing_page, 0);
            CHECK_EQ_INT(fake_Audio.plays, 1);
            CHECK_EQ_INT(fake_Audio.song, 17);
            // Without VSyncs the story stands still.
            for (int32_t i = 0; i < 100; i++) {
                CHECK(!M_Update((INPUT_SAMPLE) {}, false));
            }
            const int32_t story = route == 1 //
                ? (bad != 0 ? 3202 : 6174)
                : (bad != 0 ? 2910 : 5528);
            // The story's waits, then 934 VSyncs of results.
            CHECK_EQ_INT(M_RunToEnd(), story + 934);
            CHECK_EQ_INT(fake_Audio.fades, 1);
            CHECK_EQ_INT(fake_Audio.stops, 1);
            CHECK_EQ_INT(fake_Audio.plays, 2);
            CHECK_EQ_INT(fake_Audio.song, 1);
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
    Th01Test_SetVSync(300, 400);
    M_Begin();
    CHECK_EQ_INT(g_WaitVSync->count1, 0);
    for (int32_t i = 0; i < 5; i++) {
        CHECK(!M_Update((INPUT_SAMPLE) {}, true));
    }
    CHECK_EQ_INT(g_WaitVSync->count1, 5);
    CHECK(!M_Update((INPUT_SAMPLE) {}, true));
    CHECK_EQ_INT(g_WaitVSync->count1, 0);
    Arena_Free(&f.arena);
}

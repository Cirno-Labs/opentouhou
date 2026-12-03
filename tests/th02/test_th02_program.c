#include "tests/shell_fake.h"
#include "tests/test.h"
#include "tests/th02/fakes/fake.h"
#include "tests/th02/fakes/opening.h"
#include "tests/th02/fakes/saves.h"
#include "tests/th02/fakes/score.h"
#include "tests/th02/fakes/scores.h"
#include "tests/th02/th02_vsync.h"
#include "th02/gameplay.h"
#include "th02/program.h"
#include "th02/screens/game_over.h"
#include "th02/wait.h"

#include "core/base/hook.h"

#include <stdio.h>
#include <string.h>

typedef struct {
    int8_t rank;
    uint8_t stage;
    uint16_t continues_used;
} START;

static void M_Start(void *const arg, void *const data)
{
    const START *const start = arg;
    SESSION *const session = data;
    Fake_Called("on_start");
    session->stage = start->stage;
    session->rank = start->rank;
    session->shot_type = 2;
    session->score = 12345;
    session->continues_used = start->continues_used;
}

static void M_Begin(START *const start)
{
    FakeShell_Reset();
    Fake_Reset();
    memset(&fake_Opening, 0, sizeof(fake_Opening));
    memset(&fake_Scores, 0, sizeof(fake_Scores));
    memset(&fake_Saves, 0, sizeof(fake_Saves));
    Score_Init();
    Hook_Clear();
    CHECK(Result_Ignore(Hook_Subscribe(PROGRAM_EVENT_START, M_Start, start)));
    CHECK(IS_OK(g_GameDesc.init()));
    Fake_Reset();
}

// Runs one tick and returns the names the fakes logged during it, after
// the audio and present calls every tick makes are removed. A test calls
// Fake_Reset before the tick when it also sets return values.
static bool M_Tick(const INPUT_SAMPLE *const input, char trace[256])
{
    const int first = Fake_CallTotal();
    const bool running = g_GameDesc.tick(input);
    trace[0] = 0;
    for (int i = first; Fake_CallAt(i) != nullptr; i++) {
        const char *const name = Fake_CallAt(i);
        if (strncmp(name, "Audio_", 6) == 0 || strncmp(name, "Fonts_", 6) == 0
            || strcmp(name, "Present_Draw") == 0) {
            continue;
        }
        const size_t used = strlen(trace);
        snprintf(trace + used, 256 - used, "%s%s", used != 0 ? " " : "", name);
    }
    return running;
}

static PROGRAM_VIEW M_View(void)
{
    PROGRAM_VIEW view;
    Program_GetView(&view);
    return view;
}

static const char m_StartEnding[] =
    "Opening_Update on_start Saves_GetClears Ending_Begin";

TEST(starting_at_stage_127_enters_the_ending_with_the_hook_values)
{
    START start = { .rank = 1, .stage = 127 };
    M_Begin(&start);
    fake_Opening.events.menu_events.action = MAIN_MENU_START;
    const INPUT_SAMPLE input = {};
    char trace[256];
    CHECK(M_Tick(&input, trace));
    CHECK_EQ_STR(trace, m_StartEnding);
    CHECK(!Program_Failed());
    CHECK_EQ_INT(M_View().scene, PROGRAM_SCENE_ENDING);
    CHECK(M_View().ending_program);
    CHECK_EQ_INT(M_View().stage, 127);
    fake_Opening.events.menu_events.action = MAIN_MENU_NONE;
    CHECK(M_Tick(&input, trace));
    CHECK_EQ_STR(trace, "Ending_Update");
    CHECK_EQ_INT(M_View().scene, PROGRAM_SCENE_ENDING);
    g_GameDesc.shutdown();
}

TEST(ending_completion_enters_registration_and_saves_at_tick_end)
{
    START start = { .rank = 1, .stage = 127, .continues_used = 1 };
    M_Begin(&start);
    fake_Opening.events.menu_events.action = MAIN_MENU_START;
    const INPUT_SAMPLE input = { .date = 20261231 };
    char trace[256];
    CHECK(M_Tick(&input, trace));
    CHECK_EQ_STR(trace, m_StartEnding);
    fake_Opening.events.menu_events.action = MAIN_MENU_NONE;
    Fake_Reset();
    Fake_Return(Ending_Update, 1);
    fake_Scores.entry_events.result = SCORES_ENTRY_FRAME;
    CHECK(M_Tick(&input, trace));
    CHECK_EQ_STR(trace, "Ending_Update Scores_BeginEntry Scores_UpdateEntry");
    CHECK_EQ_INT(M_View().scene, PROGRAM_SCENE_ENDING_REGISTRATION);
    CHECK(M_View().ending_program);
    Fake_Reset();
    CHECK(M_Tick(&input, trace));
    CHECK_EQ_STR(trace, "Scores_UpdateEntry");
    CHECK_EQ_INT(M_View().scene, PROGRAM_SCENE_ENDING_REGISTRATION);
    fake_Scores.entry_events =
        (SCORES_ENTRY_EVENTS) { SCORES_ENTRY_COMPLETE, true };
    CHECK(M_Tick(&input, trace));
    CHECK_EQ_STR(
        trace,
        "Scores_UpdateEntry Opening_BeginProgram Opening_Update "
        "Saves_SaveScores");
    CHECK_EQ_INT(M_View().scene, PROGRAM_SCENE_OPENING);
    CHECK(!M_View().ending_program);
    CHECK(!Program_Failed());
    g_GameDesc.shutdown();
}

TEST(save_and_audio_failures_stop_future_ticks)
{
    for (unsigned audio = 0; audio < 2; audio++) {
        START start = { .rank = 1, .stage = 127 };
        M_Begin(&start);
        fake_Opening.events.menu_events.action = MAIN_MENU_START;
        const INPUT_SAMPLE input = {};
        char trace[256];
        CHECK(M_Tick(&input, trace));
        fake_Opening.events.menu_events.action = MAIN_MENU_NONE;
        Fake_Reset();
        Fake_Return(Ending_Update, 1);
        fake_Scores.entry_events =
            (SCORES_ENTRY_EVENTS) { SCORES_ENTRY_COMPLETE, true };
        Fake_Return(Saves_SaveScores, audio == 0);
        Fake_Return(Audio_Failed, audio != 0);
        CHECK(!M_Tick(&input, trace));
        CHECK(Program_Failed());
        CHECK_EQ_STR(
            trace,
            audio == 0 ? "Ending_Update Scores_BeginEntry Scores_UpdateEntry "
                         "Opening_BeginProgram Opening_Update Saves_SaveScores"
                       : "");
        CHECK(!M_Tick(&input, trace));
        CHECK_EQ_STR(trace, "");
        g_GameDesc.shutdown();
        CHECK(Program_Failed());
    }
}

TEST(quitting_and_unavailable_scenes_stop_the_program)
{
    for (unsigned quit = 0; quit < 2; quit++) {
        START start = { .rank = 1, .stage = 127 };
        M_Begin(&start);
        fake_Opening.events.menu_events.quit = quit != 0;
        fake_Opening.events.menu_events.action =
            quit != 0 ? MAIN_MENU_NONE : MAIN_MENU_SCORES;
        const INPUT_SAMPLE input = {};
        char trace[256];
        CHECK(!M_Tick(&input, trace));
        CHECK_EQ_STR(trace, "Opening_Update");
        CHECK_EQ_INT(Program_Failed(), quit == 0);
        g_GameDesc.shutdown();
    }
}

TEST(game_over_registers_then_resumes_or_leaves_for_the_opening)
{
    for (unsigned resume = 0; resume < 2; resume++) {
        START start = { .rank = 1, .stage = 2 };
        M_Begin(&start);
        fake_Opening.events.menu_events.action = MAIN_MENU_START;
        const INPUT_SAMPLE input = {};
        char trace[256];
        CHECK(M_Tick(&input, trace));
        CHECK_EQ_STR(
            trace,
            "Opening_Update on_start Sprites_BuildBombTail Gameplay_Begin "
            "Gameplay_BeginStage");
        CHECK_EQ_INT(M_View().scene, PROGRAM_SCENE_GAMEPLAY);
        CHECK_EQ_INT(M_View().stage, 2);
        fake_Opening.events.menu_events.action = MAIN_MENU_NONE;
        Fake_Reset();
        Fake_Return(Gameplay_Update, GAMEPLAY_GAME_OVER);
        CHECK(M_Tick(&input, trace));
        CHECK_EQ_STR(
            trace, "Gameplay_Update Scores_GetMainScore GameOver_Begin");
        CHECK_EQ_INT(M_View().scene, PROGRAM_SCENE_GAME_OVER);
        Fake_Reset();
        Fake_Return(GameOver_Update, GAME_OVER_NAME);
        fake_Scores.entry_events.result = SCORES_ENTRY_FRAME;
        CHECK(M_Tick(&input, trace));
        CHECK_EQ_STR(
            trace, "GameOver_Update Scores_BeginEntry Scores_UpdateEntry");
        CHECK_EQ_INT(M_View().scene, PROGRAM_SCENE_REGISTRATION);
        CHECK(!M_View().ending_program);
        Fake_Reset();
        fake_Scores.entry_events.result = SCORES_ENTRY_COMPLETE;
        Fake_Return(
            GameOver_Update, resume != 0 ? GAME_OVER_RESUME : GAME_OVER_EXIT);
        CHECK(M_Tick(&input, trace));
        CHECK_EQ_STR(
            trace,
            resume != 0 ? "Scores_UpdateEntry GameOver_Resume GameOver_Update "
                          "Gameplay_EndCredit"
                        : "Scores_UpdateEntry GameOver_Resume GameOver_Update "
                          "Gameplay_EndCredit Opening_BeginProgram "
                          "Opening_Update");
        CHECK_EQ_INT(
            M_View().scene,
            resume != 0 ? PROGRAM_SCENE_GAMEPLAY : PROGRAM_SCENE_OPENING);
        CHECK(!Program_Failed());
        g_GameDesc.shutdown();
    }
}

TEST(pause_entry_reads_input_before_its_first_frame_delay)
{
    START start = { .rank = 1, .stage = 2 };
    M_Begin(&start);
    fake_Opening.events.menu_events.action = MAIN_MENU_START;
    INPUT_SAMPLE input = {};
    char trace[256];
    CHECK(M_Tick(&input, trace));
    fake_Opening.events.menu_events.action = MAIN_MENU_NONE;
    Fake_Reset();
    Fake_SetReturn("Gameplay_Update.paused", 1);
    Fake_SetReturn("Gameplay_Update.keys", GAME_KEY_CANCEL);
    TestVSync_SetFrame(100);
    input.cancel = true;
    CHECK(M_Tick(&input, trace));
    CHECK_EQ_STR(trace, "Gameplay_Update");
    CHECK_EQ_INT(g_WaitVSync->count1, 0);
    input.cancel = false;
    CHECK(M_Tick(&input, trace));
    CHECK_EQ_STR(trace, "");
    for (unsigned i = 0; i < 3; i++) {
        input.cancel = i == 1;
        Wait_VSync();
        CHECK(M_Tick(&input, trace));
        CHECK_EQ_STR(trace, i < 2 ? "" : "Gameplay_Resume Gameplay_Update");
    }
    g_GameDesc.shutdown();
}

TEST(stage_clears_pass_the_bonus_then_the_next_stage_or_the_ending)
{
    for (unsigned extra = 0; extra < 2; extra++) {
        START start = { .rank = extra != 0 ? SESSION_EXTRA_RANK : 1,
                        .stage = extra != 0 ? 5 : 0 };
        M_Begin(&start);
        fake_Opening.events.menu_events.action = MAIN_MENU_START;
        const INPUT_SAMPLE input = {};
        char trace[256];
        CHECK(M_Tick(&input, trace));
        fake_Opening.events.menu_events.action = MAIN_MENU_NONE;
        Fake_Reset();
        Fake_Return(Gameplay_Update, GAMEPLAY_CLEAR);
        CHECK(M_Tick(&input, trace));
        CHECK_EQ_STR(trace, "Gameplay_Update Bonus_Begin");
        CHECK_EQ_INT(M_View().scene, PROGRAM_SCENE_BONUS);
        Fake_Reset();
        CHECK(M_Tick(&input, trace));
        CHECK_EQ_STR(trace, "Bonus_Update");
        Fake_Reset();
        Fake_Return(Bonus_Update, 1);
        CHECK(M_Tick(&input, trace));
        if (extra != 0) {
            CHECK_EQ_STR(
                trace,
                "Bonus_Update Saves_RecordClear Scores_GetMainScore "
                "Saves_GetClears Ending_Begin Saves_SaveScores");
            CHECK_EQ_INT(M_View().scene, PROGRAM_SCENE_ENDING);
            CHECK_EQ_INT(M_View().stage, 127);
        } else {
            CHECK_EQ_STR(trace, "Bonus_Update");
            CHECK_EQ_INT(M_View().scene, PROGRAM_SCENE_STAGE_LEAVE);
            size_t ticks = 0;
            while (M_View().scene == PROGRAM_SCENE_STAGE_LEAVE && ticks < 100) {
                Fake_Reset();
                CHECK(M_Tick(&input, trace));
                ticks++;
            }
            CHECK_EQ_STR(trace, "Gameplay_BeginStage");
            CHECK_EQ_INT(M_View().scene, PROGRAM_SCENE_GAMEPLAY);
            CHECK_EQ_INT(M_View().stage, 1);
            CHECK(ticks > 1);
        }
        CHECK(!Program_Failed());
        g_GameDesc.shutdown();
    }
}

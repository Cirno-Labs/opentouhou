#include "tests/host_fake.h"
#include "tests/scene_test.h"
#include "tests/test.h"
#include "tests/th02/fakes/fake.h"
#include "tests/th02/fakes/game_over.h"
#include "tests/th02/fakes/saves.h"
#include "tests/th02/fakes/scenes/name_entry.h"
#include "tests/th02/fakes/score.h"
#include "tests/th02/fakes/title.h"
#include "tests/th02/th02_vsync.h"
#include "th02/gameplay.h"
#include "th02/program.h"
#include "th02/session.h"
#include "th02/wait.h"

#include "core/base/hook.h"
#include "core/base/log.h"

#include <stdio.h>
#include <string.h>

typedef struct {
    int8_t difficulty;
    uint8_t stage;
    uint16_t continues_used;
} START;

static void M_Start(void *const arg, void *const data)
{
    const START *const start = arg;
    SESSION *const session = data;
    Fake_Called("on_start");
    session->stage = start->stage;
    session->difficulty = start->difficulty;
    session->shot_type = 2;
    session->score = 12345;
    session->continues_used = start->continues_used;
}

static void M_Begin(START *const start)
{
    FakeHost_Reset();
    Fake_Reset();
    memset(&fake_Title, 0, sizeof(fake_Title));
    memset(&fake_NameEntry, 0, sizeof(fake_NameEntry));
    memset(&fake_Saves, 0, sizeof(fake_Saves));
    Score_Init();
    Hook_Clear();
    CHECK(Result_Ignore(Hook_Subscribe(PROGRAM_EVENT_START, M_Start, start)));
    CHECK(IS_OK(g_GameDesc.init()));
    // The fake logo switches to the title on the first tick.
    CHECK(g_GameDesc.tick(&(INPUT_SAMPLE) {}));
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

// Returns whether gameplay runs a stage, its bonus or its leave wipe.
static bool M_Playing(void)
{
    return Scene_IsOpen(SCENE_GAMEPLAY) && !Scene_IsOpen(SCENE_GAME_OVER);
}

static const char m_StartEnding[] = "Title_Update on_start Ending_Begin";

TEST(starting_at_stage_127_enters_the_ending_with_the_hook_values)
{
    START start = { .difficulty = 1, .stage = 127 };
    M_Begin(&start);
    fake_Title.action = TITLE_MENU_START;
    const INPUT_SAMPLE input = {};
    char trace[256];
    CHECK(M_Tick(&input, trace));
    CHECK_EQ_STR(trace, m_StartEnding);
    CHECK(!Program_Failed());
    CHECK_EQ_INT(SceneTest_Bottom(), SCENE_ENDING);
    CHECK_EQ_INT(*g_ProgramKind, PROGRAM_ENDING);
    CHECK_EQ_INT(g_Session->stage, 127);
    fake_Title.action = TITLE_MENU_NONE;
    CHECK(M_Tick(&input, trace));
    CHECK_EQ_STR(trace, "Ending_Update");
    CHECK_EQ_INT(SceneTest_Bottom(), SCENE_ENDING);
    g_GameDesc.shutdown();
}

TEST(ending_completion_enters_name_entry_and_saves_at_tick_end)
{
    START start = { .difficulty = 1, .stage = 127, .continues_used = 1 };
    M_Begin(&start);
    fake_Title.action = TITLE_MENU_START;
    const INPUT_SAMPLE input = { .date = 20261231 };
    char trace[256];
    CHECK(M_Tick(&input, trace));
    CHECK_EQ_STR(trace, m_StartEnding);
    fake_Title.action = TITLE_MENU_NONE;
    Fake_Reset();
    Fake_Return(Ending_Update, 1);
    fake_NameEntry.complete = false;
    CHECK(M_Tick(&input, trace));
    CHECK_EQ_STR(
        trace, "Ending_Update HighScores_BeginEntry HighScores_UpdateEntry");
    CHECK_EQ_INT(SceneTest_Bottom(), SCENE_NAME_ENTRY);
    CHECK_EQ_INT(*g_ProgramKind, PROGRAM_ENDING);
    Fake_Reset();
    CHECK(M_Tick(&input, trace));
    CHECK_EQ_STR(trace, "HighScores_UpdateEntry");
    CHECK_EQ_INT(SceneTest_Bottom(), SCENE_NAME_ENTRY);
    fake_NameEntry =
        (FAKE_NAME_ENTRY) { .complete = true, .save_section = true };
    CHECK(M_Tick(&input, trace));
    CHECK_EQ_STR(
        trace, "HighScores_UpdateEntry Title_Begin Saves_SaveHighScores");
    CHECK_EQ_INT(SceneTest_Bottom(), SCENE_TITLE);
    CHECK(*g_ProgramKind != PROGRAM_ENDING);
    CHECK(!Program_Failed());
    g_GameDesc.shutdown();
}

TEST(save_and_audio_failures_stop_future_ticks)
{
    for (unsigned audio = 0; audio < 2; audio++) {
        START start = { .difficulty = 1, .stage = 127 };
        M_Begin(&start);
        fake_Title.action = TITLE_MENU_START;
        const INPUT_SAMPLE input = {};
        char trace[256];
        CHECK(M_Tick(&input, trace));
        fake_Title.action = TITLE_MENU_NONE;
        Fake_Reset();
        Fake_Return(Ending_Update, 1);
        fake_NameEntry =
            (FAKE_NAME_ENTRY) { .complete = true, .save_section = true };
        Fake_Return(Saves_SaveHighScores, audio == 0);
        Fake_Return(Audio_Begin, audio != 0);
        CHECK(!M_Tick(&input, trace));
        CHECK(Program_Failed());
        const char *const expected = audio == 0
            ? "Ending_Update HighScores_BeginEntry HighScores_UpdateEntry "
              "Title_Begin Saves_SaveHighScores"
            : "";
        CHECK_EQ_STR(trace, expected);
        CHECK(!M_Tick(&input, trace));
        CHECK_EQ_STR(trace, "");
        g_GameDesc.shutdown();
        CHECK(Program_Failed());
    }
}

TEST(quitting_stops_the_program)
{
    START start = { .difficulty = 1, .stage = 127 };
    M_Begin(&start);
    fake_Title.quit = true;
    fake_Title.action = TITLE_MENU_NONE;
    const INPUT_SAMPLE input = {};
    char trace[256];
    CHECK(!M_Tick(&input, trace));
    CHECK_EQ_STR(trace, "Title_Update");
    CHECK(!Program_Failed());
    g_GameDesc.shutdown();
}

TEST(an_audio_failure_in_a_quitting_tick_fails_the_program)
{
    START start = { .difficulty = 1, .stage = 127 };
    M_Begin(&start);
    fake_Title.quit = true;
    fake_Title.action = TITLE_MENU_NONE;
    Fake_Return(Audio_End, 1);
    FILE *const log = tmpfile();
    CHECK(log != nullptr);
    Log_SetFile(log);
    const INPUT_SAMPLE input = {};
    char trace[256];
    CHECK(!M_Tick(&input, trace));
    Log_SetFile(nullptr);
    CHECK(Program_Failed());
    char text[256];
    rewind(log);
    const size_t size = fread(text, 1, sizeof(text) - 1, log);
    text[size] = '\0';
    fclose(log);
    CHECK(strstr(text, "Audio_End fake failure") != nullptr);
    g_GameDesc.shutdown();
}

TEST(game_over_registers_then_resumes_or_leaves_for_the_title)
{
    for (unsigned resume = 0; resume < 2; resume++) {
        START start = { .difficulty = 1, .stage = 2 };
        M_Begin(&start);
        fake_Title.action = TITLE_MENU_START;
        const INPUT_SAMPLE input = {};
        char trace[256];
        CHECK(M_Tick(&input, trace));
        CHECK_EQ_STR(
            trace,
            "Title_Update on_start Gameplay_Begin "
            "Gameplay_BeginStage");
        CHECK(M_Playing());
        CHECK_EQ_INT(g_Session->stage, 2);
        fake_Title.action = TITLE_MENU_NONE;
        Fake_Reset();
        Fake_Return(Gameplay_Update, GAMEPLAY_GAME_OVER);
        CHECK(M_Tick(&input, trace));
        CHECK_EQ_STR(trace, "Gameplay_Update GameOver_Begin");
        CHECK_EQ_INT(SceneTest_Bottom(), SCENE_GAMEPLAY);
        CHECK(!M_Playing());
        Fake_Reset();
        Fake_Return(GameOver_Update, FAKE_GAME_OVER_NAME);
        fake_NameEntry.complete = false;
        CHECK(M_Tick(&input, trace));
        CHECK_EQ_STR(
            trace,
            "GameOver_Update HighScores_BeginEntry HighScores_UpdateEntry");
        CHECK_EQ_INT(SceneTest_Bottom(), SCENE_NAME_ENTRY);
        CHECK(*g_ProgramKind != PROGRAM_ENDING);
        Fake_Reset();
        fake_NameEntry.complete = true;
        Fake_Return(
            GameOver_Update,
            resume != 0 ? FAKE_GAME_OVER_RESUME : FAKE_GAME_OVER_EXIT);
        CHECK(M_Tick(&input, trace));
        static const char *const traces[] = {
            "HighScores_UpdateEntry GameOver_Begin GameOver_Update "
            "Gameplay_EndCredit Title_Begin",
            "HighScores_UpdateEntry GameOver_Begin GameOver_Update "
            "Gameplay_EndCredit",
        };
        CHECK_EQ_STR(trace, traces[resume != 0]);
        CHECK_EQ_INT(
            SceneTest_Bottom(), resume != 0 ? SCENE_GAMEPLAY : SCENE_TITLE);
        CHECK(!Program_Failed());
        g_GameDesc.shutdown();
    }
}

TEST(pause_entry_reads_input_before_its_first_frame_delay)
{
    START start = { .difficulty = 1, .stage = 2 };
    M_Begin(&start);
    fake_Title.action = TITLE_MENU_START;
    INPUT_SAMPLE input = {};
    char trace[256];
    CHECK(M_Tick(&input, trace));
    fake_Title.action = TITLE_MENU_NONE;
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
        START start = {
            .difficulty = extra != 0 ? SESSION_EXTRA_DIFFICULTY : 1,
            .stage = extra != 0 ? 5 : 0,
        };
        M_Begin(&start);
        fake_Title.action = TITLE_MENU_START;
        const INPUT_SAMPLE input = {};
        char trace[256];
        CHECK(M_Tick(&input, trace));
        fake_Title.action = TITLE_MENU_NONE;
        Fake_Reset();
        Fake_Return(Gameplay_Update, GAMEPLAY_CLEAR);
        CHECK(M_Tick(&input, trace));
        CHECK_EQ_STR(trace, "Gameplay_Update Bonus_Begin");
        CHECK(M_Playing());
        Fake_Reset();
        CHECK(M_Tick(&input, trace));
        CHECK_EQ_STR(trace, "Bonus_Update");
        Fake_Reset();
        Fake_Return(Bonus_Update, 1);
        if (extra != 0) {
            Fake_Return(Gameplay_GetResult, GAMEPLAY_ENDING);
        }
        CHECK(M_Tick(&input, trace));
        if (extra != 0) {
            CHECK_EQ_STR(
                trace,
                "Bonus_Update HighScores_GetMainScore Ending_Begin "
                "Saves_SaveHighScores");
            CHECK_EQ_INT(SceneTest_Bottom(), SCENE_ENDING);
            CHECK_EQ_INT(g_Session->stage, 127);
        } else {
            CHECK_EQ_STR(trace, "Bonus_Update Gameplay_BeginStage");
            CHECK(M_Playing());
            CHECK_EQ_INT(g_Session->stage, 1);
            Fake_Reset();
            CHECK(M_Tick(&input, trace));
            CHECK_EQ_STR(trace, "Gameplay_Update");
        }
        CHECK(!Program_Failed());
        g_GameDesc.shutdown();
    }
}

// TOUHOU.DAT is on th01's and th03's disks too, so the archive comes first:
// the first data file marks the game's folder inside an .hdi.
TEST(the_archive_marks_the_folder_of_the_data)
{
    CHECK_EQ_INT(g_GameDesc.data_file_count, 2);
    CHECK_EQ_STR(g_GameDesc.data_files[0], "東方封魔.録");
    CHECK_EQ_STR(g_GameDesc.data_files[1], "TOUHOU.DAT");
}

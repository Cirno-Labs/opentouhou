#include "tests/shell_fake.h"
#include "tests/test.h"
#include "tests/th03/fakes/fake.h"
#include "tests/th03/fakes/saves.h"
#include "th03/program.h"

#include "core/base/hook.h"
#include "shell/null.h"

static SESSION *m_Session;

static void M_Start(void *const context, void *const data)
{
    SESSION *const session = data;
    m_Session = session;
}

static void M_Tick(void)
{
    INPUT_SAMPLE input[2] = {};
    CHECK(g_GameDesc.tick(input));
}

static void M_Clear(const uint8_t character, const uint8_t credits)
{
    FakeShell_Reset();
    Fake_Reset();
    fake_ScoresSaved = 0;
    Hook_Clear();
    CHECK(Result_Ignore(Hook_Subscribe(PROGRAM_EVENT_START, M_Start, nullptr)));
    CHECK(Result_Ignore(g_GameDesc.init()));
    M_Tick();
    fake_Screens.opening.action = OPENING_STORY;
    M_Tick();
    fake_Screens.opening.action = OPENING_NONE;
    m_Session->paletted[0] = character * 2 + 1;
    fake_Screens.selection.complete = true;
    M_Tick();
    fake_Screens.selection.complete = false;
    fake_Screens.stage_intro.complete = true;
    M_Tick();
    fake_Screens.stage_intro.complete = false;
    m_Session->stage = 8;
    m_Session->credits = credits;
    m_Session->winner = 0;
    fake_Screens.gameplay.result = GAMEPLAY_COMPLETE;
    M_Tick();
    fake_Screens.gameplay.result = GAMEPLAY_RUNNING;
    CHECK_EQ_INT(m_Session->stage, 9);
    CHECK_EQ_INT(Fake_CallCount("Winner_Begin"), 0);
    CHECK_EQ_INT(Fake_CallCount("Ending_Begin"), 1);
    CHECK_EQ_INT(fake_Screens.script, 30 + character);
    fake_Screens.ending.complete = true;
    M_Tick();
    fake_Screens.ending.complete = false;
    CHECK_EQ_INT(m_Session->stage, 99);
    CHECK_EQ_INT(Fake_CallCount("Scores_Begin"), 1);
    CHECK_EQ_INT(fake_ScoresSaved, 0);
    fake_Screens.scores = (SCORES_EVENTS) {
        .save_scores = true,
        .complete = true,
    };
    M_Tick();
    fake_Screens.scores = (SCORES_EVENTS) {};
    CHECK_EQ_INT(fake_ScoresSaved, 1);
    const bool bonus = credits == 3 && character < 7;
    CHECK_EQ_INT(Fake_CallCount("Cutscene_Begin"), bonus ? 1 : 0);
    if (bonus) {
        CHECK_EQ_INT(fake_Screens.script, 40);
        fake_Screens.cutscene.complete = true;
        M_Tick();
    }
    PROGRAM_VIEW view;
    Program_GetView(&view);
    CHECK_EQ_INT(view.program, PROGRAM_OPENING);
    CHECK_EQ_INT(Fake_CallCount("Opening_Begin"), 2);
    CHECK_EQ_INT(m_Session->stage, 99);
    CHECK_EQ_INT(m_Session->credits, credits);
    g_GameDesc.shutdown();
    Hook_Clear();
    NullShell_CloseFiles();
}

TEST(clears_cover_all_characters_registration_and_bonus_branches)
{
    const SETTINGS saved = g_Settings;
    g_Settings.music = 0;
    g_Settings.fix_debouncing = false;
    for (uint8_t character = 0; character < 9; character++) {
        M_Clear(character, 3);
    }
    for (uint8_t credits = 0; credits < 3; credits++) {
        M_Clear(credits, credits);
    }
    g_Settings = saved;
}

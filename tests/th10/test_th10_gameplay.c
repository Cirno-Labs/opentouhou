#include "tests/test.h"
#include "tests/th10/th10_menu_setup.h"
#include "th10/menu.h"
#include "th10/progress.h"
#include "th10/scene.h"
#include "th10/scenes/gameplay.h"
#include "th10/session.h"

#define M_ENTRY_START 0
// The calcs that the select takes from the last press to the stage.
#define M_LAUNCH_TICKS 120

static const BUTTONS_SAMPLE m_Shoot = { .shoot = true };
static const BUTTONS_SAMPLE m_Up = { .up = true };

// Starts Reimu A on Easy from the title and runs until the stage opens.
static void M_StartEasy(const char *const case_name)
{
    MenuSetup_Start(case_name);
    MenuSetup_OpenMenu();
    MenuSetup_Choose(M_ENTRY_START);
    MenuSetup_Press(m_Up);
    MenuSetup_PressTo(m_Shoot, MENU_SCREEN_CHARACTER);
    MenuSetup_PressTo(m_Shoot, MENU_SCREEN_SHOT_TYPE);
    MenuSetup_Press(m_Shoot);
    for (int32_t i = 0; i < M_LAUNCH_TICKS && !Scene_IsOpen(SCENE_GAMEPLAY);
         i++) {
        MenuSetup_Run(1);
    }
    CHECK(Scene_IsOpen(SCENE_GAMEPLAY));
}

TEST(start_on_easy_opens_stage_1_with_a_new_game)
{
    M_StartEasy("new_game");
    CHECK_EQ_INT(g_Session->run.stage, STAGE_1);
    CHECK_EQ_INT(g_Session->run.difficulty, DIFFICULTY_EASY);
    CHECK_EQ_INT(g_Session->player.lives, 2);
    CHECK_EQ_INT(g_Session->player.power, 0);
    CHECK_EQ_INT(g_Session->faith.value, SESSION_FAITH_MIN);
    CHECK_EQ_INT(g_Session->faith.decay, 9);
    CHECK_EQ_INT(Progress_GetRecord(CHARACTER_REIMU, 0)->play_count, 1);
    MenuSetup_Stop();
}

TEST(the_stage_counts_its_calcs_and_the_shot_records_them)
{
    M_StartEasy("calcs");
    const int32_t frame = g_Gameplay->timer.current;
    const int32_t played = Progress_GetRecord(CHARACTER_REIMU, 0)->play_frames;
    MenuSetup_Run(10);
    CHECK_EQ_INT(g_Gameplay->timer.current, frame + 10);
    CHECK_EQ_INT(
        Progress_GetRecord(CHARACTER_REIMU, 0)->play_frames, played + 10);
    MenuSetup_Stop();
}

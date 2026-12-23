#include "tests/test.h"
#include "tests/th10/th10_menu_setup.h"
#include "th10/game_time.h"
#include "th10/menu.h"
#include "th10/scene.h"
#include "th10/scenes/gameplay.h"

#define M_ENTRY_START 0
// The calcs that the select takes from the last press to the stage.
#define M_LAUNCH_TICKS 120
// The calcs that the pause takes to open its menu, and to close.
#define M_OPEN_TICKS 11
#define M_CLOSE_TICKS 13
// The calcs from yes or no to the menu or the closing, and from the
// choice to the answers.
#define M_ANSWER_TICKS 21
#define M_QUESTION_TICKS 31

static const BUTTONS_SAMPLE m_Shoot = { .shoot = true };
static const BUTTONS_SAMPLE m_Up = { .up = true };
static const BUTTONS_SAMPLE m_Down = { .down = true };
static const BUTTONS_SAMPLE m_Menu = { .menu = true };

// Starts Reimu A on Easy from the title, runs the stage for 40 calcs and
// opens the pause menu with the game at speed.
static void M_StartPausedAt(const char *const case_name, const float speed)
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
    MenuSetup_Run(40);
    GameTime_SlowDown(speed);
    MenuSetup_Press(m_Menu);
    CHECK(Scene_IsOpen(SCENE_PAUSE));
    MenuSetup_Run(M_OPEN_TICKS);
}

static void M_StartPaused(const char *const case_name)
{
    M_StartPausedAt(case_name, 1.0f);
}

TEST(the_pause_freezes_the_stage_until_the_menu_button)
{
    M_StartPaused("pause_resume");
    const int32_t calcs = g_Gameplay->timer.current;
    MenuSetup_Run(30);
    CHECK_EQ_INT(g_Gameplay->timer.current, calcs);
    MenuSetup_Press(m_Menu);
    MenuSetup_Run(M_CLOSE_TICKS);
    CHECK(!Scene_IsOpen(SCENE_PAUSE));
    MenuSetup_Run(1);
    CHECK(g_Gameplay->timer.current > calcs);
    MenuSetup_Stop();
}

TEST(the_pause_runs_at_full_speed_and_resumes_at_the_game_speed)
{
    M_StartPausedAt("pause_speed", 0.5f);
    CHECK(GameTime_GetSpeed() == 1.0f);
    MenuSetup_Press(m_Menu);
    MenuSetup_Run(M_CLOSE_TICKS);
    CHECK(!Scene_IsOpen(SCENE_PAUSE));
    CHECK(GameTime_GetSpeed() == 0.5f);
    MenuSetup_Stop();
}

TEST(no_to_return_to_title_goes_back_to_the_menu)
{
    M_StartPaused("pause_no");
    MenuSetup_Press(m_Down);
    MenuSetup_Press(m_Shoot);
    MenuSetup_Run(M_QUESTION_TICKS);
    MenuSetup_Press(m_Shoot);
    MenuSetup_Run(M_ANSWER_TICKS + M_CLOSE_TICKS);
    CHECK(Scene_IsOpen(SCENE_PAUSE));
    CHECK(Scene_IsOpen(SCENE_GAMEPLAY));
    MenuSetup_Stop();
}

TEST(yes_to_return_to_title_leaves_the_stage)
{
    M_StartPaused("pause_quit");
    MenuSetup_Press(m_Down);
    MenuSetup_Press(m_Shoot);
    MenuSetup_Run(M_QUESTION_TICKS);
    MenuSetup_Press(m_Up);
    MenuSetup_Press(m_Shoot);
    MenuSetup_Run(M_ANSWER_TICKS + M_CLOSE_TICKS + 2);
    CHECK(!Scene_IsOpen(SCENE_GAMEPLAY));
    CHECK(Scene_IsOpen(SCENE_TITLE));
    MenuSetup_Stop();
}

TEST(the_retry_button_starts_the_stage_again)
{
    M_StartPaused("pause_retry");
    MenuSetup_Press((BUTTONS_SAMPLE) { .retry = true });
    MenuSetup_Run(M_CLOSE_TICKS + 2);
    CHECK(!Scene_IsOpen(SCENE_PAUSE));
    CHECK(Scene_IsOpen(SCENE_GAMEPLAY));
    CHECK(g_Gameplay->timer.current < 10);
    MenuSetup_Stop();
}

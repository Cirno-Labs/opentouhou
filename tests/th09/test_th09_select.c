#include "tests/test.h"
#include "tests/th09/th09_menu_setup.h"
#include "th09/menu.h"
#include "th09/network.h"
#include "th09/progress.h"
#include "th09/scene.h"
#include "th09/scenes/title.h"
#include "th09/session.h"
#include "th09/settings.h"

// Brings the title from its first calc to its menu.
#define M_OPEN_FRAMES 18
// Counts the calcs before a select takes input: after the calc that pushed
// it, and after a choice that opened the next one in the same calc.
#define M_PUSH_FRAMES 8
#define M_NEXT_FRAMES 7

static const BUTTONS_SAMPLE m_Shoot = { .shoot = true };
static const BUTTONS_SAMPLE m_Bomb = { .bomb = true };
static const BUTTONS_SAMPLE m_Down = { .down = true };
static const BUTTONS_SAMPLE m_Left = { .left = true };
static const BUTTONS_SAMPLE m_Right = { .right = true };

// Opens the select of the title entry that downs presses of down reach,
// which skip the locked Extra entry, at its first input.
static void M_OpenSelect(const int32_t downs)
{
    MenuSetup_Run(M_OPEN_FRAMES);
    CHECK(Title_IsIdle());
    for (int32_t i = 0; i < downs; i++) {
        MenuSetup_Press(m_Down);
    }
    MenuSetup_Press(m_Shoot);
    CHECK(Scene_IsOpen(SCENE_SELECT));
    MenuSetup_Run(M_PUSH_FRAMES);
}

// Chooses the entry at the cursor, which opens the next select.
static void M_Next(const BUTTONS_SAMPLE input)
{
    MenuSetup_Press(input);
    MenuSetup_Run(M_NEXT_FRAMES);
}

TEST(a_returned_match_can_change_difficulty_before_choosing_again)
{
    MenuSetup_Start("returned_match");
    Session_SetMode(SESSION_MODE_MATCH);
    Session_SetMatch(SESSION_MATCH_HUMAN_VS_COM);
    Settings_SetDifficulty(DIFFICULTY_NORMAL);
    MenuSetup_Run(10);
    CHECK(Scene_IsOpen(SCENE_SELECT));
    MenuSetup_Press(m_Bomb);
    MenuSetup_Run(M_PUSH_FRAMES);
    MenuSetup_Press(m_Down);
    MenuSetup_Press(m_Shoot);
    CHECK_EQ_INT(g_Settings->difficulty, DIFFICULTY_HARD);
    CHECK(Scene_IsOpen(SCENE_SELECT));
    MenuSetup_Stop();
}

TEST(the_story_starts_with_the_difficulty_and_character_chosen)
{
    MenuSetup_Start("story");
    M_OpenSelect(0);
    CHECK_EQ_INT(g_Session->run.lives[SIDE_P1], 10);
    MenuSetup_Press(m_Down);
    M_Next(m_Shoot);
    CHECK_EQ_INT(g_Settings->difficulty, 2);
    MenuSetup_Press(m_Right);
    MenuSetup_Press(m_Shoot);
    CHECK(!Scene_IsOpen(SCENE_SELECT));
    CHECK(Scene_IsOpen(SCENE_GAMEPLAY));
    CHECK(g_Session->run.playing);
    CHECK_EQ_INT(g_Session->run.mode, SESSION_MODE_STORY);
    CHECK_EQ_INT(g_Session->run.difficulty, 2);
    CHECK_EQ_INT(g_Session->run.characters[SIDE_P1], 1);
    // The gameplay scene draws P2 among the first round's opponents.
    CHECK_EQ_INT(g_Session->story.round, 0);
    CHECK_EQ_INT(g_Session->story.opponent->round, 0);
    CHECK_EQ_INT(
        g_Session->run.characters[SIDE_P2],
        g_Session->story.opponent->character);
    CHECK(g_Session->story.met[g_Session->run.characters[SIDE_P2]]);
    CHECK(!g_Session->run.cpu[SIDE_P1]);
    CHECK(g_Session->run.cpu[SIDE_P2]);
    MenuSetup_Stop();
}

TEST(the_story_select_skips_the_characters_not_open)
{
    MenuSetup_Start("story_locked");
    M_OpenSelect(0);
    M_Next(m_Shoot);
    MenuSetup_Press(m_Left);
    MenuSetup_Press(m_Shoot);
    CHECK_EQ_INT(g_Session->run.characters[SIDE_P1], 4);
    MenuSetup_Stop();
}

TEST(a_cancel_goes_back_to_the_title_after_twenty_calcs)
{
    MenuSetup_Start("cancel");
    M_OpenSelect(0);
    MenuSetup_Press(m_Down);
    MenuSetup_Tick(m_Bomb);
    MenuSetup_Run(19);
    CHECK(Scene_IsOpen(SCENE_SELECT));
    MenuSetup_Run(1);
    CHECK(!Scene_IsOpen(SCENE_SELECT));
    CHECK_EQ_INT(g_Settings->difficulty, 2);
    MenuSetup_Run(M_OPEN_FRAMES);
    CHECK(Title_IsIdle());
    CHECK_EQ_INT(g_Menu->help, 0);
    MenuSetup_Stop();
}

TEST(a_character_cancel_goes_back_to_the_difficulty)
{
    MenuSetup_Start("back");
    M_OpenSelect(0);
    M_Next(m_Shoot);
    MenuSetup_Press(m_Right);
    MenuSetup_Press(m_Bomb);
    CHECK(Scene_IsOpen(SCENE_SELECT));
    CHECK_EQ_INT(g_Session->run.characters[SIDE_P1], 1);
    MenuSetup_Run(M_PUSH_FRAMES);
    M_Next(m_Shoot);
    MenuSetup_Press(m_Shoot);
    CHECK_EQ_INT(g_Session->run.characters[SIDE_P1], 1);
    MenuSetup_Stop();
}

TEST(two_players_choose_with_their_own_inputs_then_the_stage)
{
    MenuSetup_Start("versus");
    M_OpenSelect(1);
    M_Next(m_Shoot);
    M_Next(m_Shoot);
    MenuSetup_PressOn(SIDE_P2, m_Right);
    MenuSetup_PressOn(SIDE_P2, m_Shoot);
    MenuSetup_Press(m_Shoot);
    MenuSetup_Run(M_NEXT_FRAMES);
    MenuSetup_Press(m_Shoot);
    CHECK_EQ_INT(g_Session->run.mode, SESSION_MODE_MATCH);
    CHECK_EQ_INT(g_Session->run.match, SESSION_MATCH_HUMAN_VS_HUMAN);
    CHECK_EQ_INT(g_Session->run.characters[SIDE_P1], 0);
    CHECK_EQ_INT(g_Session->run.characters[SIDE_P2], 2);
    CHECK(!g_Session->run.cpu[SIDE_P1]);
    CHECK(!g_Session->run.cpu[SIDE_P2]);
    // The cursor starts on the first of the two entries past the open
    // characters, which stands for -1.
    CHECK_EQ_INT(g_Session->run.stage_choice, -1);
    // The gameplay scene draws the stage of either side's character.
    CHECK(Scene_IsOpen(SCENE_GAMEPLAY));
    CHECK_EQ_INT(g_Session->story.round, SESSION_MATCH_ROUND);
    CHECK_EQ_INT(g_Session->match.wins_needed, 2);
    CHECK(g_Session->match.stage == 0 || g_Session->match.stage == 1);
    MenuSetup_Stop();
}

TEST(against_the_cpu_the_shared_input_chooses_both_sides)
{
    MenuSetup_Start("versus_cpu");
    M_OpenSelect(1);
    MenuSetup_Press(m_Down);
    M_Next(m_Shoot);
    M_Next(m_Shoot);
    MenuSetup_Press(m_Shoot);
    MenuSetup_Press(m_Right);
    MenuSetup_Press(m_Right);
    MenuSetup_Press(m_Shoot);
    MenuSetup_Run(M_NEXT_FRAMES);
    MenuSetup_Press(m_Shoot);
    CHECK_EQ_INT(g_Session->run.match, SESSION_MATCH_HUMAN_VS_COM);
    CHECK_EQ_INT(g_Session->run.characters[SIDE_P1], 0);
    CHECK_EQ_INT(g_Session->run.characters[SIDE_P2], 3);
    CHECK(g_Session->run.cpu[SIDE_P2]);
    MenuSetup_Stop();
}

TEST(the_same_character_on_both_sides_takes_the_other_variant)
{
    MenuSetup_Start("variant");
    M_OpenSelect(1);
    M_Next(m_Shoot);
    M_Next(m_Shoot);
    MenuSetup_PressOn(SIDE_P2, m_Left);
    MenuSetup_Press(m_Shoot);
    MenuSetup_PressOn(SIDE_P2, m_Shoot);
    CHECK_EQ_INT(g_Session->run.variants[SIDE_P1], 0);
    CHECK_EQ_INT(g_Session->run.variants[SIDE_P2], 1);
    MenuSetup_Stop();
}

// Hosts on a free port, so that the tests need no fixed one.
static void M_HostAnywhere(void)
{
    SETTINGS settings = *g_Settings;
    settings.netplay.host[0] = '\0';
    settings.netplay.port = 0;
    Settings_Set(&settings);
}

TEST(the_netplay_entry_waits_for_the_other_side_until_a_cancel)
{
    MenuSetup_Start("netplay");
    M_HostAnywhere();
    M_OpenSelect(1);
    for (int32_t i = 0; i < 4; i++) {
        MenuSetup_Press(m_Down);
    }
    MenuSetup_Press(m_Shoot);
    MenuSetup_Run(10);
    CHECK_EQ_INT(g_Session->run.match, SESSION_MATCH_NETPLAY);
    CHECK(Scene_IsOpen(SCENE_SELECT));
    CHECK_EQ_INT(g_Settings->difficulty, 1);
    CHECK(Network_IsOpen());
    MenuSetup_Press(m_Bomb);
    MenuSetup_Run(10);
    CHECK(!Network_IsOpen());
    CHECK(Scene_IsOpen(SCENE_SELECT));
    MenuSetup_Stop();
}

TEST(leaving_the_select_closes_the_network)
{
    MenuSetup_Start("netplay_leave");
    M_HostAnywhere();
    M_OpenSelect(0);
    NETWORK_CONFIG config = { .hosting = true };
    CHECK(Result_Log(Network_Open(&config), LOG_LEVEL_ERROR));
    MenuSetup_Tick(m_Bomb);
    MenuSetup_Run(20);
    CHECK(!Scene_IsOpen(SCENE_SELECT));
    CHECK(!Network_IsOpen());
    MenuSetup_Stop();
}

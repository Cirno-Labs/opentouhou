#include "tests/chain_probe.h"
#include "tests/host_fake.h"
#include "tests/scene_test.h"
#include "tests/test.h"
#include "tests/th09/th09_menu_setup.h"
#include "th09/ascii.h"
#include "th09/menu.h"
#include "th09/progress.h"
#include "th09/saves.h"
#include "th09/scene.h"
#include "th09/scenes/title.h"
#include "th09/session.h"
#include "th09/settings.h"
#include "th09/sound.h"

#include "core/base/color.h"
#include "core/gfx.h"
#include "stg/chain.h"
#include "stg/scene_strategy.h"

#include <string.h>

// Brings the title from its first calc to its menu: eight calcs render the
// help, ten more pass before the menu takes a choice.
#define M_OPEN_FRAMES 18
#define M_EXTRA_CHARACTER 12

static const BUTTONS_SAMPLE m_Shoot = { .shoot = true };
static const BUTTONS_SAMPLE m_Bomb = { .bomb = true };
static const BUTTONS_SAMPLE m_Up = { .up = true };
static const BUTTONS_SAMPLE m_Down = { .down = true };
static const BUTTONS_SAMPLE m_Right = { .right = true };

static void M_OpenTitle(void)
{
    MenuSetup_Run(M_OPEN_FRAMES);
    CHECK(Title_IsIdle());
}

// Returns the title menu's entry that shows as chosen.
static int32_t M_Chosen(void)
{
    int32_t chosen = -1;
    for (int32_t i = 0; i < 8; i++) {
        const ANM_VM *const vm = &g_Menu->sprites[i + 1];
        if (vm->sprite == vm->base_sprite) {
            CHECK_EQ_INT(chosen, -1);
            chosen = i;
        }
    }
    return chosen;
}

TEST(the_title_renders_a_help_text_a_calc_then_takes_input)
{
    MenuSetup_Start("help_a_calc");
    MenuSetup_Run(8);
    CHECK(!Title_IsIdle());
    MenuSetup_Run(1);
    CHECK(Title_IsIdle());
    CHECK_EQ_INT(M_Chosen(), 0);
    CHECK_EQ_INT(g_Menu->help, 0);
    MenuSetup_Stop();
}

TEST(the_cursor_skips_the_locked_extra_entry_and_wraps)
{
    MenuSetup_Start("locked_extra");
    M_OpenTitle();
    CHECK_EQ_INT(g_Menu->sprites[2].color, COLOR_ARGB(0xb0, 0xb0, 0xb0, 0x40));
    MenuSetup_Press(m_Down);
    CHECK_EQ_INT(M_Chosen(), 2);
    CHECK_EQ_INT(g_Menu->help, 2);
    MenuSetup_Press(m_Up);
    CHECK_EQ_INT(M_Chosen(), 0);
    MenuSetup_Press(m_Up);
    CHECK_EQ_INT(M_Chosen(), 7);
    MenuSetup_Press(m_Down);
    CHECK_EQ_INT(M_Chosen(), 0);
    MenuSetup_Stop();
}

TEST(the_extra_entry_opens_with_the_extra_story)
{
    MenuSetup_Start("open_extra");
    Progress_OpenExtra(M_EXTRA_CHARACTER);
    M_OpenTitle();
    CHECK(g_Menu->sprites[2].color != COLOR_ARGB(0xb0, 0xb0, 0xb0, 0x40));
    MenuSetup_Press(m_Down);
    CHECK_EQ_INT(M_Chosen(), 1);
    MenuSetup_Stop();
}

TEST(a_locked_extra_entry_refuses_and_stays)
{
    MenuSetup_Start("refuse_extra");
    M_OpenTitle();
    // Opens the Extra story to move onto its entry, then closes it again.
    Progress_OpenExtra(M_EXTRA_CHARACTER);
    MenuSetup_Press(m_Down);
    Progress_Reset();
    MenuSetup_Press(m_Shoot);
    CHECK(Title_IsIdle());
    CHECK_EQ_INT(M_Chosen(), 1);
    MenuSetup_Stop();
}

TEST(after_a_replay_the_title_opens_the_replay_menu)
{
    MenuSetup_Start("after_replay");
    Session_SetMode(SESSION_MODE_MATCH);
    Session_SetReplay(true);
    Session_SetCharacter(SIDE_P1, CHARACTER_YUUKA);
    MenuSetup_Run(1);
    CHECK(Scene_IsOpen(SCENE_REPLAYS));
    CHECK_EQ_INT(g_Session->run.characters[SIDE_P1], CHARACTER_REIMU);
    CHECK_EQ_INT(g_Session->run.characters[SIDE_P2], CHARACTER_MARISA);
    MenuSetup_Stop();
}

TEST(after_a_demo_the_title_stays)
{
    MenuSetup_Start("after_demo");
    Session_SetMode(SESSION_MODE_MATCH);
    Session_SetReplay(true);
    Session_SetDemo(true);
    M_OpenTitle();
    CHECK(!Scene_IsOpen(SCENE_REPLAYS));
    CHECK(!Scene_IsOpen(SCENE_SELECT));
    MenuSetup_Stop();
}

TEST(after_a_match_the_character_select_keeps_both_players_choices)
{
    MenuSetup_Start("after_match");
    Session_SetMode(SESSION_MODE_MATCH);
    Session_SetMatch(SESSION_MATCH_HUMAN_VS_HUMAN);
    Session_SetCharacter(SIDE_P1, CHARACTER_REIMU);
    Session_SetCharacter(SIDE_P2, CHARACTER_MARISA);
    Session_SetLives(SIDE_P1, 5);
    Session_SetLives(SIDE_P2, 8);
    MenuSetup_Run(1);
    CHECK(Scene_IsOpen(SCENE_SELECT));
    CHECK_EQ_INT(g_Menu->cursor, 2);
    MenuSetup_Run(9);
    CHECK(!Title_IsIdle());
    CHECK_EQ_INT(g_Session->run.characters[SIDE_P1], CHARACTER_REIMU);
    CHECK_EQ_INT(g_Session->run.characters[SIDE_P2], CHARACTER_MARISA);
    CHECK_EQ_INT(g_Session->run.lives[SIDE_P1], 5);
    CHECK_EQ_INT(g_Session->run.lives[SIDE_P2], 8);
    MenuSetup_Stop();
}

TEST(after_an_extra_run_the_title_selects_extra)
{
    MenuSetup_Start("after_extra");
    Progress_OpenExtra(M_EXTRA_CHARACTER);
    Session_SetMode(SESSION_MODE_EXTRA);
    M_OpenTitle();
    CHECK_EQ_INT(M_Chosen(), 1);
    MenuSetup_Press(m_Shoot);
    MenuSetup_Run(10);
    CHECK(Scene_IsOpen(SCENE_SELECT));
    CHECK_EQ_INT(g_Menu->cursor, 1);
    MenuSetup_Stop();
}

TEST(an_extra_replay_or_demo_does_not_select_extra)
{
    MenuSetup_Start("after_extra_replay");
    Session_SetMode(SESSION_MODE_EXTRA);
    Session_SetReplay(true);
    MenuSetup_Run(1);
    CHECK(Scene_IsOpen(SCENE_REPLAYS));
    CHECK_EQ_INT(g_Menu->cursor, 0);
    MenuSetup_Stop();

    MenuSetup_Start("after_extra_demo");
    Session_SetMode(SESSION_MODE_EXTRA);
    Session_SetReplay(true);
    Session_SetDemo(true);
    M_OpenTitle();
    CHECK_EQ_INT(M_Chosen(), 0);
    MenuSetup_Stop();
}

TEST(cancel_moves_to_quit_and_quit_leaves_sixty_calcs_after)
{
    MenuSetup_Start("quit");
    M_OpenTitle();
    MenuSetup_Press(m_Bomb);
    CHECK_EQ_INT(M_Chosen(), 7);
    MenuSetup_Tick(m_Shoot);
    MenuSetup_Run(59);
    CHECK(Scene_IsOpen(SCENE_TITLE));
    MenuSetup_Run(1);
    CHECK(!Scene_IsOpen(SCENE_TITLE));
    MenuSetup_Stop();
}

// Keeps the calc result observable: a requested reset must not be hidden
// by a host restarting the game on the next tick.
static CHAIN_RUN M_Tick(const BUTTONS_SAMPLE input)
{
    const BUTTONS_SAMPLE inputs[BUTTONS_PLAYER_COUNT] = {
        input,
        g_MenuNoInput,
    };
    Sound_Reset();
    Buttons_Latch(inputs);
    SceneStrategy_BeginCalc();
    Gfx_BeginTick((GFX_COLOR) {});
    Chain_RunDraw();
    Gfx_EndTick();
    Ascii_Reset();
    const CHAIN_RUN run = Chain_RunCalc();
    Saves_ScanReplays();
    return run;
}

static void M_OpenOptions(void)
{
    M_OpenTitle();
    for (int32_t i = 0; i < 5; i++) {
        MenuSetup_Press(m_Down);
    }
    MenuSetup_Press(m_Shoot);
    MenuSetup_Run(33);
    CHECK(Scene_IsOpen(SCENE_OPTIONS));
}

// The title remains registered beneath Options throughout a live change.
static const CHAIN_ELEM *M_TitleCalc(void)
{
    for (const CHAIN_ELEM *elem = ChainProbe_GetCalc()->next; elem != nullptr;
         elem = elem->next) {
        if (elem->priority == 4) {
            return elem;
        }
    }
    return nullptr;
}

static void M_LivePress(const BUTTONS_SAMPLE input)
{
    CHECK_EQ_INT(M_Tick(input), CHAIN_RUN_CONTINUE);
    CHECK_EQ_INT(M_Tick(g_MenuNoInput), CHAIN_RUN_CONTINUE);
}

TEST(window_options_keep_the_title_and_game_state_alive)
{
    for (int32_t fullscreen = 0; fullscreen <= 1; fullscreen++) {
        MenuSetup_Start(
            fullscreen ? "window_live_fullscreen" : "window_live_windowed");
        g_FakeHost.fullscreen = fullscreen != 0;
        M_OpenOptions();
        Session_AddScore(SIDE_P1, 12345);
        Progress_CountClear(CHARACTER_REIMU, DIFFICULTY_NORMAL);
        const SESSION session = *g_Session;
        const PROGRESS progress = *g_Progress;
        const CHAIN_ELEM *const title = M_TitleCalc();
        CHECK(title != nullptr);
        for (int32_t row = 0; row < 5; row++) {
            M_LivePress(m_Down);
        }
        M_LivePress(m_Right);
        CHECK_EQ_INT(g_FakeHost.request_count, 0);
        CHECK(M_TitleCalc() == title);
        const SETTINGS chosen_settings = *g_Settings;
        // Cancel first selects Quit, then closes Options through its own edge.
        M_LivePress(m_Bomb);
        M_LivePress(m_Bomb);
        for (int32_t i = 0; i < 40; i++) {
            CHECK_EQ_INT(M_Tick(g_MenuNoInput), CHAIN_RUN_CONTINUE);
        }
        CHECK_EQ_INT(SceneTest_Top(), SCENE_TITLE);
        CHECK(M_TitleCalc() == title);
        CHECK_EQ_INT(g_FakeHost.request_count, 1);
        CHECK_EQ_INT(g_FakeHost.requests[0].kind, 'f');
        CHECK_EQ_INT(g_FakeHost.requests[0].action, fullscreen == 0);
        CHECK(
            memcmp(g_Settings, &chosen_settings, sizeof(chosen_settings)) == 0);
        CHECK(memcmp(g_Session, &session, sizeof(session)) == 0);
        CHECK(memcmp(g_Progress, &progress, sizeof(progress)) == 0);
        MenuSetup_Stop();
    }
}

TEST(color_options_keep_the_title_and_game_state_alive)
{
    for (int32_t fullscreen = 0; fullscreen <= 1; fullscreen++) {
        MenuSetup_Start(
            fullscreen ? "color_live_fullscreen" : "color_live_windowed");
        g_FakeHost.fullscreen = fullscreen != 0;
        M_OpenOptions();
        Session_AddScore(SIDE_P1, 12345);
        Progress_CountClear(CHARACTER_REIMU, DIFFICULTY_NORMAL);
        const SESSION session = *g_Session;
        const PROGRESS progress = *g_Progress;
        const CHAIN_ELEM *const title = M_TitleCalc();
        CHECK(title != nullptr);
        M_LivePress(m_Down);
        M_LivePress(m_Right);
        CHECK_EQ_INT(g_Settings->color, SETTINGS_COLOR_16);
        CHECK_EQ_INT(g_FakeHost.request_count, 0);
        CHECK(M_TitleCalc() == title);
        const SETTINGS chosen_settings = *g_Settings;
        // Cancel first selects Quit, then closes Options through its own edge.
        M_LivePress(m_Bomb);
        M_LivePress(m_Bomb);
        for (int32_t i = 0; i < 40; i++) {
            CHECK_EQ_INT(M_Tick(g_MenuNoInput), CHAIN_RUN_CONTINUE);
        }
        CHECK_EQ_INT(SceneTest_Top(), SCENE_TITLE);
        CHECK(M_TitleCalc() == title);
        CHECK_EQ_INT(g_FakeHost.request_count, 0);
        CHECK_EQ_INT(g_Settings->color, SETTINGS_COLOR_16);
        CHECK(
            memcmp(g_Settings, &chosen_settings, sizeof(chosen_settings)) == 0);
        CHECK(memcmp(g_Session, &session, sizeof(session)) == 0);
        CHECK(memcmp(g_Progress, &progress, sizeof(progress)) == 0);
        MenuSetup_Stop();
    }
}

TEST(defaults_options_keep_the_title_and_game_state_alive)
{
    for (int32_t fullscreen = 0; fullscreen <= 1; fullscreen++) {
        MenuSetup_Start(
            fullscreen ? "defaults_live_fullscreen" : "defaults_live_windowed");
        g_FakeHost.fullscreen = fullscreen != 0;
        SETTINGS settings = *g_Settings;
        settings.color = SETTINGS_COLOR_16;
        settings.lives = 1;
        settings.music = SETTINGS_MUSIC_OFF;
        settings.sound = false;
        Settings_Set(&settings);
        M_OpenOptions();
        Session_AddScore(SIDE_P1, 12345);
        Progress_CountClear(CHARACTER_REIMU, DIFFICULTY_NORMAL);
        const SESSION session = *g_Session;
        const PROGRESS progress = *g_Progress;
        const CHAIN_ELEM *const title = M_TitleCalc();
        CHECK(title != nullptr);
        for (int32_t row = 0; row < 5; row++) {
            M_LivePress(m_Down);
        }
        M_LivePress(m_Right);
        for (int32_t row = 5; row < 6; row++) {
            M_LivePress(m_Down);
        }
        M_LivePress(m_Shoot);
        CHECK_EQ_INT(g_Settings->lives, 0);
        CHECK_EQ_INT(g_Settings->music, SETTINGS_MUSIC_WAVE);
        CHECK(g_Settings->sound);
        CHECK_EQ_INT(g_FakeHost.request_count, 0);
        CHECK(M_TitleCalc() == title);
        const SETTINGS chosen_settings = *g_Settings;
        // Cancel first selects Quit, then closes Options through its own edge.
        M_LivePress(m_Bomb);
        M_LivePress(m_Bomb);
        for (int32_t i = 0; i < 40; i++) {
            CHECK_EQ_INT(M_Tick(g_MenuNoInput), CHAIN_RUN_CONTINUE);
        }
        CHECK_EQ_INT(SceneTest_Top(), SCENE_TITLE);
        CHECK(M_TitleCalc() == title);
        CHECK_EQ_INT(g_FakeHost.request_count, 1);
        CHECK_EQ_INT(g_FakeHost.requests[0].kind, 'f');
        CHECK_EQ_INT(g_FakeHost.requests[0].action, fullscreen == 0);
        CHECK_EQ_INT(g_Settings->color, SETTINGS_COLOR_16);
        CHECK(
            memcmp(g_Settings, &chosen_settings, sizeof(chosen_settings)) == 0);
        CHECK(memcmp(g_Session, &session, sizeof(session)) == 0);
        CHECK(memcmp(g_Progress, &progress, sizeof(progress)) == 0);
        MenuSetup_Stop();
    }
}

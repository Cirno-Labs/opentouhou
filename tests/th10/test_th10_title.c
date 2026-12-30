#include "tests/test.h"
#include "tests/th10/th10_menu_setup.h"
#include "th10/anm.h"
#include "th10/menu.h"
#include "th10/scenes/title.h"
#include "th10/sound.h"

#include "core/base/hook.h"
#include "core/base/log.h"

// Names the title menu's entries as the cursor counts them.
#define M_ENTRY_START 0
#define M_ENTRY_PRACTICE 2
#define M_ENTRY_QUIT 7

// The logo, title.anm's script that the opening spawns.
#define M_LOGO_SCRIPT 88

static const BUTTONS_SAMPLE m_Shoot = { .shoot = true };
static const BUTTONS_SAMPLE m_Bomb = { .bomb = true };
static const BUTTONS_SAMPLE m_Up = { .up = true };
static const BUTTONS_SAMPLE m_Down = { .down = true };

TEST(the_opening_waits_for_a_button_then_opens_the_menu)
{
    MenuSetup_Start("opening");
    MenuSetup_Run(60);
    CHECK_EQ_INT(g_Menu->screen, MENU_SCREEN_OPENING);
    MenuSetup_Press(m_Shoot);
    MenuSetup_Run(20);
    CHECK_EQ_INT(g_Menu->screen, MENU_SCREEN_OPENING);
    MenuSetup_Run(15);
    CHECK_EQ_INT(g_Menu->screen, MENU_SCREEN_MAIN);
    CHECK_EQ_INT(g_Menu->cursor.selection, M_ENTRY_START);
    MenuSetup_Stop();
}

TEST(the_cursor_skips_the_locked_extra_entry_and_wraps)
{
    MenuSetup_Start("cursor");
    MenuSetup_OpenMenu();
    MenuSetup_Press(m_Down);
    CHECK_EQ_INT(g_Menu->cursor.selection, M_ENTRY_PRACTICE);
    MenuSetup_Press(m_Up);
    CHECK_EQ_INT(g_Menu->cursor.selection, M_ENTRY_START);
    MenuSetup_Press(m_Up);
    CHECK_EQ_INT(g_Menu->cursor.selection, M_ENTRY_QUIT);
    MenuSetup_Press(m_Down);
    CHECK_EQ_INT(g_Menu->cursor.selection, M_ENTRY_START);
    MenuSetup_Stop();
}

TEST(cancel_moves_to_quit_and_quit_ends_the_game)
{
    MenuSetup_Start("quit");
    MenuSetup_OpenMenu();
    MenuSetup_Press(m_Bomb);
    CHECK_EQ_INT(g_Menu->cursor.selection, M_ENTRY_QUIT);
    CHECK_EQ_INT(g_Menu->screen, MENU_SCREEN_MAIN);
    MenuSetup_Press(m_Bomb);
    bool running = true;
    for (int32_t i = 0; i < 60 && running; i++) {
        running = MenuSetup_TickRunning(g_MenuNoInput);
    }
    CHECK(!running);
    MenuSetup_Stop();
}

static void M_CountStops(void *const arg, void *const data)
{
    int32_t *const stops = arg;
    if (*(const char *const *)data == nullptr) {
        (*stops)++;
    }
}

TEST(quit_stops_the_music_before_the_game_ends)
{
    MenuSetup_Start("quit_music");
    MenuSetup_OpenMenu();
    MenuSetup_Press(m_Bomb);
    int32_t stops = 0;
    CHECK(Result_Log(
        Hook_Subscribe(SOUND_EVENT_MUSIC, M_CountStops, &stops),
        LOG_LEVEL_ERROR));
    MenuSetup_Press(m_Bomb);
    bool running = true;
    for (int32_t i = 0; i < 60 && running; i++) {
        running = MenuSetup_TickRunning(g_MenuNoInput);
    }
    Hook_Unsubscribe(SOUND_EVENT_MUSIC, M_CountStops, &stops);
    CHECK(!running);
    CHECK_EQ_INT(stops, 1);
    MenuSetup_Stop();
}

TEST(the_title_frees_its_anm_files_and_their_sprites_as_it_ends)
{
    MenuSetup_Start("end");
    MenuSetup_OpenMenu();
    const ANM_ID menu = g_Menu->sprites[M_LOGO_SCRIPT];
    CHECK(Anm_Find(menu) != nullptr);
    CHECK(Anm_GetFile(MENU_ANM_SLOT) != nullptr);
    CHECK(Anm_GetFile(MENU_V_ANM_SLOT) != nullptr);
    g_SceneTitle.end(SCENE_GAMEPLAY);
    CHECK(Anm_GetFile(MENU_ANM_SLOT) == nullptr);
    CHECK(Anm_GetFile(MENU_V_ANM_SLOT) == nullptr);
    // The switch's own calc has run the sprites and let go of the menus'.
    CHECK(Anm_Find(menu) == nullptr);
    MenuSetup_Stop();
}

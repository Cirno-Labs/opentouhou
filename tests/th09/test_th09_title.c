#include "tests/test.h"
#include "tests/th09/th09_menu_setup.h"
#include "th09/menu.h"
#include "th09/progress.h"
#include "th09/scene.h"
#include "th09/scenes/title.h"
#include "th09/session.h"

#include "core/base/color.h"

// Brings the title from its first calc to its menu: eight calcs render the
// help, ten more pass before the menu takes a choice.
#define M_OPEN_FRAMES 18
#define M_EXTRA_CHARACTER 12

static const BUTTONS_SAMPLE m_Shoot = { .shoot = true };
static const BUTTONS_SAMPLE m_Bomb = { .bomb = true };
static const BUTTONS_SAMPLE m_Up = { .up = true };
static const BUTTONS_SAMPLE m_Down = { .down = true };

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
    Session_SetReplay(true);
    Session_SetDemo(true);
    M_OpenTitle();
    CHECK(!Scene_IsOpen(SCENE_REPLAYS));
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

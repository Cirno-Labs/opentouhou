#include "tests/test.h"
#include "tests/th10/th10_menu_setup.h"
#include "th10/anm.h"
#include "th10/ascii.h"
#include "th10/menu.h"
#include "th10/scenes/select.h"
#include "th10/session.h"

#define M_ENTRY_START 0
#define M_ENTRY_PRACTICE 2
// The selects' layer, and ascii.anm's frame with its leaves behind them.
#define M_LAYER 15
#define M_ASCII_FRAME_SCRIPT 8

static const BUTTONS_SAMPLE m_Shoot = { .shoot = true };
static const BUTTONS_SAMPLE m_Bomb = { .bomb = true };
static const BUTTONS_SAMPLE m_Down = { .down = true };
static const BUTTONS_SAMPLE m_Right = { .right = true };

static void M_OpenDifficulty(const char *const case_name)
{
    MenuSetup_Start(case_name);
    MenuSetup_OpenMenu();
    MenuSetup_Choose(M_ENTRY_START);
    CHECK_EQ_INT(g_Menu->screen, MENU_SCREEN_DIFFICULTY);
}

TEST(the_difficulty_select_opens_on_normal_and_cancels_with_its_cursor)
{
    M_OpenDifficulty("difficulty_cancel");
    CHECK_EQ_INT(g_Menu->cursor.selection, DIFFICULTY_NORMAL);
    MenuSetup_Press(m_Down);
    CHECK_EQ_INT(g_Menu->cursor.selection, DIFFICULTY_HARD);
    MenuSetup_PressTo(m_Bomb, MENU_SCREEN_MAIN);
    CHECK_EQ_INT(g_Session->run.difficulty, DIFFICULTY_HARD);
    CHECK_EQ_INT(g_Menu->cursor.selection, M_ENTRY_START);
    MenuSetup_Stop();
}

static ANM_VM *M_FindAsciiFrame(void)
{
    for (ANM_VM *vm = Anm_GetLayer(M_LAYER); vm != nullptr;
         vm = vm->next_in_layer) {
        if (vm->file == ASCII_SLOT
            && vm->script_index == M_ASCII_FRAME_SCRIPT) {
            return vm;
        }
    }
    return nullptr;
}

TEST(the_select_lets_its_frame_fade_out_as_it_ends_for_the_game)
{
    M_OpenDifficulty("frame_end");
    ANM_VM *const frame = M_FindAsciiFrame();
    CHECK(frame != nullptr);
    g_SceneSelect.end(SCENE_GAMEPLAY);
    CHECK(!frame->removing);
    CHECK_EQ_INT(frame->pending_interrupt, 1);
    MenuSetup_Stop();
}

TEST(the_selects_choose_the_difficulty_character_and_shot_type)
{
    M_OpenDifficulty("chain");
    MenuSetup_Press(m_Down);
    MenuSetup_PressTo(m_Shoot, MENU_SCREEN_CHARACTER);
    CHECK_EQ_INT(g_Session->run.difficulty, DIFFICULTY_HARD);
    CHECK_EQ_INT(g_Menu->cursor.selection, CHARACTER_REIMU);
    MenuSetup_Press(m_Right);
    CHECK_EQ_INT(g_Menu->cursor.selection, CHARACTER_MARISA);
    MenuSetup_PressTo(m_Shoot, MENU_SCREEN_SHOT_TYPE);
    CHECK_EQ_INT(g_Session->run.character, CHARACTER_MARISA);
    CHECK_EQ_INT(g_Menu->cursor.selection, 0);
    MenuSetup_Press(m_Down);
    CHECK_EQ_INT(g_Menu->cursor.selection, 1);
    MenuSetup_PressTo(m_Bomb, MENU_SCREEN_CHARACTER);
    CHECK_EQ_INT(g_Menu->cursor.selection, CHARACTER_MARISA);
    MenuSetup_PressTo(m_Bomb, MENU_SCREEN_DIFFICULTY);
    CHECK_EQ_INT(g_Menu->cursor.selection, DIFFICULTY_HARD);
    MenuSetup_Stop();
}

TEST(start_opens_the_difficulty_select_and_practice_marks_the_run)
{
    MenuSetup_Start("start");
    MenuSetup_OpenMenu();
    MenuSetup_Choose(M_ENTRY_START);
    CHECK_EQ_INT(g_Menu->screen, MENU_SCREEN_DIFFICULTY);
    CHECK(!g_Session->run.practice);
    MenuSetup_Stop();
    MenuSetup_Start("practice");
    MenuSetup_OpenMenu();
    MenuSetup_Choose(M_ENTRY_PRACTICE);
    CHECK_EQ_INT(g_Menu->screen, MENU_SCREEN_DIFFICULTY);
    CHECK(g_Session->run.practice);
    MenuSetup_Stop();
}

static void M_OpenPracticeStage(const char *const case_name)
{
    MenuSetup_Start(case_name);
    MenuSetup_OpenMenu();
    MenuSetup_Choose(M_ENTRY_PRACTICE);
    MenuSetup_PressTo(m_Shoot, MENU_SCREEN_CHARACTER);
    MenuSetup_PressTo(m_Shoot, MENU_SCREEN_SHOT_TYPE);
    MenuSetup_PressTo(m_Shoot, MENU_SCREEN_PRACTICE_STAGE);
}

// The digits go to the run even on a locked stage, as the original's do.
TEST(a_digit_held_at_the_practice_confirm_sets_the_lives)
{
    M_OpenPracticeStage("practice_lives");
    MenuSetup_Press((BUTTONS_SAMPLE) { .shoot = true, .digit_3 = true });
    CHECK_EQ_INT(g_Session->run.practice_lives, 3);
    MenuSetup_Press(
        (BUTTONS_SAMPLE) { .shoot = true, .digit_7 = true, .digit_2 = true });
    CHECK_EQ_INT(g_Session->run.practice_lives, 2);
    MenuSetup_Press((BUTTONS_SAMPLE) { .digit_9 = true });
    CHECK_EQ_INT(g_Session->run.practice_lives, 2);
    MenuSetup_Press(m_Shoot);
    CHECK_EQ_INT(g_Session->run.practice_lives, 0);
    MenuSetup_Stop();
}

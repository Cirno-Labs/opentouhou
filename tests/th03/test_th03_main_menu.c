#include "tests/test.h"
#include "th03/input.h"
#include "th03/screens/main_menu.h"

static MAIN_MENU_EVENTS M_Press(const uint16_t keys, SESSION *const session)
{
    MainMenu_Update(0, session, true);
    return MainMenu_Update(keys, session, true);
}

TEST(initial_main_accepts_held_input_but_later_menus_require_release)
{
    SESSION session = {};
    MainMenu_Begin(MAIN_MENU_MAIN, 0, true);
    CHECK_EQ_INT(
        MainMenu_Update(GAME_KEY_DOWN, &session, true).action, MAIN_MENU_NONE);
    CHECK_EQ_INT(MainMenu_GetView().selection, 1);
    MainMenu_Update(GAME_KEY_DOWN, &session, true);
    CHECK_EQ_INT(MainMenu_GetView().selection, 1);
    M_Press(GAME_KEY_UP, &session);
    CHECK_EQ_INT(MainMenu_GetView().selection, 0);
    CHECK_EQ_INT(M_Press(GAME_KEY_UP, &session).quit, false);
    CHECK_EQ_INT(MainMenu_GetView().selection, 5);
    CHECK(MainMenu_Update(0, &session, true).action == MAIN_MENU_NONE);
    CHECK(MainMenu_Update(GAME_KEY_OK, &session, true).quit);
    MainMenu_Begin(MAIN_MENU_MAIN, 4, false);
    MainMenu_Update(GAME_KEY_OK, &session, true);
    CHECK_EQ_INT(MainMenu_GetView().kind, MAIN_MENU_MAIN);
    CHECK(M_Press(GAME_KEY_OK, &session).menu_changed);
    CHECK_EQ_INT(MainMenu_GetView().kind, MAIN_MENU_OPTIONS);
    MainMenu_Update(GAME_KEY_DOWN, &session, true);
    CHECK_EQ_INT(MainMenu_GetView().selection, 0);
    M_Press(GAME_KEY_DOWN, &session);
    CHECK_EQ_INT(MainMenu_GetView().selection, 1);
}

TEST(options_preserve_ordered_simultaneous_input_and_audio_toggle_count)
{
    SESSION session = {};
    session.options.rank = 3;
    session.options.music = 2;
    session.options.keys = 2;
    MainMenu_Begin(MAIN_MENU_OPTIONS, 0, true);
    M_Press(GAME_KEY_RIGHT, &session);
    CHECK_EQ_INT(session.options.rank, 0);
    M_Press(GAME_KEY_LEFT, &session);
    CHECK_EQ_INT(session.options.rank, 3);
    M_Press(GAME_KEY_UP | GAME_KEY_DOWN, &session);
    CHECK_EQ_INT(MainMenu_GetView().selection, 0);
    M_Press(GAME_KEY_DOWN, &session);
    const MAIN_MENU_EVENTS events =
        M_Press(GAME_KEY_RIGHT | GAME_KEY_LEFT, &session);
    CHECK_EQ_INT(events.music_toggles, 2);
    CHECK_EQ_INT(session.options.music, 1);
    MainMenu_Update(0, &session, false);
    CHECK_EQ_INT(
        MainMenu_Update(GAME_KEY_RIGHT, &session, false).music_toggles, 0);
    CHECK_EQ_INT(session.options.music, 1);
    M_Press(GAME_KEY_DOWN, &session);
    CHECK_EQ_INT(MainMenu_GetView().selection, 2);
    M_Press(GAME_KEY_LEFT, &session);
    CHECK_EQ_INT(session.options.keys, 2);
    CHECK(M_Press(GAME_KEY_SHOT, &session).menu_changed);
    CHECK_EQ_INT(MainMenu_GetView().kind, MAIN_MENU_MAIN);
    CHECK_EQ_INT(MainMenu_GetView().selection, 4);
    CHECK(!MainMenu_GetView().input_allowed);
}

TEST(versus_has_three_choices_and_no_cancel_branch)
{
    SESSION session = {};
    MainMenu_Begin(MAIN_MENU_VERSUS, 0, false);
    CHECK_EQ_INT(M_Press(GAME_KEY_CANCEL, &session).action, MAIN_MENU_NONE);
    CHECK_EQ_INT(MainMenu_GetView().kind, MAIN_MENU_VERSUS);
    M_Press(GAME_KEY_UP, &session);
    CHECK_EQ_INT(MainMenu_GetView().selection, 2);
    CHECK_EQ_INT(M_Press(GAME_KEY_SHOT, &session).action, MAIN_MENU_VS_START);
    CHECK_EQ_INT(
        MainMenu_Update(GAME_KEY_SHOT, &session, true).action, MAIN_MENU_NONE);
    CHECK_EQ_INT(session.seed, 0);
}

TEST(main_handoffs_return_before_processing_the_cancel_branch)
{
    SESSION session = {};
    const MAIN_MENU_ACTION actions[] = {
        MAIN_MENU_STORY,
        MAIN_MENU_VS,
        MAIN_MENU_MUSIC,
        MAIN_MENU_SCORES,
    };
    for (int8_t selection = 0; selection < 4; selection++) {
        MainMenu_Begin(MAIN_MENU_MAIN, selection, true);
        const MAIN_MENU_EVENTS events =
            MainMenu_Update(GAME_KEY_OK | GAME_KEY_CANCEL, &session, true);
        CHECK_EQ_INT(events.action, actions[selection]);
        CHECK(!events.quit);
        CHECK_EQ_INT(session.seed, 0);
    }
}

TEST(debouncing_requires_a_fresh_initial_confirmation_and_keeps_directions)
{
    for (size_t fix = 0; fix < 2; fix++) {
        SESSION session = {};
        session.options.fix_debouncing = fix != 0;
        MainMenu_Begin(MAIN_MENU_MAIN, 0, true);
        CHECK_EQ_INT(
            MainMenu_Update(GAME_KEY_SHOT, &session, true).action,
            fix != 0 ? MAIN_MENU_NONE : MAIN_MENU_STORY);
        CHECK_EQ_INT(
            MainMenu_Update(GAME_KEY_SHOT, &session, true).action,
            MAIN_MENU_NONE);
        CHECK_EQ_INT(M_Press(GAME_KEY_SHOT, &session).action, MAIN_MENU_STORY);
        CHECK_EQ_INT(
            MainMenu_Update(GAME_KEY_SHOT, &session, true).action,
            MAIN_MENU_NONE);
    }
    SESSION session = {};
    session.options.fix_debouncing = true;
    MainMenu_Begin(MAIN_MENU_MAIN, 0, true);
    CHECK_EQ_INT(
        MainMenu_Update(GAME_KEY_SHOT | GAME_KEY_DOWN, &session, true).action,
        MAIN_MENU_NONE);
    CHECK_EQ_INT(MainMenu_GetView().selection, 1);
}

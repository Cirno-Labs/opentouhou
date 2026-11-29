#include "tests/test.h"
#include "tests/th02/fakes/tram.h"
#include "tests/th02/th02_palette.h"
#include "th02/screens/main_menu.h"

#include "core/base/arena.h"

#include <string.h>

typedef struct {
    ARENA arena;
    GAIJI glyphs;
    SESSION session;
    SETTINGS settings;
    TRAM_CONSOLE console;
    TITLE_IMAGE background;
    uint8_t pixels[32];
    TITLE_ASSETS assets;
} FIXTURE;

static void M_Init(FIXTURE *const fixture)
{
    TestPalette_Zero();
    Draw_ChargerInit();
    Text_InitRam();
    memset(fixture, 0, sizeof(*fixture));
    Arena_Init(&fixture->arena, "Main menu test", 1024 * 1024);
    Video_Init(Arena_Allocator(&fixture->arena));
    memset(g_Video->pages[0], 9, VIDEO_PAGE_SIZE);
    memset(g_Video->pages[1], 6, VIDEO_PAGE_SIZE);
    memset(&fake_Tram, 0x99, sizeof(fake_Tram));
    Draw_ClipReset();
    Palette_Init();
    Text_ConsoleInit(&fixture->console, 0xc1);
    fixture->settings.difficulty = SETTINGS_DIFFICULTY_NORMAL;
    fixture->background.view = (TITLE_FLASH_IMAGE) { fixture->pixels, 16, 2 };
    fixture->assets.glyphs = &fixture->glyphs;
    fixture->assets.menu_background = fixture->background;
    for (size_t i = 0; i < 16; i++) {
        fixture->assets.menu_palette[i] = (GFX_COLOR) { 255, 0, 0, 255 };
    }
}

static void M_Begin(FIXTURE *const fixture, const bool extra_unlocked)
{
    MainMenu_Init();
    MainMenu_Begin(
        &fixture->session, &fixture->settings, &fixture->assets, nullptr,
        nullptr, &fixture->console, extra_unlocked, 1);
}

TEST(menu_clear_uses_live_console_state_instead_of_the_fallback_attribute)
{
    FIXTURE fixture;
    M_Init(&fixture);
    TRAM_CONSOLE console;
    Text_ConsoleInit(&console, 0xc1);
    console.cursor_visible = console.system_line_visible = false;
    console.cursor_column = 61;
    console.cursor_row = 19;
    Menu_Clear(&console, 5);
    CHECK_EQ_INT(console.cursor_column, 0);
    CHECK_EQ_INT(console.cursor_row, 0);
    CHECK(!console.cursor_visible && !console.system_line_visible);
    CHECK_EQ_INT(fake_Tram.attributes[0], 0xc1);
    CHECK_EQ_INT(fake_Tram.attributes[1999], 0xc1);
    CHECK_EQ_INT(fake_Tram.attributes[2000], 0x9999);
    CHECK_EQ_INT(g_Video->pages[0][0], 9);
    CHECK_EQ_INT(g_Video->pages[1][0], 6);
    Arena_Free(&fixture.arena);
}

TEST(begin_copies_the_visible_page_and_puts_the_labels_in_their_slots)
{
    FIXTURE fixture;
    M_Init(&fixture);
    Draw_ChargerSetColor(15);
    Palette_SetToneQuiet(50);
    Video_ShowPage(1);
    Video_AccessPage(1);
    Video_SetSplit(123, 456, 789);
    M_Begin(&fixture, false);
    CHECK_EQ_INT(MainMenu_Update(GAME_KEY_SHOT).action, MAIN_MENU_NONE);
    CHECK_EQ_INT(g_Palette->tone, 50);
    CHECK_EQ_INT(g_Video->visible_page, 0);
    CHECK_EQ_INT(g_Video->drawing_page, 0);
    CHECK_EQ_INT(g_Video->first_lines, 123);
    CHECK_EQ_INT(g_Video->first_address, 456);
    CHECK_EQ_INT(g_Video->second_address, 789);
    CHECK_EQ_INT(g_Grcg->mode, 0);
    for (size_t i = 0; i < 4; i++) {
        CHECK_EQ_INT(g_Grcg->tiles[i], 0);
    }
    for (size_t i = 0; i < VIDEO_PAGE_SIZE; i++) {
        CHECK_EQ_INT(g_Video->pages[0][i], i < VIDEO_VISIBLE_SIZE ? 6 : 9);
        CHECK_EQ_INT(g_Video->pages[1][i], 6);
    }
    CHECK_EQ_INT(fake_Tram.codes[16 * 80 + 35], 0x3c57);
    CHECK_EQ_INT(fake_Tram.codes[16 * 80 + 36], 0xbc57);
    CHECK_EQ_INT(fake_Tram.attributes[16 * 80 + 35], 0xe1);
    CHECK_EQ_INT(fake_Tram.attributes[17 * 80 + 29], 0x21);
    CHECK_EQ_INT(fake_Tram.codes[23 * 80 + 26], 0x3b57);
    CHECK_EQ_INT(fake_Tram.attributes[23 * 80 + 26], 0x81);
    CHECK_EQ_INT(fake_Tram.codes[23 * 80 + 40], 0x3657);
    CHECK_EQ_INT(fake_Tram.codes[23 * 80 + 46], 0x3757);
    CHECK_EQ_INT(fake_Tram.codes[2000], 0x9999);
    Arena_Free(&fixture.arena);
}

TEST(main_menu_requires_release_and_handles_up_then_down_independently)
{
    FIXTURE fixture;
    M_Init(&fixture);
    M_Begin(&fixture, false);
    MAIN_MENU_EVENTS events = MainMenu_Update(GAME_KEY_SHOT);
    CHECK_EQ_INT(events.action, MAIN_MENU_NONE);
    CHECK(events.wait_frame);
    CHECK_EQ_INT(MainMenu_GetSample().idle_frame, 1);
    CHECK(!MainMenu_GetSample().main_input);
    MainMenu_Update(GAME_KEY_SHOT);
    CHECK_EQ_INT(MainMenu_GetSample().idle_frame, 2);
    MainMenu_Update(0);
    CHECK(MainMenu_GetSample().main_input);
    MainMenu_Update(GAME_KEY_DOWN);
    CHECK_EQ_INT(MainMenu_GetSample().selection, 2);
    CHECK_EQ_INT(MainMenu_GetSample().idle_frame, 1);
    CHECK_EQ_INT(fake_Tram.attributes[16 * 80 + 35], 0xc1);
    CHECK_EQ_INT(fake_Tram.attributes[18 * 80 + 33], 0xe1);
    MainMenu_Update(GAME_KEY_DOWN);
    CHECK_EQ_INT(MainMenu_GetSample().selection, 2);
    MainMenu_Update(0);
    events = MainMenu_Update(GAME_KEY_UP | GAME_KEY_DOWN);
    CHECK_EQ_INT(events.action, MAIN_MENU_NONE);
    CHECK_EQ_INT(MainMenu_GetSample().selection, 2);
    CHECK_EQ_INT(fake_Tram.attributes[16 * 80 + 35], 0xc1);
    CHECK_EQ_INT(fake_Tram.attributes[18 * 80 + 33], 0xe1);
    Arena_Free(&fixture.arena);
}

TEST(score_return_restores_both_visible_pages_and_keeps_the_tone)
{
    FIXTURE fixture;
    M_Init(&fixture);
    memset(fixture.pixels, 3, sizeof(fixture.pixels));
    Palette_SetToneQuiet(50);
    M_Begin(&fixture, false);
    MainMenu_Update(0);
    MainMenu_Update(GAME_KEY_DOWN);
    MainMenu_Update(0);
    const MAIN_MENU_EVENTS events = MainMenu_Update(GAME_KEY_SHOT);
    CHECK_EQ_INT(events.action, MAIN_MENU_SCORES);
    CHECK(!events.wait_frame);
    CHECK_EQ_INT(fixture.session.frame, 3);
    MainMenu_Resume(0);
    CHECK(!MainMenu_GetSample().main_ready);
    CHECK_EQ_INT(g_Video->drawing_page, 0);
    CHECK_EQ_INT(g_Video->visible_page, 0);
    CHECK_EQ_INT(g_Palette->tone, 50);
    for (size_t i = 0; i < VIDEO_PAGE_SIZE; i++) {
        const bool image = i / 640 < 2 && i % 640 < 16;
        CHECK_EQ_INT(g_Video->pages[1][i], image ? 3 : 6);
        CHECK_EQ_INT(
            g_Video->pages[0][i],
            i >= VIDEO_VISIBLE_SIZE ? 9
                : image             ? 3
                                    : 6);
    }
    for (size_t i = 0; i < 16; i++) {
        CHECK_EQ_INT(g_Video->palette[i].red, 119);
        CHECK_EQ_INT(g_Video->palette[i].green, 0);
        CHECK_EQ_INT(g_Palette->colors[i][0], 255);
    }
    Arena_Free(&fixture.arena);
}

TEST(unreleased_keys_allow_idle_demo_and_demo_return_only_finishes_the_frame)
{
    SESSION session = { .frame = INT32_MAX };
    SETTINGS settings = {};
    MainMenu_Init();
    MainMenu_Begin(
        &session, &settings, nullptr, nullptr, nullptr, nullptr, true, 3);
    for (size_t i = 0; i < 641; i++) {
        const MAIN_MENU_EVENTS events = MainMenu_Update(GAME_KEY_Q);
        CHECK_EQ_INT(events.action, MAIN_MENU_NONE);
        CHECK(events.wait_frame && !events.quit);
    }
    MAIN_MENU_EVENTS events = MainMenu_Update(GAME_KEY_Q);
    CHECK_EQ_INT(events.action, MAIN_MENU_DEMO);
    CHECK_EQ_INT(events.demo, 3);
    CHECK(!events.wait_frame && !events.quit);
    CHECK_EQ_INT(MainMenu_GetSample().idle_frame, 641);
    CHECK_EQ_INT(session.frame, (int32_t)((uint32_t)INT32_MAX + 641u));
    const int32_t before = session.frame;
    events = MainMenu_Update(GAME_KEY_CANCEL);
    CHECK_EQ_INT(events.action, MAIN_MENU_NONE);
    CHECK(!events.wait_frame);
    CHECK_EQ_INT(session.frame, before);
    events = MainMenu_Resume(GAME_KEY_CANCEL);
    CHECK(events.wait_frame && !events.quit);
    CHECK_EQ_INT(MainMenu_GetSample().idle_frame, 642);
    CHECK_EQ_INT(session.frame, before + 1);
    events = MainMenu_Resume(GAME_KEY_CANCEL);
    CHECK(!events.wait_frame && !events.quit);
}

TEST(option_selection_and_cancel_still_complete_one_frame_before_quit)
{
    SESSION session = { .frame = -1 };
    SETTINGS settings = {};
    MainMenu_Init();
    MainMenu_Begin(
        &session, &settings, nullptr, nullptr, nullptr, nullptr, true, 1);
    MainMenu_Update(0);
    for (int i = 0; i < 3; i++) {
        MainMenu_Update(GAME_KEY_DOWN);
        MainMenu_Update(0);
    }
    CHECK_EQ_INT(MainMenu_GetSample().selection, 3);
    const MAIN_MENU_EVENTS events =
        MainMenu_Update(GAME_KEY_SHOT | GAME_KEY_CANCEL);
    CHECK_EQ_INT(events.action, MAIN_MENU_OPTIONS);
    CHECK(events.wait_frame && events.quit);
    CHECK(MainMenu_GetSample().in_options && !MainMenu_GetSample().main_ready);
    CHECK_EQ_INT(MainMenu_GetSample().selection, 0);
    CHECK_EQ_INT(MainMenu_GetSample().idle_frame, 1);
}

TEST(shared_navigation_skips_extra_only_outside_options)
{
    MENU_NAV nav = { .selection = 0 };
    Menu_Move(&nav, 5, 1);
    CHECK_EQ_INT(nav.selection, 2);
    Menu_Move(&nav, 5, -1);
    CHECK_EQ_INT(nav.selection, 0);
    Menu_Move(&nav, 5, -1);
    CHECK_EQ_INT(nav.selection, 5);
    nav.selection = 0;
    nav.in_option = true;
    Menu_Move(&nav, 6, 1);
    CHECK_EQ_INT(nav.selection, 1);
    nav.in_option = false;
    nav.extra_unlocked = true;
    Menu_Move(&nav, 5, -1);
    CHECK_EQ_INT(nav.selection, 0);
}

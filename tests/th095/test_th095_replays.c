#include "tests/test.h"
#include "tests/th095/th095_menu_setup.h"
#include "th095/ascii.h"
#include "th095/menu.h"
#include "th095/replay.h"
#include "th095/saves.h"
#include "th095/scenes/replays.h"
#include "th095/strings.h"

#include "core/base/memory.h"
#include "core/io/writer.h"

#include <string.h>

// The title menu's entry of the browser.
#define M_ENTRY_REPLAY 1
#define M_PAGE_COUNT 4
// The calcs from the pick until the browser gives way to the scene.
#define M_LAUNCH_CALCS 40
#define M_LIST_Y 88.0f

static const BUTTONS_SAMPLE m_Aim = { .aim = true };
static const BUTTONS_SAMPLE m_Down = { .down = true };
static const BUTTONS_SAMPLE m_Left = { .left = true };
static const BUTTONS_SAMPLE m_Photo = { .photo = true };

static void M_OpenBrowser(const char *const case_name)
{
    MenuSetup_Start(case_name);
    MenuSetup_Choose(M_ENTRY_REPLAY);
    CHECK_EQ_INT(g_Menu->screen, MENU_SCREEN_REPLAYS);
}

// Records an empty replay and puts it in numbered slot slot.
static void M_PutReplay(const int32_t slot)
{
    Replay_Select(nullptr);
    CHECK(Result_Log(Replay_Register(), LOG_LEVEL_ERROR));
    WRITER writer;
    Writer_OpenBuffer(&writer, &g_HeapAllocator, nullptr);
    const REPLAY_SAVE_INFO info = { .name = "AYA", .date = 1 };
    CHECK(Result_Log(Replay_Save(&writer, &info), LOG_LEVEL_ERROR));
    Replay_Discard();
    const size_t size = Writer_Tell(&writer);
    size_t capacity = 0;
    uint8_t *const data = Writer_TakeBuffer(&writer, &capacity);
    CHECK(Result_Ignore(Writer_Close(&writer)));
    uint8_t *const copy = Allocator_Alloc(&g_HeapAllocator, size);
    memcpy(copy, data, size);
    Allocator_Free(&g_HeapAllocator, data, capacity);
    char *const path = Saves_GetSlotPath(slot);
    Saves_PutReplayFile(path, copy, size);
    Mem_Free(path);
}

// Returns the text of the first list row drawn, or "" with none.
static const char *M_FirstRow(void)
{
    for (int32_t i = 0; i < g_AsciiText->string_count; i++) {
        const ASCII_STRING *const string = &g_AsciiText->strings[i];
        if (string->pos.y == M_LIST_Y) {
            return string->text;
        }
    }
    return "";
}

TEST(the_list_shows_empty_rows_until_the_browser_has_read_the_replays)
{
    MenuSetup_Start("opening");
    M_PutReplay(0);
    MenuSetup_Press(m_Down);
    CHECK_EQ_INT(g_Menu->cursor.selection, M_ENTRY_REPLAY);
    MenuSetup_Tick(m_Photo);
    CHECK(Scene_IsOpen(SCENE_REPLAYS));
    CHECK_EQ_STR(M_FirstRow(), g_Strings[STRING_MENU_REPLAY_USER_EMPTY]);
    MenuSetup_Tick(g_MenuNoInput);
    CHECK_EQ_STR(M_FirstRow(), "No.01 --------  *-* --/--/-- --:-- ------ --%");
    MenuSetup_Tick(g_MenuNoInput);
    CHECK(strncmp(M_FirstRow(), "No.01 AYA ", 10) == 0);
    MenuSetup_Stop();
}

TEST(cancel_returns_to_the_title_on_the_replay_entry)
{
    M_OpenBrowser("cancel");
    CHECK_EQ_INT(g_Menu->cursor.count, M_PAGE_COUNT);
    CHECK_EQ_INT(g_Menu->cursor.selection, 0);
    MenuSetup_Press(m_Left);
    CHECK_EQ_INT(g_Menu->cursor.selection, M_PAGE_COUNT - 1);
    MenuSetup_PressTo(m_Aim, MENU_SCREEN_MAIN);
    CHECK_EQ_INT(g_Menu->cursor.selection, M_ENTRY_REPLAY);
    MenuSetup_Stop();
}

TEST(confirm_on_an_empty_row_plays_nothing)
{
    M_OpenBrowser("empty");
    MenuSetup_Press(m_Photo);
    CHECK_EQ_INT(g_Menu->screen, MENU_SCREEN_REPLAYS);
    CHECK(!Replay_IsPlaying());
    MenuSetup_Stop();
}

TEST(confirm_on_a_replay_plays_it_once_the_browser_fades)
{
    M_OpenBrowser("play");
    M_PutReplay(1);
    MenuSetup_Press(m_Down);
    CHECK_EQ_INT(g_Menu->cursor.selection, 0);
    MenuSetup_Tick(m_Photo);
    CHECK_EQ_INT(g_Menu->screen, MENU_SCREEN_LAUNCH_REPLAY);
    CHECK_EQ_INT(g_Menu->cursor.selection, M_ENTRY_REPLAY);
    CHECK(!Replay_IsPlaying());
    MenuSetup_Tick(g_MenuNoInput);
    CHECK(Replay_IsPlaying());
    for (int32_t i = 2; i < M_LAUNCH_CALCS; i++) {
        MenuSetup_Tick(g_MenuNoInput);
    }
    CHECK(Scene_IsOpen(SCENE_REPLAYS));
    MenuSetup_Tick(g_MenuNoInput);
    MenuSetup_Tick(g_MenuNoInput);
    CHECK(!Scene_IsOpen(SCENE_REPLAYS));
    CHECK(Scene_IsOpen(SCENE_GAMEPLAY));
    MenuSetup_Stop();
    Replay_Discard();
    Replay_Select(nullptr);
}

TEST(the_end_of_a_replay_returns_to_the_browser_on_its_page)
{
    M_OpenBrowser("return");
    M_PutReplay(1);
    MenuSetup_Press(m_Down);
    MenuSetup_Tick(m_Photo);
    for (int32_t i = 1; i <= M_LAUNCH_CALCS + 1; i++) {
        MenuSetup_Tick(g_MenuNoInput);
    }
    CHECK(Scene_IsOpen(SCENE_GAMEPLAY));
    Scene_Notify(SCENE_EVENT_QUIT_REPLAY);
    MenuSetup_PressTo(g_MenuNoInput, MENU_SCREEN_REPLAYS);
    CHECK(Scene_IsOpen(SCENE_REPLAYS));
    CHECK(!Replay_IsPlaying());
    CHECK_EQ_INT(g_Menu->cursor.selection, 0);
    MenuSetup_PressTo(m_Aim, MENU_SCREEN_MAIN);
    CHECK_EQ_INT(g_Menu->cursor.selection, M_ENTRY_REPLAY);
    MenuSetup_Stop();
}

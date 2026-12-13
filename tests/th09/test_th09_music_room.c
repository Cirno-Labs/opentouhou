#include "tests/test.h"
#include "tests/th09/th09_menu_setup.h"
#include "th09/menu.h"
#include "th09/progress.h"
#include "th09/scene.h"
#include "th09/scenes/music_room.h"
#include "th09/scenes/title.h"
#include "th09/sound.h"

#include "core/base/memory.h"
#include "core/base/string.h"
#include "core/io/reader.h"

#include <string.h>

// Brings the title from its first calc to its menu.
#define M_OPEN_FRAMES 18
// Counts the downs from the title menu's first entry to Music Room, past
// the locked Extra entry.
#define M_MUSIC_ROOM_DOWNS 4
#define M_FIRST_TITLE 0x9f

static const BUTTONS_SAMPLE m_Shoot = { .shoot = true };
static const BUTTONS_SAMPLE m_Bomb = { .bomb = true };
static const BUTTONS_SAMPLE m_Up = { .up = true };
static const BUTTONS_SAMPLE m_Down = { .down = true };

static MUSIC_ROOM_TUNE m_Tunes[MUSIC_ROOM_TUNE_COUNT];

static int32_t M_Parse(const char *const text)
{
    READER reader;
    Reader_OpenBuffer(&reader, text, strlen(text), nullptr);
    int32_t count = -1;
    memset(m_Tunes, 0xcc, sizeof(m_Tunes));
    CHECK(Result_Log(
        MusicRoom_ReadComments(&reader, m_Tunes, &count), LOG_LEVEL_ERROR));
    return count;
}

TEST(the_comment_rows_start_after_the_title)
{
    const int32_t count = M_Parse(
        "@bgm/"
        "th09_01.mid\r\nNo.1  "
        "Title\r\n1\r\n2\r\n3\r\n4\r\n5\r\n6\r\n7\r\n8\r\n");
    CHECK_EQ_INT(count, 1);
    CHECK_EQ_STR(m_Tunes[0].path, "bgm/th09_01.mid");
    CHECK_EQ_STR(m_Tunes[0].title, "No.1  Title");
    CHECK_EQ_STR(m_Tunes[0].prefix, "No.1 ");
    CHECK_EQ_STR(m_Tunes[0].comment[0], "1");
    CHECK_EQ_STR(m_Tunes[0].comment[6], "7");
}

TEST(an_at_sign_starts_the_next_tune)
{
    const int32_t count =
        M_Parse("junk\n@a.mid\nA\n\nx\n@b.mid\nB\n\ny\n\nz\n");
    CHECK_EQ_INT(count, 2);
    CHECK_EQ_STR(m_Tunes[0].comment[0], "x");
    CHECK_EQ_STR(m_Tunes[0].comment[1], "");
    CHECK_EQ_STR(m_Tunes[1].path, "b.mid");
    CHECK_EQ_STR(m_Tunes[1].comment[0], "y");
    CHECK_EQ_STR(m_Tunes[1].comment[1], "z");
}

TEST(a_tune_cut_by_the_end_of_the_data_counts)
{
    CHECK_EQ_INT(M_Parse("@a.mid\nTit"), 1);
    CHECK_EQ_STR(m_Tunes[0].title, "Tit");
    CHECK_EQ_INT(M_Parse("no tunes\n"), 0);
}

TEST(the_list_holds_32_tunes)
{
    char *text = Str_Dup("");
    for (int32_t i = 0; i < 33; i++) {
        char *const next = Str_Format("%s@%d.mid\nT\n\nx\n", text, i);
        Mem_Free(text);
        text = next;
    }
    CHECK_EQ_INT(M_Parse(text), 32);
    CHECK_EQ_STR(m_Tunes[31].path, "31.mid");
    Mem_Free(text);
}

// Opens the room from the title and waits out its first eight calcs.
static void M_OpenRoom(const char *const case_name)
{
    MenuSetup_Start(case_name);
    MenuSetup_Run(M_OPEN_FRAMES);
    CHECK(Title_IsIdle());
    for (int32_t i = 0; i < M_MUSIC_ROOM_DOWNS; i++) {
        MenuSetup_Press(m_Down);
    }
    MenuSetup_Press(m_Shoot);
    CHECK(Scene_IsOpen(SCENE_MUSIC_ROOM));
    CHECK_EQ_INT(g_Menu->help, -1);
    MenuSetup_Run(8);
}

static bool M_Plays(const char *const path)
{
    return g_SoundEvents->music == SOUND_MUSIC_PLAY
        && strcmp(g_SoundEvents->music_path, path) == 0;
}

static bool M_IsShown(const int32_t tune)
{
    return g_Menu->sprites[M_FIRST_TITLE + tune].visible;
}

TEST(the_list_shows_ten_titles_and_scrolls_with_the_cursor)
{
    M_OpenRoom("music_scroll");
    CHECK(M_IsShown(0));
    CHECK(M_IsShown(9));
    CHECK(!M_IsShown(10));
    CHECK(g_Menu->sprites[M_FIRST_TITLE + 9].pos.y == 10 * 18 + 84.0f);
    // Up from the first tune wraps to the last, which ends the list.
    MenuSetup_Press(m_Up);
    CHECK(!M_IsShown(1));
    CHECK(M_IsShown(2));
    CHECK(M_IsShown(11));
    CHECK(g_Menu->sprites[M_FIRST_TITLE + 2].pos.y == 18 + 84.0f);
    MenuSetup_Tick(m_Shoot);
    CHECK(M_Plays("bgm/th09_11.wav"));
    MenuSetup_Run(1);
    MenuSetup_Press(m_Down);
    CHECK(M_IsShown(0));
    CHECK(!M_IsShown(11));
    MenuSetup_Stop();
}

TEST(focus_fades_quit_pauses_and_retry_plays_again)
{
    M_OpenRoom("music_keys");
    MenuSetup_Press(m_Down);
    MenuSetup_Press(m_Shoot);
    MenuSetup_Press(m_Down);
    MenuSetup_Tick((BUTTONS_SAMPLE) { .focus = true });
    CHECK(g_SoundEvents->fade == SOUND_FADE_OUT);
    CHECK(g_SoundEvents->fade_seconds == 20.0f);
    MenuSetup_Run(1);
    MenuSetup_Tick((BUTTONS_SAMPLE) { .quit = true });
    CHECK(g_SoundEvents->pause == SOUND_PAUSE_MUSIC);
    MenuSetup_Run(1);
    MenuSetup_Tick((BUTTONS_SAMPLE) { .quit = true });
    CHECK(g_SoundEvents->pause == SOUND_RESUME_MUSIC);
    MenuSetup_Run(1);
    MenuSetup_Tick((BUTTONS_SAMPLE) { .retry = true });
    CHECK(M_Plays("bgm/th09_01.wav"));
    MenuSetup_Stop();
}

TEST(confirm_wins_over_cancel_and_cancel_returns_to_music_room)
{
    M_OpenRoom("music_cancel");
    MenuSetup_Tick((BUTTONS_SAMPLE) { .shoot = true, .bomb = true });
    CHECK(M_Plays("bgm/th09_00.wav"));
    CHECK(Scene_IsOpen(SCENE_MUSIC_ROOM));
    MenuSetup_Run(1);
    MenuSetup_Tick(m_Bomb);
    CHECK_EQ_INT(g_SoundEvents->queue[0], SOUND_EFFECT_CANCEL);
    MenuSetup_Run(1);
    CHECK(!Scene_IsOpen(SCENE_MUSIC_ROOM));
    MenuSetup_Run(8);
    CHECK(Title_IsIdle());
    CHECK_EQ_INT(g_Menu->help, 5);
    MenuSetup_Stop();
}

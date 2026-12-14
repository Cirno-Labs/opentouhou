#include "tests/test.h"
#include "tests/th09/th09_menu_setup.h"
#include "th09/ascii.h"
#include "th09/menu.h"
#include "th09/replay.h"
#include "th09/saves.h"
#include "th09/scene.h"
#include "th09/scenes/title.h"
#include "th09/session.h"
#include "th09/sound.h"

#include "core/base/memory.h"
#include "core/gfx.h"
#include "core/io/writer.h"
#include "stg/chain.h"

#include <string.h>

// Brings the title from its first calc to its menu.
#define M_OPEN_FRAMES 18
// Counts the downs from the title menu's first entry to Replay, past the
// locked Extra entry.
#define M_REPLAY_DOWNS 2
#define M_LIT 0xffffffffu
#define M_DIM 0xff808080u

static const BUTTONS_SAMPLE m_Shoot = { .shoot = true };
static const BUTTONS_SAMPLE m_Bomb = { .bomb = true };
static const BUTTONS_SAMPLE m_Up = { .up = true };
static const BUTTONS_SAMPLE m_Down = { .down = true };
static const BUTTONS_SAMPLE m_Left = { .left = true };
static const BUTTONS_SAMPLE m_Right = { .right = true };

static void M_PressTimes(const BUTTONS_SAMPLE input, const int32_t times)
{
    for (int32_t i = 0; i < times; i++) {
        MenuSetup_Press(input);
    }
}

// Writes name as a match of Human vs Com on Normal by "TEST", with rounds
// 2 and 5: Cirno against Reimu, then Aya against Yuka.
static void M_WriteReplay(const char *const name)
{
    REPLAY_FRAME frames[3] = {};
    uint8_t fps[] = { 60 };
    static REPLAY_ROUND rounds[2];
    const uint8_t characters[2][2] = { { 5, 0 }, { 10, 9 } };
    for (int32_t r = 0; r < 2; r++) {
        rounds[r] = (REPLAY_ROUND) { .fps = fps, .fps_count = 1 };
        for (int32_t side = 0; side < SIDE_COUNT; side++) {
            rounds[r].streams[side].frames = frames;
            rounds[r].streams[side].frame_count = 3;
        }
        rounds[r].streams[SIDE_P1].character = characters[r][0];
        rounds[r].streams[SIDE_P2].character = characters[r][1];
    }
    const REPLAY_FILE file = {
        .saved = 1,
        .difficulty = 1,
        .mode = 2,
        .match = 1,
        .date = "11/16",
        .name = "TEST",
        .random = { 70, 1, 2 },
        .version_letter = 'a',
        .sub_version = 0x150,
        .format_version = 30,
        .rounds = { [2] = &rounds[0], [5] = &rounds[1] },
    };
    WRITER writer;
    Writer_OpenBuffer(&writer, &g_HeapAllocator, nullptr);
    CHECK(Result_Log(Replay_Write(&writer, &file), LOG_LEVEL_ERROR));
    size_t size = 0;
    uint8_t *const data = Writer_TakeBuffer(&writer, &size);
    Result_Ignore(Writer_Close(&writer));
    MenuSetup_WriteFile(name, data, size);
    Allocator_Free(&g_HeapAllocator, data, size);
}

// Opens the replay menu from the title and waits out its first eight
// calcs.
static void M_OpenReplays(void)
{
    MenuSetup_Run(M_OPEN_FRAMES);
    CHECK(Title_IsIdle());
    M_PressTimes(m_Down, M_REPLAY_DOWNS);
    MenuSetup_Press(m_Shoot);
    CHECK(Scene_IsOpen(SCENE_REPLAYS));
    CHECK_EQ_INT(g_Menu->help, -1);
    MenuSetup_Run(8);
}

static void M_Draw(void)
{
    Ascii_Reset();
    Gfx_BeginTick((GFX_COLOR) {});
    Chain_RunDraw();
    Gfx_EndTick();
}

// Returns the line at the cursor of the list, which is lit.
static int32_t M_ListCursor(void)
{
    M_Draw();
    CHECK_EQ_INT(g_AsciiText->string_count, SAVED_REPLAY_COUNT);
    int32_t lit = -1;
    for (int32_t i = 0; i < SAVED_REPLAY_COUNT; i++) {
        if (g_AsciiText->strings[i].color == M_LIT) {
            CHECK_EQ_INT(lit, -1);
            lit = i;
        }
    }
    return lit;
}

TEST(the_list_moves_by_line_and_column_and_cancels_to_replay)
{
    MenuSetup_Start("replays");
    M_OpenReplays();
    CHECK_EQ_INT(M_ListCursor(), 0);
    MenuSetup_Press(m_Up);
    CHECK_EQ_INT(M_ListCursor(), 49);
    MenuSetup_Press(m_Right);
    CHECK_EQ_INT(M_ListCursor(), 24);
    MenuSetup_Press(m_Down);
    CHECK_EQ_INT(M_ListCursor(), 25);
    MenuSetup_Press(m_Left);
    CHECK_EQ_INT(M_ListCursor(), 0);
    MenuSetup_Tick(m_Shoot);
    CHECK_EQ_INT(g_SoundEvents->queue[0], SOUND_EFFECT_INVALID);
    MenuSetup_Tick(m_Bomb);
    CHECK_EQ_INT(g_SoundEvents->queue[0], SOUND_EFFECT_CANCEL);
    MenuSetup_Run(1);
    CHECK(!Scene_IsOpen(SCENE_REPLAYS));
    MenuSetup_Run(8);
    CHECK(Title_IsIdle());
    CHECK_EQ_INT(g_Menu->help, 3);
    MenuSetup_Stop();
}

TEST(the_list_shows_the_slots_then_the_user_files)
{
    MenuSetup_Start("replays_list");
    M_WriteReplay("replay/th9_03.rpy");
    M_WriteReplay("replay/th9_udabcd.rpy");
    M_OpenReplays();
    M_Draw();
    const ASCII_STRING *const strings = g_AsciiText->strings;
    CHECK_EQ_STR(strings[0].text, "No.01 -------- --/--/--");
    CHECK_EQ_STR(strings[2].text, "No.03     TEST    11/16");
    CHECK_EQ_INT(strings[2].color, M_DIM);
    CHECK(strings[25].pos.x == 352.0f);
    CHECK(strings[25].pos.y == 90.0f);
    CHECK_EQ_STR(strings[25].text, "abcd      TEST    11/16");
    CHECK_EQ_STR(strings[26].text, "user  -------- --/--/--");
    MenuSetup_Stop();
}

TEST(a_replay_lists_its_rounds_and_cancels_to_its_line)
{
    MenuSetup_Start("replays_rounds");
    M_WriteReplay("replay/th9_03.rpy");
    M_OpenReplays();
    M_PressTimes(m_Down, 2);
    MenuSetup_Tick(m_Shoot);
    CHECK_EQ_INT(g_SoundEvents->queue[0], SOUND_EFFECT_OK);
    M_Draw();
    // The line moves up from its place, a tenth of the way a calc.
    const ASCII_STRING *const strings = g_AsciiText->strings;
    CHECK_EQ_INT(g_AsciiText->string_count, 4);
    CHECK_EQ_STR(strings[0].text, "No.03     TEST    11/16");
    CHECK(strings[0].pos.x == 32.0f + (216.5f - 32.0f) * 0.1f);
    CHECK_EQ_STR(strings[1].text, "Human vs Com  -Normal -");
    CHECK(strings[1].pos.x == 320.0f - 23 * 4.5f);
    CHECK_EQ_STR(strings[2].text, "Cirno    vs Reimu   ");
    CHECK_EQ_INT(strings[2].color, M_LIT);
    CHECK_EQ_STR(strings[3].text, "Aya      vs Yuka    ");
    CHECK_EQ_INT(strings[3].color, M_DIM);
    // Up wraps past the empty rounds to the last one present.
    MenuSetup_Press(m_Up);
    MenuSetup_Run(7);
    M_Draw();
    CHECK_EQ_INT(strings[3].color, M_LIT);
    CHECK(strings[0].pos.x == 216.5f);
    CHECK(strings[0].pos.y == 160.0f);
    MenuSetup_Press(m_Bomb);
    CHECK_EQ_INT(M_ListCursor(), 2);
    MenuSetup_Stop();
}

TEST(ok_on_a_round_plays_it_in_the_replays_mode)
{
    MenuSetup_Start("replays_play");
    M_WriteReplay("replay/th9_03.rpy");
    M_OpenReplays();
    M_PressTimes(m_Down, 2);
    MenuSetup_Tick(m_Shoot);
    MenuSetup_Run(8);
    MenuSetup_Press(m_Shoot);
    CHECK(!Scene_IsOpen(SCENE_REPLAYS));
    CHECK(!Scene_IsOpen(SCENE_TITLE));
    CHECK(Scene_IsOpen(SCENE_GAMEPLAY));
    CHECK(g_Session->run.in_replay);
    CHECK(!g_Session->run.in_demo);
    CHECK_EQ_INT(g_Session->run.mode, SESSION_MODE_MATCH);
    // Round 2's streams set the characters.
    CHECK_EQ_INT(g_Session->run.characters[SIDE_P1], 5);
    CHECK_EQ_INT(g_Session->run.characters[SIDE_P2], 0);
    CHECK_EQ_INT(g_Session->run.difficulty, 1);
    MenuSetup_Stop();
}

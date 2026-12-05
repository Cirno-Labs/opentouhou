#include "tests/test.h"
#include "tests/th02/fakes/fake.h"
#include "tests/th02/fakes/program.h"
#include "tests/th02/fakes/scene.h"
#include "tests/th02/th02_palette.h"
#include "tests/th02/th02_session.h"
#include "tests/th02/th02_video.h"
#include "tests/th02/th02_vsync.h"
#include "th02/input.h"
#include "th02/program.h"
#include "th02/scenes/select.h"

#include "core/base/arena.h"

#include <string.h>

typedef struct {
    ARENA arena;
    uint8_t background[32];
    uint8_t portrait[32];
} FIXTURE;

static void M_Begin(FIXTURE *const fixture)
{
    Fake_Reset();
    memset(&fake_Scene, 0, sizeof(fake_Scene));
    TestVSync_Set(0, 0, 0);
    TestPalette_Zero();
    Draw_ChargerInit();
    Text_InitRam();
    memset(fixture, 0, sizeof(*fixture));
    memset(&g_Program, 0, sizeof(g_Program));
    Arena_Init(&fixture->arena, "Select test", 1024 * 1024);
    Video_Init(Arena_Allocator(&fixture->arena));
    TestVideo_Fill(0, 9);
    TestVideo_Fill(1, 6);
    Video_ShowPage(1);
    Video_SetSplit(123, 456, 789);
    Draw_ClipReset();
    Palette_Init();
    Text_ConsoleInit(&g_Program.display.console, 0xe1);
    TestSession_Set((SESSION) { .shot_type = 2, .frame = 1234 });
    SELECT_ASSETS *const assets = &fake_Assets.select;
    memset(fixture->background, 3, sizeof(fixture->background));
    memset(fixture->portrait, 10, sizeof(fixture->portrait));
    assets->background.view = (PICTURE_VIEW) { fixture->background, 16, 2 };
    for (size_t i = 0; i < 3; i++) {
        assets->portraits[i] = (PICTURE_VIEW) { fixture->portrait, 16, 2 };
    }
    CHECK(IS_OK(g_SceneSelect.begin(SCENE_TITLE)));
}

// Runs one tick after a VSync; returns whether the select started the
// game.
static bool M_Tick(const uint16_t keys)
{
    Wait_VSync();
    static INPUT_SAMPLE sample;
    memset(&sample, 0, sizeof(sample));
    sample.left = (keys & GAME_KEY_LEFT) != 0;
    sample.right = (keys & GAME_KEY_RIGHT) != 0;
    sample.shot = (keys & GAME_KEY_SHOT) != 0;
    sample.ok = (keys & GAME_KEY_OK) != 0;
    Input_Latch(&sample);
    const int requests = Fake_CallCount("Scene_Request");
    g_SceneSelect.update();
    return Fake_CallCount("Scene_Request") != requests;
}

// Runs ticks with keys held; returns how many ran before the game started.
static int M_Hold(const uint16_t keys, const int ticks)
{
    for (int i = 0; i < ticks; i++) {
        if (M_Tick(keys)) {
            return i;
        }
    }
    return ticks;
}

TEST(select_draws_the_portraits_and_fades_in_then_out)
{
    FIXTURE fixture;
    M_Begin(&fixture);
    CHECK_EQ_INT(g_Video->pages[1][0], 3);
    CHECK_EQ_INT(g_Video->pages[1][32000], 9);
    CHECK_EQ_INT(g_Video->pages[1][VIDEO_VISIBLE_SIZE], 6);
    CHECK_EQ_INT(g_Video->pages[0][VIDEO_VISIBLE_SIZE], 9);
    CHECK_EQ_INT(g_Video->pages[0][136 * 640 + 24], 10);
    CHECK_EQ_INT(g_Video->pages[0][136 * 640 + 25], 0);
    CHECK_EQ_INT(g_Video->pages[0][137 * 640 + 24], 0);
    CHECK_EQ_INT(g_Video->pages[0][137 * 640 + 25], 10);
    CHECK_EQ_INT(g_Video->pages[0][224 * 640 + 224], 10);
    CHECK_EQ_INT(g_Video->pages[0][136 * 640 + 440], 10);
    CHECK_EQ_INT(g_Session->shot_type, 1);
    CHECK_EQ_INT(g_Session->frame, 1234);
    CHECK_EQ_INT(g_Video->drawing_page, 0);
    CHECK_EQ_INT(g_Video->visible_page, 1);
    CHECK_EQ_INT(g_Video->first_lines, 123);
    CHECK_EQ_INT(g_Video->first_address, 456);
    CHECK_EQ_INT(g_Palette->tone, 0);
    CHECK_EQ_INT(g_DrawGrcg->mode, 0);
    CHECK_EQ_INT(M_Hold(GAME_KEY_SHOT, 34), 34);
    CHECK(!M_Tick(GAME_KEY_SHOT));
    CHECK_EQ_INT(g_Palette->tone, 100);
    for (size_t i = 0; i < 3; i++) {
        fake_Assets.select.portraits[i].pixels = nullptr;
    }
    CHECK_EQ_INT(M_Hold(0, 100), 17);
    CHECK_EQ_INT(g_Palette->tone, 0);
    CHECK_EQ_INT(fake_Scene.last_request, SCENE_GAMEPLAY);
    CHECK_EQ_INT(Fake_CallCount("Audio_FadeSong"), 1);
    CHECK_EQ_INT(g_Session->shot_type, 1);
    CHECK_EQ_INT(g_Session->frame, 1234);
    Arena_Free(&fixture.arena);
}

// Runs the fade in and holds right for ticks, then confirms.
static uint8_t M_HeldRight(const int ticks)
{
    FIXTURE fixture;
    M_Begin(&fixture);
    M_Hold(0, 34);
    M_Hold(GAME_KEY_RIGHT, ticks);
    M_Hold(0, 10);
    M_Tick(GAME_KEY_OK);
    CHECK(M_Hold(0, 100) < 100);
    Arena_Free(&fixture.arena);
    return g_Session->shot_type;
}

// A held direction moves, animates for 7 frames, then waits 30 more.
TEST(held_direction_repeats_after_thirty_waits)
{
    CHECK_EQ_INT(M_HeldRight(37), 2);
    CHECK_EQ_INT(M_HeldRight(38), 0);
}

TEST(a_session_at_the_ending_stage_starts_the_ending)
{
    FIXTURE fixture;
    M_Begin(&fixture);
    TestSession_Set((SESSION) {
        .shot_type = g_Session->shot_type,
        .frame = g_Session->frame,
        .stage = STAGE_ENDING,
    });
    M_Hold(0, 35);
    M_Tick(GAME_KEY_OK);
    CHECK(M_Hold(0, 100) < 100);
    CHECK_EQ_INT(fake_Scene.last_request, SCENE_ENDING);
    Arena_Free(&fixture.arena);
}

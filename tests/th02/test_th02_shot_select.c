#include "tests/test.h"
#include "tests/th02/th02_palette.h"
#include "th02/screens/shot_select.h"

#include "core/base/arena.h"

#include <string.h>

typedef struct {
    ARENA arena;
    SESSION session;
    SHOT_SELECT_ASSETS assets;
    uint8_t background[32];
    uint8_t portrait[32];
} FIXTURE;

static void M_Begin(FIXTURE *const fixture)
{
    TestPalette_Zero();
    Draw_ChargerInit();
    memset(fixture, 0, sizeof(*fixture));
    Arena_Init(&fixture->arena, "Shot select test", 1024 * 1024);
    Video_Init(Arena_Allocator(&fixture->arena));
    memset(g_Video->pages[0], 9, VIDEO_PAGE_SIZE);
    memset(g_Video->pages[1], 6, VIDEO_PAGE_SIZE);
    Video_ShowPage(1);
    Video_SetSplit(123, 456, 789);
    Draw_ClipReset();
    Palette_Init();
    fixture->session.shot_type = 2;
    fixture->session.frame = 1234;
    memset(fixture->background, 3, sizeof(fixture->background));
    memset(fixture->portrait, 10, sizeof(fixture->portrait));
    fixture->assets.background.view =
        (TITLE_FLASH_IMAGE) { fixture->background, 16, 2 };
    for (size_t i = 0; i < 3; i++) {
        fixture->assets.portraits[i] =
            (TITLE_FLASH_IMAGE) { fixture->portrait, 16, 2 };
    }
    const bool cleared[3] = {};
    ShotSelect_Begin(&fixture->session, &fixture->assets, cleared);
}

static int M_Fade(void)
{
    int edges = 0;
    do {
        edges++;
    } while (!ShotSelect_VSync() && edges < 100);
    return edges;
}

static SHOT_SELECT_EVENTS M_Loop(const uint16_t keys, int *const frames)
{
    SHOT_SELECT_EVENTS events = ShotSelect_Update(keys);
    *frames = 0;
    while (events.wait == SHOT_SELECT_FRAME && *frames < 16) {
        (*frames)++;
        events = ShotSelect_Update((uint16_t)~keys);
    }
    return events;
}

TEST(shot_init_keeps_clean_background_page_and_darkens_alternate_portrait_dots)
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
    CHECK_EQ_INT(fixture.session.shot_type, 1);
    CHECK_EQ_INT(fixture.session.frame, 1234);
    CHECK_EQ_INT(g_Video->drawing_page, 0);
    CHECK_EQ_INT(g_Video->visible_page, 1);
    CHECK_EQ_INT(g_Video->first_lines, 123);
    CHECK_EQ_INT(g_Video->first_address, 456);
    CHECK_EQ_INT(g_Palette->tone, 0);
    CHECK_EQ_INT(g_DrawGrcg->mode, 0);
    CHECK_EQ_INT(M_Fade(), 35);
    CHECK_EQ_INT(g_Palette->tone, 100);
    CHECK(ShotSelect_VSync());
    for (size_t i = 0; i < 3; i++) {
        fixture.assets.portraits[i].pixels = nullptr;
    }
    ShotSelect_BeginFadeOut();
    CHECK_EQ_INT(M_Fade(), 18);
    CHECK_EQ_INT(g_Palette->tone, 0);
    CHECK(ShotSelect_VSync());
    Arena_Free(&fixture.arena);
}

TEST(shot_confirmation_is_immediate_and_completion_requests_are_not_repeated)
{
    FIXTURE fixture;
    M_Begin(&fixture);
    M_Fade();
    ShotSelect_BeginInput();
    const SHOT_SELECT_EVENTS events = ShotSelect_Update(GAME_KEY_SHOT);
    CHECK_EQ_INT(events.wait, SHOT_SELECT_FADE_OUT);
    CHECK_EQ_INT(events.release_images, 7);
    CHECK_EQ_INT(fixture.session.shot_type, 1);
    CHECK_EQ_INT(fixture.session.frame, 1234);
    const SHOT_SELECT_EVENTS done_events = ShotSelect_Update(GAME_KEY_RIGHT);
    CHECK_EQ_INT(done_events.wait, SHOT_SELECT_COMPLETE);
    CHECK_EQ_INT(done_events.release_images, 0);
    Arena_Free(&fixture.arena);
}

TEST(shot_held_direction_repeats_after_thirty_loop_waits)
{
    FIXTURE fixture;
    M_Begin(&fixture);
    M_Fade();
    ShotSelect_BeginInput();
    int frames;
    for (int i = 0; i < 32; i++) {
        const SHOT_SELECT_EVENTS events = M_Loop(GAME_KEY_RIGHT, &frames);
        CHECK_EQ_INT(events.wait, SHOT_SELECT_INPUT);
        CHECK_EQ_INT(frames, i == 0 || i == 31 ? 7 : 1);
    }
    CHECK_EQ_INT(fixture.session.shot_type, 1);
    CHECK_EQ_INT(M_Loop(0, &frames).wait, SHOT_SELECT_INPUT);
    CHECK_EQ_INT(ShotSelect_Update(GAME_KEY_OK).wait, SHOT_SELECT_FADE_OUT);
    CHECK_EQ_INT(fixture.session.shot_type, 0);
    Arena_Free(&fixture.arena);
}

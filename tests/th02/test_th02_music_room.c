#include "tests/test.h"
#include "tests/th02/fakes/fake.h"
#include "tests/th02/fakes/scene.h"
#include "tests/th02/th02_init.h"
#include "tests/th02/th02_palette.h"
#include "tests/th02/th02_video.h"
#include "tests/th02/th02_vsync.h"
#include "th02/audio.h"
#include "th02/input.h"
#include "th02/program.h"
#include "th02/scenes/music_room.h"

#include <stdlib.h>
#include <string.h>

typedef struct {
    uint8_t background[VIDEO_VISIBLE_SIZE];
    uint8_t menu_pixels[VIDEO_VISIBLE_SIZE];
    uint16_t rows[16];
    DRAW_TEXT_GLYPH glyph;
} FIXTURE;

static void M_Sense(const uint16_t keys)
{
    static INPUT_SAMPLE sample;
    memset(&sample, 0, sizeof(sample));
    sample.up = (keys & GAME_KEY_UP) != 0;
    sample.down = (keys & GAME_KEY_DOWN) != 0;
    sample.shot = (keys & GAME_KEY_SHOT) != 0;
    sample.cancel = (keys & GAME_KEY_CANCEL) != 0;
    sample.ok = (keys & GAME_KEY_OK) != 0;
    sample.q = (keys & GAME_KEY_Q) != 0;
    Input_Latch(&sample);
}

// Begins the room with keys held, as the title hands over.
static void M_Enter(const uint16_t keys)
{
    M_Sense(keys);
    CHECK(IS_OK(g_SceneMusicRoom.begin(SCENE_TITLE)));
}

// Runs one frame after a VSync; returns whether the room handed back to
// the title.
static bool M_Frame(const uint16_t keys)
{
    Wait_VSync();
    M_Sense(keys);
    const int requests = Fake_CallCount("Scene_Request");
    g_SceneMusicRoom.update();
    return Fake_CallCount("Scene_Request") != requests
        && fake_Scene.last_request == SCENE_TITLE;
}

static int M_SongCalls(void)
{
    return Fake_CallCount("Audio_LoadSong") + Fake_CallCount("Audio_StartSong");
}

static FIXTURE *M_Init(void)
{
    TestPalette_Zero();
    Fake_Reset();
    memset(&fake_Scene, 0, sizeof(fake_Scene));
    TestVSync_Set(0, 0, 0);
    FIXTURE *const fixture = calloc(1, sizeof(*fixture));
    CHECK(fixture != nullptr);
    TestVideo_Init();
    for (int page = 0; page < 2; page++) {
        TestVideo_Fill((uint8_t)page, 6);
    }
    Video_SetSplit(123, 41, 82);
    Draw_ClipReset();
    Draw_ChargerInit();
    Palette_Init();
    // Without files, the init clears the room and fails to load it.
    TestInit_Begin();
    CHECK(!Result_Ignore(g_SceneMusicRoom.init()));
    MUSIC_ROOM_ASSETS *const assets = &g_Program.assets.music_room;
    MENU_ASSETS *const menu = &g_Program.assets.title.menu;
    memset(assets, 0, sizeof(*assets));
    memset(menu, 0, sizeof(*menu));
    memset(fixture->background, 2, sizeof(fixture->background));
    memset(fixture->menu_pixels, 4, sizeof(fixture->menu_pixels));
    assets->background.view = (PICTURE_VIEW) { fixture->background, 640, 400 };
    menu->background.view = (PICTURE_VIEW) { fixture->menu_pixels, 640, 400 };
    for (int i = 0; i < 16; i++) {
        fixture->rows[i] = 0x8000;
        assets->background.palette[i] = (GFX_COLOR) { i * 17, 0, 0, 255 };
        menu->background.palette[i] = menu->palette[i] =
            (GFX_COLOR) { 0, i * 17, 0, 255 };
    }
    fixture->glyph = (DRAW_TEXT_GLYPH) { fixture->rows, false };
    for (int i = 0; i <= MUSIC_ROOM_QUIT; i++) {
        assets->choices[i].glyphs = &fixture->glyph;
        assets->choices[i].count = 1;
    }
    for (int line = 0; line < 2; line++) {
        assets->comments[0][line].glyphs = &fixture->glyph;
        assets->comments[0][line].count = 1;
    }
    return fixture;
}

static void M_Free(FIXTURE *const fixture)
{
    TestInit_End();
    TestVideo_Free();
    free(fixture);
}

static void M_Hidden(void)
{
    for (int page = 0; page < 2; page++) {
        for (size_t i = VIDEO_VISIBLE_SIZE; i < VIDEO_PAGE_SIZE; i++) {
            CHECK_EQ_INT(g_Video->pages[page][i], 6);
        }
    }
    CHECK_EQ_INT(g_Video->first_lines, 123);
    CHECK_EQ_INT(g_Video->first_address, 41);
    CHECK_EQ_INT(g_Video->second_address, 82);
}

// The first frame draws the polygons on page 0 and shows page 1.
TEST(begin_composes_the_room_and_quit_restores_the_menu)
{
    FIXTURE *const fixture = M_Init();
    M_Enter(GAME_KEY_UP);
    CHECK_EQ_INT(g_Video->drawing_page, 0);
    CHECK_EQ_INT(g_Video->visible_page, 1);
    CHECK_EQ_INT(g_Palette->tone, 100);
    CHECK_EQ_INT(g_Video->palette[15].red, 255);
    CHECK_EQ_INT(g_Video->pages[1][96 * 640 + 16], 15);
    CHECK_EQ_INT(g_Video->pages[1][112 * 640 + 16], 3);
    CHECK_EQ_INT(g_Video->pages[1][64 * 640 + 160], 15);
    CHECK_EQ_INT(g_Video->pages[1][80 * 640 + 304], 13);
    CHECK_EQ_INT(g_Video->pages[1][0], 2);
    M_Hidden();
    CHECK(!M_Frame(0));
    CHECK(!M_Frame(GAME_KEY_UP));
    CHECK(!M_Frame(0));
    CHECK(!M_Frame(GAME_KEY_OK));
    CHECK(M_Frame(0));
    CHECK_EQ_INT(M_SongCalls(), 0);
    CHECK_EQ_INT(g_Video->drawing_page, 0);
    CHECK_EQ_INT(g_Video->visible_page, 0);
    CHECK_EQ_INT(g_Video->palette[15].green, 255);
    CHECK_EQ_INT(g_Video->palette[15].red, 0);
    CHECK_EQ_INT(g_DrawGrcg->mode, 0);
    for (int i = 0; i < 4; i++) {
        CHECK_EQ_INT(g_DrawGrcg->tiles[i], 0);
    }
    for (int page = 0; page < 2; page++) {
        for (size_t i = 0; i < VIDEO_VISIBLE_SIZE; i++) {
            CHECK_EQ_INT(g_Video->pages[page][i], 4);
        }
    }
    M_Hidden();
    M_Free(fixture);
}

TEST(play_loads_the_song_twice_before_playing_it)
{
    FIXTURE *const fixture = M_Init();
    M_Enter(0);
    M_Frame(GAME_KEY_DOWN);
    M_Frame(0);
    CHECK(!M_Frame(GAME_KEY_OK));
    CHECK_EQ_INT(Fake_CallCount("Audio_LoadSong"), 2);
    CHECK_EQ_INT(Fake_GetReturn("Audio_LoadSong:song", -1), MUSIC_STAGE0);
    CHECK_EQ_STR(Fake_CallAt(2), "Audio_StartSong");
    M_Frame(0);
    CHECK_EQ_INT(M_SongCalls(), 3);
    M_Free(fixture);
}

TEST(play_and_cancel_finish_the_frame_before_waiting_for_release)
{
    FIXTURE *const fixture = M_Init();
    M_Enter(0);
    CHECK(!M_Frame(GAME_KEY_SHOT | GAME_KEY_CANCEL));
    CHECK(M_Frame(0));
    CHECK_EQ_INT(M_SongCalls(), 3);
    M_Free(fixture);
}

TEST(new_cancel_during_a_play_wait_does_not_replace_the_original_mask)
{
    FIXTURE *const fixture = M_Init();
    M_Enter(0);
    M_Frame(GAME_KEY_SHOT);
    CHECK(!M_Frame(GAME_KEY_CANCEL));
    M_Frame(0);
    CHECK(!M_Frame(GAME_KEY_CANCEL));
    CHECK(M_Frame(0));
    M_Free(fixture);
}

TEST(quit_selection_never_loads_a_song_and_waits_for_release)
{
    FIXTURE *const fixture = M_Init();
    M_Enter(0);
    M_Frame(GAME_KEY_UP);
    M_Frame(0);
    CHECK(!M_Frame(GAME_KEY_OK));
    CHECK(!M_Frame(GAME_KEY_SHOT));
    CHECK(M_Frame(0));
    CHECK_EQ_INT(M_SongCalls(), 0);
    M_Free(fixture);
}

TEST(playing_track_is_kept_across_visits)
{
    FIXTURE *const fixture = M_Init();
    M_Enter(0);
    M_Frame(GAME_KEY_DOWN);
    M_Frame(0);
    M_Frame(GAME_KEY_OK);
    M_Frame(0);
    CHECK(!M_Frame(GAME_KEY_CANCEL));
    CHECK(M_Frame(0));
    Fake_Reset();
    M_Enter(GAME_KEY_OK);
    M_Frame(0);
    CHECK(!M_Frame(GAME_KEY_OK));
    CHECK_EQ_INT(Fake_GetReturn("Audio_LoadSong:song", -1), MUSIC_STAGE0);
    M_Free(fixture);
}

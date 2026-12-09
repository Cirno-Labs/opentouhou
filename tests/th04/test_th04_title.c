#include "tests/test.h"
#include "tests/th04/fakes/program.h"
#include "tests/th04/fakes/scene.h"
#include "tests/th04/th04_session.h"
#include "th04/audio.h"
#include "th04/display/video.h"
#include "th04/high_scores.h"
#include "th04/input.h"
#include "th04/scenes/main_menu.h"
#include "th04/scenes/title.h"
#include "th04/session.h"
#include "th04/settings.h"
#include "th04/wait.h"

#include "core/base/arena.h"
#include "pc98/zun/palette.h"

static HIGH_SCORES m_Scores;

const HIGH_SCORES *const g_HighScores = &m_Scores;

static unsigned m_Stops;
static unsigned m_Loads;
static unsigned m_Starts;
static unsigned m_Edge;
static bool m_FailSong;
static unsigned m_Scans;
static ARENA m_Arena;

void HighScores_ReadClearData(void)
{
    m_Scans++;
}

RESULT Audio_Configure(const SETTINGS *const settings)
{
    return OK;
}

void Audio_ForceEffect(const AUDIO_EFFECT id)
{
}

void Audio_StopSong(void)
{
    CHECK_EQ_INT(m_Edge, 0);
    m_Stops++;
}

RESULT Audio_LoadSong(const MUSIC_ID song)
{
    CHECK_EQ_INT(song, MUSIC_OP);
    CHECK_EQ_INT(m_Edge, 97);
    CHECK_EQ_INT(g_Palette->tone, 200);
    CHECK_EQ_INT(g_Video->drawing_page, 0);
    CHECK_EQ_INT(g_Video->visible_page, 0);
    CHECK_EQ_INT(m_Starts, 0);
    m_Loads++;
    FAIL_IF(m_FailSong, "Synthetic title song failure");
    return OK;
}

void Audio_StartSong(void)
{
    CHECK_EQ_INT(m_Edge, 97);
    CHECK_EQ_INT(m_Loads, 1);
    CHECK_EQ_INT(g_Palette->tone, 200);
    m_Starts++;
}

static void M_Bank(
    SPRITE_BANK *const bank, const uint16_t width, const uint16_t count,
    const CDG_LAYOUT layout)
{
    bank->width = width;
    bank->height = 16;
    bank->count = count;
    bank->layout = layout;
    const size_t size = (size_t)width * 16 * count;
    SPRITE_PIXEL *const pixels =
        Arena_AllocArrZ(&m_Arena, size, sizeof(*pixels));
    bank->pixels = pixels;
}

static void M_Load(TITLE_ASSETS *const assets, const uint8_t demo)
{
    memset(assets, 0, sizeof(*assets));
    Arena_Create(&m_Arena, "title fixture", 2 * 1024 * 1024);
    for (size_t cel = 0; cel < 6; cel++) {
        PI_IMAGE *const slide = &assets->slides[cel];
        slide->width = 640;
        slide->height = 108;
        uint8_t *const pixels = Arena_Alloc(&m_Arena, 640 * 108);
        memset(pixels, cel + 1, 640 * 108);
        slide->pixels = pixels;
        for (size_t color = 0; color < 16; color++) {
            slide->palette[color] = (GFX_COLOR) {
                color * 17,
                (15 - color) * 17,
                255,
                255,
            };
        }
    }
    assets->background.width = 640;
    assets->background.height = 400;
    uint8_t *const background = Arena_Alloc(&m_Arena, VIDEO_VISIBLE_SIZE);
    for (size_t i = 0; i < VIDEO_VISIBLE_SIZE; i++) {
        background[i] = i % 16;
    }
    assets->background.pixels = background;
    for (size_t color = 0; color < 16; color++) {
        assets->background.palette[color] = (GFX_COLOR) {
            (15 - color) * 17,
            color * 17,
            255,
            255,
        };
    }
    memset(&fake_Assets, 0, sizeof(fake_Assets));
    MAIN_MENU_ASSETS *const menu = &fake_Assets.opening.menu;
    M_Bank(&menu->numerals, 96, 10, CDG_ALPHA);
    M_Bank(&menu->labels, 96, 25, CDG_ALPHA);
    M_Bank(&menu->cursors, 32, 2, CDG_ALPHA_COLORS);
    fake_Assets.opening.title = *assets;
    memset(&fake_Scene, 0, sizeof(fake_Scene));
    memset(&m_Scores, 0, sizeof(m_Scores));
    m_Stops = m_Loads = m_Starts = m_Edge = m_Scans = 0;
    m_FailSong = false;
    Session_Init(g_Settings);
    TestSession_Edit()->demo = demo;
    Input_Clear();
    Video_Init(&g_HeapAllocator);
    Palette_Init(Video_SetDac);
    Menu_Init(&g_MainMenu);
    Wait_BeginApplication();
    Wait_BeginProgram();
    CHECK(Result_Ignore(g_SceneTitle.begin(SCENE_OPENING)));
}

static void M_End(void)
{
    g_SceneTitle.end(SCENE_NONE);
    g_SceneTitle.end(SCENE_NONE);
    Video_Shutdown();
    Arena_Free(&m_Arena);
}

// Runs one update without input; returns whether the main menu is open.
static bool M_Update(void)
{
    const INPUT_SAMPLE sample = {};
    Input_Store(&sample);
    g_SceneTitle.update();
    CHECK_EQ_INT(fake_Scene.notifies, 0);
    return m_Scans == 1;
}

// Runs one update; returns whether the title shut the program down.
static bool M_Failed(void)
{
    const INPUT_SAMPLE sample = {};
    Input_Store(&sample);
    fake_Scene.notifies = 0;
    g_SceneTitle.update();
    return fake_Scene.notifies == 1 && fake_Scene.event == SCENE_EVENT_SHUTDOWN;
}

TEST(title_preserves_slide_waits_palette_reveals_and_demo_music)
{
    for (unsigned demo = 0; demo < 2; demo++) {
        TITLE_ASSETS assets;
        M_Load(&assets, (uint8_t)demo);
        CHECK_EQ_INT(m_Stops, demo == 0 ? 1 : 0);
        CHECK_EQ_INT(g_Video->drawing_page, 0);
        CHECK_EQ_INT(g_Palette->tone, 0);
        CHECK_EQ_INT(g_Video->pages[0][38 * 640], 15);
        CHECK_EQ_INT(g_Video->pages[1][38 * 640], 15);
        CHECK(!M_Update());
        for (m_Edge = 1; m_Edge <= 175; m_Edge++) {
            Wait_VSync();
            CHECK_EQ_INT(M_Update(), m_Edge == 175);
            if (m_Edge < 69) {
                CHECK_EQ_INT(g_Palette->tone, ((m_Edge - 1) / 4) * 6);
                CHECK_EQ_INT(g_Video->pages[0][38 * 640], 15);
                CHECK_EQ_INT(g_Video->pages[1][38 * 640], 15);
            } else if (m_Edge < 97) {
                const unsigned frame = m_Edge - 69;
                const unsigned cel = frame < 24 ? frame / 4 + 1 : 6;
                CHECK_EQ_INT(g_Palette->tone, 100 + 2 * frame);
                CHECK_EQ_INT(g_Video->visible_page, cel % 2);
                CHECK_EQ_INT(g_Video->drawing_page, 1 - cel % 2);
                CHECK_EQ_INT(g_Video->pages[cel % 2][38 * 640], cel);
                CHECK_EQ_INT(g_Video->pages[cel % 2][37 * 640], 15);
                CHECK_EQ_INT(m_Loads, 0);
            } else {
                CHECK_EQ_INT(m_Loads, demo == 0 ? 1 : 0);
                CHECK_EQ_INT(m_Starts, m_Loads);
                CHECK_EQ_INT(g_Palette->tone, 100);
                const uint8_t *const background = assets.background.pixels;
                const bool menu = m_Edge == 175;
                const int first =
                    memcmp(g_Video->pages[0], background, VIDEO_VISIBLE_SIZE);
                const int second =
                    memcmp(g_Video->pages[1], background, VIDEO_VISIBLE_SIZE);
                CHECK(menu || (first == 0 && second == 0));
                CHECK_EQ_INT(g_Video->visible_page, 0);
                CHECK_EQ_INT(g_Video->drawing_page, 0);
                if (m_Edge < 112) {
                    CHECK_EQ_INT(
                        g_Palette->colors[0][0], 240 - (m_Edge - 97) * 16);
                    CHECK_EQ_INT(g_Palette->colors[1][0], 255);
                } else if (m_Edge < 175) {
                    const unsigned white = 252 - (m_Edge - 112) * 4;
                    CHECK_EQ_INT(g_Palette->colors[0][0], 16);
                    CHECK_EQ_INT(g_Palette->colors[15][0], white);
                    CHECK_EQ_INT(g_Palette->colors[1][2], 255);
                    CHECK_EQ_INT(g_Palette->colors[15][1], 255);
                } else {
                    for (size_t color = 0; color < 16; color++) {
                        CHECK_EQ_INT(
                            g_Palette->colors[color][0],
                            assets.background.palette[color].red);
                        CHECK_EQ_INT(
                            g_Palette->colors[color][1],
                            assets.background.palette[color].green);
                        CHECK_EQ_INT(
                            g_Palette->colors[color][2],
                            assets.background.palette[color].blue);
                    }
                }
            }
            const PALETTE_STATE before = *g_Palette;
            const uint16_t count = g_WaitVSync->count1;
            CHECK_EQ_INT(M_Update(), m_Edge == 175);
            CHECK(memcmp(&before, g_Palette, sizeof(before)) == 0);
            CHECK_EQ_INT(g_WaitVSync->count1, count);
        }
        CHECK_EQ_INT(m_Scans, 1);
        M_End();
    }
}

TEST(failed_title_song_load_stops_before_background_and_shuts_down)
{
    TITLE_ASSETS assets;
    M_Load(&assets, 0);
    m_FailSong = true;
    for (m_Edge = 1; m_Edge < 97; m_Edge++) {
        Wait_VSync();
        CHECK(!M_Update());
    }
    Wait_VSync();
    CHECK(M_Failed());
    CHECK_EQ_INT(m_Loads, 1);
    CHECK_EQ_INT(m_Starts, 0);
    CHECK_EQ_INT(g_Palette->tone, 200);
    CHECK_EQ_INT(g_Video->pages[0][38 * 640], 6);
    CHECK_EQ_INT(g_Video->pages[1][38 * 640], 5);
    CHECK(M_Failed());
    CHECK_EQ_INT(m_Loads, 1);
    CHECK_EQ_INT(m_Scans, 0);
    M_End();
    M_Load(&assets, 1);
    CHECK(!M_Update());
    M_End();
}

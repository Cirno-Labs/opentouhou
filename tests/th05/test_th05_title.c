#include "tests/test.h"
#include "tests/th05/fakes/program.h"
#include "tests/th05/fakes/scene.h"
#include "tests/th05/th05_session.h"
#include "th05/audio.h"
#include "th05/display/video.h"
#include "th05/high_scores.h"
#include "th05/input.h"
#include "th05/main_menu.h"
#include "th05/scenes/title.h"
#include "th05/session.h"
#include "th05/settings.h"
#include "th05/wait.h"

#include "core/base/arena.h"
#include "pc98/zun/palette.h"

static HIGH_SCORES m_Scores;

const HIGH_SCORES *const g_HighScores = &m_Scores;

static unsigned m_Stops;
static unsigned m_Loads;
static unsigned m_Starts;
static unsigned m_Edge;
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

void Audio_FadeSong(const int8_t speed)
{
}

void Audio_StopSong(void)
{
    CHECK_EQ_INT(m_Edge, 0);
    m_Stops++;
}

void Audio_LoadSong(const MUSIC_ID song)
{
    CHECK_EQ_INT(song, MUSIC_OP);
    CHECK_EQ_INT(m_Edge, 64);
    CHECK_EQ_INT(g_Palette->tone, 99);
    CHECK_EQ_INT(m_Starts, 0);
    m_Loads++;
}

void Audio_StartSong(void)
{
    CHECK_EQ_INT(m_Edge, 64);
    CHECK_EQ_INT(m_Loads, 1);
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
    for (size_t cel = 0; cel < 8; cel++) {
        PI_IMAGE *const slide = &assets->slides[cel];
        slide->width = 640;
        slide->height = 122;
        uint8_t *const pixels = Arena_Alloc(&m_Arena, 640 * 122);
        memset(pixels, cel + 2, 640 * 122);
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
    Session_Init();
    TestSession_Edit()->demo = demo;
    Input_Clear();
    Video_Init(&g_HeapAllocator);
    Palette_Bind(Video_SetDac);
    Menu_SetStrategy(&g_MainMenu);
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

TEST(title_rolls_cels_fades_in_the_background_and_starts_op_music)
{
    for (unsigned demo = 0; demo < 2; demo++) {
        TITLE_ASSETS assets;
        M_Load(&assets, (uint8_t)demo);
        CHECK_EQ_INT(m_Stops, demo == 0 ? 1 : 0);
        CHECK_EQ_INT(g_Palette->tone, 0);
        CHECK_EQ_INT(g_Video->drawing_page, 0);
        CHECK_EQ_INT(g_Video->visible_page, 0);
        CHECK_EQ_INT(g_Video->pages[0][277 * 640], 1);
        CHECK_EQ_INT(g_Video->pages[0][278 * 640], 2);
        CHECK_EQ_INT(g_Video->pages[1][278 * 640], 1);
        CHECK(!M_Update());
        for (m_Edge = 1; m_Edge <= 96; m_Edge++) {
            Wait_VSync();
            CHECK_EQ_INT(M_Update(), m_Edge == 96);
            if (m_Edge < 64) {
                const uint8_t page = m_Edge % 2;
                const uint8_t cel = (uint8_t)(m_Edge / 8);
                CHECK_EQ_INT(g_Palette->tone, 35 + m_Edge);
                CHECK_EQ_INT(g_Video->drawing_page, page);
                CHECK_EQ_INT(g_Video->visible_page, 1 - page);
                if (m_Edge % 8 <= 1) {
                    CHECK_EQ_INT(g_Video->pages[page][278 * 640], cel + 2);
                    CHECK_EQ_INT(
                        g_Palette->colors[1][0],
                        assets.slides[cel].palette[1].red);
                }
                CHECK_EQ_INT(m_Loads, 0);
            } else if (m_Edge < 96) {
                CHECK_EQ_INT(g_Palette->tone, 99);
                CHECK_EQ_INT(m_Loads, demo == 0 ? 1 : 0);
                CHECK_EQ_INT(m_Starts, m_Loads);
                CHECK_EQ_INT(m_Scans, 0);
            } else {
                CHECK_EQ_INT(g_Video->visible_page, 0);
                const uint8_t *const background = assets.background.pixels;
                CHECK_EQ_INT(g_Video->pages[0][17], background[17]);
                CHECK_EQ_INT(g_Video->pages[1][17], background[17]);
                for (size_t color = 0; color < 16; color++) {
                    CHECK_EQ_INT(
                        g_Palette->colors[color][0],
                        assets.background.palette[color].red);
                }
            }
            const PALETTE_STATE before = *g_Palette;
            const uint16_t count = g_WaitVSync->count1;
            CHECK_EQ_INT(M_Update(), m_Edge == 96);
            CHECK(memcmp(&before, g_Palette, sizeof(before)) == 0);
            CHECK_EQ_INT(g_WaitVSync->count1, count);
        }
        CHECK_EQ_INT(m_Scans, 1);
        M_End();
    }
}

// Steps one VSync on sample and updates; returns the notifies so far.
static unsigned M_StepMenu(const INPUT_SAMPLE sample)
{
    Input_Store(&sample);
    Wait_VSync();
    g_SceneTitle.update();
    return fake_Scene.notifies;
}

TEST(game_opens_the_selection_and_holds_the_menu_until_it_closes)
{
    TITLE_ASSETS assets;
    M_Load(&assets, 0);
    for (m_Edge = 1; m_Edge <= 96; m_Edge++) {
        Wait_VSync();
        M_Update();
    }
    for (unsigned i = 0; i < 4; i++) {
        M_StepMenu((INPUT_SAMPLE) {});
    }
    for (unsigned i = 0; i < 8 && fake_Scene.notifies == 0; i++) {
        M_StepMenu((INPUT_SAMPLE) { .ok = true });
    }
    CHECK_EQ_INT(fake_Scene.notifies, 1);
    CHECK_EQ_INT(fake_Scene.event, SCENE_EVENT_OPEN_SELECT);
    CHECK_EQ_INT(g_Session->stage, STAGE_ONE);
    CHECK_EQ_INT(g_Session->end_sequence, END_SEQUENCE_SCORE);
    fake_Scene.top = SCENE_SELECT;
    const uint16_t seed = (uint16_t)g_Session->seed;
    for (unsigned i = 0; i < 4; i++) {
        CHECK_EQ_INT(M_StepMenu((INPUT_SAMPLE) {}), 1);
    }
    CHECK_EQ_INT(g_Session->seed, seed);
    fake_Scene.top = SCENE_NONE;
    for (unsigned i = 0; i < 4; i++) {
        CHECK_EQ_INT(M_StepMenu((INPUT_SAMPLE) {}), 1);
    }
    CHECK(g_Session->seed != seed);
    M_End();
}

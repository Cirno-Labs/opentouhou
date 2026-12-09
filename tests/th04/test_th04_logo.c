#include "tests/test.h"
#include "tests/th04/fakes/program.h"
#include "tests/th04/fakes/scene.h"
#include "tests/th04/th04_wait.h"
#include "th04/audio.h"
#include "th04/display/video.h"
#include "th04/input.h"
#include "th04/scenes/logo.h"
#include "th04/session.h"
#include "th04/settings.h"
#include "th04/wait.h"

#include "pc98/zun/palette.h"
#include "pc98/zun/random.h"

static AUDIO m_Audio;

bool Audio_IsMusicOn(void)
{
    return m_Audio.music != MUSIC_OFF;
}

bool Audio_AreEffectsOn(void)
{
    return m_Audio.effects != EFFECTS_OFF;
}

static uint16_t m_Measure;
static unsigned m_Queries;
static unsigned m_Loads;
static unsigned m_Starts;
static unsigned m_Effects;
static unsigned m_Updates;
static bool m_FailSong;

RESULT Audio_LoadSong(const MUSIC_ID song)
{
    CHECK_EQ_INT(song, MUSIC_LOGO);
    CHECK_EQ_INT(g_Palette->tone, 0);
    CHECK_EQ_INT(g_Palette->colors[0][0], 0);
    CHECK_EQ_INT(g_Palette->colors[15][0], 255);
    CHECK_EQ_INT(g_Video->drawing_page, 0);
    m_Loads++;
    FAIL_IF(m_FailSong, "Synthetic logo song failure");
    return OK;
}

void Audio_StartSong(void)
{
    CHECK_EQ_INT(m_Loads, 1);
    m_Starts++;
}

uint16_t Audio_GetSongMeasure(void)
{
    CHECK(m_Audio.music != MUSIC_OFF);
    m_Queries++;
    return m_Measure;
}

void Audio_PlayEffect(const AUDIO_EFFECT id)
{
    CHECK_EQ_INT(id, 15);
    m_Effects++;
}

void Audio_UpdateEffects(void)
{
    m_Updates++;
}

static RESULT M_BeginLogo(const LOGO2_ASSETS *const assets)
{
    memset(&fake_Scene, 0, sizeof(fake_Scene));
    fake_Assets.opening.logo = *assets;
    return g_SceneLogo.begin(SCENE_OPENING);
}

// Runs one update on sample; returns whether the logo closed.
static bool M_UpdateLogo(const INPUT_SAMPLE *const sample)
{
    Input_Store(sample);
    g_SceneLogo.update();
    const bool done =
        fake_Scene.notifies > 0 && fake_Scene.event == SCENE_EVENT_DONE;
    CHECK_EQ_INT(g_Session->logo_shown, done);
    return done;
}

static void M_EndLogo(void)
{
    g_SceneLogo.end(SCENE_NONE);
}

static void M_Load(LOGO2_ASSETS *const assets)
{
    static const int32_t counts[] = { 3, 7, 5, 5 };
    memset(assets, 0, sizeof(*assets));
    assets->picture.width = 640;
    assets->picture.height = 400;
    assets->picture.pixels = Mem_Alloc(VIDEO_VISIBLE_SIZE);
    memset(assets->picture.pixels, 4, VIDEO_VISIBLE_SIZE);
    for (size_t color = 0; color < 16; color++) {
        assets->picture.palette[color] = (GFX_COLOR) {
            color * 17,
            (15 - color) * 17,
            255,
            255,
        };
    }
    unsigned pattern = 0;
    for (size_t i = 0; i < 4; i++) {
        BFNT *const bank = &assets->fireworks[i];
        bank->width = bank->height = 16;
        bank->count = counts[i];
        bank->bits_per_pixel = 4;
        bank->has_palette = true;
        uint8_t *const pixels = Mem_Alloc(counts[i] * 256);
        memset(pixels, 0, counts[i] * 256);
        for (int32_t image = 0; image < counts[i]; image++) {
            pixels[image * 256] = pattern++ % 15 + 1;
        }
        bank->pixels = pixels;
        for (size_t color = 0; color < 16; color++) {
            bank->palette[color] = (GFX_COLOR) {
                200 + i,
                100 + i,
                50 + i,
                255,
            };
        }
    }
    m_Audio.music = MUSIC_FM86;
    m_Measure = 0;
    m_Queries = m_Loads = m_Starts = m_Effects = m_Updates = 0;
    m_FailSong = false;
    Video_Init(&g_HeapAllocator);
    Palette_Init(Video_SetDac);
    Wait_BeginApplication();
    Wait_BeginProgram();
    Random_Init(RANDOM_RING_END_CURSOR);
    Session_Init(g_Settings);
    Random_Reset();
}

static void M_End(LOGO2_ASSETS *const assets)
{
    M_EndLogo();
    M_EndLogo();
    Video_Shutdown();
    Mem_Free(assets->picture.pixels);
    for (size_t i = 0; i < 4; i++) {
        Allocator_Free(
            &g_HeapAllocator, (void *)assets->fireworks[i].pixels,
            assets->fireworks[i].count * 256);
    }
}

TEST(measure_wait_retains_input_and_inherited_counter_until_ready)
{
    LOGO2_ASSETS assets;
    M_Load(&assets);
    Input_Keep(&(INPUT_FRAME) { .actions = GAME_KEY_QUIT, .focus = true });
    INPUT_SAMPLE sample = {};
    TestWait_SetCount1(9);
    CHECK(Result_Ignore(M_BeginLogo(&assets)));
    CHECK_EQ_INT(m_Loads, 1);
    CHECK_EQ_INT(m_Starts, 1);
    CHECK(!M_UpdateLogo(&sample));
    CHECK_EQ_INT(g_WaitVSync->count1, 9);
    CHECK_EQ_INT(g_Input->actions, GAME_KEY_QUIT);
    CHECK(g_Input->focus);
    CHECK_EQ_INT(g_Random->seed, 1);
    CHECK_EQ_INT(g_Video->pages[1][0], 0);
    m_Measure = 1;
    CHECK(!M_UpdateLogo(&sample));
    CHECK_EQ_INT(g_Random->seed, 1);
    m_Measure = 2;
    CHECK(!M_UpdateLogo(&sample));
    CHECK_EQ_INT(g_WaitVSync->count1, 0);
    CHECK_EQ_INT(m_Updates, 1);
    CHECK_EQ_INT(g_Input->actions, 0);
    CHECK(!g_Input->focus);
    CHECK_EQ_INT(g_Random->seed, UINT32_C(0xbedc6c79));
    CHECK_EQ_INT(g_Video->visible_page, 1);
    CHECK_EQ_INT(g_Video->drawing_page, 0);
    CHECK_EQ_INT(g_Video->pages[1][172 * 640 + 172], 1);
    CHECK_EQ_INT(g_Palette->colors[15][0], 203);
    CHECK_EQ_INT(g_Palette->colors[0][1], 0);
    const unsigned queries = m_Queries;
    sample.shot = true;
    CHECK(!M_UpdateLogo(&sample));
    CHECK_EQ_INT(m_Queries, queries);
    CHECK_EQ_INT(g_Input->actions, 0);
    CHECK_EQ_INT(m_Updates, 1);
    M_End(&assets);
}

TEST(music_off_resets_count_and_raw_bank_palettes_wait_for_publication)
{
    LOGO2_ASSETS assets;
    M_Load(&assets);
    m_Audio.music = MUSIC_OFF;
    TestWait_SetCount1(400);
    Input_Clear();
    const INPUT_SAMPLE sample = {};
    CHECK(Result_Ignore(M_BeginLogo(&assets)));
    CHECK(!M_UpdateLogo(&sample));
    CHECK_EQ_INT(g_WaitVSync->count1, 0);
    CHECK_EQ_INT(m_Queries, 0);
    CHECK_EQ_INT(m_Updates, 0);
    CHECK_EQ_INT(g_Palette->colors[0][0], 203);
    CHECK_EQ_INT(g_Video->palette[0].red, 0);
    CHECK_EQ_INT(g_Palette->colors[15][0], 203);
    CHECK_EQ_INT(g_Video->palette[15].red, 255);
    CHECK_EQ_INT(g_Video->pages[1][0], 4);
    CHECK_EQ_INT(g_Video->visible_page, 0);
    M_End(&assets);
}

TEST(full_logo_and_early_or_late_skip_keep_original_wait_and_rng_counts)
{
    static const unsigned skip_edges[] = { UINT32_MAX, 0, 320 };
    for (size_t mode = 0; mode < 3; mode++) {
        LOGO2_ASSETS assets;
        M_Load(&assets);
        m_Audio.music = MUSIC_OFF;
        Input_Clear();
        INPUT_SAMPLE sample = { .shot = skip_edges[mode] == 0 };
        CHECK(Result_Ignore(M_BeginLogo(&assets)));
        CHECK(!M_UpdateLogo(&sample));
        unsigned edge = 0;
        bool complete = false;
        while (!complete && edge < 400) {
            edge++;
            Wait_VSync();
            sample.shot = edge >= skip_edges[mode];
            complete = M_UpdateLogo(&sample);
            if (mode == 0 && edge < 340) {
                CHECK_EQ_INT(g_Palette->tone, 100);
            }
            if (mode == 2 && edge == 340) {
                CHECK_EQ_INT(g_Palette->tone, 100);
            }
        }
        CHECK(complete);
        CHECK_EQ_INT(edge, mode == 1 ? 102 : 358);
        CHECK_EQ_INT(m_Updates, mode == 1 ? 50 : 170);
        CHECK_EQ_INT(m_Effects, mode == 1 ? 80 : 316);
        CHECK_EQ_INT(g_Palette->tone, 0);
        if (mode != 1) {
            CHECK_EQ_INT(g_Random->seed, UINT32_C(0x9838d669));
        }
        const uint32_t seed = g_Random->seed;
        CHECK(M_UpdateLogo(&sample));
        CHECK_EQ_INT(g_Random->seed, seed);
        CHECK_EQ_INT(m_Updates, mode == 1 ? 50 : 170);
        M_End(&assets);
    }
}

TEST(failed_logo_song_needs_end_and_can_restart)
{
    LOGO2_ASSETS assets;
    M_Load(&assets);
    Input_Keep(&(INPUT_FRAME) { .actions = GAME_KEY_OK });
    m_FailSong = true;
    CHECK(!Result_Ignore(M_BeginLogo(&assets)));
    CHECK_EQ_INT(m_Loads, 1);
    CHECK_EQ_INT(m_Starts, 0);
    CHECK_EQ_INT(g_Input->actions, GAME_KEY_OK);
    CHECK_EQ_INT(g_Random->seed, 1);
    M_EndLogo();
    m_FailSong = false;
    m_Loads = 0;
    CHECK(Result_Ignore(M_BeginLogo(&assets)));
    CHECK_EQ_INT(m_Starts, 1);
    M_End(&assets);
}

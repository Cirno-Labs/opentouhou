#include "tests/test.h"
#include "tests/th05/fakes/program.h"
#include "tests/th05/fakes/scene.h"
#include "th05/display/video.h"
#include "th05/input.h"
#include "th05/scenes/setup.h"
#include "th05/session.h"
#include "th05/settings.h"
#include "th05/wait.h"

#include "pc98/zun/palette.h"

static const TEXT_GLYPH m_Glyph = {
    .rows = { 0x8000 },
    .selector = 0x3021,
    .advance = 16,
};

typedef struct {
    SETUP_ASSETS assets;
    SETTINGS saved;
    unsigned edge;
} FIXTURE;

// What one update left: complete once the scene closed, and the modes
// in the settings.
typedef struct {
    bool complete;
    int32_t bgm;
    int32_t sound_effects;
} SETUP_EVENTS;

static void M_Begin(FIXTURE *const f)
{
    memset(f, 0, sizeof(*f));
    f->assets.picture.width = 640;
    f->assets.picture.height = 400;
    f->assets.picture.pixels = Mem_Alloc(VIDEO_VISIBLE_SIZE);
    memset(f->assets.picture.pixels, 6, VIDEO_VISIBLE_SIZE);
    for (size_t color = 0; color < 16; color++) {
        f->assets.picture.palette[color] = (GFX_COLOR) {
            color * 17,
            255,
            (15 - color) * 17,
            255,
        };
    }
    f->assets.windows.width = f->assets.windows.height = 16;
    f->assets.windows.count = 9;
    f->assets.windows.bits_per_pixel = 4;
    uint8_t *const pixels = Mem_Alloc(9 * 256);
    for (size_t image = 0; image < 9; image++) {
        memset(pixels + image * 256, image + 1, 256);
    }
    f->assets.windows.pixels = pixels;
    for (size_t menu = 0; menu < 2; menu++) {
        f->assets.captions[menu] = (FONTS_TEXT) { &m_Glyph, 1 };
        for (size_t choice = 0; choice < 3; choice++) {
            f->assets.choices[menu][choice] = (FONTS_TEXT) { &m_Glyph, 1 };
        }
        for (size_t line = 0; line < 9; line++) {
            f->assets.help[menu][line] = (FONTS_TEXT) { &m_Glyph, 1 };
        }
    }
    Video_Init(&g_HeapAllocator);
    Palette_Bind(Video_SetDac);
    Wait_BeginApplication();
    Wait_BeginProgram();
    f->saved = *g_Settings;
    const SETTINGS settings = { .difficulty = 3, .lives = 3, .bombs = 2 };
    Settings_Set(&settings);
    Session_Init();
    memset(&fake_Scene, 0, sizeof(fake_Scene));
    fake_Assets.opening.setup = f->assets;
    CHECK(Result_Ignore(g_SceneSetup.begin(SCENE_OPENING)));
}

static void M_End(FIXTURE *const f)
{
    g_SceneSetup.end(SCENE_NONE);
    g_SceneSetup.end(SCENE_NONE);
    Settings_Set(&f->saved);
    Video_Shutdown();
    Mem_Free(f->assets.picture.pixels);
    Allocator_Free(&g_HeapAllocator, (void *)f->assets.windows.pixels, 9 * 256);
}

static INPUT_SAMPLE M_Sample(const uint16_t keys)
{
    return (INPUT_SAMPLE) {
        .up = (keys & GAME_KEY_UP) != 0,
        .down = (keys & GAME_KEY_DOWN) != 0,
        .shot = (keys & GAME_KEY_SHOT) != 0,
        .ok = (keys & GAME_KEY_OK) != 0,
        .bomb = (keys & GAME_KEY_BOMB) != 0,
        .cancel = (keys & GAME_KEY_CANCEL) != 0,
    };
}

static SETUP_EVENTS M_Update(void)
{
    g_SceneSetup.update();
    const bool complete =
        fake_Scene.notifies > 0 && fake_Scene.event == SCENE_EVENT_DONE;
    CHECK_EQ_INT(complete, g_Settings->setup_complete);
    CHECK_EQ_INT(g_Session->options.music, g_Settings->music);
    return (SETUP_EVENTS) {
        .complete = complete,
        .bgm = g_Settings->music,
        .sound_effects = g_Settings->sound_effects,
    };
}

static SETUP_EVENTS M_Tick(FIXTURE *const f, const uint16_t keys)
{
    const INPUT_SAMPLE sample = M_Sample(keys);
    f->edge++;
    Wait_VSync();
    Input_Store(&sample);
    const SETUP_EVENTS events = M_Update();
    const INPUT_FRAME latch = *g_Input;
    const PALETTE_STATE palette = *g_Palette;
    const uint16_t count = g_WaitVSync->count1;
    const SETUP_EVENTS repeated = M_Update();
    CHECK_EQ_INT(repeated.complete, events.complete);
    CHECK_EQ_INT(repeated.bgm, events.bgm);
    CHECK_EQ_INT(repeated.sound_effects, events.sound_effects);
    CHECK_EQ_INT(g_Input->actions, latch.actions);
    CHECK_EQ_INT(g_Input->focus, latch.focus);
    CHECK_EQ_INT(g_WaitVSync->count1, count);
    CHECK(memcmp(&palette, g_Palette, sizeof(palette)) == 0);
    return events;
}

static void M_Until(FIXTURE *const f, const unsigned edge, const uint16_t keys)
{
    while (f->edge < edge) {
        CHECK(!M_Tick(f, keys).complete);
    }
}

static uint8_t M_ChoicePixel(const unsigned row)
{
    return g_Video->pages[0][(136 + row * 16) * 640 + 48];
}

TEST(default_window_timing_and_all_nine_sound_mode_pairs)
{
    for (unsigned bgm = 0; bgm < 3; bgm++) {
        for (unsigned effects = 0; effects < 3; effects++) {
            FIXTURE f;
            M_Begin(&f);
            CHECK_EQ_INT(g_Palette->tone, 0);
            CHECK_EQ_INT(g_Video->drawing_page, 0);
            CHECK_EQ_INT(g_Video->pages[0][0], 6);
            CHECK_EQ_INT(g_Video->pages[1][0], 6);
            const unsigned music_steps = (bgm + 1) % 3;
            const unsigned effects_steps = (effects + 2) % 3;
            const unsigned confirm_music = 40 + music_steps * 10;
            const unsigned first_effect = confirm_music + 50;
            const unsigned confirm_effects = first_effect + effects_steps * 10;
            const unsigned end = confirm_effects + 41;
            SETUP_EVENTS events = {};
            while (f.edge < end) {
                const unsigned next = f.edge + 1;
                uint16_t keys = 0;
                if (next >= 40 && next < confirm_music
                    && (next - 40) % 10 == 0) {
                    keys = GAME_KEY_UP;
                } else if (
                    next >= first_effect && next < confirm_effects
                    && (next - first_effect) % 10 == 0) {
                    keys = GAME_KEY_DOWN;
                } else if (next == confirm_music) {
                    keys = GAME_KEY_OK;
                } else if (next == confirm_effects) {
                    keys = GAME_KEY_SHOT;
                }
                events = M_Tick(&f, keys);
                CHECK_EQ_INT(events.complete, f.edge == end);
                if (f.edge < 18) {
                    CHECK_EQ_INT(g_Palette->tone, (f.edge - 1) * 6);
                    CHECK_EQ_INT(g_Video->pages[0][80 * 640 + 96], 6);
                } else if (f.edge == 18) {
                    CHECK_EQ_INT(g_Palette->tone, 100);
                    CHECK_EQ_INT(g_Video->pages[0][80 * 640 + 96], 6);
                    CHECK_EQ_INT(g_Video->pages[0][128 * 640 + 32], 6);
                    CHECK_EQ_INT(g_Video->pages[0][144 * 640 + 32], 3);
                    CHECK_EQ_INT(g_Video->pages[0][152 * 640 + 32], 7);
                } else if (f.edge == 38) {
                    CHECK_EQ_INT(M_ChoicePixel(0), 15);
                    CHECK_EQ_INT(M_ChoicePixel(1), 0);
                    CHECK_EQ_INT(M_ChoicePixel(2), 0);
                }
            }
            CHECK_EQ_INT(events.bgm, bgm);
            CHECK_EQ_INT(events.sound_effects, effects);
            CHECK_EQ_INT(g_Palette->tone, 0);
            CHECK_EQ_INT(g_Video->visible_page, 0);
            CHECK(
                memcmp(
                    g_Video->pages[1], f.assets.picture.pixels,
                    VIDEO_VISIBLE_SIZE)
                == 0);
            M_End(&f);
        }
    }
}

TEST(held_input_waits_for_one_clear_sample_and_senses_each_edge)
{
    FIXTURE f;
    M_Begin(&f);
    M_Until(&f, 38, GAME_KEY_SHOT);
    CHECK_EQ_INT(g_Input->actions, GAME_KEY_SHOT);
    M_Until(&f, 45, GAME_KEY_SHOT);
    CHECK_EQ_INT(M_ChoicePixel(0), 15);
    M_Tick(&f, 0);
    CHECK_EQ_INT(g_Input->actions, 0);
    M_Tick(&f, GAME_KEY_UP);
    CHECK_EQ_INT(g_Input->actions, GAME_KEY_UP);
    CHECK_EQ_INT(M_ChoicePixel(0), 15);
    M_Tick(&f, GAME_KEY_UP);
    CHECK_EQ_INT(M_ChoicePixel(0), 0);
    CHECK_EQ_INT(M_ChoicePixel(2), 15);
    M_Until(&f, 60, GAME_KEY_UP);
    CHECK_EQ_INT(M_ChoicePixel(2), 15);
    M_Tick(&f, 0);
    M_Tick(&f, GAME_KEY_DOWN);
    M_Tick(&f, 0);
    CHECK_EQ_INT(M_ChoicePixel(0), 15);
    CHECK_EQ_INT(M_ChoicePixel(2), 0);
    M_Tick(&f, GAME_KEY_OK);
    SETUP_EVENTS events = {};
    while (!events.complete && f.edge < 200) {
        events = M_Tick(&f, 0);
        if (f.edge == 120) {
            events = M_Tick(&f, GAME_KEY_DOWN);
        } else if (f.edge == 130) {
            events = M_Tick(&f, GAME_KEY_SHOT);
        }
    }
    CHECK(events.complete);
    CHECK_EQ_INT(events.bgm, 2);
    CHECK_EQ_INT(events.sound_effects, 2);
    M_End(&f);
}

TEST(opposite_arrows_run_both_moves_and_cancel_does_not_confirm)
{
    FIXTURE f;
    M_Begin(&f);
    M_Until(&f, 39, 0);
    M_Tick(&f, GAME_KEY_UP | GAME_KEY_DOWN);
    M_Tick(&f, 0);
    CHECK_EQ_INT(M_ChoicePixel(0), 15);
    CHECK_EQ_INT(M_ChoicePixel(1), 0);
    CHECK_EQ_INT(M_ChoicePixel(2), 0);
    M_Until(&f, 49, 0);
    M_Tick(&f, GAME_KEY_CANCEL | GAME_KEY_BOMB);
    M_Until(&f, 59, 0);
    CHECK_EQ_INT(M_ChoicePixel(0), 15);
    M_Tick(&f, GAME_KEY_OK);
    M_Until(&f, 109, 0);
    CHECK_EQ_INT(M_ChoicePixel(0), 15);
    M_Tick(&f, GAME_KEY_UP | GAME_KEY_DOWN);
    M_Tick(&f, 0);
    CHECK_EQ_INT(M_ChoicePixel(0), 15);
    M_Until(&f, 119, 0);
    M_Tick(&f, GAME_KEY_SHOT);
    SETUP_EVENTS events = {};
    while (!events.complete && f.edge < 200) {
        events = M_Tick(&f, 0);
    }
    CHECK(events.complete);
    CHECK_EQ_INT(events.bgm, 2);
    CHECK_EQ_INT(events.sound_effects, 1);
    M_End(&f);
}

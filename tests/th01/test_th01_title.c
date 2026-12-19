#include "tests/scene_test.h"
#include "tests/test.h"
#include "tests/th01/fakes/audio.h"
#include "tests/th01/fakes/fake.h"
#include "tests/th01/fakes/program.h"
#include "tests/th01/th01_video.h"
#include "th01/assets/loaders/data.h"
#include "th01/assets/loaders/font_assets.h"
#include "th01/display/draw.h"
#include "th01/scenes/options.h"
#include "th01/scenes/title.h"
#include "th01/session.h"
#include "th01/settings.h"
#include "th01/wait.h"

#include "core/base/arena.h"
#include "core/base/hook.h"
#include "core/base/memory.h"
#include "pc98/zun/menu.h"
#include "pc98/zun/random.h"

#include <string.h>

static int m_Starts;

static void M_SetMusic(const int32_t music)
{
    SETTINGS settings = *g_Settings;
    settings.music = music;
    Settings_Set(&settings);
}

static RESULT M_Idle(const SCENE from)
{
    return OK;
}

static void M_LogoUpdate(void)
{
    Scene_Notify(SCENE_EVENT_LOGO_END);
}

static void M_Nothing(void)
{
}

static void M_OnStart(void *const arg, void *const data)
{
    m_Starts++;
}

static const SCENE_STRATEGY m_Logo = {
    .begin = M_Idle,
    .update = M_LogoUpdate,
};

static const SCENE_STRATEGY m_Gameplay = {
    .begin = M_Idle,
    .update = M_Nothing,
};

static const SCENE_STRATEGY *const m_Scenes[SCENE_COUNT] = {
    [SCENE_LOGO] = &m_Logo,
    [SCENE_TITLE] = &g_SceneTitle,
    [SCENE_OPTIONS] = &g_SceneOptions,
    [SCENE_GAMEPLAY] = &m_Gameplay,
};

static const SCENE_EDGE m_LogoEdges[] = {
    { .on = SCENE_EVENT_LOGO_END, .switch_to = SCENE_TITLE },
};

static const SCENE_EDGE m_TitleEdges[] = {
    { .on = SCENE_EVENT_OPEN_OPTIONS, .push = SCENE_OPTIONS },
    { .on = SCENE_EVENT_START, .switch_to = SCENE_GAMEPLAY },
    { .on = SCENE_EVENT_SHUTDOWN, .switch_to = SCENE_QUIT },
};

static const SCENE_EDGE m_OptionsEdges[] = {
    { .on = SCENE_EVENT_DONE, .pop = true },
};

static const SCENE_EDGES m_Edges[SCENE_COUNT] = {
    [SCENE_LOGO] = { m_LogoEdges, ARRAY_SIZE(m_LogoEdges) },
    [SCENE_TITLE] = { m_TitleEdges, ARRAY_SIZE(m_TitleEdges) },
    [SCENE_OPTIONS] = { m_OptionsEdges, ARRAY_SIZE(m_OptionsEdges) },
};

static RESULT M_BeginScene(const SCENE scene, const SCENE from)
{
    return SceneStrategy_Begin(m_Scenes[scene], from);
}

static const SCENE_FLOW m_Flow = {
    .edges = m_Edges,
    .scene_count = SCENE_COUNT,
    .first = SCENE_LOGO,
    .begin_scene = M_BeginScene,
    .end_scene = SceneStrategy_End,
};

// Updates the top scene and applies the switch, as th01's Scene_Update
// does; returns false once the program quits.
static bool M_UpdateScenes(void)
{
    SceneStrategy_Update(true);
    return Scene_Apply() != SCENE_APPLY_QUIT;
}

// Runs a reference VSync, keeping the latched intro key.
static bool M_RunLatched(const INPUT_SAMPLE input)
{
    Input_Store(&input);
    Wait_HostTick();
    Wait_VSync();
    return M_UpdateScenes();
}

// Runs a reference VSync; returns false once the program quits.
static bool M_Run(const INPUT_SAMPLE input, const bool key)
{
    Input_ClearIntro();
    Input_LatchIntro(&(INPUT_SAMPLE) { .ok = key }, nullptr);
    return M_RunLatched(input);
}

static void M_Tick(const INPUT_SAMPLE input)
{
    CHECK(M_Run(input, false));
}

static void M_Init(ARENA *const arena)
{
    Arena_Create(arena, "title test", 4 * 1024 * 1024);
    const ALLOCATOR *const allocator = Arena_Allocator(arena);
    Video_Init(allocator);
    Wait_BeginApplication();
    Menu_SetStrategy(&g_TitleMenu);
    Fake_Reset();
    fake_Audio = (FAKE_AUDIO) {};
    m_Starts = 0;
    TITLE_ASSETS *const assets = &fake_Assets.title;
    *assets = (TITLE_ASSETS) {};
    PI_IMAGE *const images[] = {
        &assets->title,
        &assets->revealed,
        &assets->window,
    };
    for (int32_t i = 0; i < 3; i++) {
        *images[i] = (PI_IMAGE) {
            .width = VIDEO_WIDTH,
            .height = VIDEO_HEIGHT,
            .pixels = Allocator_Alloc(allocator, VIDEO_PAGE_SIZE),
        };
        memset(images[i]->pixels, i == 2 ? 15 : i + 1, VIDEO_PAGE_SIZE);
        images[i]->palette[1] = (GFX_COLOR) { 255, (uint8_t)(i * 17), 0, 255 };
    }
    assets->window.pixels[0] = 7;
    const TEXT_GLYPH glyphs[] = {
        { .code_point = 0xff33, .width = 16, .rows = { 0x4000 } },
        { .code_point = 0xff23, .width = 16, .rows = { 0x2000 } },
        { .code_point = 0xff32, .width = 16, .rows = { 0x1000 } },
        { .code_point = 0xff28, .width = 16, .rows = { 0x0800 } },
    };
    CHECK(IS_OK(FontAssets_LoadGlyphs(glyphs, 4, allocator, &assets->font)));
    CHECK(IS_OK(FontAssets_LoadGlyphs(
        glyphs, 4, allocator, &fake_Assets.options.font)));
    Settings_Set(&(SETTINGS) { .difficulty = 1 });
    CHECK(IS_OK(SceneStrategy_InitAll(m_Scenes, SCENE_COUNT)));
    Scene_Init(&m_Flow, &g_HeapAllocator);
    CHECK_EQ_INT(Scene_Apply(), SCENE_APPLY_SWITCHED);
    Input_LatchIntro(&(INPUT_SAMPLE) { .ok = true }, nullptr);
    Wait_HostTick();
    CHECK(M_UpdateScenes());
    CHECK_EQ_INT(SceneTest_Top(), SCENE_TITLE);
    CHECK_EQ_INT(fake_Audio.plays, 1);
    CHECK_EQ_INT(fake_Audio.song, 15);
    CHECK(!Input_IntroPressed());
    CHECK_EQ_INT(g_WaitVSync->count1, 0);
}

static void M_Main(void)
{
    for (int32_t i = 0; i < 200; i++) {
        M_Tick((INPUT_SAMPLE) {});
    }
    CHECK(g_Menu->page != MENU_PAGE_MAIN);
    CHECK(M_Run((INPUT_SAMPLE) {}, true));
    CHECK_EQ_INT(g_Menu->page, MENU_PAGE_MAIN);
}

static void M_Options(void)
{
    M_Main();
    M_Tick((INPUT_SAMPLE) { .down = true });
    M_Tick((INPUT_SAMPLE) {});
    M_Tick((INPUT_SAMPLE) { .down = true, .ok = true });
    CHECK_EQ_INT(SceneTest_Top(), SCENE_OPTIONS);
    M_Tick((INPUT_SAMPLE) {});
    CHECK_EQ_INT(g_Menu->selection, 0);
    CHECK_EQ_INT(g_Menu->page, MENU_PAGE_OPTIONS);
}

// Enters the music test from the top of the options.
static void M_Music(void)
{
    for (int32_t i = 0; i < 3; i++) {
        M_Tick((INPUT_SAMPLE) { .down = true });
        M_Tick((INPUT_SAMPLE) {});
    }
    M_Tick((INPUT_SAMPLE) { .ok = true });
    CHECK(!g_Menu->gates[g_Menu->page].drawn);
    CHECK_EQ_INT(g_Menu->selection, 0);
}

TEST(title_shares_fade_and_hold_counter_then_draws_unique_rows)
{
    ARENA arena;
    M_Init(&arena);
    CHECK_EQ_INT(g_Video->pages[0][0], 1);
    CHECK_EQ_INT(g_Video->pages[1][0], 2);
    CHECK_EQ_INT(g_Video->palette[1].red, 0);
    const size_t used = arena.used;
    uint64_t model_random = 1;
    bool model_rows[400] = {};
    for (int32_t tick = 1; tick <= 200; tick++) {
        M_Tick((INPUT_SAMPLE) {});
        if (tick == 16) {
            CHECK_EQ_INT(g_Video->palette[1].red, 255);
            CHECK_EQ_INT(g_Video->palette[1].green, 0);
        }
        if (tick == 99) {
            for (int32_t y = 0; y < VIDEO_HEIGHT; y++) {
                CHECK(Th01Test_Pixel(0, 639, y) != 15);
            }
        }
        if (tick >= 100 && tick < 200) {
            for (int32_t i = 0; i < 2; i++) {
                int32_t y;
                do {
                    model_random =
                        (model_random * 22695477 + 1) % UINT64_C(4294967296);
                    y = (int32_t)((model_random / 65536) % 32768) % 400;
                } while (model_rows[y]);
                model_rows[y] = true;
                CHECK_EQ_INT(Th01Test_Pixel(0, 639, y), 15);
            }
            CHECK_EQ_INT(g_Random->seed, model_random);
            int32_t whites = 0;
            for (int32_t y = 0; y < VIDEO_HEIGHT; y++) {
                whites += Th01Test_Pixel(0, 639, y) == 15;
            }
            CHECK_EQ_INT(whites, 2);
        }
    }
    CHECK(memcmp(g_Video->pages[0], g_Video->pages[1], VIDEO_PAGE_SIZE) == 0);
    CHECK_EQ_INT(g_Session->frame_rand, 0);
    CHECK_EQ_INT(arena.used, used);
    Arena_Free(&arena);
}

TEST(prompt_blinks_after_wait_and_window_keeps_saved_palette)
{
    ARENA arena;
    M_Init(&arena);
    for (int32_t i = 0; i < 200; i++) {
        M_Tick((INPUT_SAMPLE) {});
    }
    for (int32_t i = 0; i < 70; i++) {
        M_Tick((INPUT_SAMPLE) {});
        CHECK_EQ_INT(Th01Test_Pixel(0, 256, 306), i < 50 ? 15 : 2);
    }
    CHECK(g_Menu->page != MENU_PAGE_MAIN);
    CHECK(M_Run((INPUT_SAMPLE) {}, true));
    CHECK_EQ_INT(g_Menu->page, MENU_PAGE_MAIN);
    CHECK_EQ_INT(g_Random->seed, 0);
    CHECK_EQ_INT(g_Session->frame_rand, 1);
    CHECK_EQ_INT(g_Video->pages[0][0], 7);
    CHECK_EQ_INT(g_Video->pages[1][0], 7);
    CHECK_EQ_INT(g_Video->palette[1].green, 0);
    CHECK_EQ_INT(Th01Test_Pixel(0, 269, 276), 15);
    Arena_Free(&arena);
}

TEST(settings_wrap_and_horizontal_locks_persist_across_selections)
{
    ARENA arena;
    M_Init(&arena);
    M_Options();
    M_Tick((INPUT_SAMPLE) { .left = true });
    CHECK_EQ_INT(g_Settings->difficulty, 0);
    M_Tick((INPUT_SAMPLE) { .left = true });
    CHECK_EQ_INT(g_Settings->difficulty, 0);
    M_Tick((INPUT_SAMPLE) {});
    M_Tick((INPUT_SAMPLE) { .left = true });
    CHECK_EQ_INT(g_Settings->difficulty, 3);
    M_Tick((INPUT_SAMPLE) {});
    M_Tick((INPUT_SAMPLE) { .left = true, .right = true });
    CHECK_EQ_INT(g_Settings->difficulty, 3);
    M_Tick((INPUT_SAMPLE) { .down = true, .right = true });
    CHECK_EQ_INT(g_Settings->music, 0);
    M_Tick((INPUT_SAMPLE) {});
    M_Tick((INPUT_SAMPLE) { .right = true });
    CHECK_EQ_INT(g_Settings->music, 1);
    M_Tick((INPUT_SAMPLE) { .down = true });
    M_Tick((INPUT_SAMPLE) { .left = true });
    CHECK_EQ_INT(g_Settings->lives_extra, 4);
    Arena_Free(&arena);
}

TEST(music_entry_suppresses_one_confirmation_and_shares_options_history)
{
    ARENA arena;
    M_Init(&arena);
    M_Options();
    M_Music();
    int plays = fake_Audio.plays;
    M_Tick((INPUT_SAMPLE) { .ok = true, .left = true });
    CHECK_EQ_INT(fake_Audio.plays, plays);
    CHECK_EQ_INT(g_Menu->page, MENU_PAGE_SUB);
    CHECK_EQ_INT(*g_MusicTestTrack, 14);
    M_Tick((INPUT_SAMPLE) { .ok = true, .left = true });
    CHECK_EQ_INT(fake_Audio.plays, plays + 1);
    CHECK_EQ_INT(fake_Audio.song, 17);
    M_Tick((INPUT_SAMPLE) { .cancel = true, .ok = true });
    CHECK(!g_Menu->gates[g_Menu->page].drawn);
    CHECK_EQ_INT(g_Menu->selection, 0);
    const uint32_t frame_rand = g_Session->frame_rand;
    Input_LatchIntro(&(INPUT_SAMPLE) { .ok = true }, nullptr);
    for (int32_t i = 0; i < 15; i++) {
        CHECK(M_RunLatched((INPUT_SAMPLE) { .down = true }));
        CHECK_EQ_INT(g_Session->frame_rand, frame_rand);
        CHECK_EQ_INT(g_WaitVSync->count1, i);
        CHECK(Input_IntroPressed());
    }
    CHECK(M_RunLatched((INPUT_SAMPLE) { .down = true }));
    CHECK_EQ_INT(g_Session->frame_rand, frame_rand + 1);
    CHECK(!Input_IntroPressed());
    M_Tick((INPUT_SAMPLE) { .down = true });
    CHECK_EQ_INT(g_Menu->selection, 0);
    CHECK_EQ_INT(g_Menu->page, MENU_PAGE_OPTIONS);
    CHECK_EQ_INT(SceneTest_Top(), SCENE_OPTIONS);
    Arena_Free(&arena);
}

static uint32_t M_HeldStarts(const bool fix)
{
    ARENA arena;
    M_Init(&arena);
    SETTINGS settings = *g_Settings;
    settings.fix_debouncing = fix;
    Settings_Set(&settings);
    M_Options();
    M_Music();
    const int base = fake_Audio.plays;
    for (int32_t i = 0; i < 5; i++) {
        M_Tick((INPUT_SAMPLE) { .shot = true });
    }
    M_Tick((INPUT_SAMPLE) {});
    const int plays = fake_Audio.plays;
    M_Tick((INPUT_SAMPLE) { .ok = true });
    CHECK_EQ_INT(fake_Audio.plays, plays + 1);
    M_Tick((INPUT_SAMPLE) { .ok = true });
    const uint32_t starts = (uint32_t)(fake_Audio.plays - base);
    Arena_Free(&arena);
    return starts;
}

TEST(debouncing_fix_plays_once_per_confirm_press)
{
    CHECK_EQ_INT(M_HeldStarts(true), 2);
    CHECK_EQ_INT(M_HeldStarts(false), 6);
}

TEST(option_exit_waits_for_the_menu_vsync_then_fifteen_frames_and_tail)
{
    ARENA arena;
    M_Init(&arena);
    M_Options();
    M_SetMusic(1);
    M_Tick((INPUT_SAMPLE) { .cancel = true });
    const uint32_t frame_rand = g_Session->frame_rand;
    const int plays = fake_Audio.plays;
    M_Tick((INPUT_SAMPLE) {});
    CHECK_EQ_INT(fake_Audio.plays, plays + 1);
    CHECK_EQ_INT(fake_Audio.song, 15);
    CHECK_EQ_INT(g_WaitVSync->count1, 0);
    CHECK_EQ_INT(g_Session->frame_rand, frame_rand);
    for (int32_t i = 1; i < 16; i++) {
        M_Tick((INPUT_SAMPLE) {});
        CHECK_EQ_INT(g_WaitVSync->count1, i < 15 ? i : 0);
    }
    CHECK_EQ_INT(SceneTest_Top(), SCENE_OPTIONS);
    CHECK_EQ_INT(g_Session->frame_rand, frame_rand + 1);
    CHECK_EQ_INT(g_Menu->selection, 2);
    M_Tick((INPUT_SAMPLE) {});
    CHECK_EQ_INT(SceneTest_Top(), SCENE_TITLE);
    CHECK_EQ_INT(g_Session->frame_rand, frame_rand + 2);
    CHECK_EQ_INT(g_Menu->selection, 2);
    CHECK(g_Menu->gates[g_Menu->page].drawn);
    M_Tick((INPUT_SAMPLE) { .ok = true });
    CHECK_EQ_INT(SceneTest_Top(), SCENE_OPTIONS);
    M_Tick((INPUT_SAMPLE) {});
    M_SetMusic(0);
    M_Tick((INPUT_SAMPLE) { .cancel = true });
    M_Tick((INPUT_SAMPLE) {});
    CHECK_EQ_INT(fake_Audio.stops, 1);
    Arena_Free(&arena);
}

TEST(start_fades_to_black_then_requests_gameplay)
{
    ARENA arena;
    M_Init(&arena);
    CHECK(IS_OK(Hook_Subscribe(PROGRAM_EVENT_START, M_OnStart, nullptr)));
    M_Main();
    const uint32_t frame_rand = g_Session->frame_rand;
    CHECK_EQ_INT(g_Video->palette[1].red, 255);
    M_Tick((INPUT_SAMPLE) { .ok = true, .cancel = true });
    CHECK_EQ_INT(fake_Audio.fades, 1);
    CHECK(g_Menu->page != MENU_PAGE_MAIN);
    CHECK_EQ_INT(g_Session->frame_rand, frame_rand);
    for (int32_t tick = 1; tick <= 15; tick++) {
        M_Tick((INPUT_SAMPLE) { .ok = true });
        CHECK_EQ_INT(SceneTest_Bottom(), SCENE_TITLE);
        CHECK_EQ_INT(g_Video->palette[1].red, tick < 15 ? (15 - tick) * 17 : 0);
    }
    M_Tick((INPUT_SAMPLE) {});
    CHECK_EQ_INT(SceneTest_Bottom(), SCENE_GAMEPLAY);
    CHECK_EQ_INT(m_Starts, 1);
    CHECK_EQ_INT(g_Session->frame_rand, frame_rand);
    CHECK_EQ_INT(g_Video->palette[1].red, 0);
    CHECK_EQ_INT(fake_Audio.plays, 1);
    CHECK_EQ_INT(g_WaitVSync->count1, 0);
    Hook_Clear();
    Arena_Free(&arena);
}

TEST(continue_fades_and_cancel_wins_over_options)
{
    ARENA arena;
    M_Init(&arena);
    CHECK(IS_OK(Hook_Subscribe(PROGRAM_EVENT_START, M_OnStart, nullptr)));
    M_Main();
    M_Tick((INPUT_SAMPLE) { .down = true });
    M_Tick((INPUT_SAMPLE) { .shot = true });
    CHECK_EQ_INT(fake_Audio.fades, 1);
    for (int32_t tick = 0; tick < 15; tick++) {
        M_Tick((INPUT_SAMPLE) {});
    }
    M_Tick((INPUT_SAMPLE) {});
    CHECK_EQ_INT(SceneTest_Bottom(), SCENE_GAMEPLAY);
    CHECK_EQ_INT(m_Starts, 0);
    Hook_Clear();
    Arena_Free(&arena);
    M_Init(&arena);
    M_Main();
    for (int32_t i = 0; i < 2; i++) {
        M_Tick((INPUT_SAMPLE) { .down = true });
        M_Tick((INPUT_SAMPLE) {});
    }
    CHECK(M_Run((INPUT_SAMPLE) { .ok = true, .cancel = true }, false));
    CHECK_EQ_INT(SceneTest_Top(), SCENE_TITLE);
    CHECK_EQ_INT(fake_Audio.stops, 0);
    const uint32_t frame_rand = g_Session->frame_rand;
    for (int32_t tick = 0; tick < 16; tick++) {
        M_Tick((INPUT_SAMPLE) {});
        CHECK_EQ_INT(fake_Audio.stops, 1);
        CHECK_EQ_INT(g_WaitVSync->count1, 0);
        CHECK_EQ_INT(g_Session->frame_rand, frame_rand);
        CHECK_EQ_INT(Th01Test_Pixel(0, 0, 0), 0);
        CHECK_EQ_INT(Th01Test_Pixel(1, 0, 0), 0);
    }
    CHECK(!M_Run((INPUT_SAMPLE) {}, false));
    Arena_Free(&arena);
}

TEST(horizontal_locks_ignore_releases_in_other_menus_and_waits)
{
    ARENA arena;
    M_Init(&arena);
    M_Options();
    const size_t used = arena.used;
    M_Tick((INPUT_SAMPLE) { .left = true });
    CHECK_EQ_INT(g_Settings->difficulty, 0);
    for (int32_t i = 0; i < 3; i++) {
        M_Tick((INPUT_SAMPLE) { .down = true, .left = true });
        M_Tick((INPUT_SAMPLE) { .left = true });
    }
    M_Tick((INPUT_SAMPLE) { .ok = true, .left = true });
    M_Tick((INPUT_SAMPLE) { .left = true });
    CHECK_EQ_INT(*g_MusicTestTrack, 14);
    M_Tick((INPUT_SAMPLE) { .cancel = true });
    for (int32_t i = 0; i < 16; i++) {
        M_Tick((INPUT_SAMPLE) {});
    }
    M_Tick((INPUT_SAMPLE) { .left = true });
    CHECK_EQ_INT(g_Menu->selection, 0);
    CHECK_EQ_INT(g_Settings->difficulty, 0);
    M_Tick((INPUT_SAMPLE) {});
    M_Tick((INPUT_SAMPLE) { .left = true });
    CHECK_EQ_INT(g_Settings->difficulty, 3);
    CHECK_EQ_INT(arena.used, used);
    Arena_Free(&arena);
}

TEST(missing_archive_reports_the_canonical_name)
{
    VFS *const vfs = Vfs_Create(&g_HeapAllocator);
    const RESULT result = Data_MountArchive(vfs);
    CHECK(!IS_OK(result));
    CHECK(strstr(result.message, "東方靈異.伝") != nullptr);
    Result_Ignore(result);
    Vfs_Destroy(vfs);
}

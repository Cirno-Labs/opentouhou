#include "tests/scene_test.h"
#include "tests/test.h"
#include "tests/th01/th01_video.h"
#include "th01/scenes/title.c"

#include "core/base/arena.h"
#include "core/base/hook.h"
#include "core/base/memory.h"

#include <string.h>

typedef struct {
    int plays;
    int fades;
    int stops;
    int clears;
    int starts;
    size_t song;
} M_FIXTURE;

static M_FIXTURE m_Fixture;
static PROGRAM_ASSETS m_Assets;
const PROGRAM_ASSETS *const g_Assets = &m_Assets;

static PROGRAM_TICK m_Tick;
const PROGRAM_TICK *const g_Tick = &m_Tick;

void Program_ClearIntro(void)
{
    m_Tick.intro_pressed = false;
    m_Fixture.clears++;
}

void Sound_Load(size_t song)
{
}

void Music_Play(size_t song)
{
    m_Fixture.plays++;
    m_Fixture.song = song;
}

void Music_Fade(void)
{
    m_Fixture.fades++;
}

void Music_Stop(void)
{
    m_Fixture.stops++;
}

void Score_SyncSession(void)
{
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
    m_Fixture.starts++;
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

// Runs a reference VSync; returns false once the program quits.
static bool M_Run(const INPUT_SAMPLE input, const bool key)
{
    m_Tick.raw = &input;
    m_Tick.reference_edge = true;
    m_Tick.intro_pressed = key;
    Wait_VSync();
    return M_UpdateScenes();
}

static void M_Tick(const INPUT_SAMPLE input)
{
    CHECK(M_Run(input, false));
}

static void M_Init(ARENA *const arena)
{
    Arena_Init(arena, "title test", 4 * 1024 * 1024);
    const ALLOCATOR *const allocator = Arena_Allocator(arena);
    Video_Init(allocator);
    Wait_BeginApplication();
    memset(&m_Fixture, 0, sizeof(m_Fixture));
    TITLE_ASSETS *const assets = &m_Assets.title;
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
    const GAME_TEXT_GLYPH glyphs[] = {
        { .codepoint = 0xff33, .width = 16, .rows = { 0x4000 } },
        { .codepoint = 0xff23, .width = 16, .rows = { 0x2000 } },
        { .codepoint = 0xff32, .width = 16, .rows = { 0x1000 } },
        { .codepoint = 0xff28, .width = 16, .rows = { 0x0800 } },
    };
    CHECK(IS_OK(GameText_LoadGlyphs(glyphs, 4, allocator, &assets->font)));
    CHECK(IS_OK(
        GameText_LoadGlyphs(glyphs, 4, allocator, &m_Assets.options.font)));
    memset(&g_Settings, 0, sizeof(g_Settings));
    g_Settings.difficulty = 1;
    CHECK(IS_OK(SceneStrategy_InitAll(m_Scenes, SCENE_COUNT)));
    Scene_Init(&m_Flow, &g_HeapAllocator);
    CHECK_EQ_INT(Scene_Apply(), SCENE_APPLY_SWITCHED);
    m_Tick.reference_edge = false;
    CHECK(M_UpdateScenes());
    CHECK_EQ_INT(SceneTest_Top(), SCENE_TITLE);
    CHECK_EQ_INT(m_Fixture.plays, 1);
    CHECK_EQ_INT(m_Fixture.song, 15);
    CHECK_EQ_INT(m_Fixture.clears, 1);
    CHECK_EQ_INT(g_WaitVSync->count1, 0);
}

static void M_Main(void)
{
    for (int32_t i = 0; i < 200; i++) {
        M_Tick((INPUT_SAMPLE) {});
    }
    CHECK_EQ_INT(m_Title.phase, M_PROMPT);
    CHECK(M_Run((INPUT_SAMPLE) {}, true));
    CHECK_EQ_INT(m_Title.phase, M_MAIN);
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
    CHECK_EQ_INT(m_Title.palette.saved.colors[1][1], 0);
    CHECK_EQ_INT(m_Title.palette.resource.colors[1][1], 1);
    const size_t used = arena.used;
    uint64_t model_random = 1;
    bool model_rows[400] = {};
    for (int32_t tick = 1; tick <= 200; tick++) {
        M_Tick((INPUT_SAMPLE) {});
        if (tick == 16) {
            CHECK_EQ_INT(m_Title.phase, M_HOLD);
            CHECK_EQ_INT(g_Video->palette[1].red, 255);
            CHECK_EQ_INT(g_Video->palette[1].green, 0);
        }
        if (tick == 99) {
            CHECK_EQ_INT(m_Title.line_count, 0);
        }
        if (tick == 100) {
            CHECK_EQ_INT(m_Title.line_count, 1);
            CHECK_EQ_INT(m_Title.line_y[0], 346);
            CHECK_EQ_INT(m_Title.line_y[1], 130);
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
                CHECK_EQ_INT(m_Title.line_y[i], y);
            }
            CHECK_EQ_INT(g_Rng, model_random);
            int32_t whites = 0;
            for (int32_t y = 0; y < VIDEO_HEIGHT; y++) {
                whites += Th01Test_Pixel(0, 639, y) == 15;
            }
            CHECK_EQ_INT(whites, 2);
        }
    }
    CHECK_EQ_INT(m_Title.phase, M_PROMPT);
    CHECK_EQ_INT(m_Title.prompt_frame, 0);
    int32_t rows = 0;
    for (int32_t y = 0; y < VIDEO_HEIGHT; y++) {
        rows += m_Title.drawn_rows[y];
    }
    CHECK_EQ_INT(rows, 200);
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
    CHECK_EQ_INT(m_Title.prompt_frame, 0);
    CHECK(g_Menu->page != MENU_PAGE_MAIN);
    CHECK(M_Run((INPUT_SAMPLE) {}, true));
    CHECK_EQ_INT(m_Title.phase, M_MAIN);
    CHECK_EQ_INT(g_Menu->page, MENU_PAGE_MAIN);
    CHECK_EQ_INT(g_Rng, 0);
    CHECK_EQ_INT(g_Session->frame_rand, 1);
    CHECK_EQ_INT(g_Video->pages[0][0], 7);
    CHECK_EQ_INT(g_Video->pages[1][0], 7);
    CHECK_EQ_INT(m_Title.palette.resource.colors[1][1], 2);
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
    CHECK_EQ_INT(g_Settings.difficulty, 0);
    M_Tick((INPUT_SAMPLE) { .left = true });
    CHECK_EQ_INT(g_Settings.difficulty, 0);
    M_Tick((INPUT_SAMPLE) {});
    M_Tick((INPUT_SAMPLE) { .left = true });
    CHECK_EQ_INT(g_Settings.difficulty, 3);
    M_Tick((INPUT_SAMPLE) {});
    M_Tick((INPUT_SAMPLE) { .left = true, .right = true });
    CHECK_EQ_INT(g_Settings.difficulty, 3);
    M_Tick((INPUT_SAMPLE) { .down = true, .right = true });
    CHECK_EQ_INT(g_Settings.music, 0);
    M_Tick((INPUT_SAMPLE) {});
    M_Tick((INPUT_SAMPLE) { .right = true });
    CHECK_EQ_INT(g_Settings.music, 1);
    M_Tick((INPUT_SAMPLE) { .down = true });
    M_Tick((INPUT_SAMPLE) { .left = true });
    CHECK_EQ_INT(g_Settings.lives_extra, 4);
    Arena_Free(&arena);
}

TEST(music_entry_suppresses_one_confirmation_and_shares_options_history)
{
    ARENA arena;
    M_Init(&arena);
    M_Options();
    M_Music();
    int plays = m_Fixture.plays;
    M_Tick((INPUT_SAMPLE) { .ok = true, .left = true });
    CHECK_EQ_INT(m_Fixture.plays, plays);
    CHECK_EQ_INT(g_Menu->page, MENU_PAGE_MUSIC);
    CHECK_EQ_INT(*g_MusicTestTrack, 14);
    M_Tick((INPUT_SAMPLE) { .ok = true, .left = true });
    CHECK_EQ_INT(m_Fixture.plays, plays + 1);
    CHECK_EQ_INT(m_Fixture.song, 17);
    M_Tick((INPUT_SAMPLE) { .cancel = true, .ok = true });
    CHECK(!g_Menu->gates[g_Menu->page].drawn);
    CHECK_EQ_INT(g_Menu->selection, 0);
    const uint32_t frame_rand = g_Session->frame_rand;
    const int clears = m_Fixture.clears;
    for (int32_t i = 0; i < 14; i++) {
        M_Tick((INPUT_SAMPLE) { .down = true });
        CHECK_EQ_INT(g_Session->frame_rand, frame_rand);
        CHECK_EQ_INT(m_Fixture.clears, clears);
    }
    M_Tick((INPUT_SAMPLE) { .down = true });
    CHECK_EQ_INT(g_Session->frame_rand, frame_rand + 1);
    CHECK_EQ_INT(m_Fixture.clears, clears + 1);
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
    g_Settings.fix_debouncing = fix;
    M_Options();
    M_Music();
    const int base = m_Fixture.plays;
    for (int32_t i = 0; i < 5; i++) {
        M_Tick((INPUT_SAMPLE) { .shot = true });
    }
    M_Tick((INPUT_SAMPLE) {});
    const int plays = m_Fixture.plays;
    M_Tick((INPUT_SAMPLE) { .ok = true });
    CHECK_EQ_INT(m_Fixture.plays, plays + 1);
    M_Tick((INPUT_SAMPLE) { .ok = true });
    const uint32_t starts = (uint32_t)(m_Fixture.plays - base);
    Arena_Free(&arena);
    return starts;
}

TEST(debouncing_fix_plays_once_per_confirm_press)
{
    CHECK_EQ_INT(M_HeldStarts(true), 2);
    CHECK_EQ_INT(M_HeldStarts(false), 6);
}

TEST(option_exit_applies_changed_music_then_pops_after_fifteen_plus_tail)
{
    ARENA arena;
    M_Init(&arena);
    M_Options();
    g_Settings.music = 1;
    M_Tick((INPUT_SAMPLE) { .cancel = true });
    const uint32_t frame_rand = g_Session->frame_rand;
    const int plays = m_Fixture.plays;
    M_Tick((INPUT_SAMPLE) {});
    CHECK_EQ_INT(m_Fixture.plays, plays + 1);
    CHECK_EQ_INT(m_Fixture.song, 15);
    for (int32_t i = 1; i < 15; i++) {
        M_Tick((INPUT_SAMPLE) {});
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
    g_Settings.music = 0;
    M_Tick((INPUT_SAMPLE) { .cancel = true });
    M_Tick((INPUT_SAMPLE) {});
    CHECK_EQ_INT(m_Fixture.stops, 1);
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
    CHECK_EQ_INT(m_Fixture.fades, 1);
    CHECK_EQ_INT(m_Title.phase, M_EXIT_FADE);
    CHECK(g_Menu->page != MENU_PAGE_MAIN);
    CHECK_EQ_INT(g_Session->frame_rand, frame_rand);
    for (int32_t tick = 1; tick <= 15; tick++) {
        M_Tick((INPUT_SAMPLE) { .ok = true });
        CHECK_EQ_INT(SceneTest_Bottom(), SCENE_TITLE);
        CHECK_EQ_INT(g_Video->palette[1].red, tick < 15 ? (15 - tick) * 17 : 0);
    }
    M_Tick((INPUT_SAMPLE) {});
    CHECK_EQ_INT(SceneTest_Bottom(), SCENE_GAMEPLAY);
    CHECK_EQ_INT(m_Fixture.starts, 1);
    CHECK_EQ_INT(g_Session->frame_rand, frame_rand);
    CHECK_EQ_INT(g_Video->palette[1].red, 0);
    CHECK_EQ_INT(m_Fixture.plays, 1);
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
    CHECK_EQ_INT(m_Title.phase, M_EXIT_FADE);
    for (int32_t tick = 0; tick < 15; tick++) {
        M_Tick((INPUT_SAMPLE) {});
    }
    M_Tick((INPUT_SAMPLE) {});
    CHECK_EQ_INT(SceneTest_Bottom(), SCENE_GAMEPLAY);
    CHECK_EQ_INT(m_Fixture.starts, 0);
    Hook_Clear();
    Arena_Free(&arena);
    M_Init(&arena);
    M_Main();
    for (int32_t i = 0; i < 2; i++) {
        M_Tick((INPUT_SAMPLE) { .down = true });
        M_Tick((INPUT_SAMPLE) {});
    }
    CHECK(!M_Run((INPUT_SAMPLE) { .ok = true, .cancel = true }, false));
    CHECK_EQ_INT(SceneTest_Top(), SCENE_TITLE);
    CHECK_EQ_INT(m_Fixture.stops, 0);
    Arena_Free(&arena);
}

TEST(horizontal_locks_ignore_releases_in_other_menus_and_waits)
{
    ARENA arena;
    M_Init(&arena);
    M_Options();
    const size_t used = arena.used;
    M_Tick((INPUT_SAMPLE) { .left = true });
    CHECK_EQ_INT(g_Settings.difficulty, 0);
    for (int32_t i = 0; i < 3; i++) {
        M_Tick((INPUT_SAMPLE) { .down = true, .left = true });
        M_Tick((INPUT_SAMPLE) { .left = true });
    }
    M_Tick((INPUT_SAMPLE) { .ok = true, .left = true });
    M_Tick((INPUT_SAMPLE) { .left = true });
    CHECK_EQ_INT(*g_MusicTestTrack, 14);
    M_Tick((INPUT_SAMPLE) { .cancel = true });
    for (int32_t i = 0; i < 15; i++) {
        M_Tick((INPUT_SAMPLE) {});
    }
    M_Tick((INPUT_SAMPLE) { .left = true });
    CHECK_EQ_INT(g_Menu->selection, 0);
    CHECK_EQ_INT(g_Settings.difficulty, 0);
    M_Tick((INPUT_SAMPLE) {});
    M_Tick((INPUT_SAMPLE) { .left = true });
    CHECK_EQ_INT(g_Settings.difficulty, 3);
    CHECK_EQ_INT(arena.used, used);
    Arena_Free(&arena);
}

TEST(missing_archive_reports_the_canonical_name)
{
    VFS *const vfs = Vfs_Create(&g_HeapAllocator);
    const RESULT result = Title_MountArchive(vfs);
    CHECK(!IS_OK(result));
    CHECK(strstr(result.message, "東方靈異.伝") != nullptr);
    Result_Ignore(result);
    Vfs_Destroy(vfs);
}

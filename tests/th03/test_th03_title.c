#include "tests/test.h"
#include "tests/th03/fakes/fake.h"
#include "tests/th03/fakes/input.h"
#include "tests/th03/fakes/program.h"
#include "tests/th03/fakes/scene.h"
#include "th03/audio.h"
#include "th03/display/palette.h"
#include "th03/display/text.h"
#include "th03/display/video.h"
#include "th03/main_menu.h"
#include "th03/scenes/title.h"

#include "core/base/arena.h"

#include <string.h>

static uint8_t m_Audio[4];
static size_t m_AudioCount;

static void M_Audio(const uint8_t call)
{
    if (m_AudioCount < ARRAY_SIZE(m_Audio)) {
        m_Audio[m_AudioCount] = call;
    }
    m_AudioCount++;
}

void Audio_RestartMusic(const bool on)
{
}

void Audio_StopSong(void)
{
    M_Audio(0);
}

void Audio_LoadSong(const MUSIC_ID song)
{
    CHECK_EQ_INT(song, MUSIC_OP);
    M_Audio(1);
}

void Audio_StartSong(void)
{
    M_Audio(2);
}

static void M_InitReveal(ARENA *const arena)
{
    Fake_Reset();
    memset(&g_Program, 0, sizeof(g_Program));
    memset(&fake_Assets, 0, sizeof(fake_Assets));
    TITLE_ASSETS *const assets = &fake_Assets.title;
    m_AudioCount = 0;
    Arena_Init(arena, "TH03 title test", 2 * 1024 * 1024);
    Video_Init(Arena_Allocator(arena));
    Palette_Init();
    Text_InitRam();
    memset(assets, 0, sizeof(*assets));
    assets->title.width = assets->background.width = 640;
    assets->title.height = assets->background.height = 400;
    assets->title.pixels = Arena_Alloc(arena, VIDEO_VISIBLE_SIZE);
    assets->background.pixels = Arena_Alloc(arena, VIDEO_VISIBLE_SIZE);
    memset(assets->title.pixels, 15, VIDEO_VISIBLE_SIZE);
    memset(assets->background.pixels, 3, VIDEO_VISIBLE_SIZE);
    assets->title.pixels[160] = 11;
    assets->background.palette[3] = (GFX_COLOR) { 0x33, 0x66, 0x99, 255 };
}

// Updates the title without input; returns whether the menu read input,
// which it first does in the update that completes the reveal.
static bool M_Revealed(void)
{
    fake_Input = (INPUT_FRAME) {};
    const int keeps = Fake_CallCount("Input_Keep");
    g_SceneTitle.update();
    return Fake_CallCount("Input_Keep") > keeps;
}

TEST(cold_reveal_flips_shifted_pages_and_finishes_at_the_complete_background)
{
    ARENA arena;
    M_InitReveal(&arena);
    SESSION *const session = &g_Program.run.session;
    WAIT_CLOCK *const clock = &g_Program.run.clock;
    Video_SetMode(VIDEO_200_LINES);
    CHECK(Result_Ignore(g_SceneTitle.begin(SCENE_OPENING)));
    CHECK_EQ_INT(g_Video->mode, VIDEO_400_LINES);
    CHECK_EQ_INT(m_AudioCount, 2);
    CHECK_EQ_INT(m_Audio[0], 0);
    CHECK_EQ_INT(m_Audio[1], 1);
    CHECK(session->fast_title);
    CHECK_EQ_INT(g_Video->visible_page, 1);
    CHECK_EQ_INT(g_Video->pages[0][158], 11);
    CHECK_EQ_INT(g_Video->pages[1][160], 11);
    CHECK(!M_Revealed());
    for (int edge = 1; edge <= 178; edge++) {
        Wait_VSync(clock);
        const bool complete = M_Revealed();
        CHECK_EQ_INT(m_AudioCount, edge < 160 ? 2 : 3);
        CHECK_EQ_INT(complete, edge == 178);
        if (edge == 1) {
            CHECK_EQ_INT(g_Video->visible_page, 0);
            CHECK_EQ_INT(g_Video->pages[1][156], 11);
        }
        if (edge == 72) {
            CHECK_EQ_INT(g_Palette->colors[15][0], 144);
            CHECK_EQ_INT(g_Palette->tone, 100);
        }
    }
    CHECK_EQ_INT(g_Video->visible_page, 0);
    CHECK_EQ_INT(g_Video->drawing_page, 0);
    CHECK_EQ_INT(g_Video->palette[3].red, 0x33);
    CHECK_EQ_INT(g_Video->palette[3].green, 0x66);
    CHECK_EQ_INT(g_Video->palette[3].blue, 0x99);
    for (size_t i = 0; i < VIDEO_VISIBLE_SIZE; i++) {
        CHECK_EQ_INT(g_Video->pages[0][i], 3);
        CHECK_EQ_INT(g_Video->pages[1][i], 3);
    }
    const VIDEO before = *g_Video;
    CHECK(!M_Revealed());
    CHECK(memcmp(&before, g_Video, sizeof(before)) == 0);
    CHECK_EQ_INT(m_Audio[2], 2);
    CHECK_EQ_INT(m_AudioCount, 3);
    Arena_Free(&arena);
}

TEST(fast_return_uses_twenty_six_aligned_waits_and_toggles_the_resident_flag)
{
    ARENA arena;
    M_InitReveal(&arena);
    SESSION *const session = &g_Program.run.session;
    session->fast_title = true;
    WAIT_CLOCK *const clock = &g_Program.run.clock;
    Video_SetMode(VIDEO_200_LINES);
    CHECK(Result_Ignore(g_SceneTitle.begin(SCENE_OPENING)));
    CHECK_EQ_INT(g_Video->mode, VIDEO_400_LINES);
    CHECK_EQ_INT(m_AudioCount, 3);
    CHECK_EQ_INT(m_Audio[0], 0);
    CHECK_EQ_INT(m_Audio[1], 1);
    CHECK_EQ_INT(m_Audio[2], 2);
    CHECK(!session->fast_title);
    CHECK_EQ_INT(g_Palette->tone, 0);
    for (int edge = 1; edge <= 26; edge++) {
        Wait_VSync(clock);
        CHECK_EQ_INT(M_Revealed(), edge == 26);
        CHECK_EQ_INT(g_Palette->tone, edge < 25 ? edge * 4 : 100);
    }
    CHECK(!M_Revealed());
    CHECK_EQ_INT(m_AudioCount, 3);
    CHECK_EQ_INT(session->seed, 1);
    Arena_Free(&arena);
}

TEST(return_fade_stays_complete_after_a_counter_reset)
{
    ARENA arena;
    M_InitReveal(&arena);
    WAIT_CLOCK *const clock = &g_Program.run.clock;
    CHECK(Result_Ignore(g_SceneTitle.begin(SCENE_OPENING)));
    CHECK(Result_Ignore(g_SceneTitle.begin(SCENE_SELECTION)));
    for (size_t edge = 0; edge < 26; edge++) {
        Wait_VSync(clock);
        M_Revealed();
    }
    CHECK(!M_Revealed());
    Wait_ResetFrame(clock);
    CHECK(!M_Revealed());
    Arena_Free(&arena);
}

typedef struct {
    SCENE request;
    bool sensed;
    bool quit;
} M_OUT;

static void M_Init(ARENA *const arena)
{
    Fake_Reset();
    memset(&g_Program, 0, sizeof(g_Program));
    memset(&fake_Assets, 0, sizeof(fake_Assets));
    TITLE_ASSETS *const assets = &fake_Assets.title;
    SESSION *const session = &g_Program.run.session;
    Arena_Init(arena, "TH03 opening test", 2 * 1024 * 1024);
    Video_Init(Arena_Allocator(arena));
    Palette_Init();
    Text_InitRam();
    memset(assets, 0, sizeof(*assets));
    assets->title.width = assets->background.width = 640;
    assets->title.height = assets->background.height = 400;
    assets->title.pixels = Arena_AllocZ(arena, VIDEO_VISIBLE_SIZE);
    assets->background.pixels = Arena_AllocZ(arena, VIDEO_VISIBLE_SIZE);
    assets->window = (BFNT) {
        .width = 16,
        .height = 128,
        .count = 3,
        .bits_per_pixel = 4,
        .pixels = Arena_AllocZ(arena, 16 * 128 * 3),
    };
    for (size_t i = 0; i < 256; i++) {
        assets->gaiji[i].advance = 16;
        assets->gaiji[i].rows[0] = (uint16_t)(i << 8);
    }
    assets->space.advance = 8;
    session->fast_title = true;
    CHECK(Result_Ignore(g_SceneTitle.begin(SCENE_OPENING)));
}

// Updates the title with input; request is SCENE_COUNT when none is made.
static M_OUT M_Update(const INPUT_FRAME *const input)
{
    fake_Input = *input;
    fake_Scene.last_request = SCENE_COUNT;
    const int keeps = Fake_CallCount("Input_Keep");
    g_SceneTitle.update();
    return (M_OUT) {
        .request = fake_Scene.last_request,
        .sensed = Fake_CallCount("Input_Keep") > keeps,
        .quit = fake_Scene.last_request == SCENE_NONE,
    };
}

static M_OUT M_Edge(WAIT_CLOCK *const clock, const uint16_t keys)
{
    const INPUT_FRAME input = { .single = keys };
    Wait_VSync(clock);
    return M_Update(&input);
}

static void M_Main(WAIT_CLOCK *const clock)
{
    for (size_t i = 0; i < 26; i++) {
        M_Edge(clock, 0);
    }
    CHECK_EQ_INT(g_Palette->tone, 100);
    M_Edge(clock, GAME_KEY_OK);
    for (size_t i = 0; i < 15; i++) {
        M_Edge(clock, 0);
    }
    CHECK_EQ_INT(g_Text->cells[17][25].rows[0], 0x30);
    CHECK_EQ_INT(MainMenu_GetView().selection, 0);
    CHECK(MainMenu_GetView().input_allowed);
}

TEST(title_reveal_merges_p1_input_and_initial_menu_accepts_held_confirm)
{
    ARENA arena;
    M_Init(&arena);
    SESSION *const session = &g_Program.run.session;
    WAIT_CLOCK *const clock = &g_Program.run.clock;
    for (size_t i = 0; i < 26; i++) {
        M_Edge(clock, 0);
    }
    INPUT_FRAME input = { .players = { GAME_KEY_SHOT, 0 } };
    Wait_VSync(clock);
    M_Update(&input);
    M_OUT events = {};
    for (size_t i = 0; i < 15; i++) {
        Wait_VSync(clock);
        events = M_Update(&input);
    }
    CHECK_EQ_INT(events.request, SCENE_SELECTION);
    CHECK(!M_Update(&(INPUT_FRAME) {}).sensed);
    CHECK_EQ_INT(session->seed, 2);
    Arena_Free(&arena);
}

TEST(options_suspend_seed_updates_and_keep_the_input_sample_across_the_box)
{
    ARENA arena;
    M_Init(&arena);
    SESSION *const session = &g_Program.run.session;
    WAIT_CLOCK *const clock = &g_Program.run.clock;
    M_Main(clock);
    for (size_t i = 0; i < 4; i++) {
        M_Edge(clock, GAME_KEY_DOWN);
        M_Edge(clock, 0);
    }
    M_Edge(clock, GAME_KEY_OK);
    CHECK_EQ_INT(MainMenu_GetView().kind, MAIN_MENU_OPTIONS);
    const uint32_t seed = session->seed;
    CHECK(M_Edge(clock, 0).sensed);
    for (size_t i = 0; i < 12; i++) {
        M_Edge(clock, GAME_KEY_RIGHT);
        CHECK_EQ_INT(session->seed, seed);
    }
    M_Edge(clock, GAME_KEY_RIGHT);
    CHECK_EQ_INT(g_Text->cells[17][38].rows[0], 0x71);
    CHECK_EQ_INT(session->options.rank, 0);
    CHECK_EQ_INT(session->seed, seed + 1);
    M_Edge(clock, GAME_KEY_RIGHT);
    CHECK_EQ_INT(session->options.rank, 1);
    CHECK_EQ_INT(g_Text->cells[17][37].rows[0], 0x74);
    CHECK_EQ_INT(g_Text->cells[21][23].rows[0], 0);
    CHECK_EQ_INT(g_Text->cells[21][32].rows[0], 0x48);
    CHECK_EQ_INT(g_Text->cells[22][32].rows[0], 0);
    Arena_Free(&arena);
}

TEST(attract_timeout_counts_only_title_input_iterations)
{
    ARENA arena;
    M_Init(&arena);
    SESSION *const session = &g_Program.run.session;
    WAIT_CLOCK *const clock = &g_Program.run.clock;
    for (size_t i = 0; i < 26 + 519; i++) {
        CHECK_EQ_INT(M_Edge(clock, 0).request, SCENE_COUNT);
        if (i < 56) {
            CHECK_EQ_INT(clock->count1, 0);
        }
    }
    CHECK_EQ_INT(session->seed, 520);
    CHECK_EQ_INT(M_Edge(clock, GAME_KEY_OK).request, SCENE_COUNT);
    CHECK_EQ_INT(g_Palette->tone, 100);
    CHECK_EQ_INT(session->seed, 600);
    CHECK_EQ_INT(session->mode, SESSION_DEMO);
    CHECK_EQ_INT(session->paletted[0], 3);
    CHECK_EQ_INT(session->paletted[1], 1);
    const uint16_t count = clock->count1;
    for (size_t edge = 1; edge <= 18; edge++) {
        const INPUT_FRAME held = { .single = GAME_KEY_CANCEL };
        CHECK(!M_Update(&held).sensed);
        const M_OUT events = M_Edge(clock, GAME_KEY_CANCEL);
        CHECK(!events.sensed);
        CHECK_EQ_INT(
            events.request, edge == 18 ? SCENE_STAGE_INTRO : SCENE_COUNT);
        CHECK_EQ_INT(session->seed, 600);
        CHECK_EQ_INT(clock->count1, count + edge);
    }
    CHECK_EQ_INT(g_Palette->tone, 0);
    CHECK(!M_Update(&(INPUT_FRAME) {}).sensed);
    Arena_Free(&arena);
}

TEST(options_shrink_preserves_release_lock_and_defers_quit_to_the_next_edge)
{
    ARENA arena;
    M_Init(&arena);
    SESSION *const session = &g_Program.run.session;
    WAIT_CLOCK *const clock = &g_Program.run.clock;
    M_Main(clock);
    for (size_t i = 0; i < 4; i++) {
        M_Edge(clock, GAME_KEY_DOWN);
        M_Edge(clock, 0);
    }
    M_Edge(clock, GAME_KEY_OK);
    for (size_t i = 0; i < 14; i++) {
        M_Edge(clock, 0);
    }
    CHECK_EQ_INT(g_Text->cells[19][35].rows[0], 0xcf);
    CHECK_EQ_INT(g_Text->cells[19][37].rows[0], 0xcf);
    CHECK_EQ_INT(g_Text->cells[19][39].rows[0], 0x5a);
    CHECK_EQ_INT(g_Text->cells[19][41].rows[0], 0x5b);
    CHECK_EQ_INT(g_Text->cells[19][47].rows[0], 0xcf);
    M_Edge(clock, GAME_KEY_CANCEL);
    CHECK_EQ_INT(MainMenu_GetView().kind, MAIN_MENU_MAIN);
    const uint32_t seed = session->seed;
    M_Edge(clock, GAME_KEY_CANCEL);
    for (size_t i = 0; i < 13; i++) {
        CHECK(!M_Edge(clock, GAME_KEY_CANCEL).quit);
        CHECK_EQ_INT(session->seed, seed);
    }
    CHECK(!M_Edge(clock, GAME_KEY_CANCEL).quit);
    CHECK_EQ_INT(g_Text->cells[17][25].rows[0], 0x30);
    CHECK_EQ_INT(MainMenu_GetView().selection, 4);
    CHECK_EQ_INT(session->seed, seed + 1);
    CHECK(!M_Edge(clock, GAME_KEY_CANCEL).quit);
    M_Edge(clock, 0);
    CHECK(!M_Edge(clock, GAME_KEY_CANCEL).quit);
    CHECK(!M_Update(&(INPUT_FRAME) {}).quit);
    CHECK(M_Edge(clock, 0).quit);
    Arena_Free(&arena);
}

TEST(versus_accepts_held_confirm_and_return_keeps_the_main_selection)
{
    ARENA arena;
    M_Init(&arena);
    SESSION *const session = &g_Program.run.session;
    WAIT_CLOCK *const clock = &g_Program.run.clock;
    M_Main(clock);
    M_Edge(clock, GAME_KEY_DOWN);
    M_Edge(clock, 0);
    const uint32_t seed = session->seed;
    M_Edge(clock, GAME_KEY_OK);
    M_OUT events = {};
    for (size_t i = 0; i < 13; i++) {
        events = M_Edge(clock, GAME_KEY_OK);
        CHECK_EQ_INT(session->seed, seed);
    }
    CHECK_EQ_INT(events.request, SCENE_SELECTION);
    CHECK_EQ_INT(session->mode, SESSION_VERSUS_CPU);
    CHECK(!M_Update(&(INPUT_FRAME) {}).sensed);
    CHECK_EQ_INT(session->paletted[0], 1);
    CHECK_EQ_INT(session->paletted[1], 1);
    CHECK(!session->fast_title);
    CHECK(Result_Ignore(g_SceneTitle.begin(SCENE_MUSIC_ROOM)));
    for (size_t i = 0; i < 26; i++) {
        CHECK_EQ_INT(M_Edge(clock, 0).request, SCENE_COUNT);
    }
    CHECK(!session->fast_title);
    M_Edge(clock, GAME_KEY_OK);
    for (size_t i = 0; i < 15; i++) {
        CHECK_EQ_INT(M_Edge(clock, GAME_KEY_OK).request, SCENE_COUNT);
    }
    CHECK_EQ_INT(MainMenu_GetView().selection, 1);
    CHECK(!MainMenu_GetView().input_allowed);
    CHECK_EQ_INT(session->seed, seed + 3);
    CHECK_EQ_INT(g_Text->cells[17][25].rows[0], 0);
    CHECK_EQ_INT(M_Edge(clock, GAME_KEY_OK).request, SCENE_COUNT);
    CHECK_EQ_INT(g_Text->cells[17][25].rows[0], 0x30);
    M_Edge(clock, 0);
    CHECK_EQ_INT(M_Edge(clock, GAME_KEY_OK).request, SCENE_COUNT);
    CHECK_EQ_INT(MainMenu_GetView().kind, MAIN_MENU_MAIN);
    CHECK_EQ_INT(g_Text->cells[17][25].rows[0], 0);
    Arena_Free(&arena);
}

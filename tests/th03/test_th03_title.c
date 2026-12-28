#include "tests/test.h"
#include "tests/th03/fakes/audio.h"
#include "tests/th03/fakes/fake.h"
#include "tests/th03/fakes/input.h"
#include "tests/th03/fakes/program.h"
#include "tests/th03/fakes/scene.h"
#include "th03/display/text.h"
#include "th03/display/video.h"
#include "th03/scenes/opening.h"
#include "th03/scenes/title.h"

#include "core/base/arena.h"
#include "pc98/zun/menu.h"
#include "pc98/zun/palette.h"

#include <string.h>

// Returns how many song commands (stop, load, start) were sent; checks
// that every song loaded is the title's.
static size_t M_SongCommands(void)
{
    CHECK_EQ_INT(
        FakeAudio_Count(FAKE_AUDIO_LOAD_SONG, MUSIC_OP),
        FakeAudio_Count(FAKE_AUDIO_LOAD_SONG, FAKE_AUDIO_ANY));
    return FakeAudio_Count(FAKE_AUDIO_STOP_SONG, FAKE_AUDIO_ANY)
        + FakeAudio_Count(FAKE_AUDIO_LOAD_SONG, FAKE_AUDIO_ANY)
        + FakeAudio_Count(FAKE_AUDIO_START_SONG, FAKE_AUDIO_ANY);
}

// Returns the nth song command sent, or -1 past the last.
static int M_SongCommand(size_t n)
{
    for (size_t i = 0; i < fake_Audio.count; i++) {
        const FAKE_AUDIO_KIND kind = fake_Audio.calls[i].kind;
        if (kind != FAKE_AUDIO_STOP_SONG && kind != FAKE_AUDIO_LOAD_SONG
            && kind != FAKE_AUDIO_START_SONG) {
            continue;
        }
        if (n == 0) {
            return (int)kind;
        }
        n--;
    }
    return -1;
}

static void M_InitReveal(ARENA *const arena)
{
    Fake_Reset();
    Settings_Set(&(const SETTINGS) {});
    Session_Init();
    memset(&fake_Assets, 0, sizeof(fake_Assets));
    Wait_BeginApplication();
    Menu_SetStrategy(&g_TitleMenu);
    CHECK(Result_Ignore(g_SceneOpening.begin(SCENE_NONE)));
    TITLE_ASSETS *const assets = &fake_Assets.title;
    FakeAudio_Reset();
    Arena_Create(arena, "TH03 title test", 2 * 1024 * 1024);
    Video_Init(Arena_Allocator(arena));
    Palette_Bind(Video_SetDac);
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
    const SESSION *const session = g_Session;
    Video_SetMode(VIDEO_200_LINES);
    CHECK(Result_Ignore(g_SceneTitle.begin(SCENE_OPENING)));
    CHECK_EQ_INT(g_Video->mode, VIDEO_400_LINES);
    CHECK_EQ_INT(M_SongCommands(), 2);
    CHECK_EQ_INT(M_SongCommand(0), FAKE_AUDIO_STOP_SONG);
    CHECK_EQ_INT(M_SongCommand(1), FAKE_AUDIO_LOAD_SONG);
    CHECK(session->fast_title);
    CHECK_EQ_INT(g_Video->visible_page, 1);
    CHECK_EQ_INT(g_Video->pages[0][158], 11);
    CHECK_EQ_INT(g_Video->pages[1][160], 11);
    CHECK(!M_Revealed());
    for (int edge = 1; edge <= 178; edge++) {
        Wait_VSync();
        const bool complete = M_Revealed();
        CHECK_EQ_INT(M_SongCommands(), edge < 160 ? 2 : 3);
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
    CHECK_EQ_INT(M_SongCommand(2), FAKE_AUDIO_START_SONG);
    CHECK_EQ_INT(M_SongCommands(), 3);
    Arena_Free(&arena);
}

TEST(fast_return_uses_twenty_six_aligned_waits_and_toggles_the_resident_flag)
{
    ARENA arena;
    M_InitReveal(&arena);
    const SESSION *const session = g_Session;
    CHECK(!Session_FlipFastTitle());
    Video_SetMode(VIDEO_200_LINES);
    CHECK(Result_Ignore(g_SceneTitle.begin(SCENE_OPENING)));
    CHECK_EQ_INT(g_Video->mode, VIDEO_400_LINES);
    CHECK_EQ_INT(M_SongCommands(), 3);
    CHECK_EQ_INT(M_SongCommand(0), FAKE_AUDIO_STOP_SONG);
    CHECK_EQ_INT(M_SongCommand(1), FAKE_AUDIO_LOAD_SONG);
    CHECK_EQ_INT(M_SongCommand(2), FAKE_AUDIO_START_SONG);
    CHECK(!session->fast_title);
    CHECK_EQ_INT(g_Palette->tone, 0);
    for (int edge = 1; edge <= 26; edge++) {
        Wait_VSync();
        CHECK_EQ_INT(M_Revealed(), edge == 26);
        CHECK_EQ_INT(g_Palette->tone, edge < 25 ? edge * 4 : 100);
    }
    CHECK(!M_Revealed());
    CHECK_EQ_INT(M_SongCommands(), 3);
    CHECK_EQ_INT(session->seed, 1);
    Arena_Free(&arena);
}

TEST(return_fade_stays_complete_after_a_counter_reset)
{
    ARENA arena;
    M_InitReveal(&arena);
    CHECK(Result_Ignore(g_SceneTitle.begin(SCENE_OPENING)));
    CHECK(Result_Ignore(g_SceneTitle.begin(SCENE_SELECT)));
    for (size_t edge = 0; edge < 26; edge++) {
        Wait_VSync();
        M_Revealed();
    }
    CHECK(!M_Revealed());
    Wait_ResetFrame();
    CHECK(!M_Revealed());
    Arena_Free(&arena);
}

typedef struct {
    SCENE_EVENT request;
    bool sensed;
    bool quit;
} M_OUT;

static void M_Init(ARENA *const arena)
{
    Fake_Reset();
    Settings_Set(&(const SETTINGS) {});
    Session_Init();
    memset(&fake_Assets, 0, sizeof(fake_Assets));
    Wait_BeginApplication();
    Menu_SetStrategy(&g_TitleMenu);
    CHECK(Result_Ignore(g_SceneOpening.begin(SCENE_NONE)));
    TITLE_ASSETS *const assets = &fake_Assets.title;
    Arena_Create(arena, "TH03 opening test", 2 * 1024 * 1024);
    Video_Init(Arena_Allocator(arena));
    Palette_Bind(Video_SetDac);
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
    CHECK(!Session_FlipFastTitle());
    CHECK(Result_Ignore(g_SceneTitle.begin(SCENE_OPENING)));
}

// Updates the title with input; request is FAKE_SCENE_NO_EVENT when none
// is made.
static M_OUT M_Update(const INPUT_FRAME *const input)
{
    fake_Input = *input;
    fake_Scene.event = FAKE_SCENE_NO_EVENT;
    const int keeps = Fake_CallCount("Input_Keep");
    g_SceneTitle.update();
    return (M_OUT) {
        .request = fake_Scene.event,
        .sensed = Fake_CallCount("Input_Keep") > keeps,
        .quit = fake_Scene.event == SCENE_EVENT_SHUTDOWN,
    };
}

static M_OUT M_Edge(const uint16_t keys)
{
    const INPUT_FRAME input = { .single = keys };
    Wait_VSync();
    return M_Update(&input);
}

static void M_Main(void)
{
    for (size_t i = 0; i < 26; i++) {
        M_Edge(0);
    }
    CHECK_EQ_INT(g_Palette->tone, 100);
    M_Edge(GAME_KEY_OK);
    for (size_t i = 0; i < 15; i++) {
        M_Edge(0);
    }
    CHECK_EQ_INT(g_Text->cells[17][25].rows[0], 0x30);
    CHECK_EQ_INT(g_Menu->selection, 0);
    CHECK(g_Menu->gates[g_Menu->page].input_allowed);
}

TEST(title_reveal_merges_p1_input_and_initial_menu_accepts_held_confirm)
{
    ARENA arena;
    M_Init(&arena);
    const SESSION *const session = g_Session;
    for (size_t i = 0; i < 26; i++) {
        M_Edge(0);
    }
    INPUT_FRAME input = { .players = { GAME_KEY_SHOT, 0 } };
    Wait_VSync();
    M_Update(&input);
    M_OUT events = {};
    for (size_t i = 0; i < 15; i++) {
        Wait_VSync();
        events = M_Update(&input);
    }
    CHECK_EQ_INT(events.request, SCENE_EVENT_OPEN_SELECT);
    CHECK(!M_Update(&(INPUT_FRAME) {}).sensed);
    CHECK_EQ_INT(session->seed, 2);
    Arena_Free(&arena);
}

TEST(options_suspend_seed_updates_and_keep_the_input_sample_across_the_box)
{
    ARENA arena;
    M_Init(&arena);
    const SESSION *const session = g_Session;
    M_Main();
    for (size_t i = 0; i < 4; i++) {
        M_Edge(GAME_KEY_DOWN);
        M_Edge(0);
    }
    M_Edge(GAME_KEY_OK);
    CHECK_EQ_INT(g_Menu->page, MENU_PAGE_OPTIONS);
    const uint32_t seed = session->seed;
    CHECK(M_Edge(0).sensed);
    for (size_t i = 0; i < 12; i++) {
        M_Edge(GAME_KEY_RIGHT);
        CHECK_EQ_INT(session->seed, seed);
    }
    M_Edge(GAME_KEY_RIGHT);
    CHECK_EQ_INT(g_Text->cells[17][38].rows[0], 0x71);
    CHECK_EQ_INT(session->options.difficulty, 0);
    CHECK_EQ_INT(session->seed, seed + 1);
    M_Edge(GAME_KEY_RIGHT);
    CHECK_EQ_INT(session->options.difficulty, 1);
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
    const SESSION *const session = g_Session;
    for (size_t i = 0; i < 26 + 519; i++) {
        CHECK_EQ_INT(M_Edge(0).request, FAKE_SCENE_NO_EVENT);
        if (i < 56) {
            CHECK_EQ_INT(g_WaitVSync->count1, 0);
        }
    }
    CHECK_EQ_INT(session->seed, 520);
    CHECK_EQ_INT(M_Edge(GAME_KEY_OK).request, FAKE_SCENE_NO_EVENT);
    CHECK_EQ_INT(g_Palette->tone, 100);
    CHECK_EQ_INT(session->seed, 600);
    CHECK_EQ_INT(session->mode, SESSION_DEMO);
    CHECK_EQ_INT(session->paletted[0], 3);
    CHECK_EQ_INT(session->paletted[1], 1);
    const uint16_t count = g_WaitVSync->count1;
    for (size_t edge = 1; edge <= 18; edge++) {
        const INPUT_FRAME held = { .single = GAME_KEY_CANCEL };
        CHECK(!M_Update(&held).sensed);
        const M_OUT events = M_Edge(GAME_KEY_CANCEL);
        CHECK(!events.sensed);
        CHECK_EQ_INT(
            events.request,
            edge == 18 ? SCENE_EVENT_START : FAKE_SCENE_NO_EVENT);
        CHECK_EQ_INT(session->seed, 600);
        CHECK_EQ_INT(g_WaitVSync->count1, count + edge);
    }
    CHECK_EQ_INT(g_Palette->tone, 0);
    CHECK(!M_Update(&(INPUT_FRAME) {}).sensed);
    Arena_Free(&arena);
}

TEST(options_shrink_preserves_release_lock_and_defers_quit_to_the_next_edge)
{
    ARENA arena;
    M_Init(&arena);
    const SESSION *const session = g_Session;
    M_Main();
    for (size_t i = 0; i < 4; i++) {
        M_Edge(GAME_KEY_DOWN);
        M_Edge(0);
    }
    M_Edge(GAME_KEY_OK);
    for (size_t i = 0; i < 14; i++) {
        M_Edge(0);
    }
    CHECK_EQ_INT(g_Text->cells[19][35].rows[0], 0xcf);
    CHECK_EQ_INT(g_Text->cells[19][37].rows[0], 0xcf);
    CHECK_EQ_INT(g_Text->cells[19][39].rows[0], 0x5a);
    CHECK_EQ_INT(g_Text->cells[19][41].rows[0], 0x5b);
    CHECK_EQ_INT(g_Text->cells[19][47].rows[0], 0xcf);
    M_Edge(GAME_KEY_CANCEL);
    CHECK_EQ_INT(g_Menu->page, MENU_PAGE_MAIN);
    const uint32_t seed = session->seed;
    M_Edge(GAME_KEY_CANCEL);
    for (size_t i = 0; i < 13; i++) {
        CHECK(!M_Edge(GAME_KEY_CANCEL).quit);
        CHECK_EQ_INT(session->seed, seed);
    }
    CHECK(!M_Edge(GAME_KEY_CANCEL).quit);
    CHECK_EQ_INT(g_Text->cells[17][25].rows[0], 0x30);
    CHECK_EQ_INT(g_Menu->selection, 4);
    CHECK_EQ_INT(session->seed, seed + 1);
    CHECK(!M_Edge(GAME_KEY_CANCEL).quit);
    M_Edge(0);
    CHECK(!M_Edge(GAME_KEY_CANCEL).quit);
    CHECK(!M_Update(&(INPUT_FRAME) {}).quit);
    CHECK(M_Edge(0).quit);
    Arena_Free(&arena);
}

TEST(versus_accepts_held_confirm_and_return_keeps_the_main_selection)
{
    ARENA arena;
    M_Init(&arena);
    const SESSION *const session = g_Session;
    M_Main();
    M_Edge(GAME_KEY_DOWN);
    M_Edge(0);
    const uint32_t seed = session->seed;
    M_Edge(GAME_KEY_OK);
    M_OUT events = {};
    for (size_t i = 0; i < 13; i++) {
        events = M_Edge(GAME_KEY_OK);
        CHECK_EQ_INT(session->seed, seed);
    }
    CHECK_EQ_INT(events.request, SCENE_EVENT_OPEN_SELECT);
    CHECK_EQ_INT(session->mode, SESSION_VERSUS_CPU);
    CHECK(!M_Update(&(INPUT_FRAME) {}).sensed);
    CHECK_EQ_INT(session->paletted[0], 1);
    CHECK_EQ_INT(session->paletted[1], 1);
    CHECK(!session->fast_title);
    CHECK(Result_Ignore(g_SceneTitle.begin(SCENE_MUSIC_ROOM)));
    for (size_t i = 0; i < 26; i++) {
        CHECK_EQ_INT(M_Edge(0).request, FAKE_SCENE_NO_EVENT);
    }
    CHECK(!session->fast_title);
    M_Edge(GAME_KEY_OK);
    for (size_t i = 0; i < 15; i++) {
        CHECK_EQ_INT(M_Edge(GAME_KEY_OK).request, FAKE_SCENE_NO_EVENT);
    }
    CHECK_EQ_INT(g_Menu->selection, 1);
    CHECK(!g_Menu->gates[g_Menu->page].input_allowed);
    CHECK_EQ_INT(session->seed, seed + 3);
    CHECK_EQ_INT(g_Text->cells[17][25].rows[0], 0);
    CHECK_EQ_INT(M_Edge(GAME_KEY_OK).request, FAKE_SCENE_NO_EVENT);
    CHECK_EQ_INT(g_Text->cells[17][25].rows[0], 0x30);
    M_Edge(0);
    CHECK_EQ_INT(M_Edge(GAME_KEY_OK).request, FAKE_SCENE_NO_EVENT);
    CHECK_EQ_INT(g_Menu->page, MENU_PAGE_NONE);
    CHECK_EQ_INT(g_Text->cells[17][25].rows[0], 0);
    Arena_Free(&arena);
}

#include "tests/test.h"
#include "th03/display/palette.h"
#include "th03/display/text.h"
#include "th03/display/video.h"
#include "th03/screens/main_menu.h"
#include "th03/screens/opening.h"

#include "core/base/arena.h"

#include <string.h>

static void M_Init(
    ARENA *const arena, OPENING_ASSETS *const assets, SESSION *const session,
    WAIT_CLOCK *const clock)
{
    Arena_Init(arena, "TH03 opening test", 2 * 1024 * 1024);
    Video_Init(Arena_Allocator(arena));
    Palette_Init();
    Text_InitRam();
    memset(assets, 0, sizeof(*assets));
    assets->title.width = assets->background.width = 640;
    assets->title.height = assets->background.height = 400;
    assets->title.pixels = Arena_AllocZ(arena, VIDEO_VISIBLE_SIZE);
    assets->background.pixels = Arena_AllocZ(arena, VIDEO_VISIBLE_SIZE);
    assets->window = (BFNT) { .width = 16,
                              .height = 128,
                              .count = 3,
                              .bits_per_pixel = 4,
                              .pixels = Arena_AllocZ(arena, 16 * 128 * 3) };
    for (size_t i = 0; i < 256; i++) {
        assets->gaiji[i].advance = 16;
        assets->gaiji[i].rows[0] = (uint16_t)(i << 8);
    }
    assets->space.advance = 8;
    memset(session, 0, sizeof(*session));
    session->fast_title = true;
    memset(clock, 0, sizeof(*clock));
    Opening_Begin(assets, session, clock);
}

static OPENING_EVENTS M_Edge(WAIT_CLOCK *const clock, const uint16_t keys)
{
    const INPUT_FRAME input = { .single = keys };
    Wait_VSync(clock);
    return Opening_Update(&input, true);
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
    OPENING_ASSETS assets;
    SESSION session;
    WAIT_CLOCK clock;
    M_Init(&arena, &assets, &session, &clock);
    for (size_t i = 0; i < 26; i++) {
        M_Edge(&clock, 0);
    }
    INPUT_FRAME input = { .players = { GAME_KEY_SHOT, 0 } };
    Wait_VSync(&clock);
    Opening_Update(&input, true);
    OPENING_EVENTS events = {};
    for (size_t i = 0; i < 15; i++) {
        Wait_VSync(&clock);
        events = Opening_Update(&input, true);
    }
    CHECK_EQ_INT(events.action, OPENING_STORY);
    CHECK(!Opening_Update(&(INPUT_FRAME) {}, true).sensed);
    CHECK_EQ_INT(session.seed, 2);
    Arena_Free(&arena);
}

TEST(options_suspend_seed_updates_and_keep_the_input_sample_across_the_box)
{
    ARENA arena;
    OPENING_ASSETS assets;
    SESSION session;
    WAIT_CLOCK clock;
    M_Init(&arena, &assets, &session, &clock);
    M_Main(&clock);
    for (size_t i = 0; i < 4; i++) {
        M_Edge(&clock, GAME_KEY_DOWN);
        M_Edge(&clock, 0);
    }
    M_Edge(&clock, GAME_KEY_OK);
    CHECK_EQ_INT(MainMenu_GetView().kind, MAIN_MENU_OPTIONS);
    const uint32_t seed = session.seed;
    CHECK(M_Edge(&clock, 0).sensed);
    for (size_t i = 0; i < 12; i++) {
        M_Edge(&clock, GAME_KEY_RIGHT);
        CHECK_EQ_INT(session.seed, seed);
    }
    M_Edge(&clock, GAME_KEY_RIGHT);
    CHECK_EQ_INT(g_Text->cells[17][38].rows[0], 0x71);
    CHECK_EQ_INT(session.options.rank, 0);
    CHECK_EQ_INT(session.seed, seed + 1);
    M_Edge(&clock, GAME_KEY_RIGHT);
    CHECK_EQ_INT(session.options.rank, 1);
    CHECK_EQ_INT(g_Text->cells[17][37].rows[0], 0x74);
    CHECK_EQ_INT(g_Text->cells[21][23].rows[0], 0);
    CHECK_EQ_INT(g_Text->cells[21][32].rows[0], 0x48);
    CHECK_EQ_INT(g_Text->cells[22][32].rows[0], 0);
    Arena_Free(&arena);
}

TEST(attract_timeout_counts_only_title_input_iterations)
{
    ARENA arena;
    OPENING_ASSETS assets;
    SESSION session;
    WAIT_CLOCK clock;
    M_Init(&arena, &assets, &session, &clock);
    for (size_t i = 0; i < 26 + 519; i++) {
        CHECK_EQ_INT(M_Edge(&clock, 0).action, OPENING_NONE);
        if (i < 56) {
            CHECK_EQ_INT(clock.count1, 0);
        }
    }
    CHECK_EQ_INT(session.seed, 520);
    CHECK_EQ_INT(M_Edge(&clock, GAME_KEY_OK).action, OPENING_NONE);
    CHECK_EQ_INT(g_Palette->tone, 100);
    CHECK_EQ_INT(session.seed, 600);
    CHECK_EQ_INT(session.mode, SESSION_DEMO);
    CHECK_EQ_INT(session.paletted[0], 3);
    CHECK_EQ_INT(session.paletted[1], 1);
    const uint16_t count = clock.count1;
    for (size_t edge = 1; edge <= 18; edge++) {
        const INPUT_FRAME held = { .single = GAME_KEY_CANCEL };
        CHECK(!Opening_Update(&held, true).sensed);
        const OPENING_EVENTS events = M_Edge(&clock, GAME_KEY_CANCEL);
        CHECK(!events.sensed);
        CHECK_EQ_INT(events.action, edge == 18 ? OPENING_DEMO : OPENING_NONE);
        CHECK_EQ_INT(session.seed, 600);
        CHECK_EQ_INT(clock.count1, count + edge);
    }
    CHECK_EQ_INT(g_Palette->tone, 0);
    CHECK(!Opening_Update(&(INPUT_FRAME) {}, true).sensed);
    Arena_Free(&arena);
}

TEST(options_shrink_preserves_release_lock_and_defers_quit_to_the_next_edge)
{
    ARENA arena;
    OPENING_ASSETS assets;
    SESSION session;
    WAIT_CLOCK clock;
    M_Init(&arena, &assets, &session, &clock);
    M_Main(&clock);
    for (size_t i = 0; i < 4; i++) {
        M_Edge(&clock, GAME_KEY_DOWN);
        M_Edge(&clock, 0);
    }
    M_Edge(&clock, GAME_KEY_OK);
    for (size_t i = 0; i < 14; i++) {
        M_Edge(&clock, 0);
    }
    CHECK_EQ_INT(g_Text->cells[19][35].rows[0], 0xcf);
    CHECK_EQ_INT(g_Text->cells[19][37].rows[0], 0xcf);
    CHECK_EQ_INT(g_Text->cells[19][39].rows[0], 0x5a);
    CHECK_EQ_INT(g_Text->cells[19][41].rows[0], 0x5b);
    CHECK_EQ_INT(g_Text->cells[19][47].rows[0], 0xcf);
    M_Edge(&clock, GAME_KEY_CANCEL);
    CHECK_EQ_INT(MainMenu_GetView().kind, MAIN_MENU_MAIN);
    const uint32_t seed = session.seed;
    M_Edge(&clock, GAME_KEY_CANCEL);
    for (size_t i = 0; i < 13; i++) {
        CHECK(!M_Edge(&clock, GAME_KEY_CANCEL).quit);
        CHECK_EQ_INT(session.seed, seed);
    }
    CHECK(!M_Edge(&clock, GAME_KEY_CANCEL).quit);
    CHECK_EQ_INT(g_Text->cells[17][25].rows[0], 0x30);
    CHECK_EQ_INT(MainMenu_GetView().selection, 4);
    CHECK_EQ_INT(session.seed, seed + 1);
    CHECK(!M_Edge(&clock, GAME_KEY_CANCEL).quit);
    M_Edge(&clock, 0);
    CHECK(!M_Edge(&clock, GAME_KEY_CANCEL).quit);
    CHECK(!Opening_Update(&(INPUT_FRAME) {}, true).quit);
    CHECK(M_Edge(&clock, 0).quit);
    Arena_Free(&arena);
}

TEST(versus_accepts_held_confirm_and_return_keeps_the_main_selection)
{
    ARENA arena;
    OPENING_ASSETS assets;
    SESSION session;
    WAIT_CLOCK clock;
    M_Init(&arena, &assets, &session, &clock);
    M_Main(&clock);
    M_Edge(&clock, GAME_KEY_DOWN);
    M_Edge(&clock, 0);
    const uint32_t seed = session.seed;
    M_Edge(&clock, GAME_KEY_OK);
    OPENING_EVENTS events = {};
    for (size_t i = 0; i < 13; i++) {
        events = M_Edge(&clock, GAME_KEY_OK);
        CHECK_EQ_INT(session.seed, seed);
    }
    CHECK_EQ_INT(events.action, OPENING_VERSUS);
    CHECK_EQ_INT(events.versus_choice, 0);
    CHECK(!Opening_Update(&(INPUT_FRAME) {}, true).sensed);
    CHECK_EQ_INT(session.paletted[0], 1);
    CHECK_EQ_INT(session.paletted[1], 1);
    CHECK(!session.fast_title);
    Opening_Return();
    for (size_t i = 0; i < 26; i++) {
        CHECK_EQ_INT(M_Edge(&clock, 0).action, OPENING_NONE);
    }
    CHECK(!session.fast_title);
    M_Edge(&clock, GAME_KEY_OK);
    for (size_t i = 0; i < 15; i++) {
        CHECK_EQ_INT(M_Edge(&clock, GAME_KEY_OK).action, OPENING_NONE);
    }
    CHECK_EQ_INT(MainMenu_GetView().selection, 1);
    CHECK(!MainMenu_GetView().input_allowed);
    CHECK_EQ_INT(session.seed, seed + 3);
    CHECK_EQ_INT(g_Text->cells[17][25].rows[0], 0);
    CHECK_EQ_INT(M_Edge(&clock, GAME_KEY_OK).action, OPENING_NONE);
    CHECK_EQ_INT(g_Text->cells[17][25].rows[0], 0x30);
    M_Edge(&clock, 0);
    CHECK_EQ_INT(M_Edge(&clock, GAME_KEY_OK).action, OPENING_NONE);
    CHECK_EQ_INT(MainMenu_GetView().kind, MAIN_MENU_MAIN);
    CHECK_EQ_INT(g_Text->cells[17][25].rows[0], 0);
    Arena_Free(&arena);
}

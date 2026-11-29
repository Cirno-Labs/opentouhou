#include "tests/test.h"
#include "th03/display/palette.h"
#include "th03/display/text.h"
#include "th03/display/video.h"
#include "th03/screens/selection.h"

#include "core/base/arena.h"

#include <string.h>

typedef struct {
    ARENA arena;
    SELECTION_ASSETS assets;
    TEXT_GLYPH gaiji[256];
    SESSION session;
    WAIT_CLOCK clock;
} FIXTURE;

static void M_Init(FIXTURE *const fixture, const SELECTION_KIND kind)
{
    memset(fixture, 0, sizeof(*fixture));
    Arena_Init(&fixture->arena, "TH03 selection test", 2 * 1024 * 1024);
    Video_Init(Arena_Allocator(&fixture->arena));
    Palette_Init();
    Text_InitRam();
    SELECTION_ASSETS *const assets = &fixture->assets;
    const SPRITE_PIXEL *const pixels =
        Arena_AllocZ(&fixture->arena, 192 * 192 * 2 * sizeof(SPRITE_PIXEL));
    const SPRITE_BANK portrait = { 192, 192, 2, pixels };
    for (size_t i = 0; i < 9; i++) {
        assets->portraits[i] = portrait;
    }
    assets->question = portrait;
    assets->stats = portrait;
    assets->extra = portrait;
    assets->extras = (SPRITE_BANK) { 32, 44, 9, pixels };
    assets->names =
        (BFNT) { .width = 64,
                 .height = 16,
                 .count = 18,
                 .bits_per_pixel = 4,
                 .pixels = Arena_AllocZ(&fixture->arena, 64 * 16 * 18) };
    for (size_t i = 0; i < 256; i++) {
        fixture->gaiji[i].advance = 16;
    }
    fixture->session.characters_unlocked = true;
    Selection_Init();
    Selection_Begin(
        assets, fixture->gaiji, &fixture->session, &fixture->clock, kind);
}

static SELECTION_EVENTS M_Edge(FIXTURE *const fixture, const INPUT_FRAME input)
{
    Wait_VSync(&fixture->clock);
    return Selection_Update(&input);
}

static SELECTION_EVENTS M_Edges(
    FIXTURE *const fixture, const size_t count, const INPUT_FRAME input)
{
    SELECTION_EVENTS events = {};
    for (size_t i = 0; i < count; i++) {
        events = M_Edge(fixture, input);
    }
    return events;
}

TEST(story_wait_and_confirmation_keep_counter_and_draw_order)
{
    FIXTURE fixture;
    M_Init(&fixture, SELECTION_STORY);
    const INPUT_FRAME shot = { .players = { GAME_KEY_SHOT, 0 } };
    CHECK(!M_Edges(&fixture, 29, shot).sensed);
    CHECK(M_Edge(&fixture, shot).sensed);
    CHECK_EQ_INT(Selection_GetView().phase, SELECTION_CONFIRM);
    CHECK_EQ_INT(Selection_GetView().cycle, 2);
    CHECK(!Selection_GetView().confirmed[0]);
    CHECK_EQ_INT(fixture.session.paletted[0], 1);
    CHECK_EQ_INT(fixture.session.seed, 0);
    CHECK_EQ_INT(g_Video->visible_page, 0);
    CHECK_EQ_INT(fixture.clock.count1, 30);
    M_Edge(&fixture, (INPUT_FRAME) {});
    CHECK_EQ_INT(g_Palette->tone, 200);
    Selection_Update(&(INPUT_FRAME) {});
    CHECK_EQ_INT(g_Palette->tone, 200);
    M_Edges(&fixture, 16, (INPUT_FRAME) {});
    CHECK(!Selection_GetView().confirmed[0]);
    CHECK_EQ_INT(fixture.clock.count1, 47);
    CHECK(M_Edge(&fixture, (INPUT_FRAME) {}).sensed);
    CHECK(Selection_GetView().confirmed[0]);
    CHECK_EQ_INT(g_Palette->tone, 100);
    CHECK_EQ_INT(Selection_GetView().trails, 7);
    CHECK_EQ_INT(Selection_GetView().fade, 1);
    CHECK_EQ_INT(fixture.session.seed, 1);
    CHECK_EQ_INT(g_Video->visible_page, 1);
    CHECK_EQ_INT(fixture.clock.count1, 0);
    SELECTION_EVENTS events = {};
    for (size_t i = 0; i < 110 && !events.complete; i++) {
        events = M_Edge(&fixture, (INPUT_FRAME) {});
    }
    CHECK(events.complete);
    CHECK_EQ_INT(fixture.session.seed, 33);
    CHECK_EQ_INT(Selection_GetView().fade, 33);
    CHECK_EQ_INT(g_Palette->tone, 2);
    CHECK(Selection_Update(&(INPUT_FRAME) {}).complete);
    CHECK_EQ_INT(fixture.session.seed, 33);
    Arena_Free(&fixture.arena);
}

TEST(two_player_confirmation_buttons_run_four_serial_flashes)
{
    FIXTURE fixture;
    M_Init(&fixture, SELECTION_TWO_PLAYER);
    const INPUT_FRAME both = { .players = { GAME_KEY_SHOT | GAME_KEY_BOMB,
                                            GAME_KEY_SHOT | GAME_KEY_BOMB } };
    CHECK(!M_Edges(&fixture, 30, both).sensed);
    CHECK_EQ_INT(fixture.clock.count1, 0);
    CHECK(!M_Edges(&fixture, 15, both).sensed);
    CHECK(M_Edge(&fixture, both).sensed);
    CHECK_EQ_INT(fixture.clock.count1, 16);
    CHECK_EQ_INT(fixture.session.paletted[0], 1);
    M_Edges(&fixture, 18, (INPUT_FRAME) {});
    CHECK(Selection_GetView().confirmed[0]);
    CHECK_EQ_INT(fixture.session.paletted[0], 2);
    CHECK_EQ_INT(fixture.session.paletted[1], 0);
    M_Edges(&fixture, 18, (INPUT_FRAME) {});
    CHECK_EQ_INT(fixture.session.paletted[1], 1);
    CHECK(!Selection_GetView().confirmed[1]);
    M_Edges(&fixture, 18, (INPUT_FRAME) {});
    CHECK(Selection_GetView().confirmed[1]);
    CHECK_EQ_INT(fixture.session.paletted[1], 2);
    CHECK_EQ_INT(fixture.session.seed, 0);
    M_Edges(&fixture, 18, (INPUT_FRAME) {});
    CHECK_EQ_INT(fixture.session.paletted[0], 2);
    CHECK_EQ_INT(fixture.session.paletted[1], 1);
    CHECK_EQ_INT(fixture.session.seed, 1);
    CHECK_EQ_INT(Selection_GetView().fade, 1);
    Arena_Free(&fixture.arena);
}

TEST(all_characters_and_palette_choices_avoid_confirmed_opponents_palette)
{
    for (uint8_t player = 0; player < 2; player++) {
        for (uint8_t character = 0; character < 9; character++) {
            for (uint8_t palette = 0; palette < 2; palette++) {
                FIXTURE fixture;
                M_Init(&fixture, SELECTION_TWO_PLAYER);
                const uint8_t id = character * 2 + 1 + palette;
                fixture.session.paletted[0] = fixture.session.paletted[1] = id;
                Selection_Begin(
                    &fixture.assets, fixture.gaiji, &fixture.session,
                    &fixture.clock, SELECTION_TWO_PLAYER);
                INPUT_FRAME input = {};
                input.players[1 - player] =
                    palette == 0 ? GAME_KEY_SHOT : GAME_KEY_BOMB;
                M_Edges(&fixture, 46, input);
                M_Edges(&fixture, 18, (INPUT_FRAME) {});
                input.players[1 - player] = 0;
                input.players[player] =
                    palette == 0 ? GAME_KEY_SHOT : GAME_KEY_BOMB;
                M_Edges(&fixture, 3, input);
                M_Edges(&fixture, 18, (INPUT_FRAME) {});
                CHECK_EQ_INT(fixture.session.paletted[1 - player], id);
                CHECK_EQ_INT(
                    fixture.session.paletted[player],
                    palette == 0 ? id + 1 : id - 1);
                Arena_Free(&fixture.arena);
            }
        }
    }
}

TEST(cancel_runs_after_confirmation_and_reentry_retains_process_state)
{
    FIXTURE fixture;
    M_Init(&fixture, SELECTION_STORY);
    M_Edges(
        &fixture, 30,
        (INPUT_FRAME) { .single =
                            GAME_KEY_DOWN | GAME_KEY_SHOT | GAME_KEY_CANCEL });
    CHECK_EQ_INT(Selection_GetView().selected[0], 1);
    const SELECTION_EVENTS cancelled = M_Edges(&fixture, 18, (INPUT_FRAME) {});
    CHECK(cancelled.cancelled);
    CHECK_EQ_INT(fixture.session.paletted[0], 3);
    CHECK_EQ_INT(fixture.session.seed, 0);
    CHECK_EQ_INT(g_Video->visible_page, 0);
    const uint8_t cycle = Selection_GetView().cycle;
    Selection_Begin(
        &fixture.assets, fixture.gaiji, &fixture.session, &fixture.clock,
        SELECTION_STORY);
    CHECK(Selection_GetView().locked[0]);
    CHECK_EQ_INT(Selection_GetView().cycle, cycle);
    M_Edges(&fixture, 30, (INPUT_FRAME) { .single = GAME_KEY_SHOT });
    CHECK_EQ_INT(Selection_GetView().phase, SELECTION_FLIP);
    CHECK(!Selection_GetView().confirmed[0]);
    M_Edges(&fixture, 3, (INPUT_FRAME) {});
    CHECK(!Selection_GetView().locked[0]);
    M_Edges(&fixture, 3, (INPUT_FRAME) { .single = GAME_KEY_OK });
    CHECK(!Selection_GetView().confirmed[0]);
    Selection_Init();
    CHECK(!Selection_GetView().locked[0]);
    CHECK_EQ_INT(Selection_GetView().cycle, 0);
    Arena_Free(&fixture.arena);
}

TEST(locked_choices_wrap_with_independent_direction_branches)
{
    FIXTURE fixture;
    M_Init(&fixture, SELECTION_STORY);
    fixture.session.characters_unlocked = false;
    Selection_Begin(
        &fixture.assets, fixture.gaiji, &fixture.session, &fixture.clock,
        SELECTION_STORY);
    M_Edges(&fixture, 30, (INPUT_FRAME) { .single = GAME_KEY_UP });
    CHECK_EQ_INT(Selection_GetView().available, 7);
    CHECK_EQ_INT(Selection_GetView().selected[0], 6);
    M_Edges(&fixture, 3, (INPUT_FRAME) { .single = GAME_KEY_UP });
    CHECK_EQ_INT(Selection_GetView().selected[0], 6);
    M_Edges(&fixture, 3, (INPUT_FRAME) {});
    M_Edges(
        &fixture, 3, (INPUT_FRAME) { .single = GAME_KEY_UP | GAME_KEY_DOWN });
    CHECK_EQ_INT(Selection_GetView().selected[0], 6);
    M_Edges(&fixture, 3, (INPUT_FRAME) {});
    M_Edges(&fixture, 3, (INPUT_FRAME) { .single = GAME_KEY_DOWN });
    CHECK_EQ_INT(Selection_GetView().selected[0], 0);
    Arena_Free(&fixture.arena);
}

TEST(late_cpu_confirmation_switches_player_before_tail)
{
    FIXTURE fixture;
    M_Init(&fixture, SELECTION_VERSUS_CPU);
    M_Edges(&fixture, 30 + 12 * 3, (INPUT_FRAME) {});
    CHECK_EQ_INT(Selection_GetView().fade, 13);
    M_Edges(&fixture, 3, (INPUT_FRAME) { .single = GAME_KEY_SHOT });
    const uint32_t seed = fixture.session.seed;
    const uint8_t cycle = Selection_GetView().cycle;
    M_Edges(&fixture, 18, (INPUT_FRAME) { .single = GAME_KEY_SHOT });
    CHECK_EQ_INT(Selection_GetView().active_player, 1);
    CHECK_EQ_INT(Selection_GetView().fade, 0);
    CHECK_EQ_INT(Selection_GetView().cycle, (uint8_t)(cycle + 2u));
    CHECK_EQ_INT(fixture.session.seed, seed);
    CHECK_EQ_INT(Selection_GetView().phase, SELECTION_CONFIRM);
    CHECK(Selection_GetView().confirmed[0]);
    CHECK(!Selection_GetView().confirmed[1]);
    Arena_Free(&fixture.arena);
}

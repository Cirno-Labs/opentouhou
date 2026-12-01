#include "tests/test.h"
#include "th03/audio.h"
#include "th03/bomb.h"
#include "th03/charge.h"
#include "th03/collision.h"
#include "th03/display/text.h"
#include "th03/display/video.h"
#include "th03/effects.h"
#include "th03/gauge.h"
#include "th03/hud.h"
#include "th03/input.h"
#include "th03/player.h"
#include "th03/shots.h"

#include "core/base/arena.h"

typedef struct {
    ARENA arena;
    RANDOM random;
    SESSION session;
    TEXT_GLYPH gaiji[256];
    PI_IMAGE enemy;
} FIXTURE;

void Audio_PlayEffect(const int16_t sound)
{
}

void Audio_ResetEffects(void)
{
}

void Audio_UpdateEffects(void)
{
}

static void M_Init(FIXTURE *const fixture)
{
    memset(fixture, 0, sizeof(*fixture));
    Arena_Init(&fixture->arena, "TH03 HUD counters", 2 * 1024 * 1024);
    Video_Init(Arena_Allocator(&fixture->arena));
    Video_SetMode(VIDEO_200_LINES);
    Text_InitRam();
    const uint8_t characters[2] = { 0, 1 };
    Player_Init(characters);
    Bomb_Init(characters);
    Charge_Init(characters);
    Gauge_Init(characters);
    Gauge_BeginRound((const uint8_t[2]) { 7, 11 }, 16);
    Effects_Init();
    Shots_Init();
    Collision_Init();
    Random_Init(&fixture->random, 1);
    Player_BeginRound(&fixture->random, (const uint16_t[2]) { 0, 0 });
    Session_Init(&fixture->session, &(SETTINGS) {});
    fixture->session.cpu[0] = false;
    fixture->session.cpu[1] = false;
    fixture->session.mode = SESSION_STORY;
    fixture->session.lives = 2;
    for (size_t i = 0; i < 256; i++) {
        fixture->gaiji[i].advance = 16;
        fixture->gaiji[i].rows[0] = (uint16_t)((i << 8) | (255 - i));
    }
    uint8_t *const pixels = Arena_Alloc(&fixture->arena, 640 * 192);
    for (size_t i = 0; i < 640 * 192; i++) {
        pixels[i] = (uint8_t)((i + i / 640) & 15);
    }
    fixture->enemy =
        (PI_IMAGE) { .width = 640, .height = 192, .pixels = pixels };
}

static PLAYER_ACTION M_Tick(
    FIXTURE *const fixture, const uint8_t player, const uint16_t keys)
{
    const PLAYER_INPUT input = { .palette_tone = 100 };
    return Player_Update(
        player, keys, &fixture->random, &fixture->session, &input);
}

TEST(wipe_clears_masks_and_sets_both_fields_through_the_bottom_gauge_row)
{
    FIXTURE fixture;
    M_Init(&fixture);
    Text_PutGlyph(0, 0, &fixture.gaiji[99], TEXT_RED);
    Hud_Wipe();
    for (uint8_t y = 0; y < 25; y++) {
        for (uint8_t x = 0; x < 80; x++) {
            const bool field =
                y >= 1 && ((x >= 2 && x <= 37) || (x >= 42 && x <= 77));
            CHECK_EQ_INT(
                g_Text->cells[y][x].attribute,
                field ? TEXT_WHITE : TEXT_BLACK | TEXT_REVERSE);
            CHECK_EQ_INT(g_Text->cells[y][x].rows[0], 0);
        }
    }
    Arena_Free(&fixture.arena);
}

TEST(static_counters_use_each_players_columns_and_leave_older_wins_and_lives)
{
    FIXTURE fixture;
    M_Init(&fixture);
    Hud_Wipe();
    Hud_DrawStatic(
        fixture.gaiji, &fixture.session, (const uint8_t[2]) { 1, 2 });
    CHECK_EQ_INT(g_Text->cells[1][15].rows[0], 5);
    CHECK_EQ_INT(g_Text->cells[1][23].rows[0], 5);
    CHECK_EQ_INT(g_Text->cells[1][55].rows[0], 5);
    CHECK_EQ_INT(g_Text->cells[1][63].rows[0], 5);
    CHECK_EQ_INT(g_Text->cells[23][36].rows[0], 7);
    CHECK_EQ_INT(g_Text->cells[23][34].rows[0], 7);
    CHECK_EQ_INT(g_Text->cells[23][32].rows[0], 207);
    CHECK_EQ_INT(g_Text->cells[23][42].rows[0], 7);
    CHECK_EQ_INT(g_Text->cells[23][44].rows[0], 7);
    CHECK_EQ_INT(g_Text->cells[23][46].rows[0], 207);
    CHECK_EQ_INT(g_Text->cells[1][2].rows[0], 9);
    CHECK_EQ_INT(g_Text->cells[1][42].rows[0], 9);
    CHECK_EQ_INT(g_Text->cells[1][44].rows[0], 9);
    CHECK_EQ_INT(g_Text->cells[2][36].rows[0], 2);
    CHECK_EQ_INT(g_Text->cells[2][34].rows[0], 2);
    CHECK_EQ_INT(g_Text->cells[24][2].rows[0], 38);
    CHECK_EQ_INT(g_Text->cells[24][42].rows[0], 42);
    CHECK_EQ_INT(g_Text->cells[24][36].rows[0], 47);
    Hud_DrawWins(fixture.gaiji, 1, 1);
    Hud_DrawLives(fixture.gaiji, 1);
    CHECK_EQ_INT(g_Text->cells[1][44].rows[0], 9);
    CHECK_EQ_INT(g_Text->cells[2][34].rows[0], 2);
    Hud_Wipe();
    fixture.session.mode = SESSION_TWO_PLAYER;
    Hud_DrawStatic(
        fixture.gaiji, &fixture.session, (const uint8_t[2]) { 0, 0 });
    CHECK_EQ_INT(g_Text->cells[2][36].rows[0], 0);
    Arena_Free(&fixture.arena);
}

TEST(
    hit_and_bomb_events_redraw_only_the_current_counters_and_one_trailing_blank)
{
    FIXTURE fixture;
    M_Init(&fixture);
    Hud_Wipe();
    for (uint8_t frame = 0; frame < 50; frame++) {
        M_Tick(&fixture, 0, 0);
    }
    Collision_MarkRectangle(0, Player_GetCenter(0), 8, 8);
    CHECK(Player_CheckHit(0, &fixture.session, 0, 100, 0, false).hit);
    Hud_DrawHearts(fixture.gaiji, 0);
    CHECK_EQ_INT(g_Text->cells[1][21].rows[0], 5);
    CHECK_EQ_INT(g_Text->cells[1][23].rows[0], 6);
    CHECK_EQ_INT(g_Text->cells[1][25].rows[0], 0);
    CHECK(M_Tick(&fixture, 1, GAME_KEY_BOMB).spent_bomb);
    Text_PutGlyph(46, 23, &fixture.gaiji[99], TEXT_RED);
    Hud_DrawBombs(fixture.gaiji, 1);
    CHECK_EQ_INT(g_Text->cells[23][42].rows[0], 7);
    CHECK_EQ_INT(g_Text->cells[23][44].rows[0], 207);
    CHECK_EQ_INT(g_Text->cells[23][46].rows[0], 99);
    CHECK(!M_Tick(&fixture, 1, GAME_KEY_BOMB).spent_bomb);
    Arena_Free(&fixture.arena);
}

TEST(gauge_strips_copy_opaque_pixels_and_bars_extend_left_to_a_word_boundary)
{
    FIXTURE fixture;
    M_Init(&fixture);
    for (uint8_t frame = 0; frame < 9; frame++) {
        M_Tick(&fixture, 0, GAME_KEY_SHOT);
    }
    Hud_DrawGauges(&fixture.enemy, 0);
    for (uint16_t x = 0; x < 288; x++) {
        CHECK_EQ_INT(
            g_Video->pages[0][192 * 640 + 16 + x],
            fixture.enemy.pixels[176 * 640 + 320 + x]);
    }
    CHECK_EQ_INT(g_Video->pages[0][194 * 640 + 32], 15);
    CHECK_EQ_INT(g_Video->pages[0][194 * 640 + 49], 15);
    CHECK_EQ_INT(g_Video->pages[0][194 * 640 + 50], 9);
    CHECK_EQ_INT(g_Video->pages[0][194 * 640 + 95], 9);
    CHECK_EQ_INT(
        g_Video->pages[0][194 * 640 + 96],
        fixture.enemy.pixels[180 * 640 + 400]);
    CHECK_EQ_INT(
        g_Video->pages[0][193 * 640 + 32],
        fixture.enemy.pixels[178 * 640 + 336]);
    CHECK_EQ_INT(
        g_Video->pages[0][198 * 640 + 32],
        fixture.enemy.pixels[188 * 640 + 336]);
    Arena_Free(&fixture.arena);
}

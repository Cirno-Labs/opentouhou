#include "tests/test.h"
#include "tests/th01/th01_session.h"
#include "tests/th01/th01_video.h"
#include "tests/th01/th01_world.h"
#include "th01/assets/loaders/font_assets.h"
#include "th01/display/draw.h"
#include "th01/hud.h"
#include "th01/item_pool.h"
#include "th01/orb.h"
#include "th01/pellet_pool.h"
#include "th01/player.h"
#include "th01/score.h"
#include "th01/session.h"
#include "th01/shot_pool.h"

#include "core/base/arena.h"
#include "pc98/zun/random.h"

#include <string.h>

typedef struct {
    ARENA arena;
    PTN sprites;
    DRAW_TEXT_FONT font;
} CASE;

static void M_Init(CASE *const c)
{
    *c = (CASE) {};
    Th01Test_ResetWorld();
    Arena_Create(&c->arena, "items", 1024 * 1024);
    Video_Init(Arena_Allocator(&c->arena));
    c->sprites =
        (PTN) { .count = 34, .pixels = Arena_Alloc(&c->arena, 34 * 1024) };
    memset(c->sprites.pixels, 5, 34 * 1024);
    DRAW_TEXT_GLYPH glyphs[97] = {};
    for (int32_t i = 0; i < 95; i++) {
        glyphs[i] =
            (DRAW_TEXT_GLYPH) { .code_point = (uint32_t)(i + 32), .width = 8 };
        // Distinguish changing popup digits without depending on a ROM font.
        glyphs[i].rows[0] = (uint16_t)((i + 32) << 8);
    }
    glyphs[95] = (DRAW_TEXT_GLYPH) { .code_point = 0xff11, .width = 16 };
    glyphs[96] = (DRAW_TEXT_GLYPH) { .code_point = 0x842c, .width = 16 };
    CHECK(Result_Ignore(FontAssets_LoadGlyphs(
        glyphs, 97, Arena_Allocator(&c->arena), &c->font)));
    CHECK(Result_Ignore(ItemPool_ValidateAssets(&c->sprites, &c->font)));
    Hud_Init(Arena_Allocator(&c->arena));
    Hud_Load(nullptr, &c->sprites, &c->font);
}

// Runs count updates.
static void M_Update(CASE *const c, const int32_t count)
{
    for (int32_t i = 0; i < count; i++) {
        ItemPool_UpdateAndRender(&c->sprites, &c->font);
    }
}

// Reports whether the next update leaves the drawing page unchanged.
static bool M_UpdateIsIdle(CASE *const c)
{
    static uint8_t before[VIDEO_PAGE_SIZE];
    memcpy(before, g_Video->pages[0], VIDEO_PAGE_SIZE);
    M_Update(c, 1);
    return memcmp(before, g_Video->pages[0], VIDEO_PAGE_SIZE) == 0;
}

TEST(pool_splash_fall_bounce_and_reset_boundaries)
{
    CASE c;
    M_Init(&c);
    Player_MoveTo(400);
    for (int32_t i = 0; i < 5; i++) {
        ItemPool_Add((int16_t)(100 + i), 366, true);
    }
    M_Update(&c, 11);
    CHECK_EQ_INT(Th01Test_Pixel(0, 100, 366), 0);
    M_Update(&c, 1);
    CHECK_EQ_INT(Th01Test_Pixel(0, 100, 359), 0);
    CHECK_EQ_INT(Th01Test_Pixel(0, 100, 360), 5);
    ItemPool_Reset();
    CHECK(M_UpdateIsIdle(&c));
    ItemPool_Add(200, 123, true);
    CHECK(!M_UpdateIsIdle(&c));
    Arena_Free(&c.arena);
}

TEST(strict_collision_and_immediate_popup_with_bomb_cap)
{
    static const struct {
        int16_t left;
        int16_t top;
        int32_t updates;
        int16_t bombs;
        bool collected;
    } cases[] = {
        { 76, 343, 12, 4, false },
        { 100, 342, 12, 4, false },
        { 123, 366, 29, 4, true },
        { 100, 366, 14, 5, true },
    };
    for (size_t i = 0; i < sizeof(cases) / sizeof(*cases); i++) {
        CASE c;
        M_Init(&c);
        Player_MoveTo(400);
        Player_SetBombs(cases[i].bombs);
        ItemPool_Add(cases[i].left, cases[i].top, true);
        M_Update(&c, cases[i].updates);
        Player_MoveTo(100);
        const uint32_t score = g_Score->value;
        M_Update(&c, 1);
        const bool over_cap = cases[i].collected && cases[i].bombs == 5;
        CHECK_EQ_INT(
            g_Player->remaining_bombs,
            cases[i].bombs + (cases[i].collected && !over_cap ? 1 : 0));
        CHECK_EQ_INT(g_Score->value, score + (over_cap ? 10000 : 0));
        if (cases[i].collected && !over_cap) {
            // Clamps the top to 368, then the popup rises by 2.
            CHECK_EQ_INT(Th01Test_Pixel(0, 123 + 1, 366), 7);
            M_Update(&c, 15);
            CHECK(M_UpdateIsIdle(&c));
        }
        Arena_Free(&c.arena);
    }
}

TEST(point_width_wrap_cap_and_live_popup_on_drop)
{
    static const uint16_t before[] = {
        0, 9000, 10000, 49999, 50000, 55999, 56000, 59998, 59999, 60000, 65535,
    };
    static const uint16_t after[] = {
        1000, 10000, 20000, 59999, 65530, 463, 464, 4462, 59999, 65530, 65530,
    };
    CASE c;
    M_Init(&c);
    for (size_t i = 0; i < sizeof(before) / sizeof(*before); i++) {
        ItemPool_Reset();
        TestSession_Edit()->point_value = before[i];
        ItemPool_Add(0, 343, false);
        M_Update(&c, 12);
        CHECK_EQ_INT(g_Session->point_value, before[i]);
        const uint32_t score = g_Score->value;
        M_Update(&c, 1);
        CHECK_EQ_INT(g_Session->point_value, after[i]);
        CHECK_EQ_INT(g_Score->value, score + after[i]);
    }
    ItemPool_Reset();
    TestSession_Edit()->point_value = 10000;
    Player_MoveTo(300);
    ItemPool_Add(100, 366, false);
    M_Update(&c, 7);
    ItemPool_Add(300, 366, false);
    for (int32_t update = 8; update < 32; update++) {
        M_Update(&c, 1);
        CHECK(g_Session->point_value != 0);
    }
    M_Update(&c, 1);
    CHECK_EQ_INT(g_Session->point_value, 0);
    CHECK_EQ_INT(Th01Test_Pixel(0, 300 + 4 * 8 + 2, 338), 7);
    CHECK_EQ_INT(Th01Test_Pixel(0, 300 + 4 * 8 + 3, 338), 0);
    Arena_Free(&c.arena);
}

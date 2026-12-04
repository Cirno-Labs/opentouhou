#include "tests/test.h"
#include "th03/audio.h"
#include "th03/display/palette.h"
#include "th03/display/video.h"
#include "th03/screens/game_over.h"

#include "core/base/arena.h"

#include <string.h>

typedef struct {
    ARENA arena;
    GAME_OVER_ASSETS assets;
    SESSION session;
    WAIT_CLOCK clock;
} FIXTURE;

static bool m_Music;
static uint16_t m_Measure;
static uint8_t m_Fades;
static uint8_t m_Starts;
static uint8_t m_Stops;

void Audio_StopSong(void)
{
    m_Stops++;
}

void Audio_LoadSong(const MUSIC_ID song)
{
    CHECK_EQ_INT(song, MUSIC_GAME_OVER);
}

void Audio_StartSong(void)
{
    m_Starts++;
}

void Audio_FadeSong(const uint8_t speed)
{
    CHECK_EQ_INT(speed, 3);
    m_Fades++;
}

bool Audio_IsMusicOn(void)
{
    return m_Music;
}

uint16_t Audio_GetSongMeasure(void)
{
    return m_Measure;
}

static void M_Assets(
    const ALLOCATOR *const allocator, GAME_OVER_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    out->continuing.width = out->over.width = 640;
    out->continuing.height = out->over.height = 400;
    out->continuing.pixels = Allocator_AllocZ(allocator, 640 * 400);
    out->over.pixels = Allocator_AllocZ(allocator, 640 * 400);
    out->choices = (SPRITE_BANK) {
        96,
        41,
        4,
        Allocator_AllocZ(allocator, 96 * 41 * 4 * sizeof(SPRITE_PIXEL)),
    };
    for (size_t digit = 0; digit < 4; digit++) {
        out->digits[digit].advance = 8;
    }
}

static void M_Init(FIXTURE *const fixture, const uint8_t credits)
{
    memset(fixture, 0, sizeof(*fixture));
    m_Music = false;
    m_Measure = m_Fades = m_Starts = m_Stops = 0;
    Arena_Init(&fixture->arena, "Game Over test", 2 * 1024 * 1024);
    const ALLOCATOR *const allocator = Arena_Allocator(&fixture->arena);
    M_Assets(allocator, &fixture->assets);
    memset((uint8_t *)fixture->assets.continuing.pixels, 2, 640 * 400);
    memset((uint8_t *)fixture->assets.over.pixels, 3, 640 * 400);
    SPRITE_PIXEL *const choices =
        (SPRITE_PIXEL *)fixture->assets.choices.pixels;
    for (size_t cel = 0; cel < 4; cel++) {
        choices[cel * 96 * 41] =
            (SPRITE_PIXEL) { .color = 4 + cel, .clear = true, .active = true };
    }
    for (size_t digit = 0; digit < 4; digit++) {
        fixture->assets.digits[digit].advance = 8;
        fixture->assets.digits[digit].rows[digit] = 0x8000;
    }
    fixture->session.credits = credits;
    fixture->session.stage = 4;
    memset(fixture->session.scores, 7, sizeof(fixture->session.scores));
    Video_Init(allocator);
    Palette_Init();
    GameOver_Begin(&fixture->assets, &fixture->session, &fixture->clock);
    CHECK_EQ_INT(fixture->session.scores[0][0], 0);
    CHECK_EQ_INT(fixture->session.scores[1][7], 0);
}

static GAME_OVER_EVENTS M_Poll(const uint16_t keys)
{
    const INPUT_FRAME input = { .single = keys };
    return GameOver_Update(&input);
}

static GAME_OVER_EVENTS M_Edge(FIXTURE *const fixture, const uint16_t keys)
{
    Wait_VSync(&fixture->clock);
    return M_Poll(keys);
}

static void M_Advance(FIXTURE *const fixture, const uint64_t target)
{
    while (fixture->clock.edges < target) {
        CHECK_EQ_INT(M_Edge(fixture, 0).result, GAME_OVER_WAIT);
    }
}

TEST(held_confirm_precedes_cancel_and_accepts_the_last_credit)
{
    FIXTURE fixture;
    M_Init(&fixture, 1);
    CHECK_EQ_INT(g_Video->pages[0][272 * 640 + 192], 4);
    CHECK_EQ_INT(g_Video->pages[0][272 * 640 + 352], 7);
    for (size_t edge = 0; edge < 17; edge++) {
        CHECK(!M_Edge(&fixture, GAME_KEY_OK | GAME_KEY_CANCEL).sensed);
    }
    CHECK(M_Edge(&fixture, GAME_KEY_OK | GAME_KEY_CANCEL).sensed);
    CHECK_EQ_INT(fixture.session.credits, 0);
    CHECK_EQ_INT(m_Fades, 1);
    CHECK_EQ_INT(m_Starts, 0);
    CHECK_EQ_INT(g_Video->pages[0][371 * 640 + 576], 15);
    M_Advance(&fixture, 35);
    CHECK_EQ_INT(M_Edge(&fixture, 0).result, GAME_OVER_RESUME);
    CHECK_EQ_INT(fixture.session.stage, 3);
    CHECK_EQ_INT(fixture.session.lives, 2);
    CHECK_EQ_INT(g_Video->pages[0][0], 3);
    CHECK_EQ_INT(g_Palette->tone, 0);
    CHECK_EQ_INT(m_Stops, 1);
    CHECK_EQ_INT(M_Poll(0).result, GAME_OVER_RESUME);
    Arena_Free(&fixture.arena);
}

TEST(direction_locks_until_release_and_declining_restores_stage_and_lives)
{
    FIXTURE fixture;
    M_Init(&fixture, 3);
    M_Advance(&fixture, 18);
    CHECK(M_Edge(&fixture, GAME_KEY_LEFT).sensed);
    CHECK_EQ_INT(g_Video->pages[0][272 * 640 + 192], 6);
    CHECK_EQ_INT(g_Video->pages[0][272 * 640 + 352], 5);
    M_Poll(0);
    M_Poll(GAME_KEY_RIGHT);
    M_Edge(&fixture, GAME_KEY_RIGHT);
    CHECK_EQ_INT(g_Video->pages[0][272 * 640 + 192], 6);
    M_Edge(&fixture, 0);
    M_Edge(&fixture, GAME_KEY_RIGHT);
    CHECK_EQ_INT(g_Video->pages[0][272 * 640 + 192], 4);
    CHECK(M_Edge(&fixture, GAME_KEY_CANCEL).sensed);
    M_Advance(&fixture, 41);
    CHECK_EQ_INT(fixture.session.credits, 3);
    CHECK_EQ_INT(fixture.session.stage, 3);
    CHECK_EQ_INT(fixture.session.lives, 2);
    CHECK_EQ_INT(m_Starts, 1);
    M_Advance(&fixture, 140);
    CHECK_EQ_INT(M_Edge(&fixture, GAME_KEY_OK).result, GAME_OVER_EXIT);
    CHECK_EQ_INT(m_Stops, 3);
    Arena_Free(&fixture.arena);
}

TEST(no_credits_skips_choices_and_keeps_the_advanced_stage)
{
    FIXTURE fixture;
    M_Init(&fixture, 0);
    CHECK_EQ_INT(g_Video->pages[0][0], 3);
    CHECK_EQ_INT(m_Starts, 1);
    for (size_t edge = 0; edge < 99; edge++) {
        const GAME_OVER_EVENTS events = M_Edge(&fixture, GAME_KEY_OK);
        CHECK(!events.sensed);
        CHECK_EQ_INT(events.result, GAME_OVER_WAIT);
    }
    CHECK_EQ_INT(M_Edge(&fixture, GAME_KEY_OK).result, GAME_OVER_EXIT);
    CHECK_EQ_INT(fixture.session.stage, 4);
    CHECK_EQ_INT(fixture.session.lives, 0);
    CHECK_EQ_INT(m_Fades, 0);
    Arena_Free(&fixture.arena);
}

TEST(game_over_measure_wait_resumes_on_a_busy_poll)
{
    FIXTURE fixture;
    M_Init(&fixture, 0);
    m_Music = true;
    M_Advance(&fixture, 18);
    M_Advance(&fixture, 120);
    CHECK_EQ_INT(g_Palette->tone, 100);
    m_Measure = 3;
    CHECK_EQ_INT(M_Poll(0).result, GAME_OVER_WAIT);
    CHECK_EQ_INT(g_Palette->tone, 100);
    M_Advance(&fixture, 137);
    CHECK_EQ_INT(M_Edge(&fixture, 0).result, GAME_OVER_EXIT);
    Arena_Free(&fixture.arena);
}

TEST(debouncing_keeps_credits_until_a_new_confirm_after_the_entry_fade)
{
    for (size_t fix = 0; fix < 2; fix++) {
        FIXTURE fixture;
        M_Init(&fixture, 3);
        fixture.session.options.fix_debouncing = fix != 0;
        GameOver_Begin(&fixture.assets, &fixture.session, &fixture.clock);
        for (size_t edge = 0; edge < 100; edge++) {
            M_Edge(&fixture, GAME_KEY_SHOT);
        }
        CHECK_EQ_INT(fixture.session.credits, fix != 0 ? 3 : 2);
        if (fix != 0) {
            M_Edge(&fixture, 0);
            M_Edge(&fixture, GAME_KEY_SHOT);
            CHECK_EQ_INT(fixture.session.credits, 2);
            for (size_t edge = 0; edge < 18; edge++) {
                M_Edge(&fixture, GAME_KEY_SHOT);
            }
            CHECK_EQ_INT(M_Poll(GAME_KEY_SHOT).result, GAME_OVER_RESUME);
            CHECK_EQ_INT(fixture.session.credits, 2);
        }
        Arena_Free(&fixture.arena);
    }
}

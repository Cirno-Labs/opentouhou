#include "tests/test.h"
#include "th03/audio.h"
#include "th03/display/palette.h"
#include "th03/display/text.h"
#include "th03/display/video.h"
#include "th03/screens/winner.h"

#include "core/base/arena.h"

#include <string.h>

typedef struct {
    ARENA arena;
    WINNER_ASSETS assets;
    SELECTION_ASSETS portraits;
    SESSION session;
    WAIT_CLOCK clock;
    SPRITE_PIXEL logos[5];
    SPRITE_PIXEL final_logo;
    SPRITE_PIXEL faces[9][2];
    TEXT_GLYPH messages[11];
} FIXTURE;

static bool m_Music;
static uint16_t m_Measure;
static uint32_t m_Starts;

bool Audio_IsMusicOn(void)
{
    return m_Music;
}

uint16_t Audio_GetSongMeasure(void)
{
    return m_Measure;
}

void Audio_StartSong(void)
{
    m_Starts++;
}

static void M_Init(FIXTURE *const fixture)
{
    memset(fixture, 0, sizeof(*fixture));
    m_Music = false;
    m_Measure = 0;
    m_Starts = 0;
    Arena_Init(&fixture->arena, "Winner test", 1024 * 1024);
    Video_Init(Arena_Allocator(&fixture->arena));
    Text_InitRam();
    Palette_Init();
    fixture->assets.logo = (SPRITE_BANK) { 1, 1, 5, fixture->logos };
    fixture->assets.final_logo =
        (SPRITE_BANK) { 1, 1, 1, &fixture->final_logo };
    for (size_t cel = 0; cel < 5; cel++) {
        fixture->logos[cel] =
            (SPRITE_PIXEL) { .color = cel + 1, .clear = true, .active = true };
    }
    fixture->final_logo =
        (SPRITE_PIXEL) { .color = 6, .clear = true, .active = true };
    for (size_t message = 0; message < 11; message++) {
        fixture->messages[message].advance = 16;
        fixture->messages[message].rows[message] = 0x8000;
    }
    for (size_t character = 0; character < 9; character++) {
        fixture->portraits.portraits[character] =
            (SPRITE_BANK) { 1, 1, 2, fixture->faces[character] };
        for (size_t palette = 0; palette < 2; palette++) {
            fixture->faces[character][palette] = (SPRITE_PIXEL) {
                .color = character + palette + 1,
                .clear = true,
                .active = true,
            };
        }
        for (size_t message = 0; message < 11; message++) {
            for (size_t line = 0; line < 3; line++) {
                fixture->assets.messages[character][message][line] =
                    (FONTS_TEXT) { &fixture->messages[message], 1 };
            }
        }
    }
    fixture->session.paletted[0] = 2;
    fixture->session.paletted[1] = 5;
}

static WINNER_EVENTS M_Poll(const uint16_t keys)
{
    const INPUT_FRAME input = { .single = keys };
    WINNER_EVENTS events = Winner_Update(&input);
    if (events.caption_ready) {
        events = Winner_Update(&input);
        CHECK(!events.caption_ready);
    }
    return events;
}

static WINNER_EVENTS M_Edge(FIXTURE *const fixture, const uint16_t keys)
{
    Wait_VSync(&fixture->clock);
    return M_Poll(keys);
}

static void M_Advance(FIXTURE *const fixture, const uint16_t edge)
{
    while (fixture->clock.edges < edge) {
        CHECK(!M_Edge(fixture, 0).complete);
    }
}

TEST(fallback_orders_logos_flash_caption_and_held_key_exit)
{
    FIXTURE fixture;
    M_Init(&fixture);
    Winner_Begin(
        &fixture.assets, &fixture.portraits, &fixture.session,
        fixture.session.paletted, &fixture.clock);
    CHECK_EQ_INT(m_Starts, 1);
    CHECK_EQ_INT(g_Video->pages[0][300 * 640 + 352], 1);
    CHECK_EQ_INT(g_Palette->tone, 0);
    CHECK(!M_Poll(GAME_KEY_OK).sensed);
    M_Advance(&fixture, 35);
    CHECK_EQ_INT(g_Palette->tone, 100);
    M_Advance(&fixture, 50);
    CHECK_EQ_INT(g_Video->pages[0][300 * 640 + 352], 1);
    for (size_t cel = 1; cel < 5; cel++) {
        M_Advance(&fixture, 51 + (cel - 1) * 6);
        CHECK_EQ_INT(g_Video->pages[0][300 * 640 + 352], cel + 1);
    }
    M_Advance(&fixture, 138);
    CHECK_EQ_INT(g_Video->pages[0][64 * 640 + 224], 0);
    M_Advance(&fixture, 139);
    CHECK_EQ_INT(g_Palette->tone, 200);
    CHECK_EQ_INT(g_Video->pages[0][64 * 640 + 224], 2);
    CHECK_EQ_INT(g_Video->pages[0][300 * 640 + 352], 6);
    M_Advance(&fixture, 161);
    CHECK_EQ_INT(g_Palette->tone, 100);
    M_Advance(&fixture, 168);
    CHECK_EQ_INT(g_Video->pages[0][274 * 640 + 80], 0);
    CHECK(M_Edge(&fixture, GAME_KEY_OK).sensed);
    CHECK_EQ_INT(g_Video->pages[0][274 * 640 + 80], 15);
    CHECK_EQ_INT(g_Video->drawing_page, 0);
    CHECK_EQ_INT(g_Video->visible_page, 0);
    CHECK(!M_Poll(GAME_KEY_OK).complete);
    M_Advance(&fixture, 186);
    CHECK(M_Edge(&fixture, 0).complete);
    CHECK_EQ_INT(g_Palette->tone, 0);
    CHECK(M_Poll(0).complete);
    Arena_Free(&fixture.arena);
}

TEST(music_measure_waits_resume_without_another_reference_edge)
{
    FIXTURE fixture;
    M_Init(&fixture);
    m_Music = true;
    Winner_Begin(
        &fixture.assets, &fixture.portraits, &fixture.session,
        fixture.session.paletted, &fixture.clock);
    M_Advance(&fixture, 100);
    CHECK_EQ_INT(g_Video->pages[0][300 * 640 + 352], 1);
    m_Measure = 6;
    M_Poll(0);
    CHECK_EQ_INT(g_Video->pages[0][300 * 640 + 352], 2);
    M_Advance(&fixture, 124);
    CHECK_EQ_INT(g_Palette->tone, 100);
    m_Measure = 10;
    M_Poll(0);
    CHECK_EQ_INT(g_Palette->tone, 200);
    m_Measure = 11;
    M_Poll(0);
    CHECK_EQ_INT(g_Palette->tone, 200);
    M_Advance(&fixture, 150);
    CHECK_EQ_INT(g_Video->drawing_page, 0);
    CHECK_EQ_INT(g_Video->pages[0][274 * 640 + 80], 15);
    const INPUT_FRAME player = { .players = { GAME_KEY_BOMB, 0 } };
    Wait_VSync(&fixture.clock);
    CHECK(Winner_Update(&player).sensed);
    M_Advance(&fixture, 168);
    CHECK(M_Edge(&fixture, 0).complete);
    Arena_Free(&fixture.arena);
}

TEST(caption_uses_played_pair_and_special_next_stage_messages)
{
    for (uint8_t winner = 0; winner < 2; winner++) {
        for (uint8_t stage = 5; stage <= 7; stage++) {
            FIXTURE fixture;
            M_Init(&fixture);
            fixture.session.winner = winner;
            fixture.session.stage = stage;
            const uint8_t played[2] = { 2, 5 };
            fixture.session.paletted[1] = 17;
            Winner_Begin(
                &fixture.assets, &fixture.portraits, &fixture.session, played,
                &fixture.clock);
            M_Advance(&fixture, 169);
            const uint8_t message = winner == 0 && stage == 6 //
                ? 9
                : winner == 0 && stage == 7 //
                    ? 10
                    : winner == 0 //
                        ? 2
                        : 0;
            for (size_t row = 0; row < 11; row++) {
                CHECK_EQ_INT(
                    g_Video->pages[0][(272 + row) * 640 + 80],
                    row == message ? 15 : 0);
            }
            CHECK_EQ_INT(
                g_Video->pages[0][64 * 640 + 224], winner == 0 ? 2 : 3);
            Arena_Free(&fixture.arena);
        }
    }
}

TEST(caption_event_precedes_input_and_resumes_on_the_same_poll_once)
{
    FIXTURE fixture;
    M_Init(&fixture);
    Winner_Begin(
        &fixture.assets, &fixture.portraits, &fixture.session,
        fixture.session.paletted, &fixture.clock);
    M_Advance(&fixture, 168);
    Wait_VSync(&fixture.clock);
    const INPUT_FRAME input = { .single = GAME_KEY_OK };
    const WINNER_EVENTS caption = Winner_Update(&input);
    CHECK(caption.caption_ready);
    CHECK(!caption.sensed);
    CHECK(!caption.complete);
    CHECK_EQ_INT(g_Palette->tone, 100);
    const WINNER_EVENTS sensed = Winner_Update(&input);
    CHECK(!sensed.caption_ready);
    CHECK(sensed.sensed);
    for (size_t edge = 0; edge < 17; edge++) {
        CHECK(!M_Edge(&fixture, 0).complete);
    }
    CHECK(M_Edge(&fixture, 0).complete);
    CHECK(!Winner_Update(&input).caption_ready);
    Arena_Free(&fixture.arena);
}

TEST(debouncing_ignores_the_battle_key_until_release_and_a_fresh_press)
{
    for (size_t fix = 0; fix < 2; fix++) {
        FIXTURE fixture;
        M_Init(&fixture);
        fixture.session.options.fix_debouncing = fix != 0;
        Winner_Begin(
            &fixture.assets, &fixture.portraits, &fixture.session,
            fixture.session.paletted, &fixture.clock);
        bool complete = false;
        for (size_t edge = 0; edge < 250; edge++) {
            complete |= M_Edge(&fixture, GAME_KEY_SHOT).complete;
        }
        CHECK_EQ_INT(complete, fix == 0);
        if (fix != 0) {
            CHECK(!M_Edge(&fixture, 0).complete);
            CHECK(!M_Edge(&fixture, GAME_KEY_SHOT).complete);
            for (size_t edge = 0; edge < 18; edge++) {
                complete |= M_Edge(&fixture, GAME_KEY_SHOT).complete;
            }
            CHECK(complete);
        }
        Arena_Free(&fixture.arena);
    }
}

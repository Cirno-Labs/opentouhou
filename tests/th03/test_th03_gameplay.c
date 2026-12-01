#include "tests/test.h"
#include "th03/audio.h"
#include "th03/collision.h"
#include "th03/display/palette.h"
#include "th03/display/text.h"
#include "th03/display/video.h"
#include "th03/gameplay.h"
#include "th03/gauge.h"
#include "th03/hud.h"
#include "th03/player.h"
#include "th03/random.h"
#include "th03/score.h"
#include "th03/screens/pause.h"

#include "core/base/arena.h"

#include <string.h>

typedef struct {
    ARENA arena;
    STAGE_INTRO_ASSETS pictures;
    GAMEPLAY_ASSETS assets;
    WAIT_CLOCK clock;
    SESSION session;
} FIXTURE;

static uint8_t m_PauseBeeps;
static uint8_t m_WarningBeeps;
static uint8_t m_MusicStarts;
static FIXTURE *m_Fixture;
static INPUT_FRAME m_PauseInput;
static bool m_Paused;

void Audio_StartSong(void)
{
    m_MusicStarts++;
}

void Audio_PlayEffect(const int16_t sound)
{
    m_PauseBeeps += sound == 21;
    m_WarningBeeps += sound == 19;
}

void Audio_ResetEffects(void)
{
}

void Audio_UpdateEffects(void)
{
}

static PI_IMAGE M_Picture(
    const ALLOCATOR *const allocator, const int32_t width, const int32_t height,
    const uint8_t color)
{
    PI_IMAGE image = { .width = width, .height = height };
    image.pixels = Allocator_Alloc(allocator, (size_t)width * height);
    memset(image.pixels, color, (size_t)width * height);
    image.palette[0] = (GFX_COLOR) { 0x50, 0x60, 0x70, 255 };
    return image;
}

static void M_Pictures(
    const ALLOCATOR *const allocator, STAGE_INTRO_ASSETS *const assets)
{
    for (size_t i = 0; i < 6; i++) {
        assets->backgrounds[i] =
            M_Picture(allocator, 640, i == 0 ? 400 : 96, (uint8_t)(i + 2));
    }
    assets->frame = M_Picture(allocator, 640, 48, 3);
    for (size_t i = 0; i < 5; i++) {
        assets->enemies[i] = M_Picture(allocator, 640, 192, 4);
    }
    for (size_t i = 0; i < 18; i++) {
        assets->shots[i][0] = M_Picture(allocator, 320, 16, 1);
        const int32_t height = i < 2 || (i >= 10 && i <= 13) ? 144 : 128;
        assets->shots[i][1] = M_Picture(allocator, 320, height, 2);
    }
    assets->numbers = (SPRITE_BANK) {
        32, 34, 10,
        Allocator_AllocZ(allocator, 32 * 34 * 10 * sizeof(SPRITE_PIXEL))
    };
}

static BFNT M_Patterns(
    const ALLOCATOR *const allocator, const int32_t width, const int32_t height,
    const int32_t count)
{
    return (BFNT) {
        .width = width,
        .height = height,
        .count = count,
        .bits_per_pixel = 4,
        .pixels = Allocator_AllocZ(allocator, (size_t)width * height * count),
    };
}

static void M_Assets(
    const ALLOCATOR *const allocator, GAMEPLAY_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    for (uint8_t i = 0; i < 18; i++) {
        out->players[i] = M_Patterns(allocator, 32, 32, 9);
        out->bombs[i] = (SPRITE_BANK) {
            288, 184, 1,
            Allocator_AllocZ(allocator, 288 * 184 * sizeof(SPRITE_PIXEL))
        };
        out->portraits[i] = (SPRITE_BANK) {
            288, 184, 1,
            Allocator_AllocZ(allocator, 288 * 184 * sizeof(SPRITE_PIXEL))
        };
    }
    out->loss = M_Patterns(allocator, 64, 32, 4);
    out->round = M_Patterns(allocator, 32, 16, 22);
    out->rings = M_Patterns(allocator, 32, 16, 16);
    for (uint16_t i = 0; i < 256; i++) {
        out->gaiji[i].advance = 16;
    }
    const uint8_t *const script = Allocator_AllocZ(allocator, 1);
    out->formations.count = 2;
    for (uint8_t i = 0; i < 2; i++) {
        out->formations.items[i].count = 1;
        out->formations.items[i].scripts[0] = (ENEMY_SCRIPT) { script, 1 };
    }
}

static void M_InitMode(FIXTURE *const fixture, const uint8_t demo)
{
    m_MusicStarts = 0;
    memset(fixture, 0, sizeof(*fixture));
    Arena_Init(&fixture->arena, "TH03 Gameplay", 32 * 1024 * 1024);
    const ALLOCATOR *const allocator = Arena_Allocator(&fixture->arena);
    M_Pictures(allocator, &fixture->pictures);
    M_Assets(allocator, &fixture->assets);
    Video_Init(allocator);
    Palette_Init();
    Text_InitRam();
    Session_Init(&fixture->session, &(SETTINGS) {});
    if (demo == 0) {
        CHECK(Result_Ignore(Session_BeginVersus(&fixture->session, 1)));
        fixture->session.paletted[0] = 1;
        fixture->session.paletted[1] = 3;
        fixture->session.seed = 0x12345678;
    } else {
        fixture->session.demo = demo - 1;
        Session_BeginDemo(&fixture->session);
    }
    m_Fixture = fixture;
    m_Paused = false;
    Pause_Init();
    CHECK(Result_Ignore(Gameplay_Begin(
        &fixture->session, &fixture->pictures, &fixture->assets,
        &fixture->pictures.enemies[0], &fixture->clock)));
    CHECK_EQ_INT(g_Video->mode, VIDEO_200_LINES);
    CHECK_EQ_INT(m_MusicStarts, 1);
    m_PauseBeeps = m_WarningBeeps = 0;
}

static void M_Init(FIXTURE *const fixture)
{
    M_InitMode(fixture, 0);
}

// Runs the battle and its pause as the program does.
static GAMEPLAY_EVENTS M_Run(const INPUT_FRAME *const input)
{
    bool sensed = false;
    if (m_Paused) {
        const PAUSE_EVENTS pause = Pause_Update(input);
        if (pause.sensed) {
            m_PauseInput = *input;
            sensed = true;
        }
        if (pause.result == PAUSE_WAIT) {
            return (GAMEPLAY_EVENTS) { .input = m_PauseInput,
                                       .sensed = sensed };
        }
        m_Paused = false;
        Gameplay_Resume(pause.result == PAUSE_QUIT, &m_PauseInput);
    }
    GAMEPLAY_EVENTS events = Gameplay_Update(input);
    events.sensed |= sensed;
    if (events.paused) {
        m_Paused = true;
        m_PauseInput = events.input;
        if (Pause_Begin(
                m_Fixture->session.cpu[0] && m_Fixture->session.cpu[1], input,
                &m_Fixture->clock)
                .sensed) {
            m_PauseInput = events.input = *input;
            events.sensed = true;
        }
    }
    return events;
}

static GAMEPLAY_EVENTS M_Edge(FIXTURE *const fixture, const INPUT_FRAME input)
{
    Wait_VSync(&fixture->clock);
    return M_Run(&input);
}

static void M_Close(FIXTURE *const fixture)
{
    Gameplay_End();
    Arena_Free(&fixture->arena);
}

TEST(ordinary_waits_prepare_one_update_then_hold_without_repeating_it)
{
    FIXTURE fixture;
    M_Init(&fixture);
    CHECK_EQ_INT(g_Video->visible_page, 0);
    CHECK_EQ_INT(g_Video->drawing_page, 1);
    const INPUT_FRAME right = { .players = { GAME_KEY_RIGHT, 0 } };
    const INPUT_FRAME left = { .players = { GAME_KEY_LEFT, 0 } };
    GAMEPLAY_EVENTS events = M_Run(&right);
    CHECK(events.sensed);
    CHECK_EQ_INT(events.result, GAMEPLAY_RUNNING);
    CHECK_EQ_INT(Player_GetCenter(0).x, 2368);
    for (uint8_t i = 0; i < 8; i++) {
        events = M_Run(&left);
        CHECK(!events.sensed);
        CHECK_EQ_INT(Player_GetCenter(0).x, 2368);
    }
    events = M_Edge(&fixture, left);
    CHECK(events.sensed);
    CHECK_EQ_INT(Player_GetCenter(0).x, 2304);
    CHECK_EQ_INT(events.input.players[0], GAME_KEY_LEFT);
    CHECK_EQ_INT(g_Video->visible_page, 1);
    CHECK_EQ_INT(g_Video->drawing_page, 0);
    M_Edge(&fixture, right);
    CHECK_EQ_INT(Player_GetCenter(0).x, 2368);
    CHECK_EQ_INT(g_Video->visible_page, 0);
    CHECK_EQ_INT(g_Video->drawing_page, 1);
    M_Close(&fixture);
}

TEST(pause_waits_freeze_controls_and_quit_finishes_the_interrupted_iteration)
{
    FIXTURE fixture;
    M_Init(&fixture);
    const INPUT_FRAME cancel = { .single = GAME_KEY_CANCEL,
                                 .players = { GAME_KEY_RIGHT, 0 } };
    const INPUT_FRAME none = {};
    M_Run(&cancel);
    CHECK_EQ_INT(m_PauseBeeps, 1);
    CHECK_EQ_INT(Player_GetCenter(0).x, 2368);
    M_Edge(&fixture, cancel);
    CHECK_EQ_INT(Player_GetCenter(0).x, 2368);
    M_Edge(&fixture, none);
    CHECK_EQ_INT(Player_GetCenter(0).x, 2368);
    const GAMEPLAY_EVENTS events = M_Edge(
        &fixture, (INPUT_FRAME) { .single = GAME_KEY_Q | GAME_KEY_CANCEL });
    CHECK_EQ_INT(events.result, GAMEPLAY_QUIT);
    CHECK_EQ_INT(m_PauseBeeps, 1);
    CHECK_EQ_INT(Player_GetCenter(0).x, 2368);
    CHECK_EQ_INT(fixture.session.seed, 1);
    CHECK_EQ_INT(g_Video->visible_page, 1);
    CHECK_EQ_INT(M_Run(&cancel).result, GAMEPLAY_QUIT);
    CHECK_EQ_INT(fixture.session.seed, 1);
    M_Close(&fixture);
}

TEST(warning_flash_freezes_all_controls_for_twenty_seven_real_edges)
{
    FIXTURE fixture;
    M_Init(&fixture);
    Gauge_ReleaseCharge(0, 2048, 4080);
    const INPUT_FRAME right = { .players = { GAME_KEY_RIGHT, 0 } };
    M_Run(&right);
    CHECK_EQ_INT(Player_GetCenter(0).x, 2368);
    M_Edge(&fixture, right);
    CHECK_EQ_INT(m_WarningBeeps, 1);
    CHECK_EQ_INT(Player_GetCenter(0).x, 2432);
    for (uint8_t flash = 0; flash < 27; flash++) {
        M_Edge(&fixture, right);
        CHECK_EQ_INT(g_Palette->tone, 100 + (flash & 1) * 50);
        CHECK_EQ_INT(Player_GetCenter(0).x, flash < 26 ? 2432 : 2496);
    }
    CHECK_EQ_INT(m_WarningBeeps, 1);
    M_Close(&fixture);
}

TEST(resuming_inside_a_warning_waits_a_new_edge_before_showing_the_next_tone)
{
    FIXTURE fixture;
    M_Init(&fixture);
    const INPUT_FRAME none = {};
    Gauge_ReleaseCharge(0, 2048, 4080);
    M_Run(&none);
    M_Edge(&fixture, none);
    M_Edge(&fixture, (INPUT_FRAME) { .single = GAME_KEY_CANCEL });
    CHECK_EQ_INT(m_PauseBeeps, 1);
    CHECK_EQ_INT(g_Palette->tone, 100);
    M_Edge(&fixture, none);
    M_Edge(&fixture, (INPUT_FRAME) { .single = GAME_KEY_CANCEL });
    M_Edge(&fixture, none);
    M_Edge(&fixture, (INPUT_FRAME) { .single = GAME_KEY_CANCEL });
    CHECK_EQ_INT(m_PauseBeeps, 2);
    CHECK_EQ_INT(g_Palette->tone, 100);
    M_Edge(&fixture, none);
    CHECK_EQ_INT(g_Palette->tone, 150);
    CHECK_EQ_INT(m_PauseBeeps, 2);
    M_Close(&fixture);
}

TEST(cpu_only_quit_runs_the_existing_eighteen_edge_fade_and_no_beeps)
{
    FIXTURE fixture;
    M_Init(&fixture);
    Gameplay_End();
    fixture.session.cpu[0] = fixture.session.cpu[1] = true;
    m_Paused = false;
    CHECK(Result_Ignore(Gameplay_Begin(
        &fixture.session, &fixture.pictures, &fixture.assets,
        &fixture.pictures.enemies[0], &fixture.clock)));
    const INPUT_FRAME quit = { .single = GAME_KEY_OK };
    M_Run(&quit);
    for (uint8_t edge = 0; edge < 18; edge++) {
        const GAMEPLAY_EVENTS events = M_Edge(&fixture, quit);
        CHECK_EQ_INT(
            events.result, edge < 17 ? GAMEPLAY_RUNNING : GAMEPLAY_QUIT);
        CHECK_EQ_INT(g_Palette->tone, edge < 17 ? 100 - edge * 6 : 0);
    }
    CHECK_EQ_INT(m_PauseBeeps, 0);
    M_Close(&fixture);
}

TEST(quitting_inside_a_warning_finishes_all_flash_edges_before_exit)
{
    FIXTURE fixture;
    M_Init(&fixture);
    const INPUT_FRAME none = {};
    Gauge_ReleaseCharge(0, 2048, 4080);
    M_Run(&none);
    M_Edge(&fixture, none);
    const int16_t center = Player_GetCenter(0).x;
    M_Edge(&fixture, (INPUT_FRAME) { .single = GAME_KEY_CANCEL });
    M_Edge(&fixture, none);
    CHECK_EQ_INT(
        M_Edge(&fixture, (INPUT_FRAME) { .single = GAME_KEY_Q }).result,
        GAMEPLAY_RUNNING);
    for (uint8_t i = 0; i < 26; i++) {
        const GAMEPLAY_EVENTS events = M_Edge(&fixture, none);
        CHECK_EQ_INT(events.result, i < 25 ? GAMEPLAY_RUNNING : GAMEPLAY_QUIT);
        CHECK_EQ_INT(Player_GetCenter(0).x, center);
    }
    CHECK_EQ_INT(m_PauseBeeps, 1);
    CHECK_EQ_INT(fixture.session.seed, 2);
    M_Close(&fixture);
}

static void M_DefeatPlayerZero(FIXTURE *const fixture)
{
    Random_Reset();
    const PLAYER_INPUT input = { .palette_tone = 100 };
    for (uint8_t hit = 0; hit < 5; hit++) {
        for (uint8_t tick = 0; tick < 110; tick++) {
            Player_Update(0, 0, &fixture->session, &input);
        }
        Collision_Clear();
        Collision_MarkRectangle(0, Player_GetCenter(0), 32, 32);
        const PLAYER_HIT result =
            Player_CheckHit(0, &fixture->session, 0, 100, 0, false);
        CHECK(result.hit);
        CHECK_EQ_INT(result.defeated, hit == 4);
    }
}

TEST(controlled_story_loss_retries_with_health_restored_and_one_less_life)
{
    for (uint8_t warmup = 0; warmup < 2; warmup++) {
        FIXTURE fixture;
        M_Init(&fixture);
        Gameplay_End();
        Session_BeginStory(&fixture.session);
        fixture.session.paletted[1] = 3;
        m_Paused = false;
        CHECK(Result_Ignore(Gameplay_Begin(
            &fixture.session, &fixture.pictures, &fixture.assets,
            &fixture.pictures.enemies[0], &fixture.clock)));
        CHECK_EQ_INT(m_MusicStarts, 2);
        const INPUT_FRAME none = {};
        if (warmup != 0) {
            M_Edge(&fixture, none);
        }
        M_DefeatPlayerZero(&fixture);
        M_Run(&none);
        for (uint16_t edge = 0; edge < 600 && fixture.session.lives == 2;
             edge++) {
            CHECK_EQ_INT(M_Edge(&fixture, none).result, GAMEPLAY_RUNNING);
        }
        CHECK_EQ_INT(fixture.session.lives, 1);
        CHECK_EQ_INT(m_MusicStarts, 2);
        CHECK_EQ_INT(Player_GetHud(0).halfhearts, 10);
        CHECK_EQ_INT(Player_GetHud(0).bombs, 2);
        CHECK_EQ_INT(Player_GetCenter(0).x, 2304);
        CHECK(!Hud_IsCovered());
        CHECK_EQ_INT(g_Palette->tone, 100);
        CHECK_EQ_INT(g_Video->visible_page, 0);
        CHECK_EQ_INT(g_Video->drawing_page, 1);
        M_Close(&fixture);
    }
}

TEST(controlled_last_life_loss_commits_score_and_completes_without_retry)
{
    FIXTURE fixture;
    M_Init(&fixture);
    Gameplay_End();
    Session_BeginStory(&fixture.session);
    fixture.session.lives = 0;
    fixture.session.paletted[1] = 3;
    m_Paused = false;
    CHECK(Result_Ignore(Gameplay_Begin(
        &fixture.session, &fixture.pictures, &fixture.assets,
        &fixture.pictures.enemies[0], &fixture.clock)));
    Score_Add(0, 12345);
    M_DefeatPlayerZero(&fixture);
    const INPUT_FRAME none = {};
    GAMEPLAY_EVENTS events = M_Run(&none);
    for (uint16_t edge = 0; edge < 600 && events.result == GAMEPLAY_RUNNING;
         edge++) {
        events = M_Edge(&fixture, none);
    }
    CHECK_EQ_INT(events.result, GAMEPLAY_COMPLETE);
    CHECK_EQ_INT(fixture.session.winner, 1);
    CHECK_EQ_INT(fixture.session.lives, 0);
    CHECK_EQ_INT(fixture.session.scores[0][0], 5);
    CHECK_EQ_INT(fixture.session.scores[0][1], 4);
    CHECK_EQ_INT(fixture.session.scores[0][2], 3);
    CHECK(Hud_IsCovered());
    M_Close(&fixture);
}

TEST(controlled_loss_waits_two_edges_without_repeating_player_updates)
{
    FIXTURE fixture;
    M_Init(&fixture);
    M_DefeatPlayerZero(&fixture);
    const INPUT_FRAME right = { .players = { 0, GAME_KEY_RIGHT } };
    M_Run(&right);
    CHECK_EQ_INT(Player_GetCenter(1).x, 2376);
    CHECK(!M_Edge(&fixture, right).sensed);
    CHECK_EQ_INT(Player_GetCenter(1).x, 2376);
    CHECK(M_Edge(&fixture, right).sensed);
    CHECK_EQ_INT(Player_GetCenter(1).x, 2448);
    CHECK(!M_Edge(&fixture, right).sensed);
    CHECK_EQ_INT(Player_GetCenter(1).x, 2448);
    M_Close(&fixture);
}

TEST(cold_main_clears_collision_history_from_the_previous_main)
{
    Collision_Init();
    const MATH16_VECTOR center = { 2304, 5376 };
    Collision_MarkRectangle(0, center, 32, 32);
    MATH16_VECTOR hit;
    CHECK(Collision_Query(0, center, 4, 100, &hit));
    CHECK(Collision_GetLastHit().y != 0);
    FIXTURE fixture;
    M_Init(&fixture);
    CHECK_EQ_INT(Collision_GetLastHit().x, 0);
    CHECK_EQ_INT(Collision_GetLastHit().y, 0);
    M_Close(&fixture);
}

TEST(frame_and_rng_observations_ignore_repeated_polls_between_edges)
{
    GAMEPLAY_VIEW expected[1100];
    for (uint8_t run = 0; run < 2; run++) {
        FIXTURE fixture;
        M_Init(&fixture);
        for (uint16_t edge = 0; edge < 1100; edge++) {
            const INPUT_FRAME input = { .players = {
                                            GAME_KEY_SHOT
                                                | (edge % 120 < 60
                                                       ? GAME_KEY_LEFT
                                                       : GAME_KEY_RIGHT),
                                            GAME_KEY_SHOT,
                                        } };
            M_Edge(&fixture, input);
            const uint8_t polls = run == 0 ? 0 : edge % 7;
            for (uint8_t poll = 0; poll < polls; poll++) {
                M_Run(&input);
            }
            GAMEPLAY_VIEW actual;
            Gameplay_GetView(&actual);
            if (run == 0) {
                expected[edge] = actual;
            } else {
                CHECK_EQ_INT(actual.round, expected[edge].round);
                for (size_t player = 0; player < 2; player++) {
                    CHECK_EQ_INT(
                        actual.wins[player], expected[edge].wins[player]);
                    CHECK_EQ_INT(
                        actual.centers[player].x,
                        expected[edge].centers[player].x);
                    CHECK_EQ_INT(
                        actual.centers[player].y,
                        expected[edge].centers[player].y);
                    CHECK_EQ_INT(
                        actual.players[player].halfhearts,
                        expected[edge].players[player].halfhearts);
                    CHECK_EQ_INT(
                        actual.players[player].gauge_available,
                        expected[edge].players[player].gauge_available);
                    CHECK_EQ_INT(
                        actual.players[player].gauge_charged,
                        expected[edge].players[player].gauge_charged);
                    CHECK_EQ_INT(
                        actual.players[player].bombs,
                        expected[edge].players[player].bombs);
                    CHECK_EQ_INT(
                        actual.players[player].hyper_active,
                        expected[edge].players[player].hyper_active);
                    CHECK_EQ_INT(
                        actual.scores[player], expected[edge].scores[player]);
                }
                CHECK_EQ_INT(actual.frame, expected[edge].frame);
                CHECK_EQ_INT(actual.result_frame, expected[edge].result_frame);
                CHECK_EQ_INT(actual.random_seed, expected[edge].random_seed);
                CHECK_EQ_INT(
                    actual.random_ring_crc, expected[edge].random_ring_crc);
                CHECK_EQ_INT(
                    actual.random_cursor, expected[edge].random_cursor);
            }
        }
        M_Close(&fixture);
    }
}

TEST(attract_pairings_accept_exit_input_without_controlling_cpu_players)
{
    const INPUT_FRAME inputs[] = {
        { .single = GAME_KEY_SHOT },
        { .single = GAME_KEY_OK },
        { .single = GAME_KEY_CANCEL },
        { .players = { GAME_KEY_RIGHT, 0 } },
    };
    for (uint8_t demo = 1; demo <= 4; demo++) {
        for (size_t control = 0; control < ARRAY_SIZE(inputs); control++) {
            FIXTURE fixture;
            M_InitMode(&fixture, demo);
            for (size_t edge = 0; edge < 8; edge++) {
                CHECK_EQ_INT(
                    M_Edge(&fixture, (INPUT_FRAME) {}).result,
                    GAMEPLAY_RUNNING);
            }
            GAMEPLAY_EVENTS events = {};
            for (size_t edge = 0; edge < 90; edge++) {
                events = M_Edge(&fixture, inputs[control]);
                if (events.sensed) {
                    CHECK_EQ_INT(events.input.players[0], 0);
                    CHECK_EQ_INT(events.input.players[1], 0);
                }
                if (events.result != GAMEPLAY_RUNNING) {
                    break;
                }
            }
            CHECK_EQ_INT(events.result, GAMEPLAY_QUIT);
            CHECK_EQ_INT(m_PauseBeeps, 0);
            CHECK_EQ_INT(fixture.session.demo, demo);
            GAMEPLAY_VIEW view;
            Gameplay_GetView(&view);
            CHECK_EQ_INT(fixture.session.seed, view.frame);
            M_Close(&fixture);
        }
    }
}

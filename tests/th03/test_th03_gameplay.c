#include "tests/test.h"
#include "tests/th03/fakes/audio.h"
#include "tests/th03/fakes/fake.h"
#include "tests/th03/fakes/input.h"
#include "tests/th03/fakes/program.h"
#include "tests/th03/fakes/scene.h"
#include "th03/collision.h"
#include "th03/display/text.h"
#include "th03/display/video.h"
#include "th03/gameplay.h"
#include "th03/gauge.h"
#include "th03/hud.h"
#include "th03/player.h"
#include "th03/scenes/pause.h"
#include "th03/score.h"

#include "core/base/arena.h"
#include "pc98/zun/palette.h"
#include "pc98/zun/random.h"

#include <string.h>

typedef struct {
    ARENA arena;
    PI_IMAGE enemy;
} FIXTURE;

// What one update did: the event the battle notified, FAKE_SCENE_NO_EVENT
// for none, whether the battle or its pause kept input, and the input kept.
typedef struct {
    SCENE_EVENT next;
    bool sensed;
    INPUT_FRAME input;
} STEP;

static bool m_Paused;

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
    out->frame = M_Picture(allocator, 640, 48, 3);
    for (uint8_t i = 0; i < 18; i++) {
        out->shots[i][0] = M_Picture(allocator, 320, 16, 1);
        const int32_t height = i < 2 || (i >= 10 && i <= 13) ? 144 : 128;
        out->shots[i][1] = M_Picture(allocator, 320, height, 2);
    }
    for (uint8_t i = 0; i < 18; i++) {
        out->players[i] = M_Patterns(allocator, 32, 32, 9);
        out->bombs[i] = (SPRITE_BANK) {
            288,
            184,
            1,
            Allocator_AllocZ(allocator, 288 * 184 * sizeof(SPRITE_PIXEL)),
        };
        out->portraits[i] = (SPRITE_BANK) {
            288,
            184,
            1,
            Allocator_AllocZ(allocator, 288 * 184 * sizeof(SPRITE_PIXEL)),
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
    FakeAudio_Reset();
    memset(fixture, 0, sizeof(*fixture));
    Settings_Set(&(const SETTINGS) {});
    Session_Init();
    memset(&fake_Assets, 0, sizeof(fake_Assets));
    Wait_BeginApplication();
    Fake_Reset();
    Arena_Create(&fixture->arena, "TH03 Gameplay", 32 * 1024 * 1024);
    const ALLOCATOR *const allocator = Arena_Allocator(&fixture->arena);
    fixture->enemy = M_Picture(allocator, 640, 192, 4);
    M_Assets(allocator, &fake_Assets.battle);
    Video_Init(allocator);
    Palette_Bind(Video_SetDac);
    Text_InitRam();
    if (demo == 0) {
        CHECK(Result_Ignore(Session_BeginVersus(1)));
        Session_SelectCharacter(0, 1);
        Session_SelectCharacter(1, 3);
        Session_Reseed(0x12345678);
    } else {
        for (uint8_t i = 0; i < demo; i++) {
            Session_BeginDemo();
        }
    }
    m_Paused = false;
    Pause_Init();
    CHECK(Result_Ignore(Gameplay_Begin(&fake_Assets.battle, &fixture->enemy)));
    CHECK_EQ_INT(g_Video->mode, VIDEO_200_LINES);
    CHECK_EQ_INT(FakeAudio_Count(FAKE_AUDIO_START_SONG, FAKE_AUDIO_ANY), 1);
    CHECK_EQ_INT(FakeAudio_Count(FAKE_AUDIO_PLAY_EFFECT, FAKE_AUDIO_ANY), 0);
}

static void M_Init(FIXTURE *const fixture)
{
    M_InitMode(fixture, 0);
}

// Updates the pause the battle pushed, then the battle, as
// pc98/scene_strategy does with input held.
static STEP M_Run(const INPUT_FRAME *const input)
{
    fake_Input = *input;
    Fake_Reset();
    if (m_Paused) {
        g_ScenePause.update();
        m_Paused = Fake_CallCount("Scene_Notify") == 0;
    }
    const int notifies = Fake_CallCount("Scene_Notify");
    Gameplay_Update();
    SCENE_EVENT next = Fake_CallCount("Scene_Notify") > notifies
        ? fake_Scene.event
        : FAKE_SCENE_NO_EVENT;
    if (next == SCENE_EVENT_PAUSE) {
        next = FAKE_SCENE_NO_EVENT;
        m_Paused = true;
        CHECK(Result_Ignore(g_ScenePause.begin(SCENE_BATTLE)));
    }
    return (STEP) {
        .next = next,
        .sensed = Fake_CallCount("Input_Keep") > 0,
        .input = fake_Kept.frame,
    };
}

static STEP M_Edge(const INPUT_FRAME input)
{
    Wait_VSync();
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
    STEP events = M_Run(&right);
    CHECK(events.sensed);
    CHECK_EQ_INT(events.next, FAKE_SCENE_NO_EVENT);
    CHECK_EQ_INT(Player_GetCenter(0).x, 2368);
    for (uint8_t i = 0; i < 8; i++) {
        events = M_Run(&left);
        CHECK(!events.sensed);
        CHECK_EQ_INT(Player_GetCenter(0).x, 2368);
    }
    events = M_Edge(left);
    CHECK(events.sensed);
    CHECK_EQ_INT(Player_GetCenter(0).x, 2304);
    CHECK_EQ_INT(events.input.players[0], GAME_KEY_LEFT);
    CHECK_EQ_INT(g_Video->visible_page, 1);
    CHECK_EQ_INT(g_Video->drawing_page, 0);
    M_Edge(right);
    CHECK_EQ_INT(Player_GetCenter(0).x, 2368);
    CHECK_EQ_INT(g_Video->visible_page, 0);
    CHECK_EQ_INT(g_Video->drawing_page, 1);
    M_Close(&fixture);
}

TEST(pause_waits_freeze_controls_and_quit_finishes_the_interrupted_iteration)
{
    FIXTURE fixture;
    M_Init(&fixture);
    const INPUT_FRAME cancel = {
        .single = GAME_KEY_CANCEL,
        .players = { GAME_KEY_RIGHT, 0 },
    };
    const INPUT_FRAME none = {};
    M_Run(&cancel);
    CHECK_EQ_INT(
        FakeAudio_Count(FAKE_AUDIO_PLAY_EFFECT, AUDIO_EFFECT_PAUSE), 1);
    CHECK_EQ_INT(Player_GetCenter(0).x, 2368);
    M_Edge(cancel);
    CHECK_EQ_INT(Player_GetCenter(0).x, 2368);
    M_Edge(none);
    CHECK_EQ_INT(Player_GetCenter(0).x, 2368);
    const STEP events =
        M_Edge((INPUT_FRAME) { .single = GAME_KEY_QUIT | GAME_KEY_CANCEL });
    CHECK_EQ_INT(events.next, SCENE_EVENT_ABORT_GAME);
    CHECK_EQ_INT(
        FakeAudio_Count(FAKE_AUDIO_PLAY_EFFECT, AUDIO_EFFECT_PAUSE), 1);
    CHECK_EQ_INT(Player_GetCenter(0).x, 2368);
    CHECK_EQ_INT(g_Session->seed, 1);
    CHECK_EQ_INT(g_Video->visible_page, 1);
    CHECK_EQ_INT(M_Run(&cancel).next, SCENE_EVENT_ABORT_GAME);
    CHECK_EQ_INT(g_Session->seed, 1);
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
    M_Edge(right);
    CHECK_EQ_INT(
        FakeAudio_Count(FAKE_AUDIO_PLAY_EFFECT, AUDIO_EFFECT_WARNING), 1);
    CHECK_EQ_INT(Player_GetCenter(0).x, 2432);
    for (uint8_t flash = 0; flash < 27; flash++) {
        M_Edge(right);
        CHECK_EQ_INT(g_Palette->tone, 100 + (flash & 1) * 50);
        CHECK_EQ_INT(Player_GetCenter(0).x, flash < 26 ? 2432 : 2496);
    }
    CHECK_EQ_INT(
        FakeAudio_Count(FAKE_AUDIO_PLAY_EFFECT, AUDIO_EFFECT_WARNING), 1);
    M_Close(&fixture);
}

TEST(resuming_inside_a_warning_waits_a_new_edge_before_showing_the_next_tone)
{
    FIXTURE fixture;
    M_Init(&fixture);
    const INPUT_FRAME none = {};
    Gauge_ReleaseCharge(0, 2048, 4080);
    M_Run(&none);
    M_Edge(none);
    M_Edge((INPUT_FRAME) { .single = GAME_KEY_CANCEL });
    CHECK_EQ_INT(
        FakeAudio_Count(FAKE_AUDIO_PLAY_EFFECT, AUDIO_EFFECT_PAUSE), 1);
    CHECK_EQ_INT(g_Palette->tone, 100);
    M_Edge(none);
    M_Edge((INPUT_FRAME) { .single = GAME_KEY_CANCEL });
    M_Edge(none);
    M_Edge((INPUT_FRAME) { .single = GAME_KEY_CANCEL });
    CHECK_EQ_INT(
        FakeAudio_Count(FAKE_AUDIO_PLAY_EFFECT, AUDIO_EFFECT_PAUSE), 2);
    CHECK_EQ_INT(g_Palette->tone, 100);
    M_Edge(none);
    CHECK_EQ_INT(g_Palette->tone, 150);
    CHECK_EQ_INT(
        FakeAudio_Count(FAKE_AUDIO_PLAY_EFFECT, AUDIO_EFFECT_PAUSE), 2);
    M_Close(&fixture);
}

TEST(cpu_only_quit_runs_the_existing_eighteen_edge_fade_and_no_beeps)
{
    FIXTURE fixture;
    M_Init(&fixture);
    Gameplay_End();
    CHECK(Result_Ignore(Session_BeginVersus(2)));
    m_Paused = false;
    CHECK(Result_Ignore(Gameplay_Begin(&fake_Assets.battle, &fixture.enemy)));
    const INPUT_FRAME quit = { .single = GAME_KEY_OK };
    M_Run(&quit);
    for (uint8_t edge = 0; edge < 18; edge++) {
        const STEP events = M_Edge(quit);
        CHECK_EQ_INT(
            events.next,
            edge < 17 ? FAKE_SCENE_NO_EVENT : SCENE_EVENT_ABORT_GAME);
        CHECK_EQ_INT(g_Palette->tone, edge < 17 ? 100 - edge * 6 : 0);
    }
    CHECK_EQ_INT(
        FakeAudio_Count(FAKE_AUDIO_PLAY_EFFECT, AUDIO_EFFECT_PAUSE), 0);
    M_Close(&fixture);
}

TEST(quitting_inside_a_warning_finishes_all_flash_edges_before_exit)
{
    FIXTURE fixture;
    M_Init(&fixture);
    const INPUT_FRAME none = {};
    Gauge_ReleaseCharge(0, 2048, 4080);
    M_Run(&none);
    M_Edge(none);
    const int16_t center = Player_GetCenter(0).x;
    M_Edge((INPUT_FRAME) { .single = GAME_KEY_CANCEL });
    M_Edge(none);
    CHECK_EQ_INT(
        M_Edge((INPUT_FRAME) { .single = GAME_KEY_QUIT }).next,
        FAKE_SCENE_NO_EVENT);
    for (uint8_t i = 0; i < 26; i++) {
        const STEP events = M_Edge(none);
        CHECK_EQ_INT(
            events.next, i < 25 ? FAKE_SCENE_NO_EVENT : SCENE_EVENT_ABORT_GAME);
        CHECK_EQ_INT(Player_GetCenter(0).x, center);
    }
    CHECK_EQ_INT(
        FakeAudio_Count(FAKE_AUDIO_PLAY_EFFECT, AUDIO_EFFECT_PAUSE), 1);
    CHECK_EQ_INT(g_Session->seed, 2);
    M_Close(&fixture);
}

static void M_DefeatPlayerZero(FIXTURE *const fixture)
{
    Random_Reset();
    const PLAYER_INPUT input = { .palette_tone = 100 };
    for (uint8_t hit = 0; hit < 5; hit++) {
        for (uint8_t tick = 0; tick < 110; tick++) {
            Player_Update(0, 0, &input);
        }
        Collision_Clear();
        Collision_MarkRectangle(0, Player_GetCenter(0), 32, 32);
        const PLAYER_HIT result = Player_CheckHit(0, 0, 100, 0, false);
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
        Session_BeginStory();
        Session_SelectCharacter(1, 3);
        m_Paused = false;
        CHECK(
            Result_Ignore(Gameplay_Begin(&fake_Assets.battle, &fixture.enemy)));
        CHECK_EQ_INT(FakeAudio_Count(FAKE_AUDIO_START_SONG, FAKE_AUDIO_ANY), 2);
        const INPUT_FRAME none = {};
        if (warmup != 0) {
            M_Edge(none);
        }
        M_DefeatPlayerZero(&fixture);
        M_Run(&none);
        for (uint16_t edge = 0; edge < 600 && g_Session->lives == 2; edge++) {
            CHECK_EQ_INT(M_Edge(none).next, FAKE_SCENE_NO_EVENT);
        }
        CHECK_EQ_INT(g_Session->lives, 1);
        CHECK_EQ_INT(FakeAudio_Count(FAKE_AUDIO_START_SONG, FAKE_AUDIO_ANY), 2);
        CHECK_EQ_INT(g_Players->players[0].halfhearts, 10);
        CHECK_EQ_INT(g_Players->players[0].bombs, 2);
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
    Session_BeginStory();
    Session_LoseLife();
    Session_LoseLife();
    Session_SelectCharacter(1, 3);
    m_Paused = false;
    CHECK(Result_Ignore(Gameplay_Begin(&fake_Assets.battle, &fixture.enemy)));
    Score_Add(0, 12345);
    M_DefeatPlayerZero(&fixture);
    const INPUT_FRAME none = {};
    STEP events = M_Run(&none);
    for (uint16_t edge = 0; edge < 600 && events.next == FAKE_SCENE_NO_EVENT;
         edge++) {
        events = M_Edge(none);
    }
    CHECK_EQ_INT(events.next, SCENE_EVENT_BATTLE_END);
    CHECK_EQ_INT(g_Session->winner, 1);
    CHECK_EQ_INT(g_Session->lives, 0);
    CHECK_EQ_INT(g_Session->scores[0][0], 5);
    CHECK_EQ_INT(g_Session->scores[0][1], 4);
    CHECK_EQ_INT(g_Session->scores[0][2], 3);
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
    CHECK(!M_Edge(right).sensed);
    CHECK_EQ_INT(Player_GetCenter(1).x, 2376);
    CHECK(M_Edge(right).sensed);
    CHECK_EQ_INT(Player_GetCenter(1).x, 2448);
    CHECK(!M_Edge(right).sensed);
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

typedef struct {
    GAMEPLAY gameplay;
    PLAYERS players;
    RANDOM_STATE random;
    uint32_t scores[2];
} OBSERVED;

static OBSERVED M_Observe(void)
{
    return (OBSERVED) {
        .gameplay = *g_Gameplay,
        .players = *g_Players,
        .random = *g_Random,
        .scores = { Score_GetValue(0), Score_GetValue(1) },
    };
}

TEST(frame_and_rng_observations_ignore_repeated_polls_between_edges)
{
    static OBSERVED expected[1100];
    for (uint8_t run = 0; run < 2; run++) {
        FIXTURE fixture;
        M_Init(&fixture);
        for (uint16_t edge = 0; edge < 1100; edge++) {
            const uint16_t side =
                edge % 120 < 60 ? GAME_KEY_LEFT : GAME_KEY_RIGHT;
            const INPUT_FRAME input = {
                .players = { GAME_KEY_SHOT | side, GAME_KEY_SHOT },
            };
            M_Edge(input);
            const uint8_t polls = run == 0 ? 0 : edge % 7;
            for (uint8_t poll = 0; poll < polls; poll++) {
                M_Run(&input);
            }
            const OBSERVED actual = M_Observe();
            if (run == 0) {
                expected[edge] = actual;
                continue;
            }
            const OBSERVED *const want = &expected[edge];
            CHECK_EQ_INT(actual.gameplay.round, want->gameplay.round);
            for (size_t player = 0; player < 2; player++) {
                const PLAYER *const got = &actual.players.players[player];
                const PLAYER *const was = &want->players.players[player];
                CHECK_EQ_INT(
                    actual.gameplay.wins[player], want->gameplay.wins[player]);
                CHECK_EQ_INT(got->center.x, was->center.x);
                CHECK_EQ_INT(got->center.y, was->center.y);
                CHECK_EQ_INT(got->halfhearts, was->halfhearts);
                CHECK_EQ_INT(got->gauge_available, was->gauge_available);
                CHECK_EQ_INT(got->gauge_charged, was->gauge_charged);
                CHECK_EQ_INT(got->bombs, was->bombs);
                CHECK_EQ_INT(got->hyper_active, was->hyper_active);
                CHECK_EQ_INT(actual.scores[player], want->scores[player]);
            }
            CHECK_EQ_INT(actual.gameplay.frame, want->gameplay.frame);
            CHECK_EQ_INT(
                actual.gameplay.result_frame, want->gameplay.result_frame);
            CHECK_EQ_INT(actual.random.seed, want->random.seed);
            CHECK(
                memcmp(
                    actual.random.ring, want->random.ring,
                    sizeof(actual.random.ring))
                == 0);
            CHECK_EQ_INT(actual.random.cursor, want->random.cursor);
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
                    M_Edge((INPUT_FRAME) {}).next, FAKE_SCENE_NO_EVENT);
            }
            STEP events = { .next = FAKE_SCENE_NO_EVENT };
            for (size_t edge = 0; edge < 90; edge++) {
                events = M_Edge(inputs[control]);
                if (events.sensed) {
                    CHECK_EQ_INT(events.input.players[0], 0);
                    CHECK_EQ_INT(events.input.players[1], 0);
                }
                if (events.next != FAKE_SCENE_NO_EVENT) {
                    break;
                }
            }
            CHECK_EQ_INT(events.next, SCENE_EVENT_DONE);
            CHECK_EQ_INT(
                FakeAudio_Count(FAKE_AUDIO_PLAY_EFFECT, AUDIO_EFFECT_PAUSE), 0);
            CHECK_EQ_INT(g_Session->demo, demo);
            CHECK_EQ_INT(g_Session->seed, g_Gameplay->frame);
            M_Close(&fixture);
        }
    }
}

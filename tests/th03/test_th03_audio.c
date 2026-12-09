#include "tests/test.h"
#include "tests/th03/sound.h"
#include "th03/audio.h"
#include "th03/collision.h"
#include "th03/enemy_pool.h"

#include "core/base/arena.h"
#include "pc98/zun/random.h"

#include <string.h>

typedef struct {
    ARENA arena;
    MUSIC_ASSETS songs;
    PMD *actual;
    PMD *expected;
} FIXTURE;

static void M_Begin(FIXTURE *const fixture)
{
    memset(fixture, 0, sizeof(*fixture));
    Arena_Create(&fixture->arena, "TH03 audio test", 4 * 1024 * 1024);
    const ALLOCATOR *const allocator = Arena_Allocator(&fixture->arena);
    CHECK(Result_Ignore(TestSound_Load(allocator, &fixture->songs)));
    CHECK(Result_Ignore(Pmd_Create(
        fixture->songs.effects, PMD_BOARD_86, 0, allocator, &fixture->actual)));
    CHECK(Result_Ignore(Pmd_Create(
        fixture->songs.effects, PMD_BOARD_86, 0, allocator,
        &fixture->expected)));
    Audio_InitEffects(fixture->actual);
    Audio_InitMusic(fixture->actual, nullptr, &fixture->songs, true);
}

static void M_Check(FIXTURE *const fixture, const int16_t effect)
{
    if (effect >= 0) {
        CHECK(IS_OK(Pmd_PlayEffect(fixture->expected, (uint8_t)effect)));
    }
    OPNA_FRAME actual[2400];
    OPNA_FRAME expected[2400];
    Pmd_Render(fixture->actual, actual, ARRAY_SIZE(actual));
    Pmd_Render(fixture->expected, expected, ARRAY_SIZE(expected));
    CHECK(memcmp(actual, expected, sizeof(actual)) == 0);
}

static void M_Close(FIXTURE *const fixture)
{
    Audio_InitEffects(nullptr);
    Audio_InitMusic(nullptr, nullptr, nullptr, false);
    Arena_Free(&fixture->arena);
}

TEST(effect_requests_keep_call_order_and_wait_for_the_update)
{
    FIXTURE fixture;
    M_Begin(&fixture);
    Audio_PlayEffect(3);
    Audio_PlayEffect(4);
    M_Check(&fixture, -1);
    Audio_UpdateEffects();
    M_Check(&fixture, 3);
    Audio_PlayEffect(9);
    Audio_UpdateEffects();
    M_Check(&fixture, 9);
    Audio_PlayEffect(8);
    Audio_PlayEffect(2);
    Audio_UpdateEffects();
    M_Check(&fixture, 8);
    M_Close(&fixture);
}

TEST(enemy_explosions_request_sound_on_the_tenth_update)
{
    FIXTURE fixture;
    M_Begin(&fixture);
    const uint8_t script[] = {
        0x10, 8, 8, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0, 3, 200, 0,
    };
    FORMATIONS formations = { .count = 2 };
    for (size_t i = 0; i < formations.count; i++) {
        formations.items[i].count = 1;
        formations.items[i].scripts[0] =
            (ENEMY_SCRIPT) { script, sizeof(script) };
    }
    CHECK(Result_Ignore(EnemyPool_Begin(&formations)));
    Random_Reset();
    Random_Seed(1);
    EnemyPool_BeginRound(false);
    Collision_Clear();
    const MATH16_VECTOR players[2] = { { 2304, 5376 }, { 2304, 5376 } };
    EnemyPool_UpdateFormations(0, false);
    EnemyPool_UpdateScripts(players);
    CHECK_EQ_INT(g_EnemyPool->slots[0].state, 1);
    EnemyPool_Explode(0, 0);
    for (uint8_t age = 1; age <= 36; age++) {
        EnemyPool_UpdateScripts(players);
        if (age == 10) {
            M_Check(&fixture, -1);
        }
        Audio_UpdateEffects();
        M_Check(&fixture, age == 10 ? 3 : -1);
        if (age == 10) {
            EnemyPool_AdvanceExplosion(0);
            Audio_ResetEffects();
        }
    }
    CHECK_EQ_INT(g_EnemyPool->slots[0].state, 0);
    CHECK_EQ_INT(g_EnemyPool->slots[1].state, 1);
    M_Close(&fixture);
}

TEST(hold_expires_after_its_inclusive_last_frame)
{
    FIXTURE fixture;
    M_Begin(&fixture);
    Audio_PlayEffect(4);
    Audio_UpdateEffects();
    M_Check(&fixture, 4);
    for (size_t i = 0; i < 3; i++) {
        Audio_UpdateEffects();
    }
    Audio_PlayEffect(1);
    Audio_UpdateEffects();
    M_Check(&fixture, -1);
    Audio_PlayEffect(1);
    Audio_UpdateEffects();
    M_Check(&fixture, 1);
    M_Close(&fixture);
}

TEST(equal_priority_restarts_the_hold_and_reset_leaves_the_voice_alone)
{
    FIXTURE fixture;
    M_Begin(&fixture);
    Audio_PlayEffect(6);
    Audio_UpdateEffects();
    M_Check(&fixture, 6);
    Audio_PlayEffect(7);
    Audio_UpdateEffects();
    M_Check(&fixture, 7);
    Audio_ResetEffects();
    Audio_UpdateEffects();
    M_Check(&fixture, -1);
    Audio_PlayEffect(1);
    Audio_UpdateEffects();
    M_Check(&fixture, 1);
    M_Close(&fixture);
}

TEST(null_driver_and_silent_attack_results_issue_no_requests)
{
    FIXTURE fixture;
    M_Begin(&fixture);
    Audio_InitEffects(nullptr);
    Audio_PlayEffect(8);
    Audio_UpdateEffects();
    M_Check(&fixture, -1);
    Audio_InitEffects(fixture.actual);
    Audio_PlayEffect(AUDIO_EFFECT_NONE);
    Audio_UpdateEffects();
    M_Check(&fixture, -1);
    M_Close(&fixture);
}

TEST(song_switches_and_options_toggles_preserve_the_loaded_song_while_off)
{
    FIXTURE fixture;
    M_Begin(&fixture);
    Audio_SwitchSong(MUSIC_OP);
    Pmd_Stop(fixture.expected);
    Pmd_SetSong(fixture.expected, fixture.songs.songs[MUSIC_OP]);
    Pmd_Start(fixture.expected);
    M_Check(&fixture, -1);
    Audio_RestartMusic(false);
    Pmd_Stop(fixture.expected);
    M_Check(&fixture, -1);
    Audio_SwitchSong(MUSIC_SELECT);
    Pmd_SetSong(fixture.expected, fixture.songs.songs[MUSIC_SELECT]);
    M_Check(&fixture, -1);
    Audio_PlayEffect(4);
    Audio_UpdateEffects();
    M_Check(&fixture, 4);
    Audio_RestartMusic(true);
    Pmd_Start(fixture.expected);
    M_Check(&fixture, -1);
    M_Close(&fixture);
}

TEST(load_does_not_start_and_start_restarts_the_loaded_song)
{
    FIXTURE fixture;
    M_Begin(&fixture);
    Audio_StartSong();
    M_Check(&fixture, -1);
    Audio_LoadSong(MUSIC_YUMEMI);
    Pmd_SetSong(fixture.expected, fixture.songs.songs[MUSIC_YUMEMI]);
    M_Check(&fixture, -1);
    Audio_StartSong();
    Pmd_Start(fixture.expected);
    M_Check(&fixture, -1);
    Audio_StartSong();
    Pmd_Start(fixture.expected);
    M_Check(&fixture, -1);
    Audio_StopSong();
    Pmd_Stop(fixture.expected);
    M_Check(&fixture, -1);
    M_Close(&fixture);
}

TEST(fade_completion_observes_the_timer_edge_before_the_next_pcm_sample)
{
    FIXTURE fixture;
    M_Begin(&fixture);
    Audio_SwitchSong(MUSIC_SCORE);
    Audio_FadeSong(16);
    CHECK(Result_Ignore(Audio_Advance(2363076000)));
    CHECK(!Audio_IsSongFaded());
    CHECK(Result_Ignore(Audio_Advance(2363076000)));
    CHECK(Result_Ignore(Audio_Advance(0)));
    CHECK(!Audio_IsSongFaded());
    CHECK(Result_Ignore(Audio_Advance(2363077000)));
    CHECK(Audio_IsSongFaded());
    Audio_StartSong();
    CHECK(!Audio_IsSongFaded());
    Audio_RestartMusic(false);
    Audio_FadeSong(16);
    CHECK(Audio_IsSongFaded());
    Audio_RestartMusic(true);
    CHECK(!Audio_IsSongFaded());
    Audio_StopSong();
    CHECK(Audio_IsSongFaded());
    M_Close(&fixture);
    CHECK(Audio_IsSongFaded());
}

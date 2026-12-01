#include "tests/test.h"
#include "th03/audio.h"
#include "th03/bosses/boss.h"
#include "th03/bullets.h"
#include "th03/charge.h"
#include "th03/collision.h"
#include "th03/display/palette.h"
#include "th03/display/video.h"
#include "th03/effects.h"
#include "th03/enemies.h"
#include "th03/extra.h"
#include "th03/gauge.h"
#include "th03/player.h"
#include "th03/score.h"
#include "th03/shots.h"

#include "core/base/arena.h"

static RANDOM m_Random;
static BOSS_INPUT m_Input;
static GFX_COLOR m_Colors[16];
static size_t m_SoundCount;
static uint8_t m_LastSound;
static PI_IMAGE m_Extra;
static PI_IMAGE m_Frame;

void Audio_PlayEffect(const int16_t sound)
{
    if (sound >= 0) {
        m_SoundCount++;
        m_LastSound = (uint8_t)sound;
    }
}

void Audio_ResetEffects(void)
{
}

static void M_Begin(const uint8_t character)
{
    const uint8_t characters[2] = { character, character };
    const uint8_t levels[2] = { 1, 1 };
    static const uint8_t stop[] = { 0 };
    static const FORMATIONS empty = {
        .count = 2,
        .items = {
            { .count = 1, .scripts = { { stop, 1 } } },
            { .count = 1, .scripts = { { stop, 1 } } },
        },
    };
    CHECK(Result_Ignore(Enemies_Begin(&empty)));
    Player_Init(characters);
    Charge_Init(characters);
    Extra_Init(characters);
    Bullets_Init();
    Effects_Init();
    Shots_Init();
    Combat_Init();
    Collision_Init();
    Boss_Init(characters);
    Gauge_Init(characters);
    Gauge_BeginRound(levels, 1);
    Random_Init(&m_Random, 0x12345678);
    Player_BeginRound(&m_Random, (const uint16_t[2]) { 0, 0 });
    Random_Fill(&m_Random);
    const SESSION session = { .mode = SESSION_TWO_PLAYER };
    Score_Begin(&session);
    memset(&m_Input, 0, sizeof(m_Input));
    m_Input.palette = m_Colors;
    m_Input.combat.frame.speed = 64;
    m_Input.combat.bullet_speed = 8;
    Palette_Init();
    Palette_Import(m_Colors);
    m_SoundCount = 0;
}

static void M_Images(ARENA *const arena)
{
    Arena_Init(arena, "Boss images", 2 * 1024 * 1024);
    Video_Init(Arena_Allocator(arena));
    memset(&m_Extra, 0, sizeof(m_Extra));
    m_Extra.width = 320;
    m_Extra.height = 144;
    m_Extra.pixels = Arena_AllocZ(arena, 320 * 144);
    memset(&m_Frame, 0, sizeof(m_Frame));
    m_Frame.width = 640;
    m_Frame.height = 48;
    m_Frame.pixels = Arena_AllocZ(arena, 640 * 48);
}

static void M_Request(const uint8_t player)
{
    CHECK(Gauge_CheckCombo(player, 30000));
    Gauge_ActivatePending(player);
}

static void M_Update(const uint8_t player)
{
    Bullets_BeginUpdate();
    Boss_Update(player, &m_Random, &m_Input);
    m_Input.frame++;
    m_Input.combat.frame.result_frame++;
}

static void M_Draw(const uint8_t player)
{
    Boss_Draw(player, &m_Extra, &m_Frame, &m_Input);
}

TEST(all_nine_launches_consume_the_request_and_publish_the_opponents_target)
{
    for (uint8_t c = 0; c < 9; c++) {
        for (uint8_t p = 0; p < 2; p++) {
            M_Begin(c);
            CHECK(Boss_GetTarget(0) == nullptr && Boss_GetTarget(1) == nullptr);
            M_Request(p);
            M_Update(p);
            CHECK_EQ_INT(Gauge_GetBoss(p).launcher, p);
            CHECK(!Gauge_GetBoss(p).requested);
            CHECK(Boss_GetTarget(p) == nullptr);
            const MATH16_VECTOR *const target = Boss_GetTarget(p ^ 1);
            CHECK(target != nullptr);
            CHECK_EQ_INT(target->x, 2304);
            CHECK_EQ_INT(target->y, 3328);
            CHECK_EQ_INT(m_SoundCount, 1);
            CHECK_EQ_INT(m_LastSound, 18);
        }
    }
}

TEST(reversal_hides_the_target_and_keeps_the_request_until_drawn_completion)
{
    ARENA arena;
    M_Images(&arena);
    M_Begin(0);
    M_Request(0);
    M_Update(0);
    M_Request(1);
    M_Update(1);
    CHECK(Boss_GetTarget(1) == nullptr);
    CHECK_EQ_INT(Gauge_GetBoss(1).launcher, 0);
    CHECK(Gauge_GetBoss(1).requested);
    for (size_t i = 0; i < 25; i++) {
        M_Update(0);
        M_Draw(0);
        CHECK_EQ_INT(Gauge_GetBoss(1).launcher, i < 24 ? 0 : 255);
    }
    M_Update(1);
    CHECK_EQ_INT(Gauge_GetBoss(1).launcher, 1);
    CHECK(!Gauge_GetBoss(1).requested);
    CHECK(Boss_GetTarget(0) != nullptr);
    Arena_Free(&arena);
}

TEST(round_retry_clears_visibility_without_starting_a_new_fight)
{
    M_Begin(0);
    M_Request(0);
    M_Update(0);
    const uint8_t levels[2] = { 2, 2 };
    Gauge_BeginRound(levels, 3);
    Boss_BeginRound();
    CHECK(Boss_GetTarget(0) == nullptr && Boss_GetTarget(1) == nullptr);
    const uint8_t cursor = m_Random.cursor;
    const size_t sounds = m_SoundCount;
    M_Update(0);
    M_Update(1);
    CHECK_EQ_INT(m_Random.cursor, cursor);
    CHECK_EQ_INT(m_SoundCount, sounds);
    CHECK_EQ_INT(Gauge_GetBoss(0).launcher, 255);
}

static void M_Defeat(const uint8_t player)
{
    M_Request(player);
    for (size_t i = 0; i < 100; i++) {
        M_Update(player);
    }
    for (size_t attempt = 0;
         attempt < 8 && Boss_GetTarget(player ^ 1) != nullptr; attempt++) {
        const MATH16_VECTOR *const target = Boss_GetTarget(player ^ 1);
        const MATH16_VECTOR center = { target->x,
                                       Math16_Wrap(target->y - 2048) };
        for (size_t i = 0; i < 32; i++) {
            Shots_Add(player ^ 1, center, 1);
        }
        M_Update(player);
    }
    CHECK(Boss_GetTarget(player ^ 1) == nullptr);
}

TEST(all_nine_bosses_take_real_shot_damage_and_release_ownership_only_on_draw)
{
    ARENA arena;
    M_Images(&arena);
    for (uint8_t c = 0; c < 9; c++) {
        for (uint8_t p = 0; p < 2; p++) {
            M_Begin(c);
            M_Defeat(p);
            CHECK_EQ_INT(Gauge_GetBoss(p).level, 3);
            for (size_t i = 0; i < 25; i++) {
                M_Update(p);
            }
            CHECK_EQ_INT(Gauge_GetBoss(p).launcher, p);
            M_Draw(p);
            CHECK_EQ_INT(Gauge_GetBoss(p).launcher, 255);
            SESSION score = {};
            Score_Commit(&score, p ^ 1);
            CHECK(memcmp(score.scores[p ^ 1], (uint8_t[8]) {}, 8) != 0);
            const SESSION awarded = score;
            M_Draw(p);
            Score_Commit(&score, p ^ 1);
            CHECK(
                memcmp(score.scores, awarded.scores, sizeof(score.scores))
                == 0);
        }
    }
    Arena_Free(&arena);
}

TEST(all_nine_finish_their_patterns_and_fall_without_an_explosion_reward)
{
    ARENA arena;
    M_Images(&arena);
    for (uint8_t c = 0; c < 9; c++) {
        M_Begin(c);
        M_Request(0);
        for (size_t i = 0;
             i < 4000 && (i == 0 || Gauge_GetBoss(0).launcher != 255); i++) {
            M_Update(0);
            M_Draw(0);
        }
        CHECK_EQ_INT(Gauge_GetBoss(0).launcher, 255);
        CHECK(Boss_GetTarget(1) == nullptr);
        SESSION score = {};
        Score_Commit(&score, 1);
        CHECK(memcmp(score.scores[1], (uint8_t[8]) {}, 8) == 0);
    }
    Arena_Free(&arena);
}

TEST(boss_hits_do_not_spend_overlapping_enemy_explosions)
{
    M_Begin(0);
    M_Request(0);
    for (size_t i = 0; i < 100; i++) {
        M_Update(0);
    }
    static const uint8_t script[] = {
        0x10, 18, 10, 1, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0, 1, 0, 255, 0, 0,
    };
    FORMATIONS formations = { .count = 2 };
    for (size_t i = 0; i < 2; i++) {
        formations.items[i].count = 1;
        formations.items[i].scripts[0] =
            (ENEMY_SCRIPT) { script, sizeof(script) };
    }
    CHECK(Result_Ignore(Enemies_Begin(&formations)));
    Enemies_BeginRound(&m_Random, false);
    Enemies_UpdateFormations(0, false);
    const MATH16_VECTOR centers[2] = { Player_GetCenter(0),
                                       Player_GetCenter(1) };
    Enemies_UpdateScripts(centers);
    const COMBAT_INPUT clear = { .damage_all = { true, true } };
    Combat_HitEnemies(&m_Random, &clear);
    for (size_t i = 0; i < 12; i++) {
        Enemies_UpdateScripts(centers);
    }
    const ENEMY_SLOT before = Enemies_GetSlot(1);
    CHECK_EQ_INT(before.state, 10);
    CHECK_EQ_INT(before.age, 12);
    M_Update(0);
    const ENEMY_SLOT after = Enemies_GetSlot(1);
    CHECK_EQ_INT(after.state, before.state);
    CHECK_EQ_INT(after.age, before.age);
    CHECK(Boss_GetTarget(1) != nullptr);
}

void Audio_UpdateEffects(void)
{
}

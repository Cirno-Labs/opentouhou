#include "th03/gauge.h"

#include "th03/effect_pool.h"
#include "th03/extra.h"
#include "th03/session.h"

#include "core/base/assert.h"
#include "pc98/zun/palette.h"
#include "pc98/zun/random.h"

#include <string.h>

typedef enum {
    GAUGE_IDLE = 0,
    GAUGE_PELLET_INIT = 1,
    GAUGE_BULLET_INIT = 3,
    GAUGE_BOSS_ATTACK = 5,
} GAUGE_STATE;

typedef struct {
    MATH16_VECTOR center;
    uint8_t frame;
    uint8_t count;
    uint8_t period;
    uint8_t speed;
    uint8_t distance;
    uint8_t duration;
    uint8_t angle;
    int8_t angular_step;
    bool reverse;
    BULLET_TYPE type;
} PATTERN;

typedef struct {
    uint8_t current;
    uint8_t next;
    uint8_t level;
    bool warning;
    bool fresh_portrait;
    uint8_t boss_attacks;
    uint8_t boss_reversals;
    uint8_t boss_panics;
    uint8_t gauge_attacks;
    bool panic;
    PATTERN pattern;
} GAUGE_PLAYER;

typedef struct {
    GAUGE_PLAYER players[2];
    uint16_t boss_threshold;
    uint8_t boss_launcher;
    uint8_t boss_level;
    uint8_t characters[2];
} GAUGE;

typedef struct {
    const PLAYFIELD_FRAME *frame;
    const GFX_COLOR *palette;
    uint8_t bullet_speed;
    uint8_t player;
} GAUGE_UPDATE;

// One character's Gauge attack. init sets the pattern up on the attack's
// first frame; update runs it on every later frame until M_Finish, and
// the frame counter steps after it.
typedef struct {
    void (*init)(PATTERN *pattern, uint8_t level, BULLET_TYPE type);
    void (*update)(
        const GAUGE_UPDATE *update, PATTERN *pattern, BULLET_TYPE type);
} GAUGE_STRATEGY;

static GAUGE m_Gauge;

// clang-format off
static const MATH16_VECTOR m_RingAimedPoints[6] = {
    { 2304, 512 },
    { 1536, 1280 },
    { 3072, 1280 },
    { 1536, 896 },
    { 3072, 896 },
    { 2304, 1664 },
};
// clang-format on

static void M_AddBullets(const GAUGE_UPDATE *const update)
{
    BulletPool_Add(
        update->player, update->bullet_speed, update->frame->speed,
        update->frame->foreground_shift);
}

static void M_Effect(
    const GAUGE_UPDATE *const update, const MATH16_VECTOR center,
    const bool quad)
{
    const uint8_t other = update->player ^ 1;
    const int16_t shift = update->frame->foreground_shift[other];
    if (quad) {
        EffectPool_AddRotatingQuad(other, center, shift);
    } else {
        EffectPool_AddConvergence(other, center, shift);
    }
}

static void M_Finish(const GAUGE_UPDATE *const update)
{
    m_Gauge.players[update->player].current = 0;
    const uint8_t other = update->player ^ 1;
    const GFX_COLOR *const color = &update->palette[other];
    Palette_SetColor(other, color->red, color->green, color->blue);
}

// Reimu: aimed fans from the field's corners and rings beside them.

static void M_InitReimu(
    PATTERN *const pattern, const uint8_t level, const BULLET_TYPE type)
{
    pattern->count = level + 32;
    pattern->period = 32 - level;
}

static void M_UpdateReimu(
    const GAUGE_UPDATE *const update, PATTERN *const pattern,
    const BULLET_TYPE type)
{
    const uint8_t frame = pattern->frame;
    BulletPool_SetType(type);
    BulletPool_SetCenterY(128);
    BulletPool_SetPlayer(update->player ^ 1);
    BulletPool_SetSpeed(32);
    BulletPool_SetAngle(0);
    if (frame % pattern->period == 0) {
        BulletPool_SetPattern(BULLET_FAN5_MEDIUM_AIMED);
        BulletPool_SetCenterX(512);
        M_Effect(update, (MATH16_VECTOR) { 512, 128 }, false);
        M_AddBullets(update);
        BulletPool_SetCenterX(4096);
        M_Effect(update, (MATH16_VECTOR) { 4096, 128 }, false);
        M_AddBullets(update);
    }
    if (frame % 32 == 16) {
        BulletPool_SetPattern(BULLET_RING);
        BulletPool_SetCount(pattern->count);
        BulletPool_SetSpeed(50);
        BulletPool_SetCenterX(1024);
        M_Effect(update, (MATH16_VECTOR) { 1024, 128 }, false);
        M_AddBullets(update);
        BulletPool_SetCenterX(3584);
        M_Effect(update, (MATH16_VECTOR) { 3584, 128 }, false);
        M_AddBullets(update);
    }
    if (frame > 64) {
        M_Finish(update);
    }
}

// Mima: a sweeping fan from one side, with rings between.

static void M_InitMima(
    PATTERN *const pattern, const uint8_t level, const BULLET_TYPE type)
{
    pattern->angular_step = (Random_RingU16() & 1) != 0 ? 7 : -7;
    pattern->angle = 64;
    pattern->count = level + 38;
    pattern->speed = level * 2 + 24;
}

static void M_UpdateMima(
    const GAUGE_UPDATE *const update, PATTERN *const pattern,
    const BULLET_TYPE type)
{
    const uint8_t frame = pattern->frame;
    if (frame % 8 == 0) {
        const int16_t x = pattern->angular_step < 0 ? 512 : 4096;
        BulletPool_SetType(type);
        BulletPool_SetOrigin(update->player ^ 1, (MATH16_VECTOR) { x, 256 });
        BulletPool_SetSpeed(pattern->speed);
        BulletPool_SetAngle(pattern->angle);
        BulletPool_SetAnimated(false);
        BulletPool_SetPattern(BULLET_FAN5);
        M_Effect(update, (MATH16_VECTOR) { x, 256 }, false);
        M_AddBullets(update);
        if (frame % 16 != 0) {
            BulletPool_SetPattern(BULLET_RING);
            BulletPool_SetCount(pattern->count);
            BulletPool_SetSpeed(54);
            M_Effect(update, (MATH16_VECTOR) { x, 256 }, false);
            M_AddBullets(update);
        }
        pattern->angle += pattern->angular_step;
        BulletPool_SetAnimated(true);
    }
    if (frame > 64) {
        M_Finish(update);
    }
}

// Marisa: slowing bullet trains from alternating sides, walking down.

static void M_InitMarisa(
    PATTERN *const pattern, const uint8_t level, const BULLET_TYPE type)
{
    pattern->center.y = -(int16_t)(Random_RingU16() & 31) * 16;
    pattern->distance = 48 - level;
}

static void M_UpdateMarisa(
    const GAUGE_UPDATE *const update, PATTERN *const pattern,
    const BULLET_TYPE type)
{
    const uint8_t frame = pattern->frame;
    BulletPool_SetType(type);
    BulletPool_SetCenterY(pattern->center.y);
    BulletPool_SetPlayer(update->player ^ 1);
    BulletPool_SetSpeed(56);
    BulletPool_SetPattern(BULLET_SINGLE);
    if (frame % 24 == 8) {
        M_Effect(update, (MATH16_VECTOR) { 0, pattern->center.y }, false);
    } else if (frame % 24 == 20) {
        M_Effect(update, (MATH16_VECTOR) { 4608, pattern->center.y }, false);
    } else if (frame % 24 == 0 || frame % 24 == 12) {
        BulletPool_SetAngle(frame % 24 == 0 ? 32 : 96);
        BulletPool_SetCenterX(frame % 24 == 0 ? 0 : 4608);
        uint8_t speed = 56;
        for (size_t i = 0; i < 5; i++) {
            M_AddBullets(update);
            speed -= 6;
            BulletPool_SetSpeed(speed);
        }
        pattern->center.y =
            Math16_Wrap(pattern->center.y + pattern->distance * 16);
    }
    if (pattern->center.y >= 5888) {
        M_Finish(update);
    }
}

// Ellen: aimed rings spreading along the top, then rings down the sides.

static void M_InitEllen(
    PATTERN *const pattern, const uint8_t level, const BULLET_TYPE type)
{
    pattern->center = (MATH16_VECTOR) { 2304, 0 };
    pattern->count = level + 14;
    pattern->speed = level + 28;
}

static void M_UpdateEllen(
    const GAUGE_UPDATE *const update, PATTERN *const pattern,
    const BULLET_TYPE type)
{
    if (pattern->frame % 8 != 0) {
        return;
    }
    const uint8_t other = update->player ^ 1;
    BulletPool_SetType(type);
    BulletPool_SetCenterY(128);
    BulletPool_SetPlayer(other);
    if (pattern->center.x > 0) {
        BulletPool_SetAngle(0);
        BulletPool_SetSpeed(56);
        BulletPool_SetPattern(BULLET_RING_AIMED);
        BulletPool_SetCount(pattern->count);
        BulletPool_SetCenterY(0);
        BulletPool_SetCenterX(pattern->center.x);
        M_Effect(update, (MATH16_VECTOR) { pattern->center.x, 0 }, false);
        M_AddBullets(update);
        const int16_t x = Math16_Wrap(4608 - pattern->center.x);
        BulletPool_SetCenterX(x);
        M_Effect(update, (MATH16_VECTOR) { x, 0 }, false);
        M_AddBullets(update);
        pattern->center.x = Math16_Wrap(pattern->center.x - 384);
    } else if (pattern->center.y < 2304) {
        BulletPool_SetAngle((uint8_t)Random_RingU16());
        BulletPool_SetSpeed(pattern->speed);
        BulletPool_SetPattern(BULLET_RING16);
        BulletPool_SetOrigin(other, (MATH16_VECTOR) { 0, pattern->center.y });
        M_Effect(update, (MATH16_VECTOR) { 0, pattern->center.y }, false);
        M_AddBullets(update);
        BulletPool_SetCenterX(4608);
        M_Effect(update, (MATH16_VECTOR) { 4608, pattern->center.y }, false);
        M_AddBullets(update);
        BulletPool_SetAngle((uint8_t)Random_RingU16());
        pattern->center.y = Math16_Wrap(pattern->center.y + 384);
    } else {
        M_Finish(update);
    }
}

// Kotohime: one Extra detonation, read back through Gauge_GetExtraPattern.

static void M_InitKotohime(
    PATTERN *const pattern, const uint8_t level, const BULLET_TYPE type)
{
    pattern->count = level / 2 + 4;
    pattern->reverse = (Random_RingU16() & 1) != 0;
    pattern->type = type;
}

static void M_UpdateKotohime(
    const GAUGE_UPDATE *const update, PATTERN *const pattern,
    const BULLET_TYPE type)
{
    if (pattern->frame == 0) {
        const int16_t x = Random_RingU16() % 2560 + 1024;
        Extra_AddSpecial(
            update->player, (MATH16_VECTOR) { x, 0 }, 64, 1, update->frame);
    } else if (pattern->frame >= 128) {
        M_Finish(update);
    }
}

// Kana: two mirrored streams that sway along the top.

static void M_InitKana(
    PATTERN *const pattern, const uint8_t level, const BULLET_TYPE type)
{
    pattern->center.x = 0;
    pattern->period = 8 - level / 4;
    pattern->speed = level + 48;
}

static void M_UpdateKana(
    const GAUGE_UPDATE *const update, PATTERN *const pattern,
    const BULLET_TYPE type)
{
    const uint8_t frame = pattern->frame;
    if (frame % pattern->period == 0) {
        BulletPool_SetType(type);
        BulletPool_SetOrigin(
            update->player ^ 1, (MATH16_VECTOR) { pattern->center.x, 0 });
        BulletPool_SetPattern(BULLET_SINGLE);
        BulletPool_SetAngle(64);
        BulletPool_SetSpeed(pattern->speed);
        M_AddBullets(update);
        M_Effect(update, (MATH16_VECTOR) { pattern->center.x, 0 }, false);
        const int16_t x = Math16_Wrap(4608 - pattern->center.x);
        BulletPool_SetCenterX(x);
        M_AddBullets(update);
        M_Effect(update, (MATH16_VECTOR) { x, 0 }, false);
    }
    pattern->center.x =
        Math16_Wrap(pattern->center.x + (frame % 64 < 32 ? 128 : -128));
    if (frame >= 128) {
        M_Finish(update);
    }
}

// Rikako: aimed shots from both top corners, their angles sweeping.

static void M_InitRikako(
    PATTERN *const pattern, const uint8_t level, const BULLET_TYPE type)
{
    pattern->period = 16 - level / 2;
    pattern->speed = level + 48;
}

static void M_UpdateRikako(
    const GAUGE_UPDATE *const update, PATTERN *const pattern,
    const BULLET_TYPE type)
{
    const uint8_t frame = pattern->frame;
    if (frame % pattern->period == 0) {
        BulletPool_SetType(type);
        BulletPool_SetPlayer(update->player ^ 1);
        BulletPool_SetCenterY(0);
        BulletPool_SetPattern(BULLET_AIMED);
        const uint8_t angle = 32 - frame / 4;
        BulletPool_SetAngle(angle);
        BulletPool_SetSpeed(pattern->speed);
        BulletPool_SetCenterX(0);
        M_AddBullets(update);
        BulletPool_SetCenterX(4608);
        M_AddBullets(update);
        BulletPool_SetAngle((uint8_t)-angle);
        M_AddBullets(update);
        BulletPool_SetCenterX(0);
        M_AddBullets(update);
        M_Effect(update, (MATH16_VECTOR) { 0, 0 }, false);
        M_Effect(update, (MATH16_VECTOR) { 4608, 0 }, false);
    }
    if (frame >= 128) {
        M_Finish(update);
    }
}

// Chiyuri: aimed pairs that walk in from the edges. It ends on the frame
// count after this frame's step, not before it.

static void M_InitChiyuri(
    PATTERN *const pattern, const uint8_t level, const BULLET_TYPE type)
{
    pattern->center.x = -384;
    pattern->duration = (level / 2) * 16 + 32;
}

static void M_UpdateChiyuri(
    const GAUGE_UPDATE *const update, PATTERN *const pattern,
    const BULLET_TYPE type)
{
    const uint8_t frame = pattern->frame;
    const uint8_t other = update->player ^ 1;
    int16_t x = pattern->center.x;
    if (frame % 16 == 0) {
        pattern->center.x = Math16_Wrap(pattern->center.x + 384);
        x = Math16_Wrap(x + 384);
        M_Effect(update, (MATH16_VECTOR) { x, 0 }, false);
        M_Effect(update, (MATH16_VECTOR) { 4608 - x, 0 }, false);
    }
    if ((frame & 1) != 0) {
        BulletPool_SetType(type);
        BulletPool_SetPlayer(other);
        BulletPool_SetSpeed((frame % 16) * 4 + 24);
        BulletPool_SetPattern(BULLET_AIMED);
        BulletPool_SetAngle(0);
        BulletPool_SetOrigin(other, (MATH16_VECTOR) { x, 0 });
        BulletPool_SetAnimated(false);
        M_AddBullets(update);
        BulletPool_SetCenterX(4608 - x);
        M_AddBullets(update);
        BulletPool_SetAnimated(true);
    }
    if ((uint8_t)(frame + 1) >= pattern->duration) {
        M_Finish(update);
    }
}

// Yumemi: aimed rings from six fixed points, each announced first.

static void M_InitYumemi(
    PATTERN *const pattern, const uint8_t level, const BULLET_TYPE type)
{
    pattern->count = level + 24;
    pattern->speed = level + 32;
}

static void M_UpdateYumemi(
    const GAUGE_UPDATE *const update, PATTERN *const pattern,
    const BULLET_TYPE type)
{
    const uint8_t frame = pattern->frame;
    if (frame % 8 != 0) {
        return;
    }
    const uint8_t other = update->player ^ 1;
    BulletPool_SetType(type);
    BulletPool_SetSpeed(pattern->speed);
    BulletPool_SetPlayer(other);
    BulletPool_SetAngle(0);
    BulletPool_SetPattern(BULLET_RING_AIMED);
    BulletPool_SetCount(pattern->count);
    if (frame >= 16) {
        BulletPool_SetOrigin(other, m_RingAimedPoints[(frame - 16) / 8]);
    }
    if (frame == 56) {
        M_Finish(update);
    }
    if (frame <= 40) {
        M_Effect(update, m_RingAimedPoints[frame / 8], true);
    }
    if (frame >= 16) {
        M_AddBullets(update);
    }
}

static const GAUGE_STRATEGY m_Strategies[CHARACTER_COUNT] = {
    [CHARACTER_REIMU] = { M_InitReimu, M_UpdateReimu },
    [CHARACTER_MIMA] = { M_InitMima, M_UpdateMima },
    [CHARACTER_MARISA] = { M_InitMarisa, M_UpdateMarisa },
    [CHARACTER_ELLEN] = { M_InitEllen, M_UpdateEllen },
    [CHARACTER_KOTOHIME] = { M_InitKotohime, M_UpdateKotohime },
    [CHARACTER_KANA] = { M_InitKana, M_UpdateKana },
    [CHARACTER_RIKAKO] = { M_InitRikako, M_UpdateRikako },
    [CHARACTER_CHIYURI] = { M_InitChiyuri, M_UpdateChiyuri },
    [CHARACTER_YUMEMI] = { M_InitYumemi, M_UpdateYumemi },
};

static void M_Pattern(const GAUGE_UPDATE *const update, const BULLET_TYPE type)
{
    const GAUGE_STRATEGY *const strategy =
        &m_Strategies[m_Gauge.characters[update->player]];
    GAUGE_PLAYER *const player = &m_Gauge.players[update->player];
    PATTERN *const pattern = &player->pattern;
    const uint8_t expected =
        type == BULLET_PELLET ? GAUGE_PELLET_INIT : GAUGE_BULLET_INIT;
    if (player->current == expected) {
        pattern->frame = 0;
        player->current++;
        strategy->init(pattern, player->level, type);
        return;
    }
    if (player->current != expected + 1) {
        return;
    }
    strategy->update(update, pattern, type);
    pattern->frame++;
}

void Gauge_Init(const uint8_t characters[2])
{
    ASSERT(characters[0] < CHARACTER_COUNT && characters[1] < CHARACTER_COUNT);
    memset(&m_Gauge, 0, sizeof(m_Gauge));
    memcpy(m_Gauge.characters, characters, sizeof(m_Gauge.characters));
}

void Gauge_BeginRound(const uint8_t levels[2], const uint8_t boss_level)
{
    m_Gauge.boss_launcher = 255;
    m_Gauge.boss_threshold = 5120;
    m_Gauge.boss_level = boss_level;
    for (uint8_t i = 0; i < 2; i++) {
        GAUGE_PLAYER *const player = &m_Gauge.players[i];
        player->current = 0;
        player->warning = false;
        player->fresh_portrait = false;
        player->level = levels[i];
        player->boss_attacks = 0;
        player->boss_reversals = 0;
        player->boss_panics = 0;
        player->gauge_attacks = 0;
    }
}

bool Gauge_CheckCombo(const uint8_t index, const uint16_t points)
{
    ASSERT(index < 2);
    GAUGE_PLAYER *const player = &m_Gauge.players[index];
    if (points < m_Gauge.boss_threshold) {
        player->panic = false;
        return false;
    }
    if (player->warning) {
        return false;
    }
    if (m_Gauge.boss_launcher != index) {
        if (player->current == GAUGE_BOSS_ATTACK) {
            return false;
        }
        player->next = GAUGE_BOSS_ATTACK;
        player->warning = true;
        player->fresh_portrait = true;
        m_Gauge.boss_threshold += 5120;
        if (m_Gauge.boss_level < 16) {
            m_Gauge.boss_level++;
        }
        if (m_Gauge.boss_launcher == 255) {
            player->boss_attacks++;
        } else {
            player->boss_reversals++;
        }
        return true;
    }
    if (points >= 30000 && !player->panic && player->current == GAUGE_IDLE) {
        player->next = GAUGE_BULLET_INIT;
        player->warning = true;
        player->fresh_portrait = true;
        player->panic = true;
        player->level = player->level > 13 ? 16 : player->level + 3;
        player->boss_panics++;
    }
    return false;
}

bool Gauge_BlocksTransfer(const uint8_t player)
{
    ASSERT(player < 2);
    return m_Gauge.players[player].current != 0;
}

uint16_t Gauge_ReleaseCharge(
    const uint8_t index, const uint16_t charged, const uint16_t available)
{
    ASSERT(index < 2 && charged >= 2048);
    GAUGE_PLAYER *const player = &m_Gauge.players[index];
    player->warning = true;
    player->fresh_portrait = true;
    if (charged >= 4080 && m_Gauge.boss_launcher != index) {
        player->next = GAUGE_BOSS_ATTACK;
        if (m_Gauge.boss_level < 16) {
            m_Gauge.boss_level++;
        }
        m_Gauge.boss_threshold += 10240;
        if (m_Gauge.boss_launcher == 255) {
            player->boss_attacks++;
        } else {
            player->boss_reversals++;
        }
        return 1024;
    }
    player->gauge_attacks++;
    player->next = charged >= 3072 ? GAUGE_BULLET_INIT : GAUGE_PELLET_INIT;
    if (player->level < 16) {
        player->level++;
    }
    return available - (charged >= 3072 ? 2048 : 1024);
}

void Gauge_ActivatePending(const uint8_t player)
{
    ASSERT(player < 2);
    m_Gauge.players[player].current = m_Gauge.players[player].next;
    m_Gauge.players[player].warning = false;
    m_Gauge.players[player].fresh_portrait = false;
}

void Gauge_Update(
    const uint8_t player, const PLAYFIELD_FRAME *const frame,
    const uint8_t bullet_speed, const GFX_COLOR palette[16])
{
    ASSERT(player < 2);
    const GAUGE_UPDATE update = {
        .frame = frame,
        .palette = palette,
        .bullet_speed = bullet_speed,
        .player = player,
    };
    if (m_Gauge.players[player].current != 0) {
        M_Pattern(&update, BULLET_PELLET);
    }
    if (m_Gauge.players[player].current != 0) {
        M_Pattern(&update, BULLET_STANDARD);
    }
}

EXTRA_PATTERN Gauge_GetExtraPattern(const uint8_t player)
{
    ASSERT(player < 2);
    const PATTERN *const pattern = &m_Gauge.players[player].pattern;
    return (EXTRA_PATTERN) { pattern->count, pattern->reverse, pattern->type };
}

GAUGE_BOSS Gauge_GetBoss(const uint8_t player)
{
    ASSERT(player < 2);
    return (GAUGE_BOSS) {
        m_Gauge.boss_launcher,
        m_Gauge.boss_level,
        m_Gauge.players[player].current == GAUGE_BOSS_ATTACK,
    };
}

void Gauge_LaunchBoss(const uint8_t player)
{
    ASSERT(player < 2 && m_Gauge.boss_launcher == 255);
    m_Gauge.boss_launcher = player;
    m_Gauge.players[player].current = GAUGE_IDLE;
}

void Gauge_DefeatBoss(const uint8_t player)
{
    ASSERT(player < 2);
    if (m_Gauge.players[player ^ 1].current != GAUGE_BOSS_ATTACK) {
        m_Gauge.boss_threshold = 5120;
    }
    if (m_Gauge.boss_level < 16) {
        m_Gauge.boss_level++;
    }
}

void Gauge_FinishBoss(void)
{
    m_Gauge.boss_launcher = 255;
}

void Gauge_FallBoss(void)
{
    m_Gauge.boss_launcher = 255;
    m_Gauge.boss_threshold = 5120;
}

GAUGE_WARNING Gauge_GetWarning(const uint8_t player)
{
    ASSERT(player < 2);
    const GAUGE_PLAYER *const p = &m_Gauge.players[player];
    return (GAUGE_WARNING) {
        .attack = (GAUGE_ATTACK)p->next,
        .level = p->next == GAUGE_BOSS_ATTACK ? m_Gauge.boss_level : p->level,
        .fresh = p->fresh_portrait,
        .active = p->current != 0,
    };
}

bool Gauge_TakeWarningPortrait(const uint8_t player)
{
    ASSERT(player < 2);
    const bool fresh = m_Gauge.players[player].fresh_portrait;
    m_Gauge.players[player].fresh_portrait = false;
    return fresh;
}

GAUGE_LEVELS Gauge_GetLevels(void)
{
    return (GAUGE_LEVELS) {
        { m_Gauge.players[0].level, m_Gauge.players[1].level },
        m_Gauge.boss_level,
    };
}

GAUGE_ATTACK_COUNTS Gauge_GetAttackCounts(const uint8_t player)
{
    ASSERT(player < 2);
    const GAUGE_PLAYER *const state = &m_Gauge.players[player];
    return (GAUGE_ATTACK_COUNTS) {
        state->gauge_attacks,
        state->boss_attacks,
        state->boss_reversals,
        state->boss_panics,
    };
}

#pragma once

#include "th03/bosses/boss.h"
#include "th03/display/draw.h"

typedef enum {
    BOSS_ENTERING = 0,
    BOSS_SELECTING = 1,
    BOSS_FALLING = 128,
    BOSS_EXPLODING = 255,
} BOSS_MODE;

typedef struct {
    MATH16_VECTOR center;
    MATH16_VECTOR scratch;
    MATH16_VECTOR velocity;
    int16_t hp;
    uint16_t effect_radius;
    uint8_t hit;
    uint8_t mode;
    uint8_t angle;
    uint8_t pattern;
    uint8_t count;
    uint8_t render_mode;
    uint8_t render_frame;
    uint8_t move_phase;
    int8_t spin;
} BOSS_STATE;

typedef struct {
    BOSS_STATE state;
    MATH16_VECTOR target;
    uint16_t frame;
    uint8_t previous;
    uint8_t parameters[7];
} BOSS_FIGHT;

typedef struct {
    RANDOM *random;
    const BOSS_INPUT *input;
    uint8_t player;
    uint8_t level;
} BOSS_TICK;

typedef struct {
    void (*init)(void);
    void (*begin)(BOSS_FIGHT *boss, const BOSS_TICK *tick);
    void (*update)(BOSS_FIGHT *boss, const BOSS_TICK *tick);
    void (*draw)(
        BOSS_FIGHT *boss, const BOSS_TICK *tick, const PI_IMAGE *extra);
} BOSS_STRATEGY;

typedef enum {
    BOSS_CONVERGENCE,
    BOSS_EXPLOSION,
    BOSS_QUAD,
} BOSS_EFFECT;

extern const BOSS_STRATEGY g_BossReimu;
extern const BOSS_STRATEGY g_BossMima;
extern const BOSS_STRATEGY g_BossMarisa;
extern const BOSS_STRATEGY g_BossEllen;
extern const BOSS_STRATEGY g_BossKotohime;
extern const BOSS_STRATEGY g_BossKana;
extern const BOSS_STRATEGY g_BossRikako;
extern const BOSS_STRATEGY g_BossChiyuri;
extern const BOSS_STRATEGY g_BossYumemi;

MATH16_VECTOR Boss_Orbit(MATH16_VECTOR center, uint8_t angle, int16_t length);
uint8_t Boss_Angle(MATH16_VECTOR from, MATH16_VECTOR to);
void Boss_MoveSine(BOSS_FIGHT *boss);
void Boss_Fall(BOSS_FIGHT *boss, const BOSS_TICK *tick);
void Boss_NextPattern(BOSS_FIGHT *boss, const BOSS_TICK *tick);
void Boss_Restore(const BOSS_TICK *tick, uint8_t field);
void Boss_Hit(
    BOSS_FIGHT *boss, const BOSS_TICK *tick, uint8_t width, uint8_t height,
    int16_t radius);
void Boss_AddBullets(const BOSS_TICK *tick);
void Boss_AddEffect(
    const BOSS_TICK *tick, MATH16_VECTOR center, BOSS_EFFECT kind);
int16_t Boss_ScreenX(const BOSS_TICK *tick, int16_t x);
void Boss_Put(
    const BOSS_TICK *tick, const PI_IMAGE *image, int16_t source_x,
    int16_t source_y, uint16_t width, uint16_t height, int16_t left,
    int16_t top, int16_t monochrome, DRAW_BLEND blend, uint16_t mask);
void Boss_PutCentered(
    const BOSS_TICK *tick, const PI_IMAGE *image, int16_t source_x,
    int16_t source_y, uint16_t width, uint16_t height, MATH16_VECTOR center,
    int16_t y_margin);

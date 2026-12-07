#include "th03/boss.h"
#include "th03/bullet_pool.h"
#include "th03/extra.h"

#include "pc98/zun/random.h"

#include <string.h>

enum {
    MARISA_CLOUD_SPEED = 0,
    MARISA_LOW_RING_COUNT = 1,
    MARISA_CLOUD_RING_SPEED = 2,
    MARISA_STANDARD_RING_SPEED = 3,
    MARISA_STANDARD_RING_COUNT = 4,
    MARISA_HIGH_RING_COUNT = 5,
    MARISA_UNUSED = 6
};

static uint8_t m_Angle;

// clang-format off
static const int m_SpecialColumns[2][4][2] = {
    { { 512, 4096 }, { 1280, 3328 }, { 2048, 2560 }, { 0, 0 } },
    { { 128, 4480 }, { 896, 3712 }, { 1664, 2944 }, { 2432, 2176 } },
};
// clang-format on

static void M_Init(void)
{
    memset(&m_Angle, 0, sizeof(m_Angle));
}

static void M_Finish(BOSS_FIGHT *boss)
{
    BOSS_STATE *const s = &boss->state;
    s->render_mode = 0;
    s->mode = BOSS_SELECTING;
    boss->frame = 0;
}

static void M_Begin(BOSS_FIGHT *boss, const BOSS_TICK *tick)
{
    const uint8_t level = tick->level;
    boss->parameters[MARISA_CLOUD_SPEED] = (uint8_t)(level * 2 + 50);
    boss->parameters[MARISA_LOW_RING_COUNT] = (uint8_t)(level * 2 + 24);
    boss->parameters[MARISA_CLOUD_RING_SPEED] = (uint8_t)(level + 32);
    boss->parameters[MARISA_STANDARD_RING_SPEED] = (uint8_t)(level + 10);
    boss->parameters[MARISA_STANDARD_RING_COUNT] =
        boss->parameters[MARISA_HIGH_RING_COUNT] = (uint8_t)(level + 22);
}

static void M_Pattern(BOSS_FIGHT *boss, const BOSS_TICK *tick)
{
    BOSS_STATE *const s = &boss->state;
    const uint8_t other = tick->player ^ 1;
    if (s->mode >= 2 && s->mode <= 5) {
        s->render_mode = 1;
        if (boss->frame < 32) {
            return;
        }
        if (boss->frame == 32) {
            m_Angle = 0;
        }
        if (boss->frame < 80) {
            if ((boss->frame % 4) == 0) {
                BulletPool_SetAngle(m_Angle);
                BulletPool_SetPattern(BULLET_MIRROR);
                BulletPool_SetOrigin(other, s->center);
                BulletPool_SetSpeed(boss->parameters[MARISA_CLOUD_SPEED]);
                BulletPool_SetType(BULLET_STANDARD);
                BulletPool_SetPlayer((uint8_t)(other));
                Boss_AddBullets(tick);
                BulletPool_SetSpeed(
                    (uint8_t)(boss->parameters[MARISA_CLOUD_SPEED] / 2));
                Boss_AddBullets(tick);
                m_Angle = (uint8_t)(m_Angle + 7);
            }
        } else {
            M_Finish(boss);
        }
    } else if (
        s->mode == 6 || s->mode == 7 || s->mode == 17
        || (s->mode >= 8 && s->mode <= 10)) {
        const bool wide = s->mode >= 8 && s->mode <= 10;
        s->render_mode = 1;
        if (boss->frame < 56) {
            return;
        }
        if (boss->frame >= 64 && boss->frame <= 112 && boss->frame % 16 == 0
            && (wide || boss->frame < 112)) {
            const uint16_t i = (boss->frame - 64) / 16;
            Extra_AddSpecial(
                tick->player,
                (MATH16_VECTOR) {
                    (int16_t)(m_SpecialColumns[wide][i][0]),
                    5888,
                },
                0, 0, &tick->input->combat.frame);
            Extra_AddSpecial(
                tick->player,
                (MATH16_VECTOR) {
                    (int16_t)(m_SpecialColumns[wide][i][1]),
                    5888,
                },
                0, 0, &tick->input->combat.frame);
            return;
        }
        if (boss->frame == (wide ? 132 : 112)) {
            M_Finish(boss);
        }
    } else if (s->mode >= 11 && s->mode <= 16) {
        Boss_MoveSine(boss);
        if ((boss->frame % 32) == 0) {
            BulletPool_SetAngle((uint8_t)(Random_RingU16()));
            BulletPool_SetPattern(BULLET_RING);
            BulletPool_SetOrigin(other, s->center);
            BulletPool_SetPlayer((uint8_t)(other));
            if (tick->level < 8) {
                BulletPool_SetCount(boss->parameters[MARISA_LOW_RING_COUNT]);
            } else {
                BulletPool_SetSpeed(
                    boss->parameters[MARISA_STANDARD_RING_SPEED]);
                BulletPool_SetCount(
                    boss->parameters[MARISA_STANDARD_RING_COUNT]);
                BulletPool_SetType(BULLET_STANDARD);
                Boss_AddBullets(tick);
                BulletPool_AdvanceAngle(
                    256 / boss->parameters[MARISA_STANDARD_RING_COUNT]);
                BulletPool_SetCount(boss->parameters[MARISA_HIGH_RING_COUNT]);
            }
            BulletPool_SetSpeed(boss->parameters[MARISA_CLOUD_RING_SPEED]);
            BulletPool_SetType(BULLET_CLOUD);
            Boss_AddBullets(tick);
        }
        if (boss->frame >= 130) {
            s->mode = BOSS_SELECTING;
            boss->frame = 0;
        }
    }
}

static void M_Update(BOSS_FIGHT *boss, const BOSS_TICK *tick)
{
    BOSS_STATE *const s = &boss->state;
    if (s->mode != BOSS_FALLING) {
        boss->target = (MATH16_VECTOR) {
            s->center.x,
            Math16_Wrap((int32_t)(s->center.y) + 2048),
        };
    }
    ++boss->frame;
    switch (s->mode) {
    case BOSS_ENTERING:
        if (boss->frame != 100) {
            return;
        }
        boss->frame = 0;
        s->mode = BOSS_SELECTING;
        break;
    case BOSS_SELECTING:
        Boss_NextPattern(boss);
        break;
    case BOSS_FALLING:
        Boss_Fall(boss, tick);
        break;
    case BOSS_EXPLODING:
        return;
    default:
        M_Pattern(boss, tick);
        break;
    }
    Boss_Hit(boss, tick, 28, 28, 512);
}

static void M_Paint(
    const BOSS_TICK *tick, const PI_IMAGE *extra, int16_t sx, int16_t sy,
    uint16_t w, uint16_t h, int16_t x, int16_t y, uint16_t mask)
{
    Boss_Put(tick, extra, sx, sy, w, h, x, y, -1, DRAW_REPLACE, mask);
}

static void M_Draw(
    BOSS_FIGHT *boss, const BOSS_TICK *tick, const PI_IMAGE *extra)
{
    const BOSS_STATE *s = &boss->state;
    const int16_t left = Boss_GetScreenX(tick, s->center.x) - 88;
    const int16_t top = Math16_ToPixel(s->center.y) - 32;
    if (s->mode == BOSS_ENTERING) {
        const int16_t offset = Math16_Wrap(200 - boss->frame * 2);
        M_Paint(tick, extra, 0, 0, 176, 48, left - offset, top, 0xaaaa);
        M_Paint(tick, extra, 0, 0, 176, 48, left + offset, top, 0x5555);
        return;
    }
    M_Paint(tick, extra, 0, 0, 176, 48, left, top, 0xffff);
    if (s->hit != 0) {
        M_Paint(tick, extra, 176, 0, 48, 40, left + 64, top + 16, 0xffff);
        return;
    }
    if (s->render_mode == 1) {
        if ((tick->input->combat.frame.result_frame & 3) < 2) {
            M_Paint(tick, extra, 224, 0, 48, 40, left + 64, top + 16, 0xffff);
            M_Paint(tick, extra, 0, 96, 112, 8, left + 32, top + 48, 0xffff);
        } else {
            M_Paint(tick, extra, 0, 112, 112, 8, left + 32, top + 48, 0xffff);
        }
    }
}

const BOSS_OPPONENT g_BossMarisa = { M_Init, M_Begin, M_Update, M_Draw };

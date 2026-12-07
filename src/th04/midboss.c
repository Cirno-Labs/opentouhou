#include "th04/midboss.h"

#include "th04/audio.h"
#include "th04/background.h"
#include "th04/bullet_pool.h"
#include "th04/display/draw.h"
#include "th04/effect_pool.h"
#include "th04/hud.h"
#include "th04/item_pool.h"
#include "th04/point_number_pool.h"
#include "th04/score.h"
#include "th04/shot_pool.h"
#include "th04/spark_pool.h"

#include "core/base/assert.h"
#include "core/base/utils.h"
#include "pc98/zun/random.h"

#include <string.h>

typedef enum {
    MIDBOSS_NONE,
    MIDBOSS_ONE,
    MIDBOSS_TWO,
    MIDBOSS_THREE,
    MIDBOSS_FOUR,
    MIDBOSS_EXTRA,
} MIDBOSS_KIND;

typedef enum {
    MIDBOSS_EXPLODE = 254,
    MIDBOSS_FINISHED = 255,
} MIDBOSS_PHASE;

typedef struct {
    MATH16_VECTOR current;
    MATH16_VECTOR previous;
    MATH16_VECTOR velocity;
    uint16_t start_frame;
    int16_t hp;
    uint8_t sprite;
    uint8_t phase;
    int16_t phase_frame;
    uint8_t damaged;
    uint8_t angle;
} MIDBOSS_ACTOR;

static_assert(sizeof(MIDBOSS_ACTOR) == 22);

typedef struct {
    MIDBOSS_KIND kind;
    uint16_t frame;
    MATH16_VECTOR position;
    MATH16_VECTOR velocity;
    int16_t hp;
} MIDBOSS_SETUP;

static const MIDBOSS_SETUP m_Setups[] = {
    { MIDBOSS_ONE, 3100, { 3072, 5888 }, { 0, 16 }, 800 },
    { MIDBOSS_TWO, 2600, { 3072, -512 }, { 0, 16 }, 750 },
    { MIDBOSS_THREE, 1600, { 3072, -512 }, { 0, 64 }, 850 },
    { MIDBOSS_FOUR, 2800, { 2304, -512 }, { 64, 32 }, 1200 },
    { MIDBOSS_NONE, 60000, {}, {}, 0 },
    { MIDBOSS_NONE, 60000, {}, {}, 0 },
    { MIDBOSS_EXTRA, 5400, { -256, 4096 }, { 64, -64 }, 4096 },
};

static const uint8_t m_FlightAngles[] = {
    24, 104, 152, 232, 0, 96, 160, 64, 224, 128, 32, 96,
};

static const uint16_t m_TileOffsets[2][4] = {
    { 0x4b4a, 0x504a, 0x1e4c, 0x234c },
    { 0x554a, 0x5a4a, 0x284c, 0x2d4c },
};

static struct {
    MIDBOSS view;
    MIDBOSS_ACTOR actor;
    MIDBOSS_KIND kind;
    uint8_t defeat_angle;
    uint8_t one_angle;
    int16_t one_vram_y;
    uint8_t two_pattern;
    uint8_t two_direction;
    uint8_t two_count;
    uint8_t three_pattern;
    uint8_t three_mirror;
    uint8_t three_count;
    uint8_t four_pattern;
    uint8_t four_count;
    uint8_t four_unknown;
    uint8_t four_aim_toggle;
    bool begun;
    bool configured;
    bool failed;
} m_Midboss;

const MIDBOSS *const g_Midboss = &m_Midboss.view;

static void M_Move(void)
{
    MIDBOSS_ACTOR *const actor = &m_Midboss.actor;
    actor->previous = actor->current;
    actor->current.x = Math16_Wrap(actor->current.x + actor->velocity.x);
    actor->current.y = Math16_Wrap(actor->current.y + actor->velocity.y);
}

static void M_Advance(void)
{
    m_Midboss.actor.phase_frame = Math16_Wrap(m_Midboss.actor.phase_frame + 1);
}

static uint8_t M_Aim(const MATH16_VECTOR player)
{
    return Math16_Angle(
        Math16_Wrap(player.y - m_Midboss.actor.current.y),
        Math16_Wrap(player.x - m_Midboss.actor.current.x));
}

static int16_t M_Hit(
    const MATH16_VECTOR radius, const AUDIO_EFFECT sound, const bool bombing,
    const uint16_t frame)
{
    const int16_t damage = Math16_Wrap(
        ShotPool_Hit(m_Midboss.actor.current, radius, false, bombing, frame));
    if (damage != 0) {
        Audio_PlayEffect(sound);
    }
    return damage;
}

static RESULT M_Fire(
    const MATH16_VECTOR player, const bool special, const bool fixed,
    bool *const player_hit)
{
    return BulletPool_Add(player, special, fixed, player_hit);
}

static void M_Bonus(const uint16_t units)
{
    Score_Add((uint16_t)(units * 1280));
    const int16_t left = Math16_Wrap(m_Midboss.actor.current.x - 1024);
    const int16_t top = Math16_Wrap(m_Midboss.actor.current.y - 1024);
    for (uint16_t i = 0; i < units; i++) {
        int16_t x = Math16_Wrap(left + Random_RingU16() % 2048);
        if (x < 0) {
            x = 0;
        } else if (x > 6144) {
            x = 6144;
        }
        const int16_t y = Math16_Wrap(top + Random_RingU16() % 2048);
        PointNumberPool_Add((MATH16_VECTOR) { x, y }, 1280, true, false);
    }
}

static int16_t M_PhysicalY(const int16_t y, const bool scroll_active)
{
    int16_t top = Math16_ToPixel(y);
    if (scroll_active) {
        top = Math16_Wrap(top + g_Background->scroll_line);
    }
    if (top < 0) {
        top += 400;
    } else if (top >= 400) {
        top -= 400;
    }
    return top;
}

static void M_Defeat(void)
{
    MIDBOSS_ACTOR *const actor = &m_Midboss.actor;
    if (actor->phase != MIDBOSS_EXPLODE) {
        Midboss_Reset();
        return;
    }
    if (actor->phase_frame == 0) {
        EffectPool_StartShake(12);
    }
    M_Advance();
    if (actor->phase_frame % 16 == 0) {
        actor->sprite++;
        if (actor->sprite >= 12) {
            actor->phase = MIDBOSS_FINISHED;
        }
    }
}

static RESULT M_OneTiles(const uint8_t set)
{
    const MATH16_VECTOR center = m_Midboss.actor.current;
    MUST(Background_SetTileVram(
        (MATH16_VECTOR) {
            Math16_Wrap(center.x - 256),
            Math16_Wrap(center.y - 256),
        },
        m_TileOffsets[set][0]));
    MUST(Background_SetTileVram(
        (MATH16_VECTOR) { center.x, Math16_Wrap(center.y - 256) },
        m_TileOffsets[set][1]));
    MUST(Background_SetTileVram(
        (MATH16_VECTOR) { Math16_Wrap(center.x - 256), center.y },
        m_TileOffsets[set][2]));
    return Background_SetTileVram(center, m_TileOffsets[set][3]);
}

static RESULT M_OnePair(const MATH16_VECTOR player, bool *const player_hit)
{
    MIDBOSS_ACTOR *const actor = &m_Midboss.actor;
    if (actor->current.y >= 4096) {
        return OK;
    }
    if (actor->phase_frame == 1) {
        m_Midboss.one_angle = 1;
    }
    if (actor->phase_frame % 8 != 0) {
        return OK;
    }
    BULLET_TEMPLATE value = g_BulletPool->template;
    value.spawn_type = BULLET_SPRITE;
    value.pattern = 76;
    value.angle = m_Midboss.one_angle;
    value.speed = 32;
    value.group = BULLET_SINGLE;
    value.special_motion = BULLET_MOTION_NONE;
    BulletPool_SetTemplate(&value);
    BulletPool_TuneTemplate();
    MUST(M_Fire(player, true, false, player_hit));
    value = g_BulletPool->template;
    value.angle = (uint8_t)(128 - m_Midboss.one_angle);
    BulletPool_SetTemplate(&value);
    MUST(M_Fire(player, true, false, player_hit));
    m_Midboss.one_angle += 12;
    return OK;
}

static RESULT M_UpdateOne(
    const MATH16_VECTOR player, const bool bombing, const bool scroll_active,
    const uint16_t frame, MATH16_VECTOR *const homing, bool *const player_hit)
{
    MIDBOSS_ACTOR *const actor = &m_Midboss.actor;
    if (actor->phase == 0) {
        actor->velocity.y = -16;
        M_Move();
        MUST(M_OneTiles(0));
        M_Advance();
        if (actor->phase_frame >= 288) {
            actor->phase = 1;
            actor->phase_frame = 0;
            actor->velocity.y = 2;
            MUST(M_OneTiles(1));
            actor->sprite = 136;
            actor->current.y = Math16_Wrap(actor->current.y - 64);
            actor->current.y =
                Math16_Wrap(actor->current.y + g_Background->fraction);
            m_Midboss.one_vram_y = M_PhysicalY(actor->current.y, scroll_active);
            SparkPool_AddCircle(actor->current, 48, 32);
            Audio_PlayEffect(AUDIO_EFFECT_BLAST);
        }
    } else if (actor->phase == 1 || actor->phase == 2) {
        const uint8_t phase = actor->phase;
        M_Move();
        *homing = actor->current;
        M_Advance();
        if (phase == 1) {
            if (actor->sprite < 139) {
                if (actor->phase_frame % 8 == 0) {
                    actor->sprite++;
                }
            } else if (actor->phase_frame >= 96) {
                actor->phase = 2;
                actor->phase_frame = 0;
                actor->sprite = 140;
                actor->current.y = Math16_Wrap(actor->current.y - 256);
                m_Midboss.one_vram_y = M_PhysicalY(
                    Math16_Wrap(actor->current.y - 256), scroll_active);
                SparkPool_AddCircle(actor->current, 48, 32);
                Audio_PlayEffect(AUDIO_EFFECT_BLAST);
            }
        } else if (actor->sprite < 146) {
            if (actor->phase_frame % 8 == 0) {
                actor->sprite += 2;
            }
        } else {
            actor->phase = 3;
            actor->phase_frame = 0;
        }
        M_Hit(
            phase == 1 //
                ? (MATH16_VECTOR) { 256, 192 }
                : (MATH16_VECTOR) { 384, 256 },
            AUDIO_EFFECT_INVINCIBLE_HIT, bombing, frame);
    } else if (actor->phase == 3) {
        M_Move();
        bool defeated = g_Background->speed > 2;
        if (!defeated) {
            *homing = actor->current;
            M_Advance();
            const int16_t damage = Math16_Wrap(ShotPool_Hit(
                actor->current, (MATH16_VECTOR) { 384, 256 }, false, bombing,
                frame));
            BULLET_TEMPLATE value = g_BulletPool->template;
            value.spawn_type = BULLET_PELLET;
            value.origin = actor->current;
            value.origin.y = Math16_Wrap(value.origin.y - 16);
            BulletPool_SetTemplate(&value);
            MUST(M_OnePair(player, player_hit));
            if (damage != 0) {
                actor->hp = Math16_Wrap(actor->hp - damage);
                if (actor->hp > 0) {
                    actor->damaged = 1;
                    Audio_PlayEffect(AUDIO_EFFECT_HIT);
                } else {
                    BulletPool_SetZap(1);
                    M_Bonus(5);
                    defeated = true;
                }
            }
        }
        if (defeated) {
            actor->phase = MIDBOSS_EXPLODE;
            actor->sprite = 4;
            actor->phase_frame = 0;
            actor->velocity.y = 0;
            SparkPool_AddCircle(actor->current, 128, 48);
            Audio_PlayEffect(AUDIO_EFFECT_PHASE_END);
            Background_SetSpeed(4);
        }
    } else {
        M_Defeat();
    }
    Hud_UpdateHp(actor->hp, 620);
    return OK;
}

static RESULT M_TwoPattern(const MATH16_VECTOR player, bool *const player_hit)
{
    MIDBOSS_ACTOR *const actor = &m_Midboss.actor;
    const int16_t frame = actor->phase_frame;
    BULLET_TEMPLATE value = g_BulletPool->template;
    if (m_Midboss.two_pattern == 0) {
        if (frame % 8 == 0) {
            Audio_PlayEffect(AUDIO_EFFECT_PATTERN_FIRE);
            value.angle = (uint8_t)((m_Midboss.two_direction << 5) + 32);
            if ((frame / 8 & 1) != 0) {
                value.spawn_type = BULLET_CLOUD_FORWARDS;
                value.pattern = 57;
                value.group = BULLET_SINGLE;
                value.speed = 42;
                BulletPool_SetTemplate(&value);
                BulletPool_TuneTemplate();
                MUST(M_Fire(player, false, false, player_hit));
                value = g_BulletPool->template;
                value.delta = 15;
            } else {
                value.delta = 10;
            }
            value.group = BULLET_SPREAD;
            value.count = 6;
            value.speed = 36;
            BulletPool_SetTemplate(&value);
            BulletPool_TuneTemplate();
            MUST(M_Fire(player, false, false, player_hit));
        }
    } else if (m_Midboss.two_pattern == 1) {
        if (frame % 8 == 0) {
            Audio_PlayEffect(AUDIO_EFFECT_PATTERN_FIRE);
            value.angle = (uint8_t)((m_Midboss.two_direction << 5) + 32);
            value.speed = (uint8_t)(frame / 2 + 32);
            value.group = BULLET_RING;
            value.count = 32;
            BulletPool_SetTemplate(&value);
            BulletPool_TuneTemplate();
            MUST(M_Fire(player, false, false, player_hit));
        }
    } else if (m_Midboss.two_pattern == 2) {
        if (frame % 4 == 0) {
            Audio_PlayEffect(AUDIO_EFFECT_PATTERN_FIRE);
            value.speed = 64;
            value.group = BULLET_SINGLE;
            value.angle = (uint8_t)((m_Midboss.two_direction << 5) + 8);
            BulletPool_SetTemplate(&value);
            BulletPool_TuneTemplate();
            MUST(M_Fire(player, false, false, player_hit));
            value = g_BulletPool->template;
            value.angle = (uint8_t)((m_Midboss.two_direction << 5) + 16);
            BulletPool_SetTemplate(&value);
            MUST(M_Fire(player, false, false, player_hit));
            value = g_BulletPool->template;
            value.angle = (uint8_t)((m_Midboss.two_direction << 5) + 56);
            BulletPool_SetTemplate(&value);
            MUST(M_Fire(player, false, false, player_hit));
            value = g_BulletPool->template;
            value.angle = (uint8_t)((m_Midboss.two_direction << 5) + 48);
            BulletPool_SetTemplate(&value);
            MUST(M_Fire(player, false, false, player_hit));
        }
    } else if (m_Midboss.two_pattern == 3) {
        const int16_t relative = Math16_Wrap(frame - 1);
        if (relative == 0) {
            actor->angle = M_Aim(player);
        }
        if (relative % 8 == 0) {
            Audio_PlayEffect(AUDIO_EFFECT_PATTERN_FIRE);
            value.speed = 40;
            value.group = BULLET_SPREAD;
            value.count = 5;
            value.delta = 16;
            value.angle = actor->angle;
            BulletPool_SetTemplate(&value);
            BulletPool_TuneTemplate();
            MUST(M_Fire(player, false, false, player_hit));
            value = g_BulletPool->template;
            value.speed = 10;
            value.angle = M_Aim(player);
            value.pattern = 76;
            value.group = BULLET_SINGLE;
            value.special_motion = BULLET_MOTION_NONE;
            BulletPool_SetTemplate(&value);
        }
        if (relative % 32 >= 24) {
            value = g_BulletPool->template;
            value.spawn_type = BULLET_CLOUD_FORWARDS;
            value.speed += 10;
            BulletPool_SetTemplate(&value);
            MUST(M_Fire(player, true, false, player_hit));
        }
    }
    const bool finished = m_Midboss.two_pattern == 3
        ? Math16_Wrap(frame - 1) >= 64
        : frame >= (m_Midboss.two_pattern == 0 ? 64 : 32);
    if (m_Midboss.two_pattern < 4 && finished) {
        actor->phase_frame = 0;
        m_Midboss.two_pattern = 255;
    }
    return OK;
}

static bool M_TwoPause(void)
{
    MIDBOSS_ACTOR *const actor = &m_Midboss.actor;
    GATHER_TEMPLATE gather = g_BulletPool->gather_template;
    gather.center = actor->current;
    BulletPool_SetGatherTemplate(&gather);
    BulletPool_AddGatherStack(
        (uint16_t)Math16_Wrap(actor->phase_frame - 48), 15, 7);
    if (actor->phase_frame == 48) {
        actor->velocity.x = 0;
    } else if (actor->phase_frame == 52) {
        actor->phase_frame = 0;
        if (m_Midboss.two_direction == 1) {
            actor->sprite = 0;
        }
        m_Midboss.two_count++;
        m_Midboss.two_pattern = m_Midboss.two_count & 3;
        return m_Midboss.two_count > 16;
    } else if (actor->phase_frame == 1) {
        gather = g_BulletPool->gather_template;
        gather.ring_points = 8;
        gather.radius = 1536;
        BulletPool_SetGatherTemplate(&gather);
        if (m_Midboss.two_direction == 1) {
            if ((Random_RingU16() & 1) != 0) {
                actor->sprite = 1;
                m_Midboss.two_direction = 0;
                actor->velocity.x = -48;
            } else {
                actor->sprite = 2;
                m_Midboss.two_direction = 2;
                actor->velocity.x = 48;
            }
        } else if (m_Midboss.two_direction == 0) {
            m_Midboss.two_direction = 1;
            actor->velocity.x = 48;
            actor->sprite = 2;
        } else if (m_Midboss.two_direction == 2) {
            m_Midboss.two_direction = 1;
            actor->velocity.x = -48;
            actor->sprite = 1;
        }
    }
    return false;
}

static RESULT M_UpdateTwo(
    const MATH16_VECTOR player, const bool bombing, const uint16_t frame,
    MATH16_VECTOR *const homing, bool *const player_hit)
{
    MIDBOSS_ACTOR *const actor = &m_Midboss.actor;
    *homing = actor->current;
    if (actor->phase == 0) {
        M_Move();
        M_Advance();
        M_Hit(
            (MATH16_VECTOR) { 384, 384 }, AUDIO_EFFECT_INVINCIBLE_HIT, bombing,
            frame);
        if (actor->phase_frame >= 96) {
            actor->phase++;
            actor->phase_frame = 0;
            actor->velocity.x = actor->velocity.y = 0;
            m_Midboss.two_pattern = 0;
            m_Midboss.two_direction = 1;
            m_Midboss.two_count = 0;
        }
    } else if (actor->phase == 1) {
        M_Move();
        M_Advance();
        BULLET_TEMPLATE value = g_BulletPool->template;
        value.spawn_type = BULLET_PELLET;
        value.origin = actor->current;
        value.origin.y = Math16_Wrap(value.origin.y - 256);
        BulletPool_SetTemplate(&value);
        bool defeated = false;
        if (m_Midboss.two_pattern == 255) {
            defeated = M_TwoPause();
        } else {
            MUST(M_TwoPattern(player, player_hit));
        }
        if (!defeated) {
            const int16_t damage = M_Hit(
                (MATH16_VECTOR) { 384, 384 }, AUDIO_EFFECT_INVINCIBLE_HIT,
                bombing, frame);
            if (damage != 0) {
                actor->hp = Math16_Wrap(actor->hp - damage);
                actor->damaged = 1;
                if (actor->hp > 0) {
                    Audio_PlayEffect(AUDIO_EFFECT_HIT);
                } else {
                    BulletPool_SetZap(1);
                    M_Bonus((uint16_t)(18 - m_Midboss.two_count));
                    ItemPool_Add(actor->current, ITEM_BOMB);
                    EffectPool_StartShake(12);
                    defeated = true;
                }
            }
        }
        if (defeated) {
            actor->phase = 2;
            actor->sprite = 0;
            actor->phase_frame = 0;
            actor->velocity.x = 0;
            actor->velocity.y = -16;
            SparkPool_AddCircle(actor->current, 128, 48);
            Audio_PlayEffect(AUDIO_EFFECT_PHASE_END);
        }
    } else if (actor->phase == 2) {
        M_Move();
        M_Advance();
        if (actor->current.y <= 0) {
            actor->phase++;
            actor->hp = 0;
        }
        if (frame % 16 == 0) {
            SparkPool_AddCircle(actor->current, 128, 16);
        }
    } else {
        Midboss_Reset();
    }
    Hud_UpdateHp(actor->hp, 750);
    return OK;
}

static RESULT M_ThreePattern(const MATH16_VECTOR player, bool *const player_hit)
{
    MIDBOSS_ACTOR *const actor = &m_Midboss.actor;
    const int16_t frame = actor->phase_frame;
    BULLET_TEMPLATE value = g_BulletPool->template;
    if (m_Midboss.three_pattern == 0) {
        if (frame == 2) {
            actor->angle = M_Aim(player);
            value.spawn_type = BULLET_SPRITE;
            value.pattern = 57;
            value.group = BULLET_RING;
            value.count = 32;
            value.speed = 40;
            value.angle = 0;
            BulletPool_SetTemplate(&value);
            BulletPool_TuneTemplate();
            MUST(M_Fire(player, false, false, player_hit));
        }
        if (frame % 4 == 0) {
            value = g_BulletPool->template;
            value.group = BULLET_SPREAD;
            value.count = 2;
            value.delta = 12;
            value.speed = 52;
            value.angle = actor->angle;
            BulletPool_SetTemplate(&value);
            BulletPool_TuneTemplate();
            MUST(M_Fire(player, false, false, player_hit));
            Audio_PlayEffect(AUDIO_EFFECT_PATTERN_FIRE);
        }
    } else if (m_Midboss.three_pattern == 1) {
        if (frame >= 32) {
            m_Midboss.three_pattern = 255;
            actor->phase_frame = 0;
            value.spawn_type = BULLET_CLOUD_BACKWARDS;
            value.pattern = 57;
            value.group = BULLET_RING;
            value.count = 32;
            value.speed = 40;
            value.angle = (uint8_t)Random_RingU16();
            BulletPool_SetTemplate(&value);
            BulletPool_TuneTemplate();
            MUST(M_Fire(player, false, true, player_hit));
            Audio_PlayEffect(AUDIO_EFFECT_BLAST);
        }
    } else if (m_Midboss.three_pattern == 2) {
        if (frame == 1) {
            actor->angle = 128;
        }
        if (frame % 2 == 0) {
            value.group = BULLET_SPREAD;
            value.count = 2;
            value.delta = 18;
            value.speed = 46;
            value.angle = actor->angle;
            actor->angle -= 8;
            BulletPool_SetTemplate(&value);
            BulletPool_TuneTemplate();
            MUST(M_Fire(player, false, false, player_hit));
            Audio_PlayEffect(AUDIO_EFFECT_PATTERN_FIRE);
        }
    } else if (m_Midboss.three_pattern == 3) {
        if (frame == 1) {
            actor->angle = (uint8_t)Random_RingU16();
        }
        if (frame % 6 == 0) {
            value.spawn_type = BULLET_SPRITE;
            value.pattern = 76;
            value.group = BULLET_RING;
            value.speed = 32;
            value.angle = actor->angle;
            value.count = 24;
            BulletPool_SetTemplate(&value);
            BulletPool_TuneTemplate();
            MUST(M_Fire(player, false, true, player_hit));
            Audio_PlayEffect(AUDIO_EFFECT_BLAST);
            actor->angle += 6;
        }
    }
    if (m_Midboss.three_pattern < 4 && frame >= 32) {
        m_Midboss.three_pattern = 255;
        actor->phase_frame = 0;
    }
    return OK;
}

static RESULT M_ThreePause(void)
{
    MIDBOSS_ACTOR *const actor = &m_Midboss.actor;
    if (m_Midboss.three_count < ARRAY_SIZE(m_FlightAngles)) {
        GATHER_TEMPLATE gather = g_BulletPool->gather_template;
        gather.center = actor->current;
        BulletPool_SetGatherTemplate(&gather);
        BulletPool_AddGatherStack(
            (uint16_t)Math16_Wrap(actor->phase_frame - 64), 15, 9);
        if (actor->phase_frame == 64) {
            actor->velocity.x = actor->velocity.y = 0;
        } else if (actor->phase_frame == 68) {
            actor->phase_frame = 0;
            m_Midboss.three_pattern = m_Midboss.three_count & 3;
            actor->sprite = 0;
        }
    }
    if (actor->phase_frame == 1) {
        FAIL_IF(
            m_Midboss.three_count >= ARRAY_SIZE(m_FlightAngles),
            "Midboss flight angle outside table");
        uint8_t angle = m_FlightAngles[m_Midboss.three_count];
        if (m_Midboss.three_mirror != 0) {
            angle = (uint8_t)(128 - angle);
        }
        actor->velocity = Math16_Vector(32, angle);
        m_Midboss.three_count++;
        actor->sprite = 1;
        GATHER_TEMPLATE gather = g_BulletPool->gather_template;
        gather.ring_points = 8;
        BulletPool_SetGatherTemplate(&gather);
    }
    return OK;
}

static RESULT M_UpdateThree(
    const MATH16_VECTOR player, const bool bombing, const uint16_t frame,
    MATH16_VECTOR *const homing, bool *const player_hit)
{
    MIDBOSS_ACTOR *const actor = &m_Midboss.actor;
    *homing = actor->current;
    if (actor->phase == 0) {
        M_Move();
        M_Advance();
        M_Hit(
            (MATH16_VECTOR) { 384, 384 }, AUDIO_EFFECT_INVINCIBLE_HIT, bombing,
            frame);
        if (actor->phase_frame >= 20) {
            actor->phase++;
            actor->phase_frame = 0;
            actor->velocity.x = actor->velocity.y = 0;
            m_Midboss.three_pattern = Random_RingU16() & 3;
            m_Midboss.three_mirror = Random_RingU16() & 1;
            m_Midboss.three_count = 0;
        }
    } else if (actor->phase == 1) {
        M_Move();
        M_Advance();
        BULLET_TEMPLATE value = g_BulletPool->template;
        value.spawn_type = BULLET_PELLET;
        value.origin = actor->current;
        value.origin.y = Math16_Wrap(value.origin.y - 256);
        BulletPool_SetTemplate(&value);
        if (m_Midboss.three_pattern == 255) {
            MUST(M_ThreePause());
        } else {
            MUST(M_ThreePattern(player, player_hit));
        }
        if (actor->current.y >= 5888 || actor->current.x <= 0
            || actor->current.x >= 6144) {
            actor->phase = 3;
        }
        const int16_t damage = M_Hit(
            (MATH16_VECTOR) { 384, 384 }, AUDIO_EFFECT_HIT, bombing, frame);
        if (damage != 0) {
            actor->hp = Math16_Wrap(actor->hp - damage);
            actor->damaged = 1;
            if (actor->hp <= 0) {
                BulletPool_SetZap(1);
                M_Bonus((uint16_t)(20 - m_Midboss.three_count));
                actor->phase = MIDBOSS_EXPLODE;
                actor->sprite = 4;
                actor->phase_frame = 0;
                actor->velocity.x = 0;
                SparkPool_AddCircle(actor->current, 96, 48);
                Audio_PlayEffect(AUDIO_EFFECT_PHASE_END);
                ItemPool_Add(actor->current, ITEM_LIFE);
            }
        }
    } else {
        M_Defeat();
    }
    Hud_UpdateHp(actor->hp, 850);
    return OK;
}

static RESULT M_FourPattern(const MATH16_VECTOR player, bool *const player_hit)
{
    MIDBOSS_ACTOR *const actor = &m_Midboss.actor;
    const int16_t frame = actor->phase_frame;
    const uint8_t pattern = m_Midboss.four_pattern;
    if (pattern >= 4) {
        return OK;
    }
    BULLET_TEMPLATE value = g_BulletPool->template;
    if (frame <= 24) {
        actor->sprite = (uint8_t)(frame / 8);
        if (frame == 24) {
            Audio_PlayEffect(AUDIO_EFFECT_LASER_BEAM);
            if (pattern == 2) {
                value.angle = actor->current.x < 3072 ? 54 : 86;
                BulletPool_SetTemplate(&value);
                m_Midboss.four_aim_toggle++;
            } else if (pattern == 3) {
                value.angle = 224;
                BulletPool_SetTemplate(&value);
            }
        }
        return OK;
    }
    if (pattern == 0) {
        if (frame < 128) {
            if ((frame & 3) == 0) {
                value.group = BULLET_SPREAD_AIMED;
                value.count = 2;
                value.delta = 6;
                value.speed = (uint8_t)(Random_RingU16() % 24 + 32);
                value.angle = (uint8_t)(Random_RingU16() % 96 - 48);
                BulletPool_SetTemplate(&value);
                BulletPool_TuneTemplate();
                MUST(M_Fire(player, false, false, player_hit));
                value = g_BulletPool->template;
                value.spawn_type = BULLET_SPRITE;
                value.pattern = 58;
                value.speed = (uint8_t)(Random_RingU16() % 24 + 32);
                value.angle = (uint8_t)(Random_RingU16() % 96 - 48);
                BulletPool_SetTemplate(&value);
                MUST(M_Fire(player, false, false, player_hit));
                Audio_PlayEffect(AUDIO_EFFECT_PATTERN_FIRE);
            }
        } else if (frame < 152) {
            actor->sprite = (uint8_t)((159 - frame) / 8);
        } else {
            actor->phase_frame = 0;
            m_Midboss.four_pattern = 255;
        }
    } else if (pattern == 1) {
        if (frame <= 120) {
            if ((frame & 7) == 0) {
                value.group = BULLET_SPREAD_AIMED;
                value.count = (uint8_t)((Random_RingU16() & 3) * 2 + 1);
                value.delta = (uint8_t)((Random_RingU16() & 7) + 10);
                value.speed = 50;
                value.angle = 0;
                BulletPool_SetTemplate(&value);
                BulletPool_TuneTemplate();
                MUST(M_Fire(player, false, true, player_hit));
            }
            const uint8_t mod32 = (uint16_t)(frame - 25) & 31;
            if (mod32 == 0) {
                actor->angle = M_Aim(player);
            }
            if ((mod32 & 3) == 0) {
                value = g_BulletPool->template;
                value.spawn_type = BULLET_SPRITE;
                value.group = BULLET_SINGLE;
                value.pattern = 92;
                value.speed = (uint8_t)(mod32 * 3 + 40);
                value.angle = actor->angle;
                BulletPool_SetTemplate(&value);
                BulletPool_TuneTemplate();
                MUST(M_Fire(player, false, true, player_hit));
                Audio_PlayEffect(AUDIO_EFFECT_PATTERN_FIRE);
            }
        } else if (frame < 144) {
            actor->sprite = (uint8_t)((151 - frame) / 8);
        } else {
            actor->phase_frame = 0;
            m_Midboss.four_pattern = 255;
        }
    } else if (pattern == 2) {
        if (frame <= 136) {
            if (((frame - 25) & 15) == 0) {
                value.group = BULLET_STACK;
                value.angle = (m_Midboss.four_aim_toggle & 1) != 0
                    ? M_Aim(player)
                    : (uint8_t)(value.angle - 8);
                const uint8_t previous_angle = value.angle;
                BulletPool_SetTemplate(&value);
                Audio_PlayEffect(AUDIO_EFFECT_PATTERN_FIRE);
                value.spawn_type = BULLET_SPRITE;
                value.pattern = 58;
                BulletPool_SetTemplate(&value);
                BulletPool_TuneTemplate();
                value = g_BulletPool->template;
                value.speed = 16;
                value.count = 12;
                value.delta = 7;
                BulletPool_SetTemplate(&value);
                MUST(M_Fire(player, false, true, player_hit));
                value = g_BulletPool->template;
                value.angle = (uint8_t)((actor->current.x > 3072 ? -96 : 96)
                                        - value.angle);
                BulletPool_SetTemplate(&value);
                MUST(M_Fire(player, false, true, player_hit));
                value = g_BulletPool->template;
                value.angle = previous_angle;
                BulletPool_SetTemplate(&value);
            }
        } else if (frame < 160) {
            actor->sprite = (uint8_t)((165 - frame) / 8);
        } else {
            actor->phase_frame = 0;
            m_Midboss.four_pattern = 255;
        }
    } else if (frame < 128) {
        if ((frame & 2) == 0) {
            value.group = BULLET_SPREAD;
            value.count = 3;
            value.delta = 6;
            value.speed = 60;
            if (actor->current.x < 3072) {
                value.angle = (uint8_t)(128 - value.angle);
            }
            BulletPool_SetTemplate(&value);
            BulletPool_TuneTemplate();
            MUST(M_Fire(player, false, false, player_hit));
            value = g_BulletPool->template;
            if (actor->current.x < 3072) {
                value.angle = (uint8_t)(128 - value.angle);
            }
            BulletPool_SetTemplate(&value);
            Audio_PlayEffect(AUDIO_EFFECT_PATTERN_FIRE);
            value.angle += 6;
            BulletPool_SetTemplate(&value);
        }
    } else if (frame < 152) {
        actor->sprite = (uint8_t)((159 - frame) / 8);
    } else {
        actor->phase_frame = 0;
        m_Midboss.four_pattern = 255;
    }
    return OK;
}

static void M_FourPause(void)
{
    MIDBOSS_ACTOR *const actor = &m_Midboss.actor;
    if (actor->phase_frame == 1) {
        actor->velocity.x = actor->current.x >= 2880 ? -64 : 64;
    } else if (m_Midboss.four_count < 8) {
        if (actor->current.x <= 768 || actor->current.x >= 5376) {
            actor->velocity.x = 0;
            actor->phase_frame = 0;
            m_Midboss.four_count++;
            m_Midboss.four_pattern = m_Midboss.four_count & 3;
        }
    } else if (actor->current.x <= -512 || actor->current.x >= 6656) {
        actor->phase = 3;
    }
}

static RESULT M_UpdateFour(
    const MATH16_VECTOR player, const bool bombing, const uint16_t frame,
    MATH16_VECTOR *const homing, bool *const player_hit)
{
    MIDBOSS_ACTOR *const actor = &m_Midboss.actor;
    *homing = actor->current;
    if (actor->phase == 0) {
        M_Move();
        M_Advance();
        M_Hit(
            (MATH16_VECTOR) { 384, 384 }, AUDIO_EFFECT_INVINCIBLE_HIT, bombing,
            frame);
        if (actor->phase_frame >= 48) {
            actor->phase++;
            actor->phase_frame = 0;
            actor->velocity.x = actor->velocity.y = 0;
            m_Midboss.four_unknown = 0;
            m_Midboss.four_pattern = 0;
            m_Midboss.four_count = 0;
        }
    } else if (actor->phase == 1) {
        M_Move();
        M_Advance();
        BULLET_TEMPLATE value = g_BulletPool->template;
        value.spawn_type = BULLET_PELLET;
        value.origin = actor->current;
        value.origin.y = Math16_Wrap(value.origin.y - 256);
        BulletPool_SetTemplate(&value);
        if (m_Midboss.four_pattern == 255) {
            M_FourPause();
        } else {
            MUST(M_FourPattern(player, player_hit));
        }
        if (actor->current.y >= 5888 || actor->current.x <= 0
            || actor->current.x >= 6144) {
            actor->phase = MIDBOSS_FINISHED;
        }
        const int16_t damage = M_Hit(
            (MATH16_VECTOR) { 384, 384 }, AUDIO_EFFECT_HIT, bombing, frame);
        if (damage != 0) {
            actor->hp = Math16_Wrap(actor->hp - damage);
            actor->damaged = 1;
            if (actor->hp <= 0) {
                BulletPool_SetZap(1);
                M_Bonus((uint16_t)(30 - m_Midboss.four_count));
                EffectPool_StartShake(12);
                actor->phase = MIDBOSS_EXPLODE;
                actor->sprite = 4;
                actor->phase_frame = 0;
                actor->velocity.x = 0;
                SparkPool_AddCircle(actor->current, 96, 48);
                Audio_PlayEffect(AUDIO_EFFECT_PHASE_END);
                ItemPool_Add(
                    actor->current,
                    actor->start_frame == 2800 ? ITEM_BOMB : ITEM_LIFE);
            }
        }
    } else if (actor->phase == MIDBOSS_EXPLODE) {
        actor->velocity.x = actor->velocity.y = 0;
        M_Move();
        M_Advance();
        if (actor->phase_frame % 16 == 0) {
            actor->sprite++;
            if (actor->sprite >= 12) {
                actor->phase++;
                actor->hp = 0;
            }
        }
    } else {
        Midboss_Reset();
        if (actor->start_frame == 2800) {
            actor->start_frame = 5600;
            actor->current = (MATH16_VECTOR) { 3840, -512 };
            actor->previous = actor->current;
            actor->velocity = (MATH16_VECTOR) { -64, 32 };
            actor->hp = 1200;
            actor->sprite = 0;
            actor->phase_frame = 0;
            return OK;
        }
    }
    Hud_UpdateHp(actor->hp, 1200);
    return OK;
}

static void M_ExtraOrbit(void)
{
    MIDBOSS_ACTOR *const actor = &m_Midboss.actor;
    actor->previous = actor->current;
    actor->current.x = Math16_PolarX(3072, actor->hp, actor->angle);
    actor->current.y = Math16_PolarY(1536, actor->hp, actor->angle);
    actor->angle -= 2;
}

static void M_ExtraWave(void)
{
    MIDBOSS_ACTOR *const actor = &m_Midboss.actor;
    actor->previous = actor->current;
    if (actor->phase_frame == 1) {
        actor->velocity.x = 16;
        actor->angle = 0;
    }
    actor->current.x = Math16_Wrap(actor->current.x + actor->velocity.x);
    if (actor->phase <= 5
        && (actor->current.x <= 256 || actor->current.x >= 5888)) {
        actor->velocity.x = Math16_Wrap(-actor->velocity.x);
    }
    actor->current.y = Math16_PolarY(1536, actor->hp, actor->angle);
    actor->angle += 2;
}

static RESULT M_ExtraRing(
    const MATH16_VECTOR player, const bool cloud, const bool dual,
    const uint16_t frame, bool *const player_hit)
{
    if (frame % 16 != 0) {
        return OK;
    }
    BULLET_TEMPLATE value = g_BulletPool->template;
    if (cloud) {
        value.spawn_type = BULLET_CLOUD_BACKWARDS;
        value.pattern = 57;
    }
    value.group = BULLET_RING;
    value.count = 32;
    value.angle = (uint8_t)Random_RingU16();
    value.speed = cloud //
        ? (uint8_t)(m_Midboss.actor.phase_frame / 4 + 10)
        : dual //
            ? 32
            : 48;
    BulletPool_SetTemplate(&value);
    BulletPool_TuneTemplate();
    MUST(M_Fire(player, false, false, player_hit));
    if (cloud) {
        Audio_PlayEffect(AUDIO_EFFECT_PATTERN_FIRE);
    } else if (dual) {
        value = g_BulletPool->template;
        value.group = BULLET_RING;
        value.count = 16;
        value.angle = (uint8_t)Random_RingU16();
        value.speed = 48;
        BulletPool_SetTemplate(&value);
        BulletPool_TuneTemplate();
        MUST(M_Fire(player, false, false, player_hit));
    }
    return OK;
}

static RESULT M_ExtraBounce(
    const MATH16_VECTOR player, const uint16_t frame, bool *const player_hit)
{
    if (frame % 16 != 0) {
        return OK;
    }
    BULLET_TEMPLATE value = g_BulletPool->template;
    value.spawn_type = BULLET_SPRITE;
    value.special_motion = BULLET_BOUNCE_X_TOP;
    value.group = BULLET_SPREAD;
    value.count = 5;
    value.delta = 12;
    value.pattern = 59;
    value.speed = 32;
    value.angle = (uint8_t)((Random_RingU16() & 15) + 184);
    BulletPool_SetTemplate(&value);
    BulletPool_TuneTemplate();
    BulletPool_SetSpecialControl(2);
    MUST(M_Fire(player, true, false, player_hit));
    Audio_PlayEffect(AUDIO_EFFECT_BLAST);
    return OK;
}

static RESULT M_ExtraEvents(const MATH16_VECTOR player, bool *const player_hit)
{
    const MIDBOSS_ACTOR *const actor = &m_Midboss.actor;
    switch (actor->phase_frame) {
    case 250:
    case 258:
    case 266:
    case 274:
        Audio_PlayEffect(AUDIO_EFFECT_BLAST);
        ItemPool_Add(actor->current, ITEM_DREAM);
        break;
    case 290:
    case 298:
    case 306:
    case 314:
    case 390:
    case 398:
    case 406:
    case 414:
    case 490:
    case 498:
    case 506:
    case 514: {
        Audio_PlayEffect(AUDIO_EFFECT_PATTERN_FIRE);
        BULLET_TEMPLATE value = g_BulletPool->template;
        value.group = BULLET_SPREAD_AIMED;
        value.count = 5;
        value.delta = 6;
        value.angle = 0;
        value.speed = 64;
        BulletPool_SetTemplate(&value);
        BulletPool_TuneTemplate();
        MUST(M_Fire(player, false, false, player_hit));
        break;
    }
    case 350:
    case 358:
    case 366:
    case 374:
        Audio_PlayEffect(AUDIO_EFFECT_BLAST);
        ItemPool_Add(actor->current, ITEM_BIG_POWER);
        break;
    case 450:
        Audio_PlayEffect(AUDIO_EFFECT_BLAST);
        ItemPool_Add(actor->current, ITEM_LIFE);
        break;
    }
    return OK;
}

static RESULT M_UpdateExtra(
    const MATH16_VECTOR player, const uint16_t frame, bool *const player_hit)
{
    MIDBOSS_ACTOR *const actor = &m_Midboss.actor;
    BULLET_TEMPLATE value = g_BulletPool->template;
    value.origin = actor->current;
    value.spawn_type = BULLET_PELLET;
    BulletPool_SetTemplate(&value);
    if (actor->phase <= 2) {
        M_ExtraOrbit();
        M_Advance();
        if (actor->phase == 1) {
            if (actor->hp < 896) {
                actor->hp = Math16_Wrap(actor->hp + 8);
            }
        } else if (actor->hp > 128) {
            actor->hp = Math16_Wrap(actor->hp - 32);
        }
        if (actor->phase_frame >= 128) {
            MUST(M_ExtraRing(
                player, actor->phase == 2, false, frame, player_hit));
            if (actor->phase_frame >= 320) {
                actor->phase_frame = 0;
                actor->phase++;
            }
        }
    } else if (actor->phase == 3) {
        if (actor->phase_frame < 128) {
            M_ExtraOrbit();
        } else {
            M_ExtraWave();
            MUST(M_ExtraBounce(player, frame, player_hit));
            if (actor->hp < 768) {
                actor->hp = Math16_Wrap(actor->hp + 8);
            }
        }
        M_Advance();
        if (actor->phase_frame >= 640) {
            actor->phase_frame = 0;
            actor->phase++;
        }
    } else if (actor->phase == 4 || actor->phase == 5) {
        const uint8_t phase = actor->phase;
        M_ExtraWave();
        if (phase == 4) {
            if (actor->phase_frame >= 160) {
                MUST(M_ExtraRing(player, false, true, frame, player_hit));
            }
        } else {
            MUST(M_ExtraEvents(player, player_hit));
        }
        M_Advance();
        if (actor->phase_frame >= (phase == 4 ? 440 : 520)) {
            actor->phase_frame = 2;
            actor->phase++;
        }
    } else if (actor->phase == 6) {
        M_ExtraWave();
        M_Advance();
        if (actor->current.x <= -256 || actor->current.x >= 6400) {
            Midboss_Reset();
        }
    }
    return OK;
}

static RESULT M_Pattern(
    const PATTERN_IMAGE patterns[256], const uint16_t pattern,
    const int16_t left, const int16_t top, const bool white)
{
    FAIL_IF(pattern >= 256, "Unowned midboss pattern %u", pattern);
    const PATTERN_IMAGE image = patterns[pattern];
    FAIL_IF(
        image.bank == nullptr || image.bank->bytes == nullptr
            || image.image >= image.bank->count,
        "Unregistered midboss pattern %u", pattern);
    FAIL_IF(top < 0 || top >= 400, "Midboss sprite row outside rolling domain");
    if (white) {
        Draw_PackedPatternMask(image.bank, image.image, left, top, 0, 15, true);
    } else {
        Draw_PackedPattern(image.bank, image.image, left, top, true);
    }
    return OK;
}

static RESULT M_DrawDefeat(
    const PATTERN_IMAGE patterns[256], const bool scroll_active)
{
    const MIDBOSS_ACTOR *const actor = &m_Midboss.actor;
    int16_t radius = Math16_Wrap(actor->phase_frame * 16);
    if (radius >= 768) {
        radius = 768;
        m_Midboss.defeat_angle++;
    }
    for (size_t i = 0; i < 16; i++) {
        const MATH16_VECTOR point = {
            Math16_PolarX(actor->current.x, radius, m_Midboss.defeat_angle),
            Math16_PolarY(actor->current.y, radius, m_Midboss.defeat_angle),
        };
        if (point.y > -256 && point.y < 6144 && point.x > -256
            && point.x < 6400) {
            MUST(M_Pattern(
                patterns, actor->sprite, Math16_ToPixel(point.x) + 16,
                M_PhysicalY(point.y, scroll_active), false));
        }
        m_Midboss.defeat_angle += 16;
    }
    return OK;
}

static RESULT M_DrawOne(
    const PATTERN_IMAGE patterns[256], const uint16_t frame,
    const bool scroll_active)
{
    MIDBOSS_ACTOR *const actor = &m_Midboss.actor;
    const int16_t left = Math16_ToPixel(actor->current.x);
    if (actor->phase == 1) {
        return M_Pattern(
            patterns, actor->sprite, left + 16,
            M_PhysicalY(actor->current.y, scroll_active), false);
    }
    if (actor->phase == 2 || actor->phase == 3) {
        const bool white = actor->phase == 3 && actor->damaged != 0;
        const uint16_t first = actor->phase == 2
            ? actor->sprite
            : (uint16_t)((frame >> 3) % 5 + 147);
        const uint16_t second = actor->phase == 2 ? actor->sprite + 1 : 146;
        MUST(M_Pattern(
            patterns, first, left,
            M_PhysicalY(Math16_Wrap(actor->current.y - 256), scroll_active),
            white));
        MUST(M_Pattern(
            patterns, second, left,
            M_PhysicalY(Math16_Wrap(actor->current.y + 256), scroll_active),
            white));
        if (white) {
            actor->damaged = 0;
        }
    } else if (actor->phase == MIDBOSS_EXPLODE) {
        MUST(M_DrawDefeat(patterns, scroll_active));
    }
    return OK;
}

static RESULT M_DrawActor(
    const PATTERN_IMAGE patterns[256], const uint16_t frame,
    const bool scroll_active)
{
    MIDBOSS_ACTOR *const actor = &m_Midboss.actor;
    if (m_Midboss.kind == MIDBOSS_ONE) {
        return M_DrawOne(patterns, frame, scroll_active);
    }
    uint16_t pattern = 0;
    if (m_Midboss.kind == MIDBOSS_TWO) {
        if (actor->current.y <= 0 || actor->phase > 2) {
            return OK;
        }
        FAIL_IF(actor->sprite > 2, "Unowned Stage 2 midboss sprite selection");
        pattern = actor->sprite == 0
            ? 146 + (frame % 16) / 4
            : 148 + actor->sprite * 2 + (frame % 8) / 4;
    } else if (
        m_Midboss.kind == MIDBOSS_THREE || m_Midboss.kind == MIDBOSS_FOUR) {
        if (actor->current.y <= 0 || actor->current.y >= 5888
            || actor->current.x <= 0 || actor->current.x >= 6144) {
            return OK;
        }
        if (actor->phase == MIDBOSS_EXPLODE) {
            return M_DrawDefeat(patterns, scroll_active);
        }
        if (actor->phase > 2) {
            return OK;
        }
        if (m_Midboss.kind == MIDBOSS_FOUR) {
            pattern = 156 + actor->sprite + (actor->current.x >= 3072 ? 4 : 0);
        } else {
            pattern = 144;
            if (actor->sprite == 1) {
                pattern += actor->phase_frame % 32 < 16
                    ? actor->phase_frame % 16 / 4
                    : 3 - actor->phase_frame % 16 / 4;
            }
        }
    } else if (m_Midboss.kind == MIDBOSS_EXTRA) {
        if (actor->current.y <= -256 || actor->current.x <= -256
            || actor->current.x >= 6272) {
            return OK;
        }
        return M_Pattern(
            patterns, 148 + frame % 16 / 4,
            Math16_ToPixel(actor->current.x) + 16,
            M_PhysicalY(actor->current.y, scroll_active), false);
    } else {
        return OK;
    }
    const bool white = actor->damaged != 0;
    MUST(M_Pattern(
        patterns, pattern, Math16_ToPixel(actor->current.x),
        M_PhysicalY(Math16_Wrap(actor->current.y - 256), scroll_active),
        white));
    if (white) {
        actor->damaged = 0;
    }
    return OK;
}

void Midboss_Begin(void)
{
    ASSERT(!m_Midboss.begun);
    memset(&m_Midboss, 0, sizeof(m_Midboss));
    m_Midboss.four_aim_toggle = 1;
    m_Midboss.begun = true;
}

void Midboss_End(void)
{
    memset(&m_Midboss, 0, sizeof(m_Midboss));
}

void Midboss_Reset(void)
{
    ASSERT(m_Midboss.begun && !m_Midboss.failed);
    m_Midboss.view.active = false;
    m_Midboss.actor.hp = 0;
}

void Midboss_StartStage(const STAGE stage)
{
    ASSERT(m_Midboss.begun && !m_Midboss.failed && !m_Midboss.view.active);
    ASSERT(stage <= STAGE_EXTRA);
    const MIDBOSS_SETUP *const setup = &m_Setups[stage];
    MIDBOSS_ACTOR *const actor = &m_Midboss.actor;
    m_Midboss.kind = setup->kind;
    m_Midboss.configured = true;
    actor->start_frame = setup->frame;
    if (setup->kind == MIDBOSS_NONE) {
        return;
    }
    actor->current = setup->position;
    actor->previous = setup->position;
    actor->velocity = setup->velocity;
    actor->hp = setup->hp;
    if (stage != STAGE_ONE) {
        actor->sprite = 0;
    }
    if (stage == STAGE_EXTRA) {
        actor->angle = 96;
    }
}

void Midboss_ClearStartFrame(void)
{
    ASSERT(m_Midboss.begun && !m_Midboss.failed && m_Midboss.configured);
    m_Midboss.actor.start_frame = 0;
}

void Midboss_Activate(const uint16_t frame)
{
    ASSERT(m_Midboss.begun && !m_Midboss.failed && m_Midboss.configured);
    if (frame == m_Midboss.actor.start_frame) {
        m_Midboss.view.active = true;
        m_Midboss.actor.phase = 0;
        m_Midboss.actor.phase_frame = 0;
    }
}

RESULT Midboss_Update(
    const MATH16_VECTOR player, const bool bombing, const bool scroll_active,
    const uint16_t frame, MATH16_VECTOR *const homing, bool *const player_hit)
{
    ASSERT(m_Midboss.begun && !m_Midboss.failed && m_Midboss.configured);
    RESULT result = OK;
    if (m_Midboss.view.active) {
        switch (m_Midboss.kind) {
        case MIDBOSS_ONE:
            result = M_UpdateOne(
                player, bombing, scroll_active, frame, homing, player_hit);
            break;
        case MIDBOSS_TWO:
            result = M_UpdateTwo(player, bombing, frame, homing, player_hit);
            break;
        case MIDBOSS_THREE:
            result = M_UpdateThree(player, bombing, frame, homing, player_hit);
            break;
        case MIDBOSS_FOUR:
            result = M_UpdateFour(player, bombing, frame, homing, player_hit);
            break;
        case MIDBOSS_EXTRA:
            result = M_UpdateExtra(player, frame, player_hit);
            break;
        case MIDBOSS_NONE:
            break;
        }
    }
    if (!IS_OK(result)) {
        m_Midboss.failed = true;
    }
    return result;
}

void Midboss_Invalidate(void)
{
    ASSERT(m_Midboss.begun && !m_Midboss.failed);
    if (m_Midboss.view.active) {
        const MIDBOSS_ACTOR *const actor = &m_Midboss.actor;
        if (actor->phase < MIDBOSS_EXPLODE) {
            Background_Invalidate(actor->previous, 64, 64);
        } else {
            Background_Invalidate(actor->current, 128, 128);
        }
    }
}

RESULT Midboss_Draw(
    const PATTERN_IMAGE patterns[256], const uint16_t frame,
    const bool scroll_active)
{
    ASSERT(m_Midboss.begun && !m_Midboss.failed);
    const RESULT result = m_Midboss.view.active
        ? M_DrawActor(patterns, frame, scroll_active)
        : OK;
    if (!IS_OK(result)) {
        m_Midboss.failed = true;
    }
    return result;
}

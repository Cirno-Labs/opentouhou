#include "th05/enemy_pool.h"

#include "th05/audio.h"
#include "th05/background.h"
#include "th05/bullet_pool.h"
#include "th05/display/draw.h"
#include "th05/item_pool.h"
#include "th05/performance.h"
#include "th05/score.h"
#include "th05/session.h"
#include "th05/spark_pool.h"

#include "core/base/assert.h"
#include "pc98/zun/random.h"

#include <string.h>

#define ENEMY_COUNT 32
#define ENEMY_HOMING_NONE (-999 * 16)
#define ENEMY_ITEM_NONE 0xfe
#define ENEMY_ITEM_NEXT_DROP 0xff
#define ENEMY_KILL_PATTERN 4
#define ENEMY_KILL_CELS 8
#define ENEMY_RANK_EASY 0
#define ENEMY_RANK_LUNATIC 3

typedef enum {
    ENEMY_FREE,
    ENEMY_ALIVE,
    ENEMY_KILLED,
    ENEMY_FIRST_FRAME,
    ENEMY_KILL_ANIMATION = 0x80,
} ENEMY_FLAG;

typedef enum {
    ENEMY_CLIP_X = 0x01,
    ENEMY_CLIP_Y = 0x10,
} ENEMY_CLIP;

typedef enum {
    ENEMY_OP_REMOVE = 0,
    ENEMY_OP_ACTIVATE = 1,
    ENEMY_OP_MOVE_ANGLE_SPEED = 2,
    ENEMY_OP_MOVE_CURRENT = 3,
    ENEMY_OP_MOVE_SPEED = 4,
    ENEMY_OP_MOVE_TURN = 5,
    ENEMY_OP_MOVE_TURN_DRIFT = 6,
    ENEMY_OP_TURN_CURRENT = 7,
    ENEMY_OP_TURN_CURRENT_DRIFT = 8,
    ENEMY_OP_WAIT = 9,
    ENEMY_OP_SCROLL = 10,
    ENEMY_OP_WAVE_X = 11,
    ENEMY_OP_WAVE_Y = 12,
    ENEMY_OP_AIM = 13,
    ENEMY_OP_ADD_ANGLE = 14,
    ENEMY_OP_ADD_SPEED = 15,
    ENEMY_OP_RANDOM_ANGLE = 16,
    ENEMY_OP_FIRE = 17,
    ENEMY_OP_SET_BULLET = 18,
    ENEMY_OP_SET_SPAWN = 19,
    ENEMY_OP_SET_OFFSET = 20,
    ENEMY_OP_SET_BULLET_ANGLE = 21,
    ENEMY_OP_ADD_BULLET_ANGLE = 22,
    ENEMY_OP_RANDOM_BULLET_ANGLE = 23,
    ENEMY_OP_SET_BULLET_PATTERN = 24,
    ENEMY_OP_SET_BULLET_SPEED = 25,
    ENEMY_OP_ADD_BULLET_SPEED = 26,
    ENEMY_OP_SET_GROUP = 27,
    ENEMY_OP_SET_INTERVAL = 28,
    ENEMY_OP_AUTOFIRE_ON = 29,
    ENEMY_OP_AUTOFIRE_OFF = 30,
    ENEMY_OP_ADD_BULLET_ANGLE_AGAIN = 31,
    ENEMY_OP_SET_SPREAD = 32,
    ENEMY_OP_SET_STACK = 33,
    ENEMY_OP_CLIP_X = 34,
    ENEMY_OP_CLIP_Y = 35,
    ENEMY_OP_CLIP_BOTH = 36,
    ENEMY_OP_ANIMATION = 37,
    ENEMY_OP_SOUND = 38,
    ENEMY_OP_SET_PATTERN = 39,
    ENEMY_OP_DISABLE_DAMAGE = 40,
    ENEMY_OP_ENABLE_DAMAGE = 41,
    ENEMY_OP_DISABLE_COLLISION = 42,
    ENEMY_OP_ENABLE_COLLISION = 43,
    ENEMY_OP_SET_POSITION = 44,
    ENEMY_OP_ADD_POSITION = 45,
    ENEMY_OP_ADD_PATTERN = 46,
    ENEMY_OP_SET_ANGLE_SPEED = 47,
    ENEMY_OP_MIRROR_ANGLE_SPEED = 48,
    ENEMY_OP_SET_SPEED = 49,
    ENEMY_OP_LOOP_BACK = 50,
    ENEMY_OP_LOOP_BACK_AGAIN = 51,
    ENEMY_OP_SKIP_SUBTYPE = 52,
    ENEMY_OP_JUMP_BACK = 53,
    ENEMY_OP_KEEP_MOVING = 54,
    ENEMY_OP_FIRE_SPECIAL = 55,
    ENEMY_OP_SET_MOTION = 56,
    ENEMY_OP_FIRE_FIXED_SPEED = 57,
    ENEMY_OP_AIM_BULLET = 58,
    ENEMY_OP_COUNT,
} ENEMY_OP;

typedef struct {
    uint8_t flag;
    uint8_t age;
    MATH16_VECTOR current;
    MATH16_VECTOR previous;
    MATH16_VECTOR velocity;
    int16_t hp;
    int16_t score;
    uint16_t script;
    int16_t ip;
    uint8_t speed;
    uint8_t pattern;
    uint8_t instruction_frame;
    uint8_t loop;
    uint8_t angle;
    uint8_t angle_delta;
    uint8_t animation_cels;
    uint8_t frames_per_cel;
    uint8_t cel;
    uint8_t clip;
    uint8_t item;
    uint8_t damaged;
    uint8_t can_be_damaged;
    uint8_t autofire;
    uint8_t collision;
    uint8_t left_half;
    uint8_t autofire_frame;
    uint8_t autofire_interval;
    BULLET_TEMPLATE bullet;
    uint8_t subtype;
    int8_t unused1;
    int16_t unused2;
    int8_t unused3;
    int8_t unused4[5];
} ENEMY;

static_assert(sizeof(BULLET_TEMPLATE) == 14);
static_assert(sizeof(ENEMY) == 64);

typedef struct {
    uint16_t offset;
    uint8_t size;
} SCRIPT_META;

static struct {
    ENEMY_POOL view;
    ENEMY slots[ENEMY_COUNT];
    SCRIPT_META scripts[32];
    const STAGE_SCRIPT *stage;
    uint8_t script_count;
    uint8_t rank;
    bool begun;
    bool failed;
} m_Enemies;

const ENEMY_POOL *const g_EnemyPool = &m_Enemies.view;

static const uint8_t m_Lengths[ENEMY_OP_COUNT] = {
    [ENEMY_OP_REMOVE] = 1,
    [ENEMY_OP_ACTIVATE] = 6,
    [ENEMY_OP_MOVE_ANGLE_SPEED] = 4,
    [ENEMY_OP_MOVE_CURRENT] = 2,
    [ENEMY_OP_MOVE_SPEED] = 3,
    [ENEMY_OP_MOVE_TURN] = 5,
    [ENEMY_OP_MOVE_TURN_DRIFT] = 7,
    [ENEMY_OP_TURN_CURRENT] = 2,
    [ENEMY_OP_TURN_CURRENT_DRIFT] = 2,
    [ENEMY_OP_WAIT] = 2,
    [ENEMY_OP_SCROLL] = 2,
    [ENEMY_OP_WAVE_X] = 5,
    [ENEMY_OP_WAVE_Y] = 5,
    [ENEMY_OP_AIM] = 3,
    [ENEMY_OP_ADD_ANGLE] = 2,
    [ENEMY_OP_ADD_SPEED] = 2,
    [ENEMY_OP_RANDOM_ANGLE] = 1,
    [ENEMY_OP_FIRE] = 1,
    [ENEMY_OP_SET_BULLET] = 6,
    [ENEMY_OP_SET_SPAWN] = 2,
    [ENEMY_OP_SET_OFFSET] = 5,
    [ENEMY_OP_SET_BULLET_ANGLE] = 2,
    [ENEMY_OP_ADD_BULLET_ANGLE] = 2,
    [ENEMY_OP_RANDOM_BULLET_ANGLE] = 1,
    [ENEMY_OP_SET_BULLET_PATTERN] = 2,
    [ENEMY_OP_SET_BULLET_SPEED] = 2,
    [ENEMY_OP_ADD_BULLET_SPEED] = 2,
    [ENEMY_OP_SET_GROUP] = 2,
    [ENEMY_OP_SET_INTERVAL] = 2,
    [ENEMY_OP_AUTOFIRE_ON] = 1,
    [ENEMY_OP_AUTOFIRE_OFF] = 1,
    [ENEMY_OP_ADD_BULLET_ANGLE_AGAIN] = 2,
    [ENEMY_OP_SET_SPREAD] = 3,
    [ENEMY_OP_SET_STACK] = 3,
    [ENEMY_OP_CLIP_X] = 1,
    [ENEMY_OP_CLIP_Y] = 1,
    [ENEMY_OP_CLIP_BOTH] = 1,
    [ENEMY_OP_ANIMATION] = 3,
    [ENEMY_OP_SOUND] = 2,
    [ENEMY_OP_SET_PATTERN] = 2,
    [ENEMY_OP_DISABLE_DAMAGE] = 1,
    [ENEMY_OP_ENABLE_DAMAGE] = 1,
    [ENEMY_OP_DISABLE_COLLISION] = 1,
    [ENEMY_OP_ENABLE_COLLISION] = 1,
    [ENEMY_OP_SET_POSITION] = 5,
    [ENEMY_OP_ADD_POSITION] = 5,
    [ENEMY_OP_ADD_PATTERN] = 2,
    [ENEMY_OP_SET_ANGLE_SPEED] = 3,
    [ENEMY_OP_MIRROR_ANGLE_SPEED] = 3,
    [ENEMY_OP_SET_SPEED] = 2,
    [ENEMY_OP_LOOP_BACK] = 3,
    [ENEMY_OP_LOOP_BACK_AGAIN] = 3,
    [ENEMY_OP_SKIP_SUBTYPE] = 3,
    [ENEMY_OP_JUMP_BACK] = 2,
    [ENEMY_OP_KEEP_MOVING] = 2,
    [ENEMY_OP_FIRE_SPECIAL] = 1,
    [ENEMY_OP_SET_MOTION] = 2,
    [ENEMY_OP_FIRE_FIXED_SPEED] = 1,
    [ENEMY_OP_AIM_BULLET] = 2,
};

static int16_t M_Word(const uint8_t *const bytes)
{
    return Math16_Wrap(bytes[0] | (uint16_t)bytes[1] << 8);
}

static void M_Move(ENEMY *const enemy)
{
    enemy->previous = enemy->current;
    enemy->current.x = Math16_Wrap(enemy->current.x + enemy->velocity.x);
    enemy->current.y = Math16_Wrap(enemy->current.y + enemy->velocity.y);
}

static bool M_MoveAndClip(ENEMY *const enemy)
{
    M_Move(enemy);
    const bool clip_x = (enemy->clip & ENEMY_CLIP_X) != 0
        && (uint16_t)(enemy->current.x + 256) >= 416 * 16;
    const bool clip_y = (enemy->clip & ENEMY_CLIP_Y) != 0
        && (uint16_t)(enemy->current.y + 256) >= 400 * 16;
    if (clip_x || clip_y) {
        m_Enemies.view.gone++;
        enemy->flag = ENEMY_KILLED;
        return true;
    }
    return false;
}

static void M_Velocity(ENEMY *const enemy)
{
    enemy->velocity = Math16_ToVector(enemy->speed, enemy->angle);
}

static uint8_t M_Aim(const MATH16_VECTOR from, const MATH16_VECTOR player)
{
    const int16_t dy = Math16_Wrap(player.y - from.y);
    const int16_t dx = Math16_Wrap(player.x - from.x);
    return Math16_AngleAbs32(dy, dx);
}

static void M_Fire(
    const ENEMY *const enemy, const bool special, const bool fixed_speed,
    const MATH16_VECTOR player, bool *const player_hit)
{
    BULLET_TEMPLATE value = enemy->bullet;
    value.origin.x = Math16_Wrap(value.origin.x + enemy->current.x);
    value.origin.y = Math16_Wrap(value.origin.y + enemy->current.y);
    BulletPool_SetTemplate(&value);
    BulletPool_TuneTemplate();
    BulletPool_Add(player, special, fixed_speed, player_hit);
}

// Scales the interval around performance 32, comparing only the low byte
// of a shortened interval against the minimum of 16.
static uint8_t M_Interval(const uint8_t frames)
{
    const uint8_t performance = Performance_GetValue();
    uint8_t value = 0;
    if (performance > 32) {
        const uint16_t step = (uint16_t)(frames * (performance - 32)) >> 6;
        value = (uint8_t)(frames - step);
        if (value < 16) {
            value = 16;
        }
    } else {
        const uint16_t step = (uint16_t)(frames * (32 - performance)) >> 6;
        const uint16_t sum = frames + step;
        value = sum >= 256 ? 255 : (uint8_t)sum;
    }
    return m_Enemies.rank == ENEMY_RANK_EASY ? 255 : value;
}

static RESULT M_RunScript(
    ENEMY *const enemy, const MATH16_VECTOR player, bool *const player_hit)
{
    FAIL_IF(m_Enemies.stage == nullptr, "Enemy VM fetch after script release");
    const ENEMY_SCRIPT *script = nullptr;
    for (size_t i = 0; i < m_Enemies.script_count; i++) {
        if (m_Enemies.scripts[i].offset == enemy->script) {
            script = &m_Enemies.stage->scripts[i];
            break;
        }
    }
    FAIL_IF(script == nullptr, "Unregistered enemy script offset");
    uint8_t visited[8192] = {};
    while (true) {
        const uint16_t ip = (uint16_t)enemy->ip;
        FAIL_IF(ip >= script->size, "Enemy instruction pointer outside script");
        const uint32_t key = (uint32_t)ip * 256 + enemy->loop;
        const uint8_t bit = (uint8_t)(1u << (key & 7));
        FAIL_IF(
            (visited[key >> 3] & bit) != 0, "Enemy immediate control cycle");
        visited[key >> 3] |= bit;
        const uint8_t *const code = script->bytes + ip;
        const uint8_t op = code[0];
        FAIL_IF(op >= ENEMY_OP_COUNT, "Unknown enemy opcode %u", op);
        uint8_t length = m_Lengths[op];
        // The turn opcodes test the low byte of the new Y velocity, which
        // the original's velocity helper leaves in their drift flag.
        MATH16_VECTOR turn = {};
        bool drift = false;
        if (op == ENEMY_OP_TURN_CURRENT || op == ENEMY_OP_TURN_CURRENT_DRIFT) {
            turn = Math16_ToVector(enemy->speed, enemy->angle);
            drift = (uint8_t)turn.y != 0;
            length = drift ? 4 : 2;
        }
        FAIL_IF(
            (size_t)ip + length > script->size, "Truncated enemy instruction");
        uint8_t duration = 0;
        bool timed = false;
        switch ((ENEMY_OP)op) {
        case ENEMY_OP_REMOVE:
            enemy->flag = ENEMY_KILLED;
            return OK;
        case ENEMY_OP_ACTIVATE:
            enemy->flag = ENEMY_ALIVE;
            enemy->pattern = code[1];
            enemy->hp = M_Word(code + 2);
            enemy->score = M_Word(code + 4);
            enemy->can_be_damaged = 1;
            enemy->collision = 1;
            break;
        case ENEMY_OP_MOVE_ANGLE_SPEED:
            if (enemy->instruction_frame == 0) {
                enemy->angle = code[1];
                enemy->speed = code[2];
                M_Velocity(enemy);
            }
            if (M_MoveAndClip(enemy)) {
                return OK;
            }
            duration = code[3];
            timed = true;
            break;
        case ENEMY_OP_MOVE_CURRENT:
        case ENEMY_OP_KEEP_MOVING:
            if (op == ENEMY_OP_MOVE_CURRENT && enemy->instruction_frame == 0) {
                M_Velocity(enemy);
            }
            if (M_MoveAndClip(enemy)) {
                return OK;
            }
            duration = code[1];
            timed = true;
            break;
        case ENEMY_OP_MOVE_SPEED:
            if (enemy->instruction_frame == 0) {
                enemy->speed = code[1];
                M_Velocity(enemy);
            }
            if (M_MoveAndClip(enemy)) {
                return OK;
            }
            duration = code[2];
            timed = true;
            break;
        case ENEMY_OP_MOVE_TURN:
        case ENEMY_OP_MOVE_TURN_DRIFT:
            if (enemy->instruction_frame == 0) {
                enemy->angle = code[1];
                enemy->speed = code[2];
                enemy->angle_delta = code[3];
            }
            M_Velocity(enemy);
            if (op == ENEMY_OP_MOVE_TURN_DRIFT) {
                enemy->velocity.x =
                    Math16_Wrap(enemy->velocity.x + (int8_t)code[4]);
                enemy->velocity.y =
                    Math16_Wrap(enemy->velocity.y + (int8_t)code[5]);
                duration = code[6];
            } else {
                duration = code[4];
            }
            if (M_MoveAndClip(enemy)) {
                return OK;
            }
            enemy->angle += enemy->angle_delta;
            timed = true;
            break;
        case ENEMY_OP_TURN_CURRENT:
        case ENEMY_OP_TURN_CURRENT_DRIFT:
            enemy->velocity = turn;
            if (drift) {
                enemy->velocity.x =
                    Math16_Wrap(enemy->velocity.x + (int8_t)code[1]);
                enemy->velocity.y =
                    Math16_Wrap(enemy->velocity.y + (int8_t)code[2]);
                duration = code[3];
            } else {
                duration = code[1];
            }
            if (M_MoveAndClip(enemy)) {
                return OK;
            }
            enemy->angle += enemy->angle_delta;
            timed = true;
            break;
        case ENEMY_OP_WAIT:
            if (enemy->instruction_frame == 0) {
                enemy->previous = enemy->current;
            }
            duration = code[1];
            timed = true;
            break;
        case ENEMY_OP_SCROLL:
            if (enemy->instruction_frame == 0) {
                enemy->velocity.x = 0;
            }
            enemy->velocity.y = g_Background->last_delta;
            if (M_MoveAndClip(enemy)) {
                return OK;
            }
            duration = code[1];
            timed = true;
            break;
        case ENEMY_OP_WAVE_X:
        case ENEMY_OP_WAVE_Y:
            if (enemy->instruction_frame == 0) {
                enemy->angle = 0;
                enemy->angle_delta = code[2];
            }
            enemy->velocity.x = Math16_PolarX(0, code[1], enemy->angle);
            enemy->velocity.y = (int8_t)code[3];
            if (op == ENEMY_OP_WAVE_Y) {
                const int16_t swap = enemy->velocity.x;
                enemy->velocity.x = enemy->velocity.y;
                enemy->velocity.y = swap;
            }
            if (M_MoveAndClip(enemy)) {
                return OK;
            }
            enemy->angle += enemy->angle_delta;
            duration = code[4];
            timed = true;
            break;
        case ENEMY_OP_AIM:
            enemy->speed = code[2];
            enemy->angle = (uint8_t)(M_Aim(enemy->current, player) + code[1]);
            M_Velocity(enemy);
            break;
        case ENEMY_OP_ADD_ANGLE:
            enemy->angle += code[1];
            M_Velocity(enemy);
            break;
        case ENEMY_OP_ADD_SPEED:
            enemy->speed += code[1];
            M_Velocity(enemy);
            break;
        case ENEMY_OP_RANDOM_ANGLE:
            enemy->angle = (uint8_t)Random_RingU16();
            break;
        case ENEMY_OP_FIRE:
            M_Fire(enemy, false, false, player, player_hit);
            break;
        case ENEMY_OP_FIRE_SPECIAL:
            M_Fire(enemy, true, false, player, player_hit);
            break;
        case ENEMY_OP_FIRE_FIXED_SPEED:
            M_Fire(enemy, false, true, player, player_hit);
            break;
        case ENEMY_OP_SET_BULLET:
            enemy->autofire = 0;
            enemy->bullet.spawn_type = code[1];
            enemy->bullet.group = code[2];
            enemy->bullet.angle = code[3];
            enemy->bullet.speed = code[4];
            enemy->bullet.pattern = code[5];
            break;
        case ENEMY_OP_SET_SPAWN:
            enemy->bullet.spawn_type = code[1];
            break;
        case ENEMY_OP_SET_OFFSET:
            enemy->bullet.origin.x = M_Word(code + 1);
            enemy->bullet.origin.y = M_Word(code + 3);
            break;
        case ENEMY_OP_SET_BULLET_ANGLE:
            enemy->bullet.angle = code[1];
            break;
        case ENEMY_OP_ADD_BULLET_ANGLE:
        case ENEMY_OP_ADD_BULLET_ANGLE_AGAIN:
            enemy->bullet.angle += code[1];
            break;
        case ENEMY_OP_RANDOM_BULLET_ANGLE:
            enemy->bullet.angle = (uint8_t)Random_RingU16();
            break;
        case ENEMY_OP_SET_BULLET_PATTERN:
            enemy->bullet.pattern = code[1];
            break;
        case ENEMY_OP_SET_BULLET_SPEED:
            enemy->bullet.speed = code[1];
            break;
        case ENEMY_OP_ADD_BULLET_SPEED:
            enemy->bullet.speed += code[1];
            break;
        case ENEMY_OP_SET_GROUP:
            enemy->bullet.group = code[1];
            break;
        case ENEMY_OP_SET_INTERVAL:
            enemy->autofire_interval = M_Interval(code[1]);
            break;
        case ENEMY_OP_AUTOFIRE_ON:
            enemy->autofire = 1;
            break;
        case ENEMY_OP_AUTOFIRE_OFF:
            enemy->autofire = 0;
            break;
        case ENEMY_OP_SET_SPREAD:
            enemy->bullet.spread = code[1];
            enemy->bullet.spread_delta = code[2];
            break;
        case ENEMY_OP_SET_STACK:
            enemy->bullet.stack = code[1];
            enemy->bullet.stack_delta = code[2];
            break;
        case ENEMY_OP_SET_MOTION:
            enemy->bullet.special_motion = code[1];
            break;
        case ENEMY_OP_AIM_BULLET: {
            const MATH16_VECTOR origin = {
                .x = Math16_Wrap(enemy->current.x + enemy->bullet.origin.x),
                .y = Math16_Wrap(enemy->current.y + enemy->bullet.origin.y),
            };
            enemy->bullet.angle = (uint8_t)(M_Aim(origin, player) + code[1]);
            break;
        }
        case ENEMY_OP_CLIP_X:
            enemy->clip |= ENEMY_CLIP_X;
            break;
        case ENEMY_OP_CLIP_Y:
            enemy->clip |= ENEMY_CLIP_Y;
            break;
        case ENEMY_OP_CLIP_BOTH:
            enemy->clip = ENEMY_CLIP_X | ENEMY_CLIP_Y;
            break;
        case ENEMY_OP_ANIMATION:
            enemy->animation_cels = code[1];
            enemy->frames_per_cel = code[2];
            break;
        case ENEMY_OP_SOUND:
            Audio_PlayEffect((AUDIO_EFFECT)code[1]);
            break;
        case ENEMY_OP_SET_PATTERN:
            enemy->pattern = code[1];
            break;
        case ENEMY_OP_ADD_PATTERN:
            enemy->pattern += code[1];
            break;
        case ENEMY_OP_DISABLE_DAMAGE:
            enemy->can_be_damaged = 0;
            enemy->autofire = 0;
            break;
        case ENEMY_OP_ENABLE_DAMAGE:
            enemy->can_be_damaged = 1;
            enemy->autofire = m_Enemies.rank == ENEMY_RANK_LUNATIC;
            break;
        case ENEMY_OP_DISABLE_COLLISION:
            enemy->collision = 0;
            break;
        case ENEMY_OP_ENABLE_COLLISION:
            enemy->collision = 1;
            break;
        case ENEMY_OP_SET_POSITION:
        case ENEMY_OP_ADD_POSITION:
            enemy->previous = enemy->current;
            if (op == ENEMY_OP_SET_POSITION) {
                enemy->current.x = M_Word(code + 1);
                enemy->current.y = M_Word(code + 3);
            } else {
                enemy->current.x =
                    Math16_Wrap(enemy->current.x + M_Word(code + 1));
                enemy->current.y =
                    Math16_Wrap(enemy->current.y + M_Word(code + 3));
            }
            timed = true;
            break;
        case ENEMY_OP_SET_ANGLE_SPEED:
        case ENEMY_OP_MIRROR_ANGLE_SPEED:
            enemy->angle = code[1];
            enemy->speed = code[2];
            if (op == ENEMY_OP_MIRROR_ANGLE_SPEED && enemy->left_half == 0) {
                enemy->angle = (uint8_t)(0x80 - enemy->angle);
            }
            M_Velocity(enemy);
            break;
        case ENEMY_OP_SET_SPEED:
            enemy->speed = code[1];
            M_Velocity(enemy);
            break;
        case ENEMY_OP_LOOP_BACK:
        case ENEMY_OP_LOOP_BACK_AGAIN:
            if (enemy->loop >= code[2]) {
                enemy->loop = 0;
                break;
            }
            enemy->loop++;
            enemy->ip = Math16_Wrap(enemy->ip - code[1]);
            continue;
        case ENEMY_OP_JUMP_BACK:
            enemy->ip = Math16_Wrap(enemy->ip - code[1]);
            continue;
        case ENEMY_OP_SKIP_SUBTYPE:
            if (code[1] != enemy->subtype) {
                length = (uint8_t)(length + code[2]);
            }
            break;
        case ENEMY_OP_COUNT:
            break;
        }
        if (timed) {
            if (enemy->instruction_frame >= duration) {
                enemy->instruction_frame = 0;
                enemy->ip = Math16_Wrap(enemy->ip + length);
            } else {
                enemy->instruction_frame++;
            }
            return OK;
        }
        enemy->ip = Math16_Wrap(enemy->ip + length);
    }
}

static void M_Kill(ENEMY *const enemy)
{
    enemy->flag = ENEMY_KILL_ANIMATION;
    enemy->animation_cels = 1;
    enemy->can_be_damaged = 0;
    enemy->collision = 0;
    enemy->velocity.x = 0;
    enemy->velocity.y = 0;
    if (enemy->item != ENEMY_ITEM_NONE) {
        const ITEM_KIND kind = enemy->item == ENEMY_ITEM_NEXT_DROP
            ? ITEM_NEXT_DROP
            : (ITEM_KIND)enemy->item;
        ItemPool_Add(enemy->current, kind);
    }
    Audio_PlayEffect(AUDIO_EFFECT_PATTERN_FIRE);
    Score_Add((uint16_t)enemy->score);
    SparkPool_AddRandom(enemy->current, 64, 7);
    m_Enemies.view.gone++;
    m_Enemies.view.killed++;
}

// Raises the dream gauge every 144 frames less 8 per targetable enemy, or
// 80 from eight on, less 16 per stage in 8 bits, kept in 4..144.
static void M_RechargeDream(const uint8_t targets, const uint16_t frame)
{
    uint8_t interval = targets >= 8 ? 80 : (uint8_t)(144 - targets * 8);
    interval = (uint8_t)(interval - g_Session->stage * 16);
    if (interval > 144 || interval < 4) {
        interval = 4;
    }
    if (frame % interval == 0 && g_ItemPool->dream < ITEM_DREAM_MAX) {
        ItemPool_SetDream((uint8_t)(g_ItemPool->dream + 1));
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

void EnemyPool_Begin(const uint8_t rank)
{
    ASSERT(!m_Enemies.begun && rank <= 4);
    memset(&m_Enemies, 0, sizeof(m_Enemies));
    m_Enemies.rank = rank;
    m_Enemies.begun = true;
}

void EnemyPool_End(void)
{
    memset(&m_Enemies, 0, sizeof(m_Enemies));
}

void EnemyPool_StartStage(const STAGE_SCRIPT *const script)
{
    ASSERT(m_Enemies.begun && !m_Enemies.failed);
    ASSERT(
        script != nullptr && script->script_count > 0
        && script->script_count <= 32);
    for (size_t i = 0; i < script->script_count; i++) {
        ASSERT(
            script->scripts[i].bytes != nullptr && script->scripts[i].size > 0);
        m_Enemies.scripts[i].offset = script->scripts[i].offset;
        m_Enemies.scripts[i].size = script->scripts[i].size;
    }
    m_Enemies.script_count = script->script_count;
    m_Enemies.stage = script;
}

void EnemyPool_ResetPool(void)
{
    ASSERT(m_Enemies.begun && !m_Enemies.failed);
    memset(m_Enemies.slots, 0, sizeof(m_Enemies.slots));
}

void EnemyPool_DropStageScripts(void)
{
    ASSERT(m_Enemies.begun && !m_Enemies.failed);
    m_Enemies.stage = nullptr;
}

void EnemyPool_Add(
    const uint8_t script, MATH16_VECTOR origin, const uint8_t item,
    const uint8_t subtype)
{
    ASSERT(
        m_Enemies.begun && !m_Enemies.failed
        && script < m_Enemies.script_count);
    ASSERT(item <= 6 || item >= ENEMY_ITEM_NONE);
    for (size_t i = 0; i < ENEMY_COUNT; i++) {
        ENEMY *const enemy = &m_Enemies.slots[i];
        if (enemy->flag != ENEMY_FREE) {
            continue;
        }
        enemy->flag = ENEMY_FIRST_FRAME;
        enemy->age = 0;
        enemy->instruction_frame = 0;
        enemy->loop = 0;
        enemy->ip = 0;
        enemy->script = m_Enemies.scripts[script].offset;
        if (origin.x == 999 * 16) {
            origin.x = Random_RingU16() % (384 * 16);
        }
        enemy->current.x = origin.x;
        enemy->left_half = origin.x < 192 * 16;
        if (origin.y == 999 * 16) {
            origin.y = Random_RingU16() % (368 * 16);
        }
        enemy->current.y = origin.y;
        enemy->item = item;
        enemy->subtype = subtype;
        enemy->damaged = 0;
        enemy->autofire = m_Enemies.rank == ENEMY_RANK_LUNATIC;
        enemy->clip = 0;
        enemy->animation_cels = 1;
        enemy->frames_per_cel = 4;
        enemy->cel = 0;
        enemy->can_be_damaged = 0;
        enemy->collision = 0;
        enemy->autofire_frame = (uint8_t)Random_RingU16();
        enemy->autofire_interval = 128;
        enemy->bullet.group = BULLET_FORCE_AIMED;
        enemy->bullet.spawn_type = BULLET_NORMAL;
        enemy->bullet.speed = 42;
        enemy->bullet.origin.x = 0;
        enemy->bullet.origin.y = 0;
        enemy->bullet.pattern = 0;
        return;
    }
}

RESULT EnemyPool_Update(
    const MATH16_VECTOR player, const SHOT_BOMB *const bomb,
    const uint16_t frame, MATH16_VECTOR *const homing, bool *const player_hit)
{
    ASSERT(m_Enemies.begun && !m_Enemies.failed);
    homing->x = homing->y = ENEMY_HOMING_NONE;
    uint8_t targets = 0;
    for (size_t i = 0; i < ENEMY_COUNT; i++) {
        ENEMY *const enemy = &m_Enemies.slots[i];
        if (enemy->flag == ENEMY_FREE) {
            continue;
        }
        if (enemy->flag == ENEMY_KILLED) {
            enemy->flag = ENEMY_FREE;
            continue;
        }
        if (enemy->flag >= ENEMY_KILL_ANIMATION) {
            M_Move(enemy);
            enemy->flag++;
            enemy->pattern = (uint8_t)((enemy->flag - ENEMY_KILL_ANIMATION) / 4
                                       + ENEMY_KILL_PATTERN);
            if (enemy->pattern >= ENEMY_KILL_PATTERN + ENEMY_KILL_CELS) {
                enemy->flag = ENEMY_KILLED;
            }
            continue;
        }
        const RESULT result = M_RunScript(enemy, player, player_hit);
        if (!IS_OK(result)) {
            m_Enemies.failed = true;
            return result;
        }
        if (enemy->collision != 0
            && (uint16_t)(enemy->current.x - player.x + 192) < 384
            && (uint16_t)(enemy->current.y - player.y + 192) < 384) {
            *player_hit = true;
            M_Kill(enemy);
            continue;
        }
        if (enemy->can_be_damaged != 0 && enemy->hp != -1
            && (uint16_t)(enemy->current.x + 256) < 416 * 16
            && (uint16_t)(enemy->current.y + 256) < 384 * 16) {
            targets++;
            if (enemy->current.y > homing->y) {
                *homing = enemy->current;
            }
            const MATH16_VECTOR radius = { 256, 192 };
            const uint8_t damage = (uint8_t)ShotPool_Hit(
                enemy->current, radius, false, bomb, frame);
            if (damage != 0) {
                if (enemy->hp == -2) {
                    Audio_PlayEffect(AUDIO_EFFECT_INVINCIBLE_HIT);
                } else if (damage < enemy->hp) {
                    enemy->hp = Math16_Wrap(enemy->hp - damage);
                    enemy->damaged = 1;
                } else {
                    M_Kill(enemy);
                    continue;
                }
            }
        }
        if (enemy->autofire != 0) {
            enemy->autofire_frame++;
            const bool near_x =
                (uint16_t)(enemy->current.x - player.x + 768) < 1536;
            const bool near_y =
                (uint16_t)(enemy->current.y - player.y + 768) < 1536;
            if (enemy->autofire_frame >= enemy->autofire_interval
                && enemy->current.y < 304 * 16 && !(near_x && near_y)) {
                enemy->autofire_frame = 0;
                M_Fire(enemy, false, false, player, player_hit);
            }
        }
        enemy->age++;
    }
    if (homing->x != ENEMY_HOMING_NONE) {
        M_RechargeDream(targets, frame);
    }
    return OK;
}

void EnemyPool_Invalidate(void)
{
    ASSERT(m_Enemies.begun && !m_Enemies.failed);
    for (size_t i = 0; i < ENEMY_COUNT; i++) {
        const ENEMY *const enemy = &m_Enemies.slots[i];
        if (enemy->flag != ENEMY_FREE && enemy->flag != ENEMY_FIRST_FRAME) {
            Background_Invalidate(enemy->previous, 32, 32);
        }
    }
}

RESULT EnemyPool_Draw(
    const BFNT_PATTERN_IMAGE patterns[256], const bool scroll_active)
{
    ASSERT(m_Enemies.begun && !m_Enemies.failed);
    for (size_t i = 0; i < ENEMY_COUNT; i++) {
        ENEMY *const enemy = &m_Enemies.slots[i];
        if ((enemy->flag != ENEMY_ALIVE && enemy->flag < ENEMY_KILL_ANIMATION)
            || enemy->previous.y <= -256 || enemy->previous.y >= 384 * 16) {
            continue;
        }
        uint8_t pattern = enemy->pattern;
        if (enemy->animation_cels > 1) {
            if (enemy->frames_per_cel == 0) {
                m_Enemies.failed = true;
                return FAIL("Enemy animation division by zero");
            }
            if (enemy->age % enemy->frames_per_cel == 0) {
                enemy->cel++;
                if (enemy->cel >= enemy->animation_cels) {
                    enemy->cel = 0;
                }
            }
            pattern += enemy->cel;
        }
        const int16_t left = Math16_ToPixel(enemy->current.x) + 16;
        const int16_t top = M_PhysicalY(enemy->current.y, scroll_active);
        if (left <= 0 || left >= 416 || enemy->current.y <= -256
            || enemy->current.y >= 384 * 16) {
            continue;
        }
        const BFNT_PATTERN_IMAGE image = patterns[pattern];
        if (image.bank == nullptr || image.bank->bytes == nullptr
            || image.image >= image.bank->count) {
            m_Enemies.failed = true;
            return FAIL("Unregistered enemy pattern %u", pattern);
        }
        if (enemy->damaged == 0) {
            Draw_PackedPattern(image.bank, image.image, left, top, true);
        } else {
            Draw_PackedPatternMask(
                image.bank, image.image, left, top, 0, 15, true);
            enemy->damaged = 0;
        }
    }
    return OK;
}

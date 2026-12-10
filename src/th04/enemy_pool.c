#include "th04/enemy_pool.h"

#include "th04/audio.h"
#include "th04/background.h"
#include "th04/bullet_pool.h"
#include "th04/display/draw.h"
#include "th04/item_pool.h"
#include "th04/performance.h"
#include "th04/score.h"
#include "th04/shot_pool.h"
#include "th04/spark_pool.h"

#include "core/base/assert.h"
#include "core/base/utils.h"
#include "pc98/zun/random.h"

#include <string.h>

#define ENEMY_COUNT 32

typedef enum {
    ENEMY_FREE,
    ENEMY_ALIVE,
    ENEMY_KILLED,
    ENEMY_FIRST_FRAME,
    ENEMY_KILL_ANIMATION = 0x80,
} ENEMY_FLAG;

typedef enum {
    ENEMY_OP_KILL = 0x00,
    ENEMY_OP_MOVE_ANGLE_SPEED = 0x01,
    ENEMY_OP_MOVE_CURRENT = 0x02,
    ENEMY_OP_MOVE_SPEED = 0x03,
    ENEMY_OP_MOVE_TURN = 0x04,
    ENEMY_OP_MOVE_TURN_ACCELERATION = 0x05,
    ENEMY_OP_WAIT = 0x06,
    ENEMY_OP_COSINE_X = 0x07,
    ENEMY_OP_COSINE_Y = 0x08,
    ENEMY_OP_AIM = 0x09,
    ENEMY_OP_ADD_ANGLE = 0x0a,
    ENEMY_OP_SCROLL = 0x0b,
    ENEMY_OP_ADD_SPEED = 0x0c,
    ENEMY_OP_TURN_CURRENT = 0x0d,
    ENEMY_OP_TURN_ACCELERATION_CURRENT = 0x0e,
    ENEMY_OP_ACTIVATE = 0x10,
    ENEMY_OP_RANDOM_ANGLE = 0x11,
    ENEMY_OP_SET_ANGLE_SPEED = 0x12,
    ENEMY_OP_MIRROR_ANGLE_SPEED = 0x13,
    ENEMY_OP_SET_SPEED = 0x14,
    ENEMY_OP_FIRE = 0x20,
    ENEMY_OP_SET_BULLET = 0x21,
    ENEMY_OP_SET_SPAWN = 0x22,
    ENEMY_OP_SET_OFFSET = 0x23,
    ENEMY_OP_SET_BULLET_ANGLE = 0x24,
    ENEMY_OP_ADD_BULLET_ANGLE = 0x25,
    ENEMY_OP_SET_BULLET_SPEED = 0x26,
    ENEMY_OP_ADD_BULLET_SPEED = 0x27,
    ENEMY_OP_SET_GROUP = 0x28,
    ENEMY_OP_SET_COUNT = 0x29,
    ENEMY_OP_SET_BULLET_PATTERN = 0x2a,
    ENEMY_OP_AUTOFIRE_ON = 0x2b,
    ENEMY_OP_SET_INTERVAL = 0x2c,
    ENEMY_OP_RANDOM_BULLET_ANGLE = 0x2d,
    ENEMY_OP_AUTOFIRE_OFF = 0x2e,
    ENEMY_OP_SET_SPREAD = 0x30,
    ENEMY_OP_LOOP_ABSOLUTE = 0x80,
    ENEMY_OP_LOOP_BACK = 0x81,
    ENEMY_OP_CLIP_X = 0x82,
    ENEMY_OP_CLIP_Y = 0x83,
    ENEMY_OP_CLIP_BOTH = 0x84,
    ENEMY_OP_ANIMATION = 0x85,
    ENEMY_OP_SOUND = 0x86,
    ENEMY_OP_SET_PATTERN = 0x87,
    ENEMY_OP_DISABLE_DAMAGE = 0x88,
    ENEMY_OP_ENABLE_DAMAGE = 0x89,
    ENEMY_OP_SET_POSITION = 0x8a,
    ENEMY_OP_ADD_POSITION = 0x8b,
    ENEMY_OP_DISABLE_COLLISION = 0x8c,
    ENEMY_OP_ENABLE_COLLISION = 0x8d,
    ENEMY_OP_ADD_PATTERN = 0x8e,
    ENEMY_OP_SET_TILE = 0x8f,
} ENEMY_OP;

typedef struct {
    uint8_t flag;
    uint8_t age;
    MATH16_VECTOR current;
    MATH16_VECTOR previous;
    MATH16_VECTOR velocity;
    uint8_t pattern;
    int8_t unused1;
    int16_t hp;
    int16_t unused2;
    int16_t score;
    uint16_t script;
    int16_t ip;
    uint8_t instruction_frame;
    uint8_t loop;
    int16_t speed;
    uint8_t angle;
    uint8_t angle_delta;
    uint8_t clip_x;
    uint8_t clip_y;
    int8_t unused3;
    uint8_t item;
    uint8_t damaged;
    uint8_t animation_cels;
    uint8_t frames_per_cel;
    uint8_t cel;
    uint8_t can_be_damaged;
    uint8_t autofire;
    uint8_t collision;
    uint8_t left_half;
    BULLET_TEMPLATE bullet;
    uint8_t autofire_frame;
    uint8_t autofire_interval;
} ENEMY;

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
    int16_t current;
    uint8_t script_count;
    uint8_t rank;
    bool begun;
    bool failed;
} m_Enemies;

const ENEMY_POOL *const g_EnemyPool = &m_Enemies.view;

static const uint8_t m_Lengths[256] = {
    [ENEMY_OP_KILL] = 1,
    [ENEMY_OP_MOVE_ANGLE_SPEED] = 4,
    [ENEMY_OP_MOVE_CURRENT] = 2,
    [ENEMY_OP_MOVE_SPEED] = 3,
    [ENEMY_OP_MOVE_TURN] = 5,
    [ENEMY_OP_MOVE_TURN_ACCELERATION] = 7,
    [ENEMY_OP_WAIT] = 2,
    [ENEMY_OP_COSINE_X] = 5,
    [ENEMY_OP_COSINE_Y] = 5,
    [ENEMY_OP_AIM] = 3,
    [ENEMY_OP_ADD_ANGLE] = 2,
    [ENEMY_OP_SCROLL] = 2,
    [ENEMY_OP_ADD_SPEED] = 2,
    [ENEMY_OP_TURN_CURRENT] = 2,
    [ENEMY_OP_TURN_ACCELERATION_CURRENT] = 4,
    [ENEMY_OP_ACTIVATE] = 6,
    [ENEMY_OP_RANDOM_ANGLE] = 1,
    [ENEMY_OP_SET_ANGLE_SPEED] = 3,
    [ENEMY_OP_MIRROR_ANGLE_SPEED] = 3,
    [ENEMY_OP_SET_SPEED] = 2,
    [ENEMY_OP_FIRE] = 1,
    [ENEMY_OP_SET_BULLET] = 11,
    [ENEMY_OP_SET_SPAWN] = 2,
    [ENEMY_OP_SET_OFFSET] = 5,
    [ENEMY_OP_SET_BULLET_ANGLE] = 2,
    [ENEMY_OP_ADD_BULLET_ANGLE] = 2,
    [ENEMY_OP_SET_BULLET_SPEED] = 2,
    [ENEMY_OP_ADD_BULLET_SPEED] = 2,
    [ENEMY_OP_SET_GROUP] = 2,
    [ENEMY_OP_SET_COUNT] = 2,
    [ENEMY_OP_SET_BULLET_PATTERN] = 2,
    [ENEMY_OP_AUTOFIRE_ON] = 1,
    [ENEMY_OP_SET_INTERVAL] = 2,
    [ENEMY_OP_RANDOM_BULLET_ANGLE] = 1,
    [ENEMY_OP_AUTOFIRE_OFF] = 1,
    [ENEMY_OP_SET_SPREAD] = 2,
    [ENEMY_OP_LOOP_ABSOLUTE] = 3,
    [ENEMY_OP_LOOP_BACK] = 3,
    [ENEMY_OP_CLIP_X] = 1,
    [ENEMY_OP_CLIP_Y] = 1,
    [ENEMY_OP_CLIP_BOTH] = 1,
    [ENEMY_OP_ANIMATION] = 3,
    [ENEMY_OP_SOUND] = 2,
    [ENEMY_OP_SET_PATTERN] = 2,
    [ENEMY_OP_DISABLE_DAMAGE] = 1,
    [ENEMY_OP_ENABLE_DAMAGE] = 1,
    [ENEMY_OP_SET_POSITION] = 5,
    [ENEMY_OP_ADD_POSITION] = 5,
    [ENEMY_OP_DISABLE_COLLISION] = 1,
    [ENEMY_OP_ENABLE_COLLISION] = 1,
    [ENEMY_OP_ADD_PATTERN] = 2,
    [ENEMY_OP_SET_TILE] = 2,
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
    if ((enemy->clip_x != 0 && (uint16_t)(enemy->current.x + 256) >= 416 * 16)
        || (enemy->clip_y != 0
            && (uint16_t)(enemy->current.y + 256) >= 400 * 16)) {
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

static RESULT M_Fire(
    const ENEMY *const enemy, const bool full, const MATH16_VECTOR player,
    bool *const player_hit)
{
    BULLET_TEMPLATE value = full ? enemy->bullet : g_BulletPool->template;
    if (!full) {
        value.spawn_type = enemy->bullet.spawn_type;
        value.pattern = enemy->bullet.pattern;
        value.group = enemy->bullet.group;
        value.angle = enemy->bullet.angle;
        value.speed = enemy->bullet.speed;
        value.count = enemy->bullet.count;
        value.delta = enemy->bullet.delta;
    }
    value.origin.x = Math16_Wrap(enemy->bullet.origin.x + enemy->current.x);
    value.origin.y = Math16_Wrap(enemy->bullet.origin.y + enemy->current.y);
    BulletPool_SetTemplate(&value);
    BulletPool_TuneTemplate();
    return BulletPool_Add(player, false, false, player_hit);
}

static uint8_t M_Interval(const uint8_t frames)
{
    int16_t value = frames;
    const uint8_t performance = Performance_GetValue();
    if (performance > 16) {
        value = Math16_Wrap((performance - 16) * frames) / 32;
        value = Math16_Wrap(frames - value);
        if (value < 16) {
            value = 16;
        }
    } else if (performance < 16) {
        value = Math16_Wrap((16 - performance) * frames) / 32;
        value = Math16_Wrap(frames + value);
        if (value >= 256) {
            value = 255;
        }
    }
    return m_Enemies.rank == 0 ? 255 : (uint8_t)value;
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
        const uint8_t length = m_Lengths[op];
        FAIL_IF(length == 0, "Unknown enemy opcode 0x%02x", op);
        FAIL_IF(
            (size_t)ip + length > script->size, "Truncated enemy instruction");
        uint8_t duration = 0;
        bool timed = false;
        switch (op) {
        case ENEMY_OP_KILL:
            enemy->flag = ENEMY_KILLED;
            return OK;
        case ENEMY_OP_MOVE_ANGLE_SPEED:
            if (enemy->instruction_frame == 0) {
                enemy->speed = code[2];
                enemy->angle = code[1];
                M_Velocity(enemy);
            }
            if (M_MoveAndClip(enemy)) {
                return OK;
            }
            duration = code[3];
            timed = true;
            break;
        case ENEMY_OP_MOVE_CURRENT:
            if (enemy->instruction_frame == 0) {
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
        case ENEMY_OP_MOVE_TURN_ACCELERATION:
            if (enemy->instruction_frame == 0) {
                enemy->angle = code[1];
                enemy->angle_delta = code[3];
                enemy->speed = code[2];
            }
            M_Velocity(enemy);
            if (op == ENEMY_OP_MOVE_TURN_ACCELERATION) {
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
        case ENEMY_OP_TURN_ACCELERATION_CURRENT:
            M_Velocity(enemy);
            if (op == ENEMY_OP_TURN_ACCELERATION_CURRENT) {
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
        case ENEMY_OP_COSINE_X:
        case ENEMY_OP_COSINE_Y:
            if (enemy->instruction_frame == 0) {
                enemy->angle = 0;
                enemy->angle_delta = code[2];
            }
            enemy->velocity.x = Math16_PolarX(0, code[1], enemy->angle);
            enemy->velocity.y = (int8_t)code[3];
            if (op == ENEMY_OP_COSINE_Y) {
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
            enemy->angle =
                (uint8_t)(code[1]
                          + Math16_AngleAbs32(
                              Math16_Wrap(player.y - enemy->current.y),
                              Math16_Wrap(player.x - enemy->current.x)));
            enemy->speed = code[2];
            M_Velocity(enemy);
            break;
        case ENEMY_OP_ADD_ANGLE:
            enemy->angle += code[1];
            M_Velocity(enemy);
            break;
        case ENEMY_OP_ADD_SPEED:
            enemy->speed = Math16_Wrap(enemy->speed + (int8_t)code[1]);
            M_Velocity(enemy);
            break;
        case ENEMY_OP_RANDOM_ANGLE:
            enemy->angle = (uint8_t)Random_RingU16();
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
        case ENEMY_OP_FIRE:
            MUST(M_Fire(enemy, false, player, player_hit));
            break;
        case ENEMY_OP_SET_BULLET:
            enemy->autofire = 0;
            enemy->bullet.spawn_type = code[1];
            enemy->bullet.origin.x = M_Word(code + 2);
            enemy->bullet.origin.y = M_Word(code + 4);
            enemy->bullet.group = code[6];
            enemy->bullet.angle = code[7];
            enemy->bullet.speed = code[8];
            enemy->bullet.pattern = code[9];
            enemy->bullet.count = code[10];
            break;
        case ENEMY_OP_SET_SPAWN:
            enemy->bullet.spawn_type = code[1];
            break;
        case ENEMY_OP_SET_OFFSET:
            if (enemy->instruction_frame == 0) {
                enemy->previous = enemy->current;
            }
            enemy->bullet.origin.x = M_Word(code + 1);
            enemy->bullet.origin.y = M_Word(code + 3);
            break;
        case ENEMY_OP_SET_BULLET_ANGLE:
            enemy->bullet.angle = code[1];
            break;
        case ENEMY_OP_ADD_BULLET_ANGLE:
            enemy->bullet.angle += code[1];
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
        case ENEMY_OP_SET_COUNT:
            enemy->bullet.count = code[1];
            break;
        case ENEMY_OP_SET_BULLET_PATTERN:
            enemy->bullet.pattern = code[1];
            break;
        case ENEMY_OP_AUTOFIRE_ON:
            enemy->autofire = 1;
            break;
        case ENEMY_OP_SET_INTERVAL:
            enemy->autofire_interval = M_Interval(code[1]);
            break;
        case ENEMY_OP_RANDOM_BULLET_ANGLE:
            enemy->bullet.angle = (uint8_t)Random_RingU16();
            break;
        case ENEMY_OP_AUTOFIRE_OFF:
            enemy->autofire = 0;
            break;
        case ENEMY_OP_SET_SPREAD:
            enemy->bullet.delta = code[1];
            break;
        case ENEMY_OP_ACTIVATE:
            enemy->flag = ENEMY_ALIVE;
            enemy->pattern = code[1];
            enemy->hp = M_Word(code + 2);
            enemy->score = M_Word(code + 4);
            enemy->can_be_damaged = 1;
            enemy->collision = 1;
            break;
        case ENEMY_OP_CLIP_X:
            enemy->clip_x = 1;
            break;
        case ENEMY_OP_CLIP_Y:
            enemy->clip_y = 1;
            break;
        case ENEMY_OP_CLIP_BOTH:
            enemy->clip_x = 1;
            enemy->clip_y = 1;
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
        case ENEMY_OP_DISABLE_DAMAGE:
            enemy->can_be_damaged = 0;
            enemy->autofire = 0;
            break;
        case ENEMY_OP_ENABLE_DAMAGE:
            enemy->can_be_damaged = 1;
            enemy->autofire = m_Enemies.rank == 3;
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
        case ENEMY_OP_DISABLE_COLLISION:
            enemy->collision = 0;
            break;
        case ENEMY_OP_ENABLE_COLLISION:
            enemy->collision = 1;
            break;
        case ENEMY_OP_ADD_PATTERN:
            enemy->pattern += code[1];
            break;
        case ENEMY_OP_SET_TILE:
            MUST(Background_SetTileVram(enemy->current, code[1]));
            break;
        case ENEMY_OP_LOOP_ABSOLUTE:
        case ENEMY_OP_LOOP_BACK:
            if (enemy->loop >= code[2]) {
                enemy->loop = 0;
                break;
            }
            enemy->loop++;
            enemy->ip = op == ENEMY_OP_LOOP_ABSOLUTE
                ? code[1]
                : Math16_Wrap(enemy->ip - code[1]);
            continue;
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
    ItemPool_Add(
        enemy->current,
        enemy->item == 0xff ? ITEM_NEXT_DROP : (ITEM_KIND)enemy->item);
    Audio_PlayEffect(AUDIO_EFFECT_PATTERN_FIRE);
    Score_Add((uint16_t)enemy->score);
    SparkPool_AddRandom(enemy->current, 64, 8);
    m_Enemies.view.gone++;
    m_Enemies.view.killed++;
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
    m_Enemies.current = -1;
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
    const uint8_t script, MATH16_VECTOR origin, const uint8_t item)
{
    ASSERT(
        m_Enemies.begun && !m_Enemies.failed
        && script < m_Enemies.script_count);
    ASSERT(item <= 6 || item == 0xff);
    for (size_t i = 0; i < ENEMY_COUNT; i++) {
        ENEMY *const enemy = &m_Enemies.slots[i];
        if (enemy->flag != ENEMY_FREE) {
            continue;
        }
        enemy->flag = ENEMY_FIRST_FRAME;
        enemy->instruction_frame = 0;
        enemy->loop = 0;
        enemy->age = 0;
        enemy->ip = 0;
        enemy->script = m_Enemies.scripts[script].offset;
        if (origin.x == 999 * 16) {
            origin.x = Random_RingU16() % (384 * 16);
        }
        if (origin.y == 999 * 16) {
            origin.y = Random_RingU16() % (368 * 16);
        }
        enemy->current = origin;
        enemy->item = item;
        enemy->damaged = 0;
        enemy->autofire = m_Enemies.rank == 3;
        enemy->clip_x = 0;
        enemy->clip_y = 0;
        enemy->animation_cels = 1;
        enemy->frames_per_cel = 4;
        enemy->cel = 0;
        enemy->can_be_damaged = 0;
        enemy->collision = 0;
        enemy->left_half = origin.x < 192 * 16;
        enemy->autofire_frame = (uint8_t)Random_RingU16();
        enemy->autofire_interval = 128;
        enemy->bullet.group = BULLET_FORCE_AIMED;
        enemy->bullet.spawn_type = BULLET_PELLET;
        enemy->bullet.speed = 42;
        enemy->bullet.origin.x = 0;
        enemy->bullet.origin.y = 0;
        return;
    }
}

RESULT EnemyPool_Update(
    const MATH16_VECTOR player, const bool bombing, const uint16_t frame,
    MATH16_VECTOR *const homing, bool *const player_hit)
{
    ASSERT(m_Enemies.begun && !m_Enemies.failed);
    homing->x = homing->y = -15984;
    for (size_t i = 0; i < ENEMY_COUNT; i++) {
        ENEMY *const enemy = &m_Enemies.slots[i];
        if (enemy->flag == ENEMY_FREE) {
            continue;
        }
        if (enemy->flag == ENEMY_KILLED) {
            enemy->flag = ENEMY_FREE;
            continue;
        }
        m_Enemies.current = i;
        if (enemy->flag >= ENEMY_KILL_ANIMATION) {
            M_Move(enemy);
            enemy->flag++;
            enemy->pattern =
                (uint8_t)(((int16_t)enemy->flag - ENEMY_KILL_ANIMATION) / 4
                          + 4);
            if (enemy->pattern >= 12) {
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
            if (enemy->current.y > homing->y && enemy->current.y <= player.y) {
                *homing = enemy->current;
            }
            const uint8_t damage = (uint8_t)ShotPool_Hit(
                enemy->current, (MATH16_VECTOR) { 256, 192 }, false, bombing,
                frame);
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
            if (enemy->autofire_frame >= enemy->autofire_interval
                && enemy->current.y < 304 * 16
                && !(
                    (uint16_t)(enemy->current.x - player.x + 768) < 1536
                    && (uint16_t)(enemy->current.y - player.y + 768) < 1536)) {
                enemy->autofire_frame = 0;
                const RESULT fire_result =
                    M_Fire(enemy, true, player, player_hit);
                if (!IS_OK(fire_result)) {
                    m_Enemies.failed = true;
                    return fire_result;
                }
            }
        }
        enemy->age++;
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

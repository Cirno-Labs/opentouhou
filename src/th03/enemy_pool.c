#include "th03/enemy_pool.h"

#include "th03/audio.h"
#include "th03/collision.h"
#include "th03/display/draw.h"

#include "core/base/assert.h"
#include "pc98/zun/random.h"

#include <string.h>

#define ENEMY_COUNT 40

typedef enum {
    ENEMY_FREE,
    ENEMY_SPAWNED = 1,
    ENEMY_WAITING = 3,
} ENEMY_STATE;

typedef struct {
    MATH16_VECTOR center;
    MATH16_VECTOR velocity;
    uint16_t angle;
    uint16_t script_ip;
    uint16_t instruction_frame;
    int8_t angle_speed;
    uint8_t state;
    uint8_t age;
    uint8_t size;
    uint8_t hp;
    uint8_t player;
    uint8_t formation;
    uint8_t formation_index;
    uint8_t speed;
    uint8_t position_flags;
    uint8_t chain;
} ENEMY;

typedef struct {
    MATH16_VECTOR center;
    uint8_t formation_index;
} ENEMY_TARGET;

typedef struct {
    const FORMATIONS *formations;
    ENEMY slots[ENEMY_COUNT];
    uint8_t formation_types[256];
    uint8_t formation_directions[256];
    uint8_t cursors[2];
    uint8_t alive[2];
    uint8_t speed;
    // The formation marker that CPU aiming and character targeting share.
    uint8_t target_formation;
} ENEMY_POOL;

static ENEMY_POOL m_Enemies;

// clang-format off
static const MATH16_VECTOR m_DrawSources[4] = {
    { 48, 0 },
    { 96, 16 },
    { 272, 0 },
    { 192, 48 },
};

static const MATH16_VECTOR m_DrawExplosions[4][4] = {
    { { 256, 48 }, { 288, 48 }, { 256, 80 }, { 288, 80 } },
    { { 320, 0 }, { 320, 48 }, { 320, 96 }, { 368, 128 } },
    { { 368, 0 }, { 368, 64 }, { 432, 0 }, { 432, 64 } },
    { { 0, 112 }, { 80, 112 }, { 160, 112 }, { 240, 112 } },
};
// clang-format on

static uint8_t M_InstructionSize(const uint8_t opcode)
{
    switch (opcode) {
    case 0:
    case 0x82:
    case 0x83:
        return 1;
    case 3:
    case 6:
        return 2;
    case 7:
        return 3;
    case 1:
    case 8:
    case 9:
        return 4;
    case 2:
    case 4:
    case 5:
        return 5;
    case 10:
        return 7;
    case 0x10:
        return 14;
    default:
        return 0;
    }
}

static RESULT M_Validate(const ENEMY_SCRIPT *const script)
{
    for (uint16_t ip = 0; ip < script->size;) {
        const uint8_t opcode = script->data[ip];
        const uint8_t size = M_InstructionSize(opcode);
        FAIL_IF(size == 0, "Unsupported enemy opcode 0x%02x", opcode);
        FAIL_IF(size > script->size - ip, "Truncated enemy instruction");
        if (opcode == 0) {
            return OK;
        }
        ip += size;
    }
    return FAIL("Enemy script has no STOP instruction");
}

static int16_t M_SignedByte(const uint8_t value)
{
    return value < 128 ? value : (int16_t)value - 256;
}

static int16_t M_Tune(const int16_t velocity)
{
    return Math16_Wrap(m_Enemies.speed * velocity) / 9
        + Math16_Wrap(2 * velocity) / 3;
}

static bool M_Move(ENEMY *const enemy)
{
    const int16_t dx = M_Tune(enemy->velocity.x);
    enemy->center.x = Math16_Wrap(
        enemy->center.x + ((enemy->position_flags & 0x80) != 0 ? dx : -dx));
    if ((enemy->position_flags & 1) != 0
        && (enemy->center.x <= -512 || enemy->center.x >= 5120)) {
        enemy->state = ENEMY_FREE;
        return true;
    }
    enemy->center.y = Math16_Wrap(enemy->center.y + M_Tune(enemy->velocity.y));
    if ((enemy->position_flags & 2) != 0 && enemy->center.y >= 6400) {
        enemy->state = ENEMY_FREE;
        return true;
    }
    return false;
}

static void M_Velocity(ENEMY *const enemy)
{
    enemy->velocity = Math16_Vector(enemy->speed, enemy->angle >> 8);
}

static void M_Turn(ENEMY *const enemy)
{
    int16_t step = Math16_Wrap(enemy->angle_speed * 512) / 3;
    step = Math16_Wrap(step + Math16_Wrap(m_Enemies.speed * step) / 9);
    enemy->angle = (uint16_t)(enemy->angle + step);
}

static bool M_Run(ENEMY *const enemy, const MATH16_VECTOR player)
{
    const ENEMY_SCRIPT *const script =
        &m_Enemies.formations->items[enemy->formation]
             .scripts[enemy->formation_index];
    while (true) {
        const uint8_t *const op = script->data + enemy->script_ip;
        const uint8_t size = M_InstructionSize(op[0]);
        uint8_t duration;
        switch (op[0]) {
        case 0:
            enemy->state = ENEMY_FREE;
            return true;
        case 1:
        case 8:
        case 9:
            if (enemy->instruction_frame == 0) {
                enemy->speed = op[2];
                enemy->angle = (uint16_t)(op[1] << 8);
                M_Velocity(enemy);
            }
            if (M_Move(enemy)) {
                return true;
            }
            const bool in_row = op[0] == 8 && enemy->center.y >= player.y - 512
                && enemy->center.y <= player.y + 512;
            const bool in_column = op[0] == 9
                && enemy->center.x >= player.x - 256
                && enemy->center.x <= player.x + 256;
            if (in_row || in_column) {
                enemy->instruction_frame = 0;
                enemy->script_ip += size;
                continue;
            }
            duration = op[3];
            break;
        case 6:
            if (M_Move(enemy)) {
                return true;
            }
            duration = op[1];
            break;
        case 7:
            if (enemy->instruction_frame == 0) {
                enemy->speed = op[1];
                M_Velocity(enemy);
            }
            if (M_Move(enemy)) {
                return true;
            }
            duration = op[2];
            break;
        case 2:
        case 10:
            if (enemy->instruction_frame == 0) {
                enemy->angle = (uint16_t)(op[1] << 8);
                enemy->angle_speed = (int8_t)M_SignedByte(op[3]);
            }
            enemy->speed = op[2];
            M_Velocity(enemy);
            if (op[0] == 10) {
                enemy->velocity.x =
                    Math16_Wrap(enemy->velocity.x + M_SignedByte(op[4]));
                enemy->velocity.y =
                    Math16_Wrap(enemy->velocity.y + M_SignedByte(op[5]));
                duration = op[6];
            } else {
                duration = op[4];
            }
            if (M_Move(enemy)) {
                return true;
            }
            M_Turn(enemy);
            break;
        case 3:
            duration = op[1];
            break;
        case 4:
        case 5:
            if (enemy->instruction_frame == 0) {
                enemy->angle = 0;
                enemy->angle_speed = (int8_t)M_SignedByte(op[2]);
            }
            enemy->velocity.x = Math16_PolarX(0, op[1], enemy->angle >> 8);
            enemy->velocity.y = M_SignedByte(op[3]);
            if (op[0] == 5) {
                const int16_t swap = enemy->velocity.x;
                enemy->velocity.x = enemy->velocity.y;
                enemy->velocity.y = swap;
            }
            if (M_Move(enemy)) {
                return true;
            }
            M_Turn(enemy);
            duration = op[4];
            break;
        case 0x10:
            enemy->state = ENEMY_SPAWNED;
            enemy->center.x = M_SignedByte(op[1]) * 128;
            if ((enemy->position_flags & 0x80) == 0) {
                enemy->center.x = Math16_Wrap(4608 - enemy->center.x);
            }
            enemy->center.y = M_SignedByte(op[2]) * 128;
            enemy->size = (uint8_t)(op[3 + m_Enemies.speed] * 16);
            enemy->hp = op[7 + m_Enemies.speed];
            enemy->position_flags |=
                (op[11] != 0 ? 1 : 0) | (op[12] != 0 ? 2 : 0);
            enemy->script_ip += size;
            continue;
        case 0x82:
        case 0x83:
            enemy->position_flags |= op[0] == 0x82 ? 1 : 2;
            enemy->script_ip += size;
            continue;
        default:
            ASSERT(false);
            return true;
        }
        // Round the two divisions independently.
        const int16_t threshold =
            (duration / 2) * 3 - (m_Enemies.speed * duration) / 6;
        if (threshold <= enemy->instruction_frame) {
            enemy->instruction_frame = 0;
            enemy->script_ip += size;
        } else {
            enemy->instruction_frame++;
        }
        return false;
    }
}

static void M_Spawn(const uint8_t player, const uint8_t cursor)
{
    const uint8_t type = m_Enemies.formation_types[cursor];
    const FORMATION *const formation = &m_Enemies.formations->items[type];
    for (uint8_t i = 0; i < formation->count; i++) {
        for (size_t slot = 0; slot < ENEMY_COUNT; slot++) {
            ENEMY *const enemy = &m_Enemies.slots[slot];
            if (enemy->state != ENEMY_FREE) {
                continue;
            }
            enemy->state = ENEMY_WAITING;
            enemy->script_ip = 0;
            enemy->instruction_frame = 0;
            enemy->player = player;
            enemy->formation = type;
            enemy->formation_index = i;
            enemy->position_flags = m_Enemies.formation_directions[cursor];
            break;
        }
    }
}

static ENEMY_TARGET M_FindTarget(const uint8_t player)
{
    ASSERT(player < 2);
    const ENEMY *selected = nullptr;
    ENEMY_TARGET target = { .center = { 2304, 4800 }, .formation_index = 255 };
    for (size_t i = 0; i < ENEMY_COUNT; i++) {
        const ENEMY *const enemy = &m_Enemies.slots[i];
        if (enemy->state != ENEMY_SPAWNED || enemy->player != player
            || enemy->center.x < 0 || enemy->center.x > 4608
            || enemy->center.y < 0 || enemy->center.y > 6144
            || enemy->formation_index >= target.formation_index) {
            continue;
        }
        selected = enemy;
        target.formation_index = enemy->formation_index;
        if (target.formation_index == 0) {
            break;
        }
    }
    if (selected != nullptr) {
        const MATH16_VECTOR aim = {
            Math16_Wrap(selected->center.x - 256),
            Math16_Wrap(selected->center.y + 1760),
        };
        if (aim.x > 0 && aim.x < 4608 && aim.y > 0 && aim.y < 6144) {
            target.center = aim;
        }
    }
    return target;
}

MATH16_VECTOR EnemyPool_SelectTarget(
    const uint8_t player, const MATH16_VECTOR *const boss)
{
    if (boss != nullptr) {
        m_Enemies.target_formation = 254;
        return *boss;
    }
    const ENEMY_TARGET target = M_FindTarget(player);
    m_Enemies.target_formation = target.formation_index;
    return target.center;
}

uint8_t EnemyPool_TakeFormation(void)
{
    const uint8_t formation = m_Enemies.target_formation;
    m_Enemies.target_formation = 0;
    return formation;
}

RESULT EnemyPool_Begin(const FORMATIONS *const formations)
{
    memset(&m_Enemies, 0, sizeof(m_Enemies));
    FAIL_IF(
        formations->count < 2, "Enemy formations need at least two entries");
    for (uint8_t i = 0; i < formations->count; i++) {
        for (uint8_t j = 0; j < formations->items[i].count; j++) {
            MUST(M_Validate(&formations->items[i].scripts[j]));
        }
    }
    m_Enemies.formations = formations;
    return OK;
}

void EnemyPool_BeginRound(const bool retry)
{
    ASSERT(m_Enemies.formations != nullptr);
    uint8_t previous = retry ? 1 : m_Enemies.formations->count;
    for (size_t i = 0; i < 256; i++) {
        uint8_t next;
        do {
            next = Random_U15() % m_Enemies.formations->count;
        } while (next == previous);
        m_Enemies.formation_types[i] = next;
        previous = next;
        m_Enemies.formation_directions[i] = (Random_U15() & 1) != 0 ? 0x80 : 0;
    }
    memset(m_Enemies.cursors, 0, sizeof(m_Enemies.cursors));
    memset(m_Enemies.alive, 0, sizeof(m_Enemies.alive));
    m_Enemies.speed = 0;
    for (size_t i = 0; i < ENEMY_COUNT; i++) {
        m_Enemies.slots[i].state = ENEMY_FREE;
    }
}

void EnemyPool_UpdateFormations(
    const uint8_t round_speed, const bool intro_active)
{
    ASSERT(round_speed <= 127);
    if (intro_active) {
        return;
    }
    for (uint8_t player = 0; player < 2; player++) {
        if (m_Enemies.alive[player] == 0) {
            m_Enemies.speed = round_speed / 32;
            const uint8_t cursor = m_Enemies.cursors[player];
            M_Spawn(player, cursor);
            m_Enemies.cursors[player]++;
        }
    }
}

void EnemyPool_UpdateScripts(const MATH16_VECTOR player_centers[2])
{
    memset(m_Enemies.alive, 0, sizeof(m_Enemies.alive));
    for (size_t i = 0; i < ENEMY_COUNT; i++) {
        ENEMY *const enemy = &m_Enemies.slots[i];
        if (enemy->state == ENEMY_FREE) {
            continue;
        }
        enemy->age++;
        if (enemy->state >= 9) {
            if (enemy->age == 10) {
                enemy->state = 10;
                Audio_PlayEffect(AUDIO_EFFECT_PATTERN_FIRE);
            } else if (enemy->age == 32) {
                enemy->state = 9;
            } else if (enemy->age >= 36) {
                enemy->state = ENEMY_FREE;
            }
            continue;
        }
        if (!M_Run(enemy, player_centers[enemy->player])) {
            m_Enemies.alive[enemy->player]++;
            if (enemy->state == ENEMY_SPAWNED) {
                const uint16_t tiles = enemy->size * 3 / 16;
                Collision_MarkRectangle(
                    enemy->player, enemy->center, tiles, tiles);
            }
        }
    }
}

bool EnemyPool_IsHittable(const uint8_t index)
{
    ASSERT(index < ENEMY_COUNT);
    const ENEMY *const enemy = &m_Enemies.slots[index];
    return enemy->state == ENEMY_SPAWNED && enemy->center.y > 0;
}

bool EnemyPool_Damage(const uint8_t index, const bool one_hit)
{
    ASSERT(index < ENEMY_COUNT);
    ENEMY *const enemy = &m_Enemies.slots[index];
    if (enemy->hp == 0 || one_hit) {
        return true;
    }
    enemy->hp--;
    enemy->age = 0;
    return false;
}

void EnemyPool_Explode(const uint8_t index, const uint8_t chain)
{
    ASSERT(index < ENEMY_COUNT);
    ENEMY *const enemy = &m_Enemies.slots[index];
    enemy->hp = 0;
    enemy->state = 9;
    enemy->chain = chain;
    enemy->age = 0;
}

void EnemyPool_AdvanceExplosion(const uint8_t index)
{
    ASSERT(index < ENEMY_COUNT);
    ASSERT(m_Enemies.slots[index].state >= 10);
    m_Enemies.slots[index].state++;
}

ENEMY_SLOT EnemyPool_GetSlot(const uint8_t index)
{
    ASSERT(index < ENEMY_COUNT);
    const ENEMY *const enemy = &m_Enemies.slots[index];
    return (ENEMY_SLOT) {
        .center = enemy->center,
        .state = enemy->state,
        .age = enemy->age,
        .size = enemy->size,
        .player = enemy->player,
        .chain = enemy->chain,
    };
}

void EnemyPool_Draw(
    const PI_IMAGE *const picture, const int16_t foreground_shift[2])
{
    ASSERT(picture->width == 640 && picture->height == 192);
    for (size_t i = 0; i < ENEMY_COUNT; i++) {
        const ENEMY *const enemy = &m_Enemies.slots[i];
        if (enemy->state == ENEMY_FREE || enemy->state == ENEMY_WAITING) {
            continue;
        }
        ASSERT(enemy->size >= 16 && enemy->size <= 64);
        MATH16_VECTOR origin = m_DrawSources[enemy->size / 16 - 1];
        origin.x -= enemy->hp * enemy->size;
        uint8_t size = enemy->size;
        if (enemy->state >= 9) {
            const uint8_t cel = enemy->age < 10 //
                ? 0
                : enemy->age < 32 //
                    ? 1 + ((enemy->age / 4) & 1)
                    : 3;
            origin = m_DrawExplosions[enemy->size / 16 - 1][cel];
            size += 16;
        }
        const SPRITE_VIEW sprite = {
            .pixels = picture->pixels + origin.y * 640 + origin.x,
            .width = size,
            .height = size / 2,
            .stride = 1280,
        };
        const CLIP clip = {
            enemy->player * 320,
            0,
            enemy->player * 320 + 319,
            399,
        };
        Draw_BattleSprite(
            &sprite, &clip,
            16 + enemy->player * 320 + Math16_ToPixel(enemy->center.x)
                + foreground_shift[enemy->player] - size / 2,
            16 + Math16_ToPixel(enemy->center.y) - size / 2, -1, DRAW_REPLACE,
            0xffff);
    }
}

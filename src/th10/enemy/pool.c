#include "th10/enemy/pool.h"

#include "th10/anm.h"
#include "th10/enemy/ecl/file.h"
#include "th10/game_time.h"
#include "th10/session.h"

#include "core/base/assert.h"
#include "core/base/memory.h"
#include "core/math/x87.h"
#include "stg/angle.h"
#include "stg/chain.h"

#include <math.h>
#include <string.h>

#define M_CALC_PRIORITY 18
#define M_FIELD_HALF_WIDTH 192.0f
#define M_FIELD_HEIGHT 448.0f
#define M_FACING_SPEED 0.1f
#define M_INVULNERABLE_FRAMES 2

// The steps from the first turning script to the one of each turn.
enum {
    M_TURN_FROM_LEFT_TO_STILL = 3,
    M_TURN_TO_LEFT = 1,
    M_TURN_TO_RIGHT = 2,
    M_TURN_FROM_RIGHT_TO_STILL = 4,
};

static ENEMY_POOL m_Pool;
const ENEMY_POOL *const g_EnemyPool = &m_Pool;

static CHAIN_ELEM m_CalcElem;

static void M_SnapToHundredths(VEC3 *const pos)
{
    pos->x = floorf(pos->x * 100.0f) * 0.01f;
    pos->y = floorf(pos->y * 100.0f) * 0.01f;
}

// Sets the velocity from the angle and speed, or turns the orbit.
static void M_Steer(ENEMY_MOTION *const motion)
{
    if (!motion->orbit) {
        X87_SinCosScale(
            motion->angle, motion->speed, &motion->velocity.x,
            &motion->velocity.y);
        motion->velocity.z = 0.0f;
        return;
    }
    motion->radius += motion->radius_step;
    motion->angle = Angle_AddNormalize(motion->speed, motion->angle);
}

// Steps the heading of motion, then sets its velocity from the path or
// steers it.
static void M_Move(
    ENEMY_MOTION *const motion, ANM_INTERP_FLOAT *const heading,
    ANM_INTERP_FLOAT *const path, const float speed)
{
    if (heading->end_time != 0) {
        float step[2] = {};
        Anm_StepInterp(heading, 2, step, speed);
        motion->angle = Angle_AddNormalize(step[0], 0.0f);
        motion->speed = step[1];
    }
    if (path->end_time == 0) {
        M_Steer(motion);
        return;
    }
    VEC3 to = {};
    Anm_StepInterp(path, 3, &to.x, speed);
    motion->velocity = Vec3_Sub(to, motion->pos);
}

static void M_Advance(ENEMY_MOTION *const motion)
{
    if (!motion->orbit) {
        motion->pos = Vec3_Add(motion->pos, motion->velocity);
    } else {
        VEC3 offset = {};
        X87_SinCosScale(motion->angle, motion->radius, &offset.x, &offset.y);
        motion->pos = Vec3_Add(offset, motion->velocity);
    }
    M_SnapToHundredths(&motion->pos);
}

// Keeps final within the limit box, and abs where that puts it.
static void M_Limit(ENEMY *const enemy)
{
    VEC3 *const pos = &enemy->final.pos;
    const float reach_x = enemy->limit_size.x * 0.5f;
    if (enemy->limit_center.x - reach_x > pos->x) {
        pos->x = enemy->limit_center.x - reach_x;
    } else if (reach_x + enemy->limit_center.x < pos->x) {
        pos->x = reach_x + enemy->limit_center.x;
    }
    const float reach_y = enemy->limit_size.y * 0.5f;
    if (enemy->limit_center.y - reach_y > pos->y) {
        pos->y = enemy->limit_center.y - reach_y;
    } else if (reach_y + enemy->limit_center.y < pos->y) {
        pos->y = reach_y + enemy->limit_center.y;
    }
    enemy->abs.pos = Vec3_Sub(*pos, enemy->rel.pos);
}

static bool M_IsOutside(const ENEMY *const enemy)
{
    const VEC3 pos = enemy->final.pos;
    const float half_width = enemy->visible_size.x * 0.5f;
    const float half_height = enemy->visible_size.y * 0.5f;
    return half_width + pos.x < -M_FIELD_HALF_WIDTH
        || pos.x - half_width > M_FIELD_HALF_WIDTH || half_height + pos.y < 0.0f
        || pos.y - half_height > M_FIELD_HEIGHT;
}

static int32_t M_TurnStep(const int32_t from, const int32_t to)
{
    switch (from) {
    case -1:
        return to != 0 ? M_TURN_TO_RIGHT : M_TURN_FROM_LEFT_TO_STILL;
    case 0:
        return to != -1 ? M_TURN_TO_RIGHT : M_TURN_TO_LEFT;
    default:
        return to != 0 ? M_TURN_TO_LEFT : M_TURN_FROM_RIGHT_TO_STILL;
    }
}

// Starts the turning script of sprite 0 when the movement turns.
static void M_Face(ENEMY *const enemy)
{
    int32_t facing = 0;
    if (enemy->final.velocity.x < -M_FACING_SPEED) {
        facing = -1;
    } else if (enemy->final.velocity.x > M_FACING_SPEED) {
        facing = 1;
    }
    if (enemy->facing == facing) {
        return;
    }
    const int32_t step = M_TurnStep(enemy->facing, facing);
    enemy->facing = facing;
    ANM_VM *const vm = Anm_Find(enemy->sprites[0]);
    if (vm != nullptr) {
        Anm_ChangeScript(vm, vm->file, enemy->facing_script + step);
    }
}

static void M_MoveSprites(ENEMY *const enemy)
{
    for (int32_t i = 0; i < ENEMY_FOLLOWING_SPRITE_COUNT; i++) {
        ANM_VM *const vm = Anm_Find(enemy->sprites[i]);
        if (vm != nullptr) {
            vm->pos = enemy->final.pos;
        }
    }
}

// Runs a frame of enemy, unless it has run this frame. Returns false when
// the enemy leaves: its script ended, or it left the play area after it
// had been in it.
static bool M_Tick(ENEMY *const enemy)
{
    if (enemy->flags & ENEMY_FLAG_TICKED) {
        return true;
    }
    enemy->flags |= ENEMY_FLAG_TICKED;
    enemy->prev = enemy->final;
    const float speed = GameTime_GetSpeed();
    M_Move(&enemy->abs, &enemy->abs_heading, &enemy->abs_path, speed);
    M_Move(&enemy->rel, &enemy->rel_heading, &enemy->rel_path, speed);
    M_Advance(&enemy->abs);
    M_Advance(&enemy->rel);
    enemy->final.velocity =
        Vec3_Sub(Vec3_Add(enemy->abs.pos, enemy->rel.pos), enemy->final.pos);
    M_Advance(&enemy->final);
    if (enemy->flags & ENEMY_FLAG_LIMITED) {
        M_Limit(enemy);
    }
    if (M_IsOutside(enemy)) {
        if ((enemy->flags & ENEMY_FLAG_SEEN)
            && !(enemy->flags & ENEMY_FLAG_KEEP_OFFSCREEN)) {
            return false;
        }
    } else {
        enemy->flags |= ENEMY_FLAG_SEEN;
    }
    if (EnemyEcl_RunEnemy(enemy) == ECL_RUN_DELETE) {
        return false;
    }
    enemy->flags &= ~(uint32_t)ENEMY_FLAG_HIT;
    if (enemy->flags & ENEMY_FLAG_FACES) {
        M_Face(enemy);
    }
    M_MoveSprites(enemy);
    if (enemy->invulnerable_timer.current > 0) {
        FrameTimer_Advance(&enemy->invulnerable_timer, -1.0f, speed);
    }
    FrameTimer_Tick(&enemy->timer, speed);
    return true;
}

static void M_Free(ENEMY *const enemy)
{
    for (int32_t i = 0; i < ENEMY_SPRITE_COUNT; i++) {
        Anm_Remove(&enemy->sprites[i]);
    }
    for (int32_t i = 0; i < ENEMY_BOSS_COUNT; i++) {
        if (m_Pool.bosses[i] == enemy) {
            m_Pool.bosses[i] = nullptr;
        }
    }
    EnemyEcl_FreeChildren(&enemy->script);
    Mem_Free(enemy);
}

static void M_Unlink(ENEMY *const enemy, ENEMY *const before)
{
    if (before == nullptr) {
        m_Pool.first = enemy->next;
    } else {
        before->next = enemy->next;
    }
    if (m_Pool.last == enemy) {
        m_Pool.last = before;
    }
    m_Pool.count--;
}

static CHAIN_STATUS M_Update(void *const arg)
{
    ENEMY *before = nullptr;
    for (ENEMY *enemy = m_Pool.first; enemy != nullptr;) {
        ENEMY *const next = enemy->next;
        if (!(enemy->flags & ENEMY_FLAG_REMOVED) && M_Tick(enemy)) {
            enemy->flags &= ~(uint32_t)ENEMY_FLAG_TICKED;
            before = enemy;
        } else {
            M_Unlink(enemy, before);
            M_Free(enemy);
        }
        enemy = next;
    }
    FrameTimer_Tick(&m_Pool.frames, GameTime_GetSpeed());
    return CHAIN_CONTINUE;
}

static void M_Deleted(void *const arg)
{
    while (m_Pool.first != nullptr) {
        ENEMY *const enemy = m_Pool.first;
        M_Unlink(enemy, nullptr);
        M_Free(enemy);
    }
    EnemyEcl_Free();
}

RESULT EnemyPool_Register(const int32_t stage)
{
    memset(&m_Pool, 0, sizeof(m_Pool));
    FrameTimer_Reset(&m_Pool.frames);
    MUST(EnemyEcl_Load(stage));
    Chain_InitElem(&m_CalcElem, M_Update, nullptr);
    m_CalcElem.deleted = M_Deleted;
    return Chain_AddCalc(&m_CalcElem, M_CALC_PRIORITY);
}

void EnemyPool_Remove(void)
{
    Chain_Remove(&m_CalcElem);
}

void EnemyPool_AssignBoss(const int32_t index, ENEMY *const enemy)
{
    ASSERT(index >= 0 && index < ENEMY_BOSS_COUNT);
    m_Pool.bosses[index] = enemy;
}

ENEMY *EnemyPool_Spawn(const ENEMY_SPAWN *const spawn, const int32_t sub)
{
    ENEMY *const enemy = Mem_AllocZ(sizeof(*enemy));
    const uint8_t rank = (uint8_t)(1 << g_Session->run.difficulty);
    EnemyEcl_Start(&enemy->script, sub, rank);
    enemy->abs.pos = spawn->pos;
    enemy->life = spawn->life;
    enemy->score = spawn->score;
    enemy->item = spawn->item;
    if (spawn->mirrored) {
        enemy->flags |= ENEMY_FLAG_MIRRORED;
    }
    memcpy(enemy->int_vars, spawn->int_vars, sizeof(enemy->int_vars));
    memcpy(enemy->float_vars, spawn->float_vars, sizeof(enemy->float_vars));
    FrameTimer_Reset(&enemy->timer);
    FrameTimer_Reset(&enemy->invulnerable_timer);
    FrameTimer_Set(&enemy->invulnerable_timer, M_INVULNERABLE_FRAMES);
    M_Tick(enemy);
    if (m_Pool.last == nullptr) {
        m_Pool.first = enemy;
    } else {
        m_Pool.last->next = enemy;
    }
    m_Pool.last = enemy;
    m_Pool.count++;
    m_Pool.spawned++;
    return enemy;
}

void Enemy_ShowSprite(ENEMY *const enemy, const int32_t slot, const bool shown)
{
    ASSERT(slot >= 0 && slot < ENEMY_SPRITE_COUNT);
    ANM_VM *const vm = Anm_Find(enemy->sprites[slot]);
    if (vm == nullptr) {
        return;
    }
    vm->shown = shown;
    if (vm->prev_child != nullptr) {
        return;
    }
    for (ANM_VM *child = vm->next_child; child != nullptr;
         child = child->next_child) {
        child->shown = shown;
    }
}

void Enemy_ShowSprites(ENEMY *const enemy, const bool shown)
{
    for (int32_t i = 0; i < ENEMY_SPRITE_COUNT; i++) {
        Enemy_ShowSprite(enemy, i, shown);
    }
}

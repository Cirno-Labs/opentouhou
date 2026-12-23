#include "th10/enemy/ecl/vars.h"

#include "th10/anm.h"
#include "th10/enemy/pool.h"
#include "th10/player.h"
#include "th10/session.h"

#include "core/base/assert.h"
#include "core/math/common.h"
#include "core/math/x87.h"
#include "stg/random.h"

#include <string.h>

#define M_TYPE_INT 'i'
#define M_TYPE_FLOAT 'f'
#define M_POP -1
#define M_RANK_SPAN 1024

static ECL_STACK *M_Stack(ENEMY *const enemy)
{
    return &enemy->script.active->stack;
}

static bool M_IsVar(const ECL_INSTR *const instr, const int32_t n)
{
    return (instr->param_mask & (1u << n)) != 0;
}

// Returns the word at offset of the frame of the active VM of enemy.
static void *M_FrameWord(ENEMY *const enemy, const int32_t offset)
{
    ECL_STACK *const stack = M_Stack(enemy);
    const int32_t at = stack->base + offset;
    ASSERT(at >= 0 && at + 4 <= ECL_STACK_SIZE);
    return &stack->data[at];
}

static int32_t M_Difficulty(void)
{
    return g_Session->run.difficulty;
}

// Returns where boss 0 is, which must be set.
static VEC3 M_BossPos(void)
{
    const ENEMY *const boss = g_EnemyPool->bosses[0];
    ASSERT(boss != nullptr);
    return boss->final.pos;
}

// Returns the script of the enemy's sprite 0, which must be set: the
// original reads it without a check (0x004121A8).
static int32_t M_SpriteScript(const ENEMY *const enemy)
{
    const ANM_VM *const vm = Anm_Find(enemy->sprites[0]);
    ASSERT(vm != nullptr);
    return vm->script_index;
}

static int32_t M_ReadInt(ENEMY *const enemy, const int32_t var)
{
    switch (var) {
    case ECL_VAR_RANDOM_U32:
        return (int32_t)Random_U32();
    case ECL_VAR_RANDOM_UNIT:
        return X87_Ftol(Random_F32());
    case ECL_VAR_RANDOM_SIGNED:
        return X87_Ftol(Random_F32Signed());
    case ECL_VAR_TIME:
        return enemy->timer.current;
    case ECL_VAR_TIMED_OUT:
        return (enemy->flags & ENEMY_FLAG_TIMED_OUT) != 0;
    case ECL_VAR_I0:
    case ECL_VAR_I1:
    case ECL_VAR_I2:
    case ECL_VAR_I3:
        return enemy->int_vars[var - ECL_VAR_I0];
    case ECL_VAR_F0:
    case ECL_VAR_F1:
    case ECL_VAR_F2:
    case ECL_VAR_F3:
        return X87_Ftol(enemy->float_vars[var - ECL_VAR_F0]);
    case ECL_VAR_LIFE:
        return enemy->life;
    case ECL_VAR_DIFFICULTY:
        return M_Difficulty();
    case ECL_VAR_EASY:
    case ECL_VAR_NORMAL:
    case ECL_VAR_HARD:
    case ECL_VAR_LUNATIC:
        return M_Difficulty() == var - ECL_VAR_EASY;
    case ECL_VAR_ONE:
        return 1;
    case ECL_VAR_RANDOM_ANGLE:
    case ECL_VAR_PLAYER_ANGLE:
    case ECL_VAR_PLAYER_ANGLE_ABS:
    case ECL_VAR_PLAYER_ANGLE_REL:
        return 0;
    case ECL_VAR_SPRITE_VALUE:
        return M_SpriteScript(enemy);
    case ECL_VAR_RANK:
        return g_Session->rank;
    default:
        break;
    }
    // The rest read as their float, truncated.
    float value = 0.0f;
    switch (var) {
    case ECL_VAR_X:
    case ECL_VAR_X_2:
        value = enemy->final.pos.x;
        break;
    case ECL_VAR_Y:
    case ECL_VAR_X_2 + 1:
        value = enemy->final.pos.y;
        break;
    case ECL_VAR_ABS_X:
    case ECL_VAR_X_2 + 2:
        value = enemy->abs.pos.x;
        break;
    case ECL_VAR_ABS_Y:
    case ECL_VAR_X_2 + 3:
        value = enemy->abs.pos.y;
        break;
    case ECL_VAR_REL_X:
    case ECL_VAR_X_2 + 4:
        value = enemy->rel.pos.x;
        break;
    case ECL_VAR_REL_Y:
    case ECL_VAR_REL_Y_2:
        value = enemy->rel.pos.y;
        break;
    case ECL_VAR_ABS_ANGLE:
        value = enemy->abs.angle;
        break;
    case ECL_VAR_REL_ANGLE:
        value = enemy->rel.angle;
        break;
    case ECL_VAR_ABS_SPEED:
        value = enemy->abs.speed;
        break;
    case ECL_VAR_REL_SPEED:
        value = enemy->rel.speed;
        break;
    case ECL_VAR_ABS_RADIUS:
        value = enemy->abs.radius;
        break;
    case ECL_VAR_REL_RADIUS:
        value = enemy->rel.radius;
        break;
    case ECL_VAR_MOVE_ANGLE:
        value = X87_Atan2(enemy->final.velocity.y, enemy->final.velocity.x);
        break;
    case ECL_VAR_BOSS_X:
        value = M_BossPos().x;
        break;
    case ECL_VAR_BOSS_Y:
        value = M_BossPos().y;
        break;
    case ECL_VAR_PLAYER_X:
    case ECL_VAR_PLAYER_X_2:
        value = g_Player->pos.x;
        break;
    case ECL_VAR_PLAYER_Y:
    case ECL_VAR_PLAYER_Y_2:
        value = g_Player->pos.y;
        break;
    default:
        return 0;
    }
    return X87_Ftol(value);
}

static float M_ReadFloat(ENEMY *const enemy, const int32_t var)
{
    switch (var) {
    case ECL_VAR_RANDOM_U32:
        return (float)Random_U32();
    case ECL_VAR_RANDOM_UNIT:
        return Random_F32();
    case ECL_VAR_RANDOM_SIGNED:
        return Random_F32Signed();
    case ECL_VAR_RANDOM_ANGLE:
        return Random_F32Signed() * MATH_PI;
    case ECL_VAR_TIME:
        return enemy->timer.elapsed;
    case ECL_VAR_TIMED_OUT:
    case ECL_VAR_I0:
    case ECL_VAR_I1:
    case ECL_VAR_I2:
    case ECL_VAR_I3:
    case ECL_VAR_LIFE:
    case ECL_VAR_DIFFICULTY:
    case ECL_VAR_EASY:
    case ECL_VAR_NORMAL:
    case ECL_VAR_HARD:
    case ECL_VAR_LUNATIC:
    case ECL_VAR_ONE:
        return (float)M_ReadInt(enemy, var);
    case ECL_VAR_F0:
    case ECL_VAR_F1:
    case ECL_VAR_F2:
    case ECL_VAR_F3:
        return enemy->float_vars[var - ECL_VAR_F0];
    case ECL_VAR_X:
    case ECL_VAR_X_2:
        return enemy->final.pos.x;
    case ECL_VAR_Y:
    case ECL_VAR_X_2 + 1:
        return enemy->final.pos.y;
    case ECL_VAR_ABS_X:
    case ECL_VAR_X_2 + 2:
        return enemy->abs.pos.x;
    case ECL_VAR_ABS_Y:
    case ECL_VAR_X_2 + 3:
        return enemy->abs.pos.y;
    case ECL_VAR_REL_X:
    case ECL_VAR_X_2 + 4:
        return enemy->rel.pos.x;
    case ECL_VAR_REL_Y:
    case ECL_VAR_REL_Y_2:
        return enemy->rel.pos.y;
    case ECL_VAR_ABS_ANGLE:
        return enemy->abs.angle;
    case ECL_VAR_REL_ANGLE:
        return enemy->rel.angle;
    case ECL_VAR_ABS_SPEED:
        return enemy->abs.speed;
    case ECL_VAR_REL_SPEED:
        return enemy->rel.speed;
    case ECL_VAR_ABS_RADIUS:
        return enemy->abs.radius;
    case ECL_VAR_REL_RADIUS:
        return enemy->rel.radius;
    case ECL_VAR_MOVE_ANGLE:
        return X87_Atan2(enemy->final.velocity.y, enemy->final.velocity.x);
    case ECL_VAR_BOSS_X:
        return M_BossPos().x;
    case ECL_VAR_BOSS_Y:
        return M_BossPos().y;
    case ECL_VAR_PLAYER_X:
    case ECL_VAR_PLAYER_X_2:
        return g_Player->pos.x;
    case ECL_VAR_PLAYER_Y:
    case ECL_VAR_PLAYER_Y_2:
        return g_Player->pos.y;
    case ECL_VAR_PLAYER_ANGLE:
        return Player_GetAngleFrom(enemy->final.pos);
    case ECL_VAR_PLAYER_ANGLE_ABS:
        return Player_GetAngleFrom(enemy->abs.pos);
    case ECL_VAR_PLAYER_ANGLE_REL:
        return Player_GetAngleFrom(enemy->rel.pos);
    case ECL_VAR_RANK:
        return (float)g_Session->rank;
    default:
        return 0.0f;
    }
}

int32_t EnemyEcl_GetIntArg(
    ENEMY *const enemy, const ECL_INSTR *const instr, const int32_t n)
{
    ASSERT(n < instr->word_count);
    const int32_t value = instr->args[n].i;
    if (!M_IsVar(instr, n)) {
        return value;
    }
    if (value >= 0) {
        int32_t word = 0;
        memcpy(&word, M_FrameWord(enemy, value), sizeof(word));
        return word;
    }
    if (value != M_POP) {
        return M_ReadInt(enemy, value);
    }
    // Returns n when the stack is empty.
    int32_t word = n;
    EnemyEcl_StackPopInt(enemy->script.active, &word);
    return word;
}

float EnemyEcl_GetFloatArg(
    ENEMY *const enemy, const ECL_INSTR *const instr, const int32_t n)
{
    ASSERT(n < instr->word_count);
    return EnemyEcl_GetFloatOperand(enemy, instr, instr->args[n].f, n);
}

int32_t EnemyEcl_GetIntOperand(
    ENEMY *const enemy, const ECL_INSTR *const instr, int32_t value,
    const int32_t n)
{
    if (!M_IsVar(instr, n)) {
        return value;
    }
    if (value >= 0) {
        int32_t word = 0;
        memcpy(&word, M_FrameWord(enemy, value), sizeof(word));
        return word;
    }
    if (value != M_POP) {
        return M_ReadInt(enemy, value);
    }
    EnemyEcl_StackPopInt(enemy->script.active, &value);
    return value;
}

float EnemyEcl_GetFloatOperand(
    ENEMY *const enemy, const ECL_INSTR *const instr, float value,
    const int32_t n)
{
    if (!M_IsVar(instr, n)) {
        return value;
    }
    if (value >= 0.0f) {
        float word = 0.0f;
        memcpy(&word, M_FrameWord(enemy, X87_Ftol(value)), sizeof(word));
        return word;
    }
    if (value != (float)M_POP) {
        return M_ReadFloat(enemy, X87_Ftol(value));
    }
    EnemyEcl_StackPopFloat(enemy->script.active, &value);
    return value;
}

int32_t *EnemyEcl_GetIntVar(
    ENEMY *const enemy, const ECL_INSTR *const instr, const int32_t n)
{
    ASSERT(n < instr->word_count && M_IsVar(instr, n));
    const int32_t value = instr->args[n].i;
    if (value >= 0) {
        return M_FrameWord(enemy, value);
    }
    ASSERT(value >= ECL_VAR_I0 && value <= ECL_VAR_I3);
    return &enemy->int_vars[value - ECL_VAR_I0];
}

float *EnemyEcl_GetFloatVar(
    ENEMY *const enemy, const ECL_INSTR *const instr, const int32_t n)
{
    ASSERT(n < instr->word_count && M_IsVar(instr, n));
    const float value = instr->args[n].f;
    if (value >= 0.0f) {
        return M_FrameWord(enemy, X87_Ftol(value));
    }
    const int32_t var = X87_Ftol(value);
    ASSERT(var >= ECL_VAR_F0 && var <= ECL_VAR_F3);
    return &enemy->float_vars[var - ECL_VAR_F0];
}

// Pushes the tag word of type, of which only the low byte is set, and
// value, unless the stack has no room for value.
static void M_PushTagged(ECL_VM *const vm, const char type, const void *value)
{
    ECL_STACK *const stack = &vm->stack;
    if (stack->sp + 4 >= ECL_STACK_SIZE) {
        return;
    }
    ASSERT(stack->sp + 8 <= ECL_STACK_SIZE);
    stack->data[stack->sp] = (uint8_t)type;
    stack->sp += 4;
    memcpy(&stack->data[stack->sp], value, 4);
    stack->sp += 4;
}

void EnemyEcl_StackPushInt(ECL_VM *const vm, const int32_t value)
{
    M_PushTagged(vm, M_TYPE_INT, &value);
}

void EnemyEcl_StackPushFloat(ECL_VM *const vm, const float value)
{
    M_PushTagged(vm, M_TYPE_FLOAT, &value);
}

bool EnemyEcl_StackPopWord(ECL_VM *const vm, int32_t *const out)
{
    ECL_STACK *const stack = &vm->stack;
    if (stack->sp - 4 < 0) {
        return false;
    }
    stack->sp -= 4;
    memcpy(out, &stack->data[stack->sp], sizeof(*out));
    return true;
}

void EnemyEcl_StackPushWord(ECL_VM *const vm, const int32_t value)
{
    ECL_STACK *const stack = &vm->stack;
    if (stack->sp + 4 >= ECL_STACK_SIZE) {
        return;
    }
    memcpy(&stack->data[stack->sp], &value, sizeof(value));
    stack->sp += 4;
}

// Pops the word and its tag, and returns the tag, or 0 when the stack is
// empty.
static char M_PopTagged(ECL_VM *const vm, int32_t *const word)
{
    if (!EnemyEcl_StackPopWord(vm, word)) {
        return 0;
    }
    ECL_STACK *const stack = &vm->stack;
    // A word without its tag would read below the stack.
    ASSERT(stack->sp >= 4);
    stack->sp -= 4;
    return (char)stack->data[stack->sp];
}

void EnemyEcl_StackPopInt(ECL_VM *const vm, int32_t *const out)
{
    int32_t word = *out;
    const char type = M_PopTagged(vm, &word);
    if (type == M_TYPE_FLOAT) {
        float value = 0.0f;
        memcpy(&value, &word, sizeof(value));
        word = X87_Ftol(value);
    }
    *out = word;
}

void EnemyEcl_StackPopFloat(ECL_VM *const vm, float *const out)
{
    int32_t word = 0;
    memcpy(&word, out, sizeof(word));
    const char type = M_PopTagged(vm, &word);
    if (type == M_TYPE_INT) {
        *out = (float)word;
        return;
    }
    memcpy(out, &word, sizeof(word));
}

int32_t EnemyEcl_LerpRank(const int32_t low, const int32_t high)
{
    const int32_t rank = g_Session->rank + M_RANK_SPAN;
    return rank * (high - low) / (2 * M_RANK_SPAN) + low;
}

float EnemyEcl_LerpRankFloat(const float low, const float high)
{
    const float rank = (float)(g_Session->rank + M_RANK_SPAN);
    return rank * (high - low) / (2 * M_RANK_SPAN) + low;
}

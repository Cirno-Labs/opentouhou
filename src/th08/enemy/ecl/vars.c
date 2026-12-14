#include "th08/enemy/ecl/vars.h"

#include "th08/enemy/pool.h"
#include "th08/game_time.h"
#include "th08/item_pool.h"
#include "th08/player.h"
#include "th08/session.h"
#include "th08/spell_card.h"

#include "core/base/assert.h"
#include "core/math/common.h"
#include "core/math/x87.h"
#include "stg/angle.h"
#include "stg/random.h"

#define M_INTERP_HERMITE 7

// Holds the shared call arguments 10061 to 10068. They last across loads.
static ECL_CALL_ARGS m_CallArgs;

// Hold the values that variables 10040 and 10041 point at. A write to
// either goes on to the session.
static int32_t m_Difficulty;
static int32_t m_Rank;

// Holds a copy of the player position for variables 10045 to 10047. A
// store to them changes the copy only.
static VEC3 m_PlayerPos;

static ECL_VARS *M_Vars(ENEMY *const enemy)
{
    ASSERT(enemy->script.current != nullptr);
    return &enemy->script.current->vars;
}

static float M_Length(const VEC3 v)
{
    return X87_Sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
}

// Returns the number of followers of the list that enemy leads or follows
// in.
static int32_t M_CountFollowers(const ENEMY *const enemy)
{
    const ENEMY *leader = enemy->followers.leader;
    if (leader == nullptr) {
        leader = enemy;
    }
    int32_t count = 0;
    for (const ENEMY *e = leader->followers.next; e != nullptr;
         e = e->followers.next) {
        count++;
    }
    return count;
}

// Returns 2 when the time orbs, with those that the capture adds and the
// time orb items on screen, reach the stage's quota, else 0.
static int32_t M_TimeOrbsReached(void)
{
    int32_t items = 0;
    for (const ITEM *item = g_ItemPool->first; item != nullptr;
         item = item->next) {
        if (item->type == ITEM_TIME_ORB) {
            items++;
        }
    }
    const int32_t orbs =
        g_Session->night.time_orbs + g_SpellCard->time_orb_bonus + items;
    return orbs < g_Session->night.time_orbs_needed ? 0 : 2;
}

// Returns whether the spell card can still be captured, or once it ended,
// whether it was.
static int32_t M_SpellCardCapture(void)
{
    if (g_SpellCard->active) {
        return g_SpellCard->capture ? 1 : 0;
    }
    return g_SpellCard->captured ? 1 : 0;
}

// Returns the value of an operand that both M_GetInt and M_GetFloat read
// as an int, or sets *found to false.
static int32_t M_GetSharedInt(
    ENEMY *const enemy, const int32_t id, bool *const found)
{
    const ECL_VARS *const vars = M_Vars(enemy);
    *found = true;
    if (id >= 10000 && id <= 10007) {
        return vars->ints[id - 10000];
    }
    if (id >= 10008 && id <= 10015) {
        return enemy->script.ints[id - 10008];
    }
    if (id >= 10053 && id <= 10056) {
        return vars->args.ints[id - 10053];
    }
    if (id >= 10036 && id <= 10039) {
        return vars->ints2[id - 10036];
    }
    if (id >= 10061 && id <= 10064) {
        return m_CallArgs.ints[id - 10061];
    }
    if (id >= 10088 && id <= 10091) {
        return enemy->callbacks.life[id - 10088];
    }
    switch (id) {
    case 10032:
        return (int32_t)(Random_U32() & 0x7fffffffu);
    case 10034:
        return (int32_t)Random_U32();
    case 10040:
        return g_Session->run.difficulty;
    case 10041:
        return g_Session->rank.value;
    case 10049:
        return enemy->callbacks.timer.current;
    case 10051:
        return enemy->life;
    case 10052:
        return g_Session->run.character;
    case 10083:
        return enemy->last_damage;
    case 10084:
        return enemy->boss_index;
    case 10092:
        return enemy->death.item;
    case 10093:
        return enemy->score;
    case 10096:
        return M_CountFollowers(enemy);
    case 10097:
        return Player_IsYoukai() ? 1 : 0;
    case 10099:
        return M_SpellCardCapture();
    default:
        *found = false;
        return 0;
    }
}

// Returns the value of an operand that both M_GetInt and M_GetFloat read
// as a float, or sets *found to false.
static float M_GetSharedFloat(
    ENEMY *const enemy, const int32_t id, bool *const found)
{
    const ECL_VARS *const vars = M_Vars(enemy);
    *found = true;
    if (id >= 10016 && id <= 10023) {
        return vars->floats[id - 10016];
    }
    if (id >= 10024 && id <= 10031) {
        return enemy->script.floats[id - 10024];
    }
    if (id >= 10057 && id <= 10060) {
        return vars->args.floats[id - 10057];
    }
    if (id >= 10065 && id <= 10068) {
        return m_CallArgs.floats[id - 10065];
    }
    switch (id) {
    case 10033:
        return Random_F32();
    case 10035:
        return Random_F32Signed();
    case 10042:
        return enemy->move.abs_pos.x;
    case 10043:
        return enemy->move.abs_pos.y;
    case 10044:
        return enemy->move.abs_pos.z;
    case 10045:
        return g_Player->pos.x;
    case 10046:
        return g_Player->pos.y;
    case 10047:
        return g_Player->pos.z;
    case 10048:
        return Player_GetAngleFrom(enemy->move.abs_pos);
    case 10050:
        return M_Length(Vec3_Sub(g_Player->pos, enemy->move.abs_pos));
    case 10069:
        return enemy->move.angle;
    case 10070:
        return enemy->move.angular_velocity;
    case 10071:
        return enemy->move.speed;
    case 10072:
        return enemy->move.acceleration;
    case 10073:
        return enemy->move.circle.radius;
    case 10074:
        return enemy->move.start.x;
    case 10075:
        return enemy->move.start.y;
    case 10076:
        return enemy->move.start.z;
    case 10077:
        return enemy->move.circle.angle;
    case 10078:
        return enemy->move.circle.angular_velocity;
    case 10085:
        return enemy->move.step.x;
    case 10086:
        return enemy->move.step.y;
    case 10087:
        return enemy->move.step.z;
    case 10094:
        return vars->floats2[0];
    case 10095:
        return vars->floats2[1];
    default:
        *found = false;
        return 0.0f;
    }
}

// Returns the value of operand id: a variable, truncated when it holds a
// float, or another value from 10000 on; any other id is its own value.
static int32_t M_GetInt(ENEMY *const enemy, const int32_t id)
{
    if (id == 10098) {
        return M_TimeOrbsReached();
    }
    if (id == 10100) {
        return g_SpellCard->time_left.current;
    }
    bool found = false;
    const int32_t value = M_GetSharedInt(enemy, id, &found);
    if (found) {
        return value;
    }
    const float f = M_GetSharedFloat(enemy, id, &found);
    return found ? X87_Ftol(f) : id;
}

// Returns the int variable that operand names, or operand itself when it
// names none or when bit is not negative and clear in mask. This table
// names fewer variables than M_GetInt reads.
static int32_t *M_ResolveInt(
    ENEMY *const enemy, int32_t *const operand, const uint16_t mask,
    const int32_t bit)
{
    if (bit >= 0 && (mask & (1u << bit)) == 0) {
        return operand;
    }
    const int32_t id = *operand;
    if (id >= 10000 && id <= 10007) {
        return &M_Vars(enemy)->ints[id - 10000];
    }
    if (id >= 10008 && id <= 10015) {
        return &enemy->script.ints[id - 10008];
    }
    if (id >= 10053 && id <= 10056) {
        return &M_Vars(enemy)->args.ints[id - 10053];
    }
    if (id >= 10036 && id <= 10039) {
        return &M_Vars(enemy)->ints2[id - 10036];
    }
    if (id >= 10061 && id <= 10064) {
        return &m_CallArgs.ints[id - 10061];
    }
    switch (id) {
    case 10040:
        m_Difficulty = g_Session->run.difficulty;
        return &m_Difficulty;
    case 10041:
        m_Rank = g_Session->rank.value;
        return &m_Rank;
    case 10049:
        return &enemy->callbacks.timer.current;
    case 10051:
        return &enemy->life;
    case 10092:
        return &enemy->death.item;
    case 10093:
        return &enemy->score;
    default:
        return operand;
    }
}

// Returns the value of float operand id as M_GetInt does, with its own
// list of ids: 10082 draws a random angle, and the moves' deltas are
// read as well.
static float M_GetFloat(ENEMY *const enemy, const float id)
{
    const int32_t n = X87_Ftol(id);
    switch (n) {
    case 10082:
        return Random_F32InRange(MATH_TWO_PI) - MATH_PI;
    case 10079:
        return enemy->move.delta.x;
    case 10080:
        return enemy->move.delta.y;
    case 10081:
        return enemy->move.delta.z;
    default:
        break;
    }
    bool found = false;
    const int32_t value = M_GetSharedInt(enemy, n, &found);
    if (found) {
        return (float)value;
    }
    const float f = M_GetSharedFloat(enemy, n, &found);
    return found ? f : id;
}

// Returns the float variable that operand names, as M_ResolveInt does.
// Variables 10042 to 10044 name the position relative to its origin.
static float *M_ResolveFloat(
    ENEMY *const enemy, float *const operand, const uint16_t mask,
    const int32_t bit)
{
    if (bit >= 0 && (mask & (1u << bit)) == 0) {
        return operand;
    }
    const int32_t n = X87_Ftol(*operand);
    if (n >= 10016 && n <= 10023) {
        return &M_Vars(enemy)->floats[n - 10016];
    }
    if (n >= 10024 && n <= 10031) {
        return &enemy->script.floats[n - 10024];
    }
    if (n >= 10057 && n <= 10060) {
        return &M_Vars(enemy)->args.floats[n - 10057];
    }
    if (n >= 10065 && n <= 10068) {
        return &m_CallArgs.floats[n - 10065];
    }
    switch (n) {
    case 10042:
        return &enemy->move.pos.x;
    case 10043:
        return &enemy->move.pos.y;
    case 10044:
        return &enemy->move.pos.z;
    case 10045:
        m_PlayerPos = g_Player->pos;
        return &m_PlayerPos.x;
    case 10046:
        m_PlayerPos = g_Player->pos;
        return &m_PlayerPos.y;
    case 10047:
        m_PlayerPos = g_Player->pos;
        return &m_PlayerPos.z;
    case 10094:
        return &M_Vars(enemy)->floats2[0];
    case 10095:
        return &M_Vars(enemy)->floats2[1];
    case 10074:
        return &enemy->move.start.x;
    case 10075:
        return &enemy->move.start.y;
    case 10076:
        return &enemy->move.start.z;
    case 10079:
        return &enemy->move.delta.x;
    case 10080:
        return &enemy->move.delta.y;
    case 10081:
        return &enemy->move.delta.z;
    case 10069:
        return &enemy->move.angle;
    case 10070:
        return &enemy->move.angular_velocity;
    case 10071:
        return &enemy->move.speed;
    case 10072:
        return &enemy->move.acceleration;
    case 10073:
        return &enemy->move.circle.radius;
    case 10077:
        return &enemy->move.circle.angle;
    case 10078:
        return &enemy->move.circle.angular_velocity;
    default:
        return operand;
    }
}

static bool M_IsVar(const ECL_INSTR *const instr, const uint16_t bit)
{
    return (instr->param_mask & bit) != 0;
}

static float *M_GetFloatVar(
    ENEMY *const enemy, ECL_INSTR *const instr, const int32_t n)
{
    return M_ResolveFloat(enemy, &instr->args[n].f, instr->param_mask, n);
}

// Moves the variable of interp to t along its curve. The original
// resolves the ends and the tangents as operands again each frame.
static void M_RunInterp(
    ENEMY *const enemy, ECL_INTERP *const interp, const float t)
{
    const float start = M_GetFloat(enemy, interp->from);
    const float end = M_GetFloat(enemy, interp->to);
    float value;
    if (interp->kind == M_INTERP_HERMITE) {
        const float slope_in = M_GetFloat(enemy, interp->tangent_from);
        const float slope_out = M_GetFloat(enemy, interp->tangent_to);
        const float h_start = (t - 1.0f) * (t - 1.0f) * (2.0f * t + 1.0f);
        const float h_end = t * t * (3.0f - 2.0f * t);
        const float w_in = (1.0f - t) * (1.0f - t) * t;
        const float w_out = (t - 1.0f) * t * t;
        value =
            h_start * start + h_end * end + w_in * slope_in + w_out * slope_out;
    } else {
        value = (end - start) * t + start;
    }
    *M_ResolveFloat(enemy, &interp->var, 0, -1) = value;
}

static int32_t M_Divide(const int32_t a, const int32_t b, const bool modulo)
{
    // The original faults on these.
    ASSERT(b != 0 && !(a == INT32_MIN && b == -1));
    return modulo ? a % b : a / b;
}

// Returns a op b for the int opcode op of ECL_OP_ADD_*_INT to
// ECL_OP_MOD_*_INT, whose operation is opcode - first.
static int32_t M_ArithInt(const int32_t op, const int32_t a, const int32_t b)
{
    switch (op) {
    case 0:
        return EnemyEcl_WrapInt((int64_t)a + b);
    case 1:
        return EnemyEcl_WrapInt((int64_t)a - b);
    case 2:
        return EnemyEcl_WrapInt((int64_t)a * b);
    default:
        return M_Divide(a, b, op == 4);
    }
}

static float M_ArithFloat(const int32_t op, const float a, const float b)
{
    switch (op) {
    case 0:
        return a + b;
    case 1:
        return a - b;
    case 2:
        return a * b;
    case 3:
        return a / b;
    default:
        return Math_Fmod(a, b);
    }
}

int32_t EnemyEcl_WrapInt(const int64_t value)
{
    return (int32_t)(uint32_t)(uint64_t)value;
}

int32_t EnemyEcl_GetIntOperand(
    ENEMY *const enemy, const ECL_INSTR *const instr, const int32_t value,
    const uint16_t bit)
{
    return M_IsVar(instr, bit) ? M_GetInt(enemy, value) : value;
}

float EnemyEcl_GetFloatOperand(
    ENEMY *const enemy, const ECL_INSTR *const instr, const float value,
    const uint16_t bit)
{
    return M_IsVar(instr, bit) ? M_GetFloat(enemy, value) : value;
}

int32_t EnemyEcl_GetIntArg(
    ENEMY *const enemy, const ECL_INSTR *const instr, const int32_t n)
{
    return EnemyEcl_GetIntOperand(
        enemy, instr, instr->args[n].i, (uint16_t)(1u << n));
}

float EnemyEcl_GetFloatArg(
    ENEMY *const enemy, const ECL_INSTR *const instr, const int32_t n)
{
    return EnemyEcl_GetFloatOperand(
        enemy, instr, instr->args[n].f, (uint16_t)(1u << n));
}

int32_t *EnemyEcl_GetIntVar(
    ENEMY *const enemy, ECL_INSTR *const instr, const int32_t n)
{
    return M_ResolveInt(enemy, &instr->args[n].i, instr->param_mask, n);
}

void EnemyEcl_SetIntArg(
    ENEMY *const enemy, ECL_INSTR *const instr, const int32_t n,
    const int32_t value)
{
    int32_t *const ref = EnemyEcl_GetIntVar(enemy, instr, n);
    *ref = value;
    if (ref == &m_Difficulty) {
        Session_SetDifficulty(m_Difficulty);
    } else if (ref == &m_Rank) {
        Session_SetRank(m_Rank);
    }
}

void EnemyEcl_SetFloatArg(
    ENEMY *const enemy, ECL_INSTR *const instr, const int32_t n,
    const float value)
{
    *M_GetFloatVar(enemy, instr, n) = value;
}

int16_t EnemyEcl_GetArgShort(const ECL_INSTR *const instr, const int32_t index)
{
    const uint32_t word = (uint32_t)instr->args[index / 2].i;
    return (int16_t)(uint16_t)(word >> (16 * (index % 2)));
}

uint8_t EnemyEcl_GetArgByte(const ECL_INSTR *const instr, const int32_t index)
{
    const uint32_t word = (uint32_t)instr->args[index / 4].i;
    return (uint8_t)(word >> (8 * (index % 4)));
}

int32_t EnemyEcl_LerpRank(const int32_t low, const int32_t high)
{
    return g_Session->rank.value * (high - low) / 32 + low;
}

float EnemyEcl_LerpRankFloat(const float low, const float high)
{
    return (float)g_Session->rank.value * (high - low) / 32.0f + low;
}

ENEMY *EnemyEcl_GetBoss(const int32_t index)
{
    ASSERT(index >= 0 && index < ENEMY_BOSS_COUNT);
    return g_EnemyPool->bosses[index];
}

ECL_STEP EnemyEcl_SetInterp(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    for (int32_t i = 0; i < ECL_INTERP_COUNT; i++) {
        ECL_INTERP *const interp = &enemy->script.current->interps[i];
        if (interp->active && interp->var != instr->args[0].f) {
            continue;
        }
        Timer_Set(&interp->timer, 0);
        interp->var = instr->args[0].f;
        interp->duration = EnemyEcl_GetIntArg(enemy, instr, 1);
        interp->kind = EnemyEcl_GetIntArg(enemy, instr, 2);
        interp->ease = EnemyEcl_GetIntArg(enemy, instr, 3);
        ASSERT(interp->kind >= 0 && interp->kind <= M_INTERP_HERMITE);
        interp->active = true;
        interp->from = EnemyEcl_GetFloatArg(enemy, instr, 4);
        interp->to = EnemyEcl_GetFloatArg(enemy, instr, 5);
        interp->tangent_from = EnemyEcl_GetFloatArg(enemy, instr, 6);
        interp->tangent_to = EnemyEcl_GetFloatArg(enemy, instr, 7);
        return ECL_STEP_NEXT;
    }
    return ECL_STEP_NEXT;
}

bool EnemyEcl_RunInterps(ENEMY *const enemy)
{
    bool moved = false;
    for (int32_t i = 0; i < ECL_INTERP_COUNT; i++) {
        ECL_INTERP *const interp = &enemy->script.current->interps[i];
        if (!interp->active) {
            continue;
        }
        Timer_TickAt(&interp->timer, GameTime_GetSpeed());
        if (interp->timer.current >= interp->duration) {
            Timer_Set(&interp->timer, interp->duration);
        }
        const float t = EnemyEcl_ApplyEase(
            interp->ease,
            Timer_GetFloat(&interp->timer) / (float)interp->duration);
        M_RunInterp(enemy, interp, t);
        if (interp->timer.current >= interp->duration) {
            interp->active = false;
        }
        if (interp->var == 10042.0f || interp->var == 10043.0f
            || interp->var == 10044.0f) {
            moved = true;
        }
    }
    return moved;
}

ECL_STEP EnemyEcl_SetInt(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    EnemyEcl_SetIntArg(enemy, instr, 0, EnemyEcl_GetIntArg(enemy, instr, 1));
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_SetFloat(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    EnemyEcl_SetFloatArg(
        enemy, instr, 0, EnemyEcl_GetFloatArg(enemy, instr, 1));
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_RandomSignInt(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    const int32_t sign = (Random_U16() & 1) != 0 ? 1 : -1;
    EnemyEcl_SetIntArg(
        enemy, instr, 0,
        EnemyEcl_WrapInt((int64_t)sign * EnemyEcl_GetIntArg(enemy, instr, 1)));
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_RandomSignFloat(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    const float sign = (Random_U16() & 1) != 0 ? 1.0f : -1.0f;
    EnemyEcl_SetFloatArg(
        enemy, instr, 0, sign * EnemyEcl_GetFloatArg(enemy, instr, 1));
    return ECL_STEP_NEXT;
}

// Stores into word 0 its own value op word 1.
ECL_STEP EnemyEcl_ArithAssignInt(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    const int32_t b = EnemyEcl_GetIntArg(enemy, instr, 1);
    const int32_t a = *EnemyEcl_GetIntVar(enemy, instr, 0);
    const int32_t op = instr->opcode - ECL_OP_ADD_ASSIGN_INT;
    EnemyEcl_SetIntArg(enemy, instr, 0, M_ArithInt(op, a, b));
    return ECL_STEP_NEXT;
}

// Stores into word 0 its own value op word 1. The modulo reads word 0
// through its operand rather than as a variable.
ECL_STEP EnemyEcl_ArithAssignFloat(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    const int32_t op = instr->opcode - ECL_OP_ADD_ASSIGN_FLOAT;
    float a;
    float b;
    if (instr->opcode == ECL_OP_MOD_ASSIGN_FLOAT) {
        a = EnemyEcl_GetFloatArg(enemy, instr, 0);
        b = EnemyEcl_GetFloatArg(enemy, instr, 1);
    } else {
        b = EnemyEcl_GetFloatArg(enemy, instr, 1);
        a = *M_GetFloatVar(enemy, instr, 0);
    }
    EnemyEcl_SetFloatArg(enemy, instr, 0, M_ArithFloat(op, a, b));
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_ArithInt(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    const int32_t a = EnemyEcl_GetIntArg(enemy, instr, 1);
    const int32_t b = EnemyEcl_GetIntArg(enemy, instr, 2);
    const int32_t op = instr->opcode - ECL_OP_ADD_INT;
    EnemyEcl_SetIntArg(enemy, instr, 0, M_ArithInt(op, a, b));
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_ArithFloat(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    const float a = EnemyEcl_GetFloatArg(enemy, instr, 1);
    const float b = EnemyEcl_GetFloatArg(enemy, instr, 2);
    const int32_t op = instr->opcode - ECL_OP_ADD_FLOAT;
    EnemyEcl_SetFloatArg(enemy, instr, 0, M_ArithFloat(op, a, b));
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_Increment(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    const int32_t value = *EnemyEcl_GetIntVar(enemy, instr, 0);
    const int32_t step = instr->opcode == ECL_OP_INCREMENT ? 1 : -1;
    EnemyEcl_SetIntArg(
        enemy, instr, 0, EnemyEcl_WrapInt((int64_t)value + step));
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_Sin(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    EnemyEcl_SetFloatArg(
        enemy, instr, 0, X87_Sin(EnemyEcl_GetFloatArg(enemy, instr, 1)));
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_Cos(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    EnemyEcl_SetFloatArg(
        enemy, instr, 0, X87_Cos(EnemyEcl_GetFloatArg(enemy, instr, 1)));
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_Angle(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    const float y = EnemyEcl_GetFloatArg(enemy, instr, 4)
        - EnemyEcl_GetFloatArg(enemy, instr, 2);
    const float x = EnemyEcl_GetFloatArg(enemy, instr, 3)
        - EnemyEcl_GetFloatArg(enemy, instr, 1);
    EnemyEcl_SetFloatArg(enemy, instr, 0, X87_Atan2(y, x));
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_Lerp(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    const float scale = EnemyEcl_GetFloatArg(enemy, instr, 1)
        - EnemyEcl_GetFloatArg(enemy, instr, 2);
    const float value = scale * EnemyEcl_GetFloatArg(enemy, instr, 3)
        + EnemyEcl_GetFloatArg(enemy, instr, 2);
    EnemyEcl_SetFloatArg(enemy, instr, 0, value);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_NormalizeAngle(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    const float angle =
        Angle_AddNormalize(EnemyEcl_GetFloatArg(enemy, instr, 0), 0.0f);
    EnemyEcl_SetFloatArg(enemy, instr, 0, angle);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_PolarNormalized(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    const float angle =
        Angle_AddNormalize(EnemyEcl_GetFloatArg(enemy, instr, 2), 0.0f);
    const float radius = EnemyEcl_GetFloatArg(enemy, instr, 3);
    // fcos and fsin stay unrounded into the multiply.
    float x = 0.0f;
    float y = 0.0f;
    X87_SinCosScale(angle, radius, &x, &y);
    EnemyEcl_SetFloatArg(enemy, instr, 0, x);
    EnemyEcl_SetFloatArg(enemy, instr, 1, y);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_Distance(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    const float x = EnemyEcl_GetFloatArg(enemy, instr, 1)
        - EnemyEcl_GetFloatArg(enemy, instr, 3);
    const float y = EnemyEcl_GetFloatArg(enemy, instr, 2)
        - EnemyEcl_GetFloatArg(enemy, instr, 4);
    EnemyEcl_SetFloatArg(enemy, instr, 0, X87_Sqrt(x * x + y * y));
    return ECL_STEP_NEXT;
}

// Reads word 1 as an operand of the boss that word 2 selects, when bit 1
// of the mask is set. The original has no check for a missing boss.
ECL_STEP EnemyEcl_GetBossInt(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    int32_t value = instr->args[1].i;
    if (M_IsVar(instr, 2)) {
        ENEMY *const boss =
            EnemyEcl_GetBoss(EnemyEcl_GetIntArg(enemy, instr, 2));
        ASSERT(boss != nullptr);
        value = M_GetInt(boss, instr->args[1].i);
    }
    EnemyEcl_SetIntArg(enemy, instr, 0, value);
    return ECL_STEP_NEXT;
}

// Reads word 1 as GetBossInt does, as a float, and does nothing when the
// boss is missing.
ECL_STEP EnemyEcl_GetBossFloat(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    if (EnemyEcl_GetBoss(EnemyEcl_GetIntArg(enemy, instr, 2)) == nullptr) {
        return ECL_STEP_NEXT;
    }
    float value = instr->args[1].f;
    if (M_IsVar(instr, 2)) {
        ENEMY *const boss =
            EnemyEcl_GetBoss(EnemyEcl_GetIntArg(enemy, instr, 2));
        value = M_GetFloat(boss, instr->args[1].f);
    }
    EnemyEcl_SetFloatArg(enemy, instr, 0, value);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_Polar(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    // The second pair of operands is read after the first store. fsin and
    // fcos stay unrounded into the multiply.
    float x = 0.0f;
    float y = 0.0f;
    X87_SinCosScale(
        EnemyEcl_GetFloatArg(enemy, instr, 2),
        EnemyEcl_GetFloatArg(enemy, instr, 3), &x, &y);
    EnemyEcl_SetFloatArg(enemy, instr, 1, y);
    X87_SinCosScale(
        EnemyEcl_GetFloatArg(enemy, instr, 2),
        EnemyEcl_GetFloatArg(enemy, instr, 3), &x, &y);
    EnemyEcl_SetFloatArg(enemy, instr, 0, x);
    return ECL_STEP_NEXT;
}

ECL_STEP EnemyEcl_RandomSideAngle(
    ENEMY *const enemy, ECL_INSTR *const instr, int32_t *const pc)
{
    float angle;
    if ((g_Player->pos.x < enemy->move.pos.x && enemy->move.pos.x > 96.0f)
        || enemy->move.pos.x > 288.0f) {
        angle = Angle_AddNormalize(
            Random_F32InRange(MATH_HALF_PI) + MATH_PI_RATIO(3, 4), 0.0f);
    } else {
        angle = Random_F32InRange(MATH_HALF_PI) - MATH_QUARTER_PI;
    }
    EnemyEcl_SetFloatArg(enemy, instr, 0, angle);
    return ECL_STEP_NEXT;
}

float EnemyEcl_ApplyEase(const int32_t ease, float t)
{
    switch (ease) {
    case ENEMY_EASE_IN:
        return t * t;
    case ENEMY_EASE_IN3:
        return t * t * t;
    case ENEMY_EASE_IN4:
        return t * t * t * t;
    case ENEMY_EASE_OUT:
        t = 1.0f - t;
        return 1.0f - t * t;
    case ENEMY_EASE_OUT3:
        t = 1.0f - t;
        return 1.0f - t * t * t;
    case ENEMY_EASE_OUT4:
        t = 1.0f - t;
        return 1.0f - t * t * t * t;
    default:
        return t;
    }
}

void EnemyEcl_CopySharedVars(ECL_VARS *const vars)
{
    vars->args = m_CallArgs;
}

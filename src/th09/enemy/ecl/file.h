#pragma once

#include "th09/side.h"

#include "core/base/result.h"

#include <stdint.h>

// Loads each side's two enemy script files (ECL), enemy.ecl and the other
// side's character's, and holds them as module state, so that the runner
// (ecl/vm.h) can read them.

#define ECL_ARG_COUNT 16
#define ECL_THREAD_COUNT 4
#define ECL_INTERP_COUNT 8
// The difficulty mask of the match: every difficulty's instructions run.
#define ECL_DIFFICULTY_MASK 0xff

// Lists the opcodes: the name, the number and the handler of each, which
// ecl/vm.h declares as EnemyEcl_<handler>. Opcodes 0 and 3 do nothing. A
// file with an opcode that is not in this list fails the load. The
// _ASSIGN arithmetic stores into word 0 from word 0 and word 1, the others
// from words 1 and 2. LOOP decrements a counter and jumps while it is above
// 0. The _CHARACTER_ sprite opcodes take their scripts from the other
// side's character's ANM. SET_FLAGS sets the six flags of ADD_FLAGS and
// REMOVE_FLAGS at once. 96 to 104 fire with each BULLET_AIM in order. The
// spawns start subroutines of the character's file. READ_UNUSED reads a
// value that nothing uses. POLAR_NORMALIZED sets x and y from an angle,
// normalized first, and a distance; POLAR sets y and x. RANDOM_SIDE_ANGLE
// picks an angle toward the side of the player.
// clang-format off
#define ECL_OPS(X)                                                 \
    X(NOP,                           0,    Nop)                    \
    X(DELETE,                        1,    Delete)                 \
    X(WAIT,                          2,    Wait)                   \
    X(NOP_3,                         3,    Nop)                    \
    X(JUMP,                          4,    Jump)                   \
    X(LOOP,                          5,    Loop)                   \
    X(SET_INT,                       6,    SetInt)                 \
    X(SET_FLOAT,                     7,    SetFloat)               \
    X(RANDOM_SIGN_INT,               8,    RandomSignInt)          \
    X(RANDOM_SIGN_FLOAT,             9,    RandomSignFloat)        \
    X(ADD_ASSIGN_INT,                10,   ArithAssignInt)         \
    X(SUB_ASSIGN_INT,                11,   ArithAssignInt)         \
    X(MUL_ASSIGN_INT,                12,   ArithAssignInt)         \
    X(DIV_ASSIGN_INT,                13,   ArithAssignInt)         \
    X(MOD_ASSIGN_INT,                14,   ArithAssignInt)         \
    X(ADD_ASSIGN_FLOAT,              15,   ArithAssignFloat)       \
    X(SUB_ASSIGN_FLOAT,              16,   ArithAssignFloat)       \
    X(MUL_ASSIGN_FLOAT,              17,   ArithAssignFloat)       \
    X(DIV_ASSIGN_FLOAT,              18,   ArithAssignFloat)       \
    X(MOD_ASSIGN_FLOAT,              19,   ArithAssignFloat)       \
    X(ADD_INT,                       20,   ArithInt)               \
    X(SUB_INT,                       21,   ArithInt)               \
    X(MUL_INT,                       22,   ArithInt)               \
    X(DIV_INT,                       23,   ArithInt)               \
    X(MOD_INT,                       24,   ArithInt)               \
    X(ADD_FLOAT,                     25,   ArithFloat)             \
    X(SUB_FLOAT,                     26,   ArithFloat)             \
    X(MUL_FLOAT,                     27,   ArithFloat)             \
    X(DIV_FLOAT,                     28,   ArithFloat)             \
    X(MOD_FLOAT,                     29,   ArithFloat)             \
    X(INCREMENT,                     30,   Increment)              \
    X(DECREMENT,                     31,   Increment)              \
    X(SIN,                           32,   Sin)                    \
    X(COS,                           33,   Cos)                    \
    X(ANGLE,                         34,   Angle)                  \
    X(LERP,                          35,   Lerp)                   \
    X(INTERPOLATE,                   36,   SetInterp)              \
    X(NORMALIZE_ANGLE,               37,   NormalizeAngle)         \
    X(POLAR_NORMALIZED,              38,   PolarNormalized)        \
    X(DISTANCE,                      39,   Distance)               \
    X(JUMP_EQUAL_INT,                40,   JumpIfInt)              \
    X(JUMP_EQUAL_FLOAT,              41,   JumpIfFloat)            \
    X(JUMP_NOT_EQUAL_INT,            42,   JumpIfInt)              \
    X(JUMP_NOT_EQUAL_FLOAT,          43,   JumpIfFloat)            \
    X(JUMP_LESS_INT,                 44,   JumpIfInt)              \
    X(JUMP_LESS_FLOAT,               45,   JumpIfFloat)            \
    X(JUMP_LESS_EQUAL_INT,           46,   JumpIfInt)              \
    X(JUMP_LESS_EQUAL_FLOAT,         47,   JumpIfFloat)            \
    X(JUMP_GREATER_INT,              48,   JumpIfInt)              \
    X(JUMP_GREATER_FLOAT,            49,   JumpIfFloat)            \
    X(JUMP_GREATER_EQUAL_INT,        50,   JumpIfInt)              \
    X(JUMP_GREATER_EQUAL_FLOAT,      51,   JumpIfFloat)            \
    X(CALL,                          52,   CallSub)                \
    X(RETURN,                        53,   Return)                 \
    X(START_SCRIPT,                  54,   StartScript)            \
    X(SET_TURNS_FROM,                55,   SetTurnsFrom)           \
    X(SET_TURNS,                     56,   SetTurns)               \
    X(START_SPRITE_SCRIPT,           57,   StartSpriteScript)      \
    X(START_CHARACTER_SCRIPT,        58,   StartScript)            \
    X(SET_CHARACTER_TURNS_FROM,      59,   SetTurnsFrom)           \
    X(SET_CHARACTER_TURNS,           60,   SetTurns)               \
    X(START_CHARACTER_SPRITE_SCRIPT, 61,   StartSpriteScript)      \
    X(START_EXTRA_SCRIPT,            62,   StartExtraScript)       \
    X(SET_POS,                       63,   SetPos)                 \
    X(MOVE_TO,                       64,   MoveTo)                 \
    X(SET_MOTION,                    65,   SetMotion)              \
    X(MOVE_ANGLE,                    66,   MoveAngle)              \
    X(RANDOM_ANGLE_IN_BOUNDS,        67,   RandomAngleInBounds)    \
    X(AIM_AT_PLAYER,                 68,   AimAtPlayer)            \
    X(MOVE_AT_PLAYER,                69,   MoveAtPlayer)           \
    X(SET_ANGULAR_VELOCITY,          70,   SetAngularVelocity)     \
    X(SET_ACCELERATION,              71,   SetAcceleration)        \
    X(MOVE_CIRCLE,                   72,   MoveCircle)             \
    X(MOVE_CIRCLE_HERE,              73,   MoveCircleHere)         \
    X(TIME_CIRCLE_MOVE,              74,   TimeCircleMove)         \
    X(SET_BOUNDS,                    75,   SetBounds)              \
    X(CLEAR_BOUNDS,                  76,   ClearBounds)            \
    X(SET_HITBOX,                    77,   SetHitbox)              \
    X(SET_EXTRA_HITBOX,              78,   SetExtraHitbox)         \
    X(SET_FLAGS,                     79,   SetFlags)               \
    X(ADD_FLAGS,                     80,   AddFlags)               \
    X(REMOVE_FLAGS,                  81,   RemoveFlags)            \
    X(SET_MIN_SHOT_DISTANCE,         82,   SetMinShotDistance)     \
    X(GET_BOSS_INT,                  86,   GetBossInt)             \
    X(GET_BOSS_FLOAT,                87,   GetBossFloat)           \
    X(CALL_BOSS,                     88,   CallBoss)               \
    X(INTERRUPT_BOSS,                89,   InterruptBoss)          \
    X(SPAWN,                         93,   Spawn)                  \
    X(SPAWN_RELATIVE,                94,   Spawn)                  \
    X(CLEAR_ENEMIES,                 95,   ClearEnemies)           \
    X(FIRE_FAN_AT_PLAYER,            96,   Fire)                   \
    X(FIRE_FAN,                      97,   Fire)                   \
    X(FIRE_RING_AT_PLAYER,           98,   Fire)                   \
    X(FIRE_RING,                     99,   Fire)                   \
    X(FIRE_RING_OFFSET_AT_PLAYER,    100,  Fire)                   \
    X(FIRE_RING_OFFSET,              101,  Fire)                   \
    X(FIRE_RANDOM_ANGLE,             102,  Fire)                   \
    X(FIRE_RING_RANDOM_SPEED,        103,  Fire)                   \
    X(FIRE_RANDOM,                   104,  Fire)                   \
    X(SET_INTERVAL,                  105,  SetInterval)            \
    X(SET_INTERVAL_RANDOM,           106,  SetInterval)            \
    X(HOLD_FIRE,                     107,  HoldFire)               \
    X(RELEASE_FIRE,                  108,  ReleaseFire)            \
    X(FIRE_AGAIN,                    109,  FireAgain)              \
    X(SET_SHOT_OFFSET,               110,  SetShotOffset)          \
    X(SET_SHOT_COMMAND,              111,  SetShotCommand)         \
    X(CLEAR_BULLETS,                 112,  ClearBullets)           \
    X(SET_SHOT_SOUND,                113,  SetShotSound)           \
    X(LASER,                         114,  SpawnLaser)             \
    X(LASER_AT_PLAYER,               115,  SpawnLaser)             \
    X(SET_LASER_INDEX,               116,  SetLaserIndex)          \
    X(TURN_LASER,                    117,  TurnLaser)              \
    X(AIM_LASER,                     118,  AimLaser)               \
    X(MOVE_LASER,                    119,  MoveLaser)              \
    X(TEST_LASER,                    120,  TestLaser)              \
    X(END_LASER,                     121,  EndLaser)               \
    X(PLAY_SOUND,                    124,  PlaySound)              \
    X(INTERRUPT,                     125,  InterruptSub)           \
    X(SET_INTERRUPT,                 126,  SetInterrupt)           \
    X(SET_BOSS,                      127,  SetBoss)                \
    X(ADD_ORBIT,                     128,  AddOrbit)               \
    X(SET_DEATH,                     129,  SetDeath)               \
    X(SET_DEATH_SUB,                 130,  SetDeathSub)            \
    X(SET_LIFE,                      131,  SetLife)                \
    X(SET_CALLBACK_TIMER,            132,  SetCallbackTimer)       \
    X(SET_LIFE_CALLBACK,             133,  SetLifeCallback)        \
    X(SET_TIME_CALLBACK,             134,  SetTimeCallback)        \
    X(START_THREAD,                  135,  StartThread)            \
    X(CALL_FUNC,                     136,  CallFunc)               \
    X(SET_FRAME_FUNC,                137,  SetFrameFunc)           \
    X(SET_DEATH_EFFECTS,             138,  SetDeathEffects)        \
    X(SPAWN_EFFECT,                  139,  SpawnEffect)            \
    X(SPAWN_MOVING_EFFECT,           140,  SpawnMovingEffect)      \
    X(SET_ITEM,                      143,  SetItem)                \
    X(SET_ITEM_COUNTS,               144,  SetItemCounts)          \
    X(SET_ROTATE_SPRITE,             145,  SetRotateSprite)        \
    X(ADD_TIME,                      146,  AddTime)                \
    X(SET_STAGE_LABEL,               147,  SetStageLabel)          \
    X(ADD_UNUSED_TIME,               148,  AddUnusedTime)          \
    X(INTERRUPT_SCRIPT,              149,  InterruptScript)        \
    X(INTERRUPT_SPRITE_SCRIPT,       150,  InterruptSpriteScript)  \
    X(SET_NO_CALL_STACK,             151,  SetNoCallStack)         \
    X(SET_RANK_GROWTH,               152,  SetRankGrowth)          \
    X(DEATH_SUB_ON_TIMER,            153,  DeathSubOnTimer)        \
    X(FORGET_LASERS,                 154,  ForgetLasers)           \
    X(SET_KEEP_SPELL_CARD,           155,  SetKeepSpellCard)       \
    X(SET_GRAZEABLE,                 156,  SetGrazeable)           \
    X(SET_TRAIL,                     157,  SetTrail)               \
    X(SET_DRAW_LIST,                 159,  SetDrawList)            \
    X(SET_INVULNERABLE,              160,  SetInvulnerable)        \
    X(CLEAR_BULLETS_IN_CIRCLE,       161,  ClearBulletsInCircle)   \
    X(DELETE_BULLETS,                162,  DeleteBullets)          \
    X(READ_UNUSED,                   163,  ReadUnused)             \
    X(SET_SPRITE_ROTATION,           165,  SetSpriteRotation)      \
    X(POLAR,                         166,  Polar)                  \
    X(SET_LASER_ANGLE,               167,  SetLaserAngle)          \
    X(RANDOM_SIDE_ANGLE,             169,  RandomSideAngle)        \
    X(HIDE_LASER_ORIGIN,             170,  HideLaserOrigin)        \
    X(SET_LASER_LENGTH,              171,  SetLaserLength)         \
    X(SET_LASER_OFFSETS,             172,  SetLaserOffsets)        \
    X(SET_HALTED_BY_BOMB,            173,  SetHaltedByBomb)        \
    X(HOLD_TIMELINE,                 175,  HoldTimeline)           \
    X(SET_PHASE_LIFE,                177,  SetPhaseLife)           \
    X(RANDOM_ANGLE_TO_ROOM,          178,  RandomAngleToRoom)      \
    X(SET_MAIN_SPRITE_OFFSET,        182,  SetMainSpriteOffset)    \
    X(SET_INTANGIBLE_IN_BOMB,        183,  SetIntangibleInBomb)    \
    X(SET_ATTACK_LEVEL,              185,  SetAttackLevel)         \
    X(START_BOSS_ATTACK,             186,  StartBossAttack)        \
    X(SET_UNCOUNTED,                 187,  SetUncounted)
// clang-format on

// Selects what an instruction does.
#define ECL_OP_ENUM(name, value, handler) ECL_OP_##name = value,
typedef enum { ECL_OPS(ECL_OP_ENUM) } ECL_OP;
#undef ECL_OP_ENUM

// Holds one member per opcode, sized one past its number, so that the
// size of the union is one past the highest opcode.
#define ECL_OP_SIZE(name, value, handler) char name[value + 1];
typedef union {
    ECL_OPS(ECL_OP_SIZE)
} ECL_OP_SIZES;
#undef ECL_OP_SIZE

enum { ECL_OP_COUNT = sizeof(ECL_OP_SIZES) };

// Selects the script file that a context runs: enemy.ecl, or the other
// side's character's plXX.ecl, which holds the enemies of its attacks.
typedef enum {
    ECL_FILE_ENEMY = 0,
    ECL_FILE_CHARACTER = 1,
    ECL_FILE_COUNT,
} ECL_FILE;

// Selects the function that opcodes 136 and 137 run. The EX_ATTACK ones
// send that extra attack to the other side.
typedef enum {
    ECL_FUNC_NONE = -1,
    ECL_FUNC_EX_ATTACK_1 = 0,
    // Freezes both sides while word 1 is set, with sound 0x34.
    ECL_FUNC_SET_FROZEN = 1,
    // Stops every bullet of both sides at a random angle, to speed up after
    // 60 frames by floats 0.
    ECL_FUNC_SCATTER_BULLETS = 2,
    ECL_FUNC_EX_ATTACK_7 = 3,
    ECL_FUNC_EX_ATTACK_9 = 4,
    ECL_FUNC_EX_ATTACK_8 = 5,
    ECL_FUNC_EX_ATTACK_10 = 6, // at floats2
    ECL_FUNC_EX_ATTACK_11 = 7, // at floats2, with floats 0
    ECL_FUNC_EX_ATTACK_12 = 8, // at floats2, with floats 0
    ECL_FUNC_EX_ATTACK_22 = 9, // three, fanned up from the enemy
    ECL_FUNC_EX_ATTACK_23 = 10,
    ECL_FUNC_EX_ATTACK_24 = 11,
    ECL_FUNC_COUNT,
} ECL_FUNC;

// Holds one argument word, which an opcode reads as an int or a float.
typedef union {
    int32_t i;
    float f;
} ECL_ARG;

// Holds one parsed instruction. Normally bit n of param_mask marks word n
// as a variable. For opcodes 96 to 104, bits 0 and 1 are the two halves of
// word 0 (sprite, color), then bits 2 to 7 are words 1 to 6. For 114 and
// 115, bit 1 is the high half of word 0 (color), then bit n + 1 is word n.
// Instructions stay writable: an operand that names no variable is
// written into the instruction itself, which every enemy on that
// subroutine shares.
typedef struct {
    int32_t time;
    int16_t opcode;
    uint8_t difficulty_mask;
    uint16_t param_mask;
    int32_t target; // the instruction a jump goes to
    ECL_ARG args[ECL_ARG_COUNT];
} ECL_INSTR;

// Holds the instructions of a subroutine. The last one has time -1 and
// never runs.
typedef struct {
    ECL_INSTR *instrs;
    int32_t count;
} ECL_SUB;

// Loads side's two files: enemy.ecl and the other side's character's. A
// file whose version is not 0x900, whose header, subroutine table or
// instructions run past its end, that has an opcode that is not an
// ECL_OP, whose instruction is shorter than its opcode reads, that jumps
// to a position that is not an instruction of its subroutine, or that
// names a subroutine, thread, function or curve it does not have, fails
// the load. The timelines of enemy.ecl are enemy/timeline.h's.
RESULT EnemyEcl_Load(SIDE_ID side);

// Frees side's files.
void EnemyEcl_Free(SIDE_ID side);

// Returns instruction pc of subroutine sub of side's file.
ECL_INSTR *EnemyEcl_GetInstr(
    SIDE_ID side, ECL_FILE file, int16_t sub, int32_t pc);

// Returns whether sub names a subroutine of side's file.
bool EnemyEcl_IsSub(SIDE_ID side, ECL_FILE file, int32_t sub);

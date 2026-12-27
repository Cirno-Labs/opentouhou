#pragma once

#include "core/base/result.h"

#include <stdint.h>

// Loads the scene's enemy script file (ECL): its subroutines, which the
// runner (ecl/vm.h) reads, and its timelines, which spawn the enemies.

#define ECL_ARG_COUNT 16
#define ECL_TIMELINE_COUNT 16
#define ECL_TIMELINE_ARG_COUNT 7

// Lists the opcodes: the name, the number and the handler of each, which
// ecl/vm.h declares as EnemyEcl_<handler>. An opcode outside the list does
// nothing. Opcodes 86 to 94 fire a pattern with the shot words of
// ecl/shots.c; HOLD_FIRE keeps it for the interval instead. The SET_FLAG
// opcodes store a flag that nothing reads.
// clang-format off
#define ECL_OPS(X)                                                 \
    X(DELETE,                        1,    Delete)                 \
    X(WAIT,                          2,    Wait)                   \
    X(NOP,                           3,    Nop)                    \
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
    X(JUMP_EQUAL_INT,                40,   JumpIf)                 \
    X(JUMP_EQUAL_FLOAT,              41,   JumpIf)                 \
    X(JUMP_NOT_EQUAL_INT,            42,   JumpIf)                 \
    X(JUMP_NOT_EQUAL_FLOAT,          43,   JumpIf)                 \
    X(JUMP_LESS_INT,                 44,   JumpIf)                 \
    X(JUMP_LESS_FLOAT,               45,   JumpIf)                 \
    X(JUMP_LESS_EQUAL_INT,           46,   JumpIf)                 \
    X(JUMP_LESS_EQUAL_FLOAT,         47,   JumpIf)                 \
    X(JUMP_GREATER_INT,              48,   JumpIf)                 \
    X(JUMP_GREATER_FLOAT,            49,   JumpIf)                 \
    X(JUMP_GREATER_EQUAL_INT,        50,   JumpIf)                 \
    X(JUMP_GREATER_EQUAL_FLOAT,      51,   JumpIf)                 \
    X(CALL,                          52,   CallSub)                \
    X(RETURN,                        53,   Return)                 \
    X(START_SCRIPT,                  54,   StartScript)            \
    X(SET_TURNS_FROM,                55,   SetTurnsFrom)           \
    X(SET_TURNS,                     56,   SetTurns)               \
    X(START_ALT_SCRIPT,              58,   StartScript)            \
    X(SET_ALT_TURNS_FROM,            59,   SetTurnsFrom)           \
    X(SET_ALT_TURNS,                 60,   SetTurns)               \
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
    X(SPAWN,                         83,   Spawn)                  \
    X(SPAWN_RELATIVE,                84,   SpawnRelative)          \
    X(CLEAR_ENEMIES,                 85,   ClearEnemies)           \
    X(FIRE_FAN_AT_PLAYER,            86,   Fire)                   \
    X(FIRE_FAN,                      87,   Fire)                   \
    X(FIRE_RING_AT_PLAYER,           88,   Fire)                   \
    X(FIRE_RING,                     89,   Fire)                   \
    X(FIRE_RING_OFFSET_AT_PLAYER,    90,   Fire)                   \
    X(FIRE_RING_OFFSET,              91,   Fire)                   \
    X(FIRE_RANDOM_ANGLE,             92,   Fire)                   \
    X(FIRE_RING_RANDOM_SPEED,        93,   Fire)                   \
    X(FIRE_RANDOM,                   94,   Fire)                   \
    X(SET_INTERVAL,                  95,   SetInterval)            \
    X(SET_INTERVAL_RANDOM,           96,   SetInterval)            \
    X(HOLD_FIRE,                     97,   HoldFire)               \
    X(RELEASE_FIRE,                  98,   ReleaseFire)            \
    X(FIRE_AGAIN,                    99,   FireAgain)              \
    X(SET_SHOT_OFFSET,               100,  SetShotOffset)          \
    X(SET_SHOT_COMMAND,              101,  SetShotCommand)         \
    X(CLEAR_BULLETS,                 102,  ClearBullets)           \
    X(SET_SHOT_SOUND,                103,  SetShotSound)           \
    X(START_SPELL_CARD,              104,  ShotStub)               \
    X(END_SPELL_CARD,                105,  ShotStub)               \
    X(PLAY_SOUND,                    106,  PlaySound)              \
    X(CALL_SLOT,                     107,  CallSlot)               \
    X(SET_SLOT,                      108,  SetSlot)                \
    X(SET_PHOTO_TARGET,              109,  SetPhotoTarget)         \
    X(SET_CAPTURE_SUB,               112,  SetCaptureSub)          \
    X(SET_LIFE,                      113,  SetLife)                \
    X(SET_TIME_LIMIT,                114,  SetTimeLimit)           \
    X(CALL_AT_PHOTO,                 115,  CallAtPhoto)            \
    X(RESET_TIMER,                   116,  ResetTimer)             \
    X(START_THREAD,                  117,  StartThread)            \
    X(CALL_FUNC,                     118,  CallFunc)               \
    X(SET_FRAME_FUNC,                119,  SetFrameFunc)           \
    X(SET_FLAG_23,                   120,  Nop)                    \
    X(ADD_TIME,                      121,  AddTime)                \
    X(INTERRUPT_SPRITE,              124,  InterruptSprite)        \
    X(SET_NO_CALL_STACK,             126,  SetNoCallStack)         \
    X(RESET_CAPTURE_TIMER,           128,  ResetTimer)             \
    X(SET_DRAW_LIST_2,               130,  SetDrawList)            \
    X(SET_TRAIL,                     131,  ShotStub)               \
    X(SET_DRAW_LIST,                 132,  SetDrawList)            \
    X(SET_FLAG_TIMER,                133,  Nop)                    \
    X(SET_SPRITE_ROTATION,           135,  SetSpriteRotation)      \
    X(POLAR,                         136,  Polar)                  \
    X(RANDOM_SIDE_ANGLE,             137,  RandomSideAngle)        \
    X(SET_FLAG_28,                   138,  Nop)                    \
    X(SET_PHASE_LIFE,                139,  SetPhaseLife)           \
    X(SET_FLAG_SECONDARY_5,          140,  Nop)                    \
    X(SET_PHOTO_LIMIT,               141,  SetPhotoLimit)          \
    X(END_DEATH,                     142,  EndDeath)               \
    X(SET_PHOTO_MARKER,              143,  SetPhotoMarker)         \
    X(PHOTO_PULSE,                   144,  PhotoPulse)             \
    X(LASER,                         145,  LaserLine)              \
    X(LASER_AT_PLAYER,               146,  LaserLine)              \
    X(ROTATING_LASER,                147,  LaserBeam)              \
    X(ROTATING_LASER_AT_PLAYER,      148,  LaserBeam)              \
    X(SET_SCORE_MULTIPLIER,          149,  SetScoreMultiplier)               \
    X(SPAWN_EFFECT,                  150,  SpawnEffect)            \
    X(SPAWN_HELD_EFFECT,             151,  SpawnEffect)            \
    X(INTERRUPT_EFFECT,              152,  InterruptEffect)        \
    X(GROWING_LASER,                 153,  LaserBeam)              \
    X(GROWING_LASER_AT_PLAYER,       154,  LaserBeam)              \
    X(MOVING_LASER,                  155,  LaserBeam)              \
    X(MOVING_LASER_AT_PLAYER,        156,  LaserBeam)              \
    X(MOVING_LASER_FAST,             157,  LaserBeam)              \
    X(SET_EFFECT_FROZEN,             158,  SetEffectFrozen)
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

#define ECL_OP_COUNT ((int32_t)sizeof(ECL_OP_SIZES))

// Holds one argument word, which an opcode reads as an int or a float.
typedef union {
    int32_t i;
    float f;
} ECL_ARG;

// Holds one parsed instruction. Bit n of param_mask marks word n as a
// variable (ecl/vars.h). The instructions are writable: an opcode that
// writes to a word that names no variable writes the word itself.
typedef struct {
    int32_t time;
    int16_t opcode;
    uint16_t param_mask;
    int32_t target; // the instruction that a jump goes to
    ECL_ARG args[ECL_ARG_COUNT];
} ECL_INSTR;

// Holds the instructions of a subroutine. The last one has time -1 and
// never runs.
typedef struct {
    ECL_INSTR *instrs;
    int32_t count;
} ECL_SUB;

// Selects what a timeline instruction does.
typedef enum {
    ECL_TIMELINE_SPAWN = 0,
    ECL_TIMELINE_SPAWN_MIRRORED = 1,
    ECL_TIMELINE_SPAWN_IN_RANGE = 2,
    ECL_TIMELINE_SPAWN_ACROSS = 3,
    ECL_TIMELINE_SPAWN_IN_RANGE_MIRRORED = 4,
    ECL_TIMELINE_SPAWN_ACROSS_MIRRORED = 5,
    ECL_TIMELINE_CALL_SLOT = 8,
    ECL_TIMELINE_WAIT_FOR_ENEMY = 10,
    ECL_TIMELINE_SPAWN_WITH_ARGS = 11,
    ECL_TIMELINE_SPAWN_WITH_ARGS_MIRRORED = 12,
    ECL_TIMELINE_SPAWN_AGAIN = 15, // as ECL_TIMELINE_SPAWN
} ECL_TIMELINE_OP;

// Holds one timeline instruction; other opcodes do nothing. The words of
// the spawns are the subroutine, x and y (or x from and to, or y alone for
// the ones across the play area), the life, the item and the score.
typedef struct {
    int32_t time; // negative ends the timeline
    int16_t opcode;
    ECL_ARG args[ECL_TIMELINE_ARG_COUNT];
} ECL_TIMELINE_INSTR;

// Holds the instructions of a timeline, the last one with a negative time.
typedef struct {
    ECL_TIMELINE_INSTR *instrs;
    int32_t count;
} ECL_TIMELINE;

// Loads path; a malformed file fails the load.
RESULT EnemyEcl_Load(const char *path);

// Frees the file.
void EnemyEcl_Free(void);

// Returns instruction pc of subroutine sub.
ECL_INSTR *EnemyEcl_GetInstr(int16_t sub, int32_t pc);

// Returns whether sub names a subroutine of the file.
bool EnemyEcl_IsSub(int32_t sub);

// Returns the number of timelines of the file.
int32_t EnemyEcl_GetTimelineCount(void);

// Returns timeline index of the file.
const ECL_TIMELINE *EnemyEcl_GetTimeline(int32_t index);

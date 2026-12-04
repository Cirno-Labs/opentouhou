#pragma once

#include "core/base/result.h"
#include "core/math/vec.h"

#include <stdint.h>

// Loads an enemy script file (ECL) and holds it as module state, so that
// the runner (ecl/ecl.h) and the timeline of enemy.h can read it.

#define ECL_ARG_COUNT 16
#define ECL_SPELL_CARD_COUNT 0x40

// Selects one of the pattern functions that an enemy script calls once
// (opcode 121) or sets as the frame function of its state (opcode 122).
// Scripts select a function by number, so the numbers are fixed. Only the
// functions marked "frame" run as a frame function. A frame function runs
// without an opcode, so one that reads the argument of opcode 121 (0, 1,
// 4, 7, 13 and 16) is fatal as a frame function.
typedef enum {
    ECL_FUNC_NONE = -1,
    ECL_FUNC_FREEZE_BULLETS = 0, // stops the bullets, or sends them drifting
    ECL_FUNC_SHOOT_FROM_RANDOM_POINT = 1,
    ECL_FUNC_STAR_PATTERN = 2, // frame
    ECL_FUNC_GET_SHOT_TYPE_VALUES = 3,
    ECL_FUNC_FREEZE_OR_SEND_OFF = 4, // freezes the game, or sends bullets off
    ECL_FUNC_SIDE_ARC_FANS = 5, // frame
    ECL_FUNC_SPARK_CIRCLE = 6, // frame
    ECL_FUNC_TWO_RING_SHOTS = 7,
    ECL_FUNC_SHOOT_FROM_LARGE_BULLETS = 8,
    ECL_FUNC_SWIRL_STOPPED_BULLETS = 9,
    ECL_FUNC_SPARKS_AND_BOMB_SHIELD = 10, // frame
    ECL_FUNC_SCATTER_STOPPED_BULLETS = 11,
    ECL_FUNC_SHOOT_FROM_LASERS = 12,
    ECL_FUNC_ARENA_CIRCLE_SHOTS = 13,
    ECL_FUNC_SHOOT_ALONG_LASERS = 14,
    ECL_FUNC_BURST_AROUND_LARGE_BULLETS = 15, // frame
    ECL_FUNC_FOLLOW_LIFE = 16,
    ECL_FUNC_COUNT = 17,
} ECL_FUNC;

// Lists the opcodes: the name, the number and the handler of each,
// which ecl/handlers.h declares as Ecl_<handler>. Opcodes 0 and 127 do
// nothing. A file with an opcode that is not in this list fails the
// load. LOOP decrements a counter and jumps while it is above 0. 67 to
// 75 fire with each BULLET_AIM in order.
// clang-format off
#define ECL_OPS(X)                                               \
    X(NOP,                         0,    Nop)                    \
    X(DELETE,                      1,    Delete)                 \
    X(JUMP,                        2,    Jump)                   \
    X(LOOP,                        3,    Loop)                   \
    X(SET_INT,                     4,    SetVar)                 \
    X(SET_FLOAT,                   5,    SetVar)                 \
    X(RANDOM_INT,                  6,    RandomInt)              \
    X(RANDOM_INT_FROM,             7,    RandomIntFrom)          \
    X(RANDOM_FLOAT,                8,    RandomFloat)            \
    X(RANDOM_FLOAT_FROM,           9,    RandomFloatFrom)        \
    X(GET_X,                       10,   GetX)                   \
    X(GET_Y,                       11,   GetY)                   \
    X(GET_Z,                       12,   GetZ)                   \
    X(ADD_INT,                     13,   Arith)                  \
    X(SUB_INT,                     14,   Arith)                  \
    X(MUL_INT,                     15,   Arith)                  \
    X(DIV_INT,                     16,   Arith)                  \
    X(MOD_INT,                     17,   Arith)                  \
    X(INCREMENT,                   18,   Increment)              \
    X(DECREMENT,                   19,   Increment)              \
    X(ADD_FLOAT,                   20,   Arith)                  \
    X(SUB_FLOAT,                   21,   Arith)                  \
    X(MUL_FLOAT,                   22,   Arith)                  \
    X(DIV_FLOAT,                   23,   Arith)                  \
    X(MOD_FLOAT,                   24,   Arith)                  \
    X(ANGLE,                       25,   Angle)                  \
    X(NORMALIZE_ANGLE,             26,   NormalizeAngle)         \
    X(COMPARE_INT,                 27,   CompareInt)             \
    X(COMPARE_FLOAT,               28,   CompareFloat)           \
    X(JUMP_LESS,                   29,   JumpIf)                 \
    X(JUMP_LESS_EQUAL,             30,   JumpIf)                 \
    X(JUMP_EQUAL,                  31,   JumpIf)                 \
    X(JUMP_GREATER,                32,   JumpIf)                 \
    X(JUMP_GREATER_EQUAL,          33,   JumpIf)                 \
    X(JUMP_NOT_EQUAL,              34,   JumpIf)                 \
    X(CALL,                        35,   CallSub)                \
    X(RETURN,                      36,   Return)                 \
    X(CALL_LESS,                   37,   CallIf)                 \
    X(CALL_LESS_EQUAL,             38,   CallIf)                 \
    X(CALL_EQUAL,                  39,   CallIf)                 \
    X(CALL_GREATER,                40,   CallIf)                 \
    X(CALL_GREATER_EQUAL,          41,   CallIf)                 \
    X(CALL_NOT_EQUAL,              42,   CallIf)                 \
    X(SET_POS,                     43,   SetPos)                 \
    X(SET_VELOCITY,                44,   SetVelocity)            \
    X(SET_ANGLE_SPEED,             45,   SetAngleSpeed)          \
    X(SET_ANGULAR_VELOCITY,        46,   SetAngularVelocity)     \
    X(SET_SPEED,                   47,   SetSpeed)               \
    X(SET_ACCELERATION,            48,   SetAcceleration)        \
    X(RANDOM_ANGLE,                49,   RandomAngle)            \
    X(RANDOM_ANGLE_IN_BOUNDS,      50,   RandomAngleInBounds)    \
    X(AIM_AT_PLAYER,               51,   AimAtPlayer)            \
    X(MOVE_ANGLE_OUT,              52,   MoveAngle)              \
    X(MOVE_ANGLE_OUT4,             53,   MoveAngle)              \
    X(MOVE_ANGLE_IN,               54,   MoveAngle)              \
    X(MOVE_ANGLE_IN4,              55,   MoveAngle)              \
    X(MOVE_TO_LINEAR,              56,   MoveTo)                 \
    X(MOVE_TO_OUT,                 57,   MoveTo)                 \
    X(MOVE_TO_OUT4,                58,   MoveTo)                 \
    X(MOVE_TO_IN,                  59,   MoveTo)                 \
    X(MOVE_TO_IN4,                 60,   MoveTo)                 \
    X(MOVE_TIME_OUT,               61,   MoveTime)               \
    X(MOVE_TIME_OUT4,              62,   MoveTime)               \
    X(MOVE_TIME_IN,                63,   MoveTime)               \
    X(MOVE_TIME_IN4,               64,   MoveTime)               \
    X(SET_BOUNDS,                  65,   SetBounds)              \
    X(CLEAR_BOUNDS,                66,   ClearBounds)            \
    X(FIRE_FAN_AT_PLAYER,          67,   Fire)                   \
    X(FIRE_FAN,                    68,   Fire)                   \
    X(FIRE_RING_AT_PLAYER,         69,   Fire)                   \
    X(FIRE_RING,                   70,   Fire)                   \
    X(FIRE_RING_OFFSET_AT_PLAYER,  71,   Fire)                   \
    X(FIRE_RING_OFFSET,            72,   Fire)                   \
    X(FIRE_RANDOM_ANGLE,           73,   Fire)                   \
    X(FIRE_RING_RANDOM_SPEED,      74,   Fire)                   \
    X(FIRE_RANDOM,                 75,   Fire)                   \
    X(SET_INTERVAL,                76,   SetInterval)            \
    X(SET_INTERVAL_RANDOM,         77,   SetIntervalRandom)      \
    X(HOLD_FIRE,                   78,   HoldFire)               \
    X(RELEASE_FIRE,                79,   ReleaseFire)            \
    X(FIRE_AGAIN,                  80,   FireAgain)              \
    X(SET_SHOT_OFFSET,             81,   SetShotOffset)          \
    X(SET_SHOT_EXTRAS,             82,   SetShotExtras)          \
    X(CLEAR_BULLETS,               83,   ClearBullets)           \
    X(SET_SHOT_SOUND,              84,   SetShotSound)           \
    X(LASER,                       85,   SpawnLaser)             \
    X(LASER_AT_PLAYER,             86,   SpawnLaser)             \
    X(SET_LASER_INDEX,             87,   SetLaserIndex)          \
    X(TURN_LASER,                  88,   TurnLaser)              \
    X(AIM_LASER,                   89,   AimLaser)               \
    X(MOVE_LASER,                  90,   MoveLaser)              \
    X(TEST_LASER,                  91,   TestLaser)              \
    X(END_LASER,                   92,   EndLaser)               \
    X(START_SPELL_CARD,            93,   StartSpellCard)         \
    X(END_SPELL_CARD,              94,   EndSpellCard)           \
    X(SPAWN,                       95,   Spawn)                  \
    X(KILL_ALL,                    96,   KillAll)                \
    X(START_SCRIPT,                97,   StartScript)            \
    X(SET_TURNS,                   98,   SetTurns)               \
    X(START_SPRITE_SCRIPT,         99,   StartSpriteScript)      \
    X(SET_DEATH_EFFECTS,           100,  SetDeathEffects)        \
    X(SET_BOSS,                    101,  SetBoss)                \
    X(ADD_ORBIT,                   102,  AddOrbit)               \
    X(SET_HITBOX,                  103,  SetHitbox)              \
    X(SET_CONTACT_DAMAGE,          104,  SetContactDamage)       \
    X(SET_TAKES_DAMAGE,            105,  SetTakesDamage)         \
    X(PLAY_SOUND,                  106,  PlaySound)              \
    X(SET_DEATH,                   107,  SetDeath)               \
    X(SET_DEATH_SUB,               108,  SetDeathSub)            \
    X(SET_INTERRUPT,               109,  SetInterrupt)           \
    X(INTERRUPT,                   110,  InterruptSub)           \
    X(SET_LIFE,                    111,  SetLife)                \
    X(SET_CALLBACK_TIMER,          112,  SetCallbackTimer)       \
    X(SET_LIFE_CALLBACK,           113,  SetLifeCallback)        \
    X(SET_LIFE_CALLBACK_SUB,       114,  SetLifeCallbackSub)     \
    X(SET_TIME_CALLBACK,           115,  SetTimeCallback)        \
    X(SET_TIME_CALLBACK_SUB,       116,  SetTimeCallbackSub)     \
    X(SET_SHOOTABLE,               117,  SetShootable)           \
    X(SPAWN_EFFECT,                118,  SpawnEffect)            \
    X(DROP_ITEMS,                  119,  DropItems)              \
    X(SET_ROTATE_SPRITE,           120,  SetRotateSprite)        \
    X(CALL_FUNC,                   121,  CallFunc)               \
    X(SET_FRAME_FUNC,              122,  SetFrameFunc)           \
    X(ADD_TIME,                    123,  AddTime)                \
    X(DROP_ITEM,                   124,  DropItem)               \
    X(RESUME_STAGE,                125,  ResumeStage)            \
    X(SET_BOSS_LIVES,              126,  SetBossLives)           \
    X(NOP_127,                     127,  Nop)                    \
    X(INTERRUPT_SCRIPT,            128,  InterruptScript)        \
    X(INTERRUPT_SPRITE_SCRIPT,     129,  InterruptSpriteScript)  \
    X(SET_NO_CALL_STACK,           130,  SetNoCallStack)         \
    X(SET_RANK_GROWTH,             131,  SetRankGrowth)          \
    X(SET_HIDDEN,                  132,  SetHidden)              \
    X(DEATH_SUB_ON_TIMER,          133,  DeathSubOnTimer)        \
    X(FORGET_LASERS,               134,  ForgetLasers)           \
    X(SET_KEEP_SPELL_CARD,         135,  SetKeepSpellCard)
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

// Holds one parsed instruction. args holds the argument words as the file
// stores them. Operands are resolved from them, and opcodes 18 and 19
// write through an operand that names no variable into args itself.
typedef struct {
    int32_t time;
    int16_t opcode;
    uint8_t difficulty_mask;
    int32_t target; // the instruction a jump goes to
    int32_t args[ECL_ARG_COUNT];
    char *text; // the spell card name of opcode 93, in UTF-8
} ECL_INSTR;

// Holds the instructions of a subroutine. The last one has time
// M_END_TIME and never runs.
typedef struct {
    ECL_INSTR *instrs;
    int32_t count;
} ECL_SUB;

// Selects what an entry of the timeline does on its frame. The spawn
// entries do nothing while a boss is present. A spawn without its own
// values gives the enemy the life and score of its subroutine and an item
// from the drop table. A random spawn places the enemy at random in the
// player area on each axis whose position is -990 or less. A mirrored
// spawn mirrors the enemy after its first frame.
typedef enum {
    ECL_TIMELINE_SPAWN = 0,
    ECL_TIMELINE_SPAWN_DEFAULT = 1,
    ECL_TIMELINE_SPAWN_MIRRORED = 2,
    ECL_TIMELINE_SPAWN_MIRRORED_DEFAULT = 3,
    ECL_TIMELINE_SPAWN_RANDOM = 4,
    ECL_TIMELINE_SPAWN_RANDOM_DEFAULT = 5,
    ECL_TIMELINE_SPAWN_RANDOM_MIRRORED = 6,
    ECL_TIMELINE_SPAWN_RANDOM_MIRRORED_DEFAULT = 7,
    // Starts dialogue arg + 10 * the character, or 3 + 10 * the character
    // for arg 1 on easy stage 5.
    ECL_TIMELINE_START_MSG = 8,
    ECL_TIMELINE_WAIT_MSG = 9, // waits while Gui_MsgHoldsTimeline holds
    ECL_TIMELINE_INTERRUPT_BOSS = 10,
    ECL_TIMELINE_SET_POWER = 11, // sets the power to arg
    ECL_TIMELINE_WAIT_BOSS = 12, // waits while boss arg is active
} ECL_TIMELINE_OP;

// Holds one entry of the timeline. The last entry has a negative time.
typedef struct {
    int16_t time;
    int16_t opcode; // ECL_TIMELINE_OP
    int16_t arg; // the subroutine of a spawn
    union {
        // A negative life or score is the subroutine's own. The item is
        // as in Enemy_Spawn.
        struct {
            VEC3 pos;
            int16_t life;
            int16_t item;
            int32_t score;
        } spawn;
        // The file stores these two in the bytes of spawn.pos.x and
        // spawn.pos.y.
        struct {
            int32_t boss;
            int32_t interrupt;
        } interrupt;
    } args;
} ECL_TIMELINE_ENTRY;

// Loads the enemy script file of g_Session->run.stage. A file whose
// subroutine table, timeline or instructions run past its end, that has an
// opcode that is not an ECL_OP, that names a subroutine it does not have,
// that jumps to a position that is not an instruction, or whose spell card
// names are not CP932 text, fails the load.
RESULT Ecl_Load(void);

// Frees the file loaded by Ecl_Load.
void Ecl_Free(void);

// Returns the timeline of the loaded file.
const ECL_TIMELINE_ENTRY *Ecl_GetTimeline(void);

// Returns instruction pc of subroutine sub of the loaded file.
ECL_INSTR *Ecl_GetInstr(int16_t sub, int32_t pc);

// Returns whether sub names a subroutine of the loaded file.
bool Ecl_IsSub(int32_t sub);

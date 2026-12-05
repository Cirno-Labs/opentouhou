#pragma once

#include "core/base/result.h"
#include "core/math/vec.h"

#include <stdint.h>

// Loads an enemy script file (ECL) and holds it as module state, so that
// the runner (ecl/ecl.h) and the timelines of enemy.h can read it.

#define ECL_TIMELINE_COUNT 16
#define ECL_ARG_COUNT 16
#define ECL_SPELL_CARD_COUNT 141

// Selects one of the pattern functions that an enemy script calls once
// (opcode 121) or sets as the frame function of its state (opcode 122).
// Scripts pick them by number, so the numbers are fixed. Each function
// receives word 1 of the instruction that selected it.
typedef enum {
    ECL_FUNC_NONE = -1,
    // Takes the position, velocity and angle of boss arg.
    ECL_FUNC_WARP_TO_BOSS = 0,
    // Shakes, flashes and turns the bullets not turned yet.
    ECL_FUNC_SPIN_BULLETS = 1,
    ECL_FUNC_FANS_FROM_NEAR_BULLETS = 2,
    ECL_FUNC_NOP = 3,
    // Puts the position of a tall bullet into floats 0 and 1.
    ECL_FUNC_TALL_BULLET_TO_EFFECT = 4,
    ECL_FUNC_COPY_BOSS_CIRCLE = 5,
    ECL_FUNC_FANS_BACK_FROM_BULLETS = 6,
    ECL_FUNC_TURN_AT_LASER_EDGES = 7,
    ECL_FUNC_DEFLECT_OFF_LASERS = 8,
    ECL_FUNC_START_PETALS_FALLING = 9,
    ECL_FUNC_SLOW_DOWN = 10, // sets the game speed to 1 / arg
    ECL_FUNC_END_SLOW_DOWN = 11,
    ECL_FUNC_BURST_TALL_BULLETS = 12, // by difficulty
    ECL_FUNC_TURN_BULLETS_BELOW = 13,
    ECL_FUNC_AIM_TURNED_BULLETS = 14,
    ECL_FUNC_FLASH = 15,
    ECL_FUNC_FIRE_BACK_FROM_UNTURNED = 16,
    ECL_FUNC_BULLETS_TO_ENEMIES = 17,
    ECL_FUNC_COUNT_UNTURNED = 18, // into ints 0
    ECL_FUNC_FADE_OUT_MUSIC = 19,
    ECL_FUNC_PLAY_BOSS_MUSIC = 20,
    ECL_FUNC_BURST_TALL_BULLETS_FIXED = 21,
    ECL_FUNC_FIRE_FROM_TALL_BULLETS = 22,
    ECL_FUNC_FIRE_FROM_TALL_BULLETS_2 = 23,
    ECL_FUNC_COUNT = 24,
} ECL_FUNC;

// Lists the opcodes: the name, the number and the handler of each,
// which ecl/handlers.h declares as Ecl_<handler>. Opcodes 0, 127 and
// 141 do nothing. A file with an opcode that is not in this list fails
// the load. LOOP decrements a counter and jumps while it is above 0. 59
// to 61 move in one mode for a number of frames. 64 to 72 fire with
// each BULLET_AIM in order. READ_UNUSED reads a value that nothing
// uses. POLAR sets x and y from an angle and a distance.
// RANDOM_SIDE_ANGLE picks an angle toward the side of the player.
// clang-format off
#define ECL_OPS(X)                                               \
    X(NOP,                         0,    Nop)                    \
    X(DELETE,                      1,    Delete)                 \
    X(JUMP,                        2,    Jump)                   \
    X(LOOP,                        3,    Loop)                   \
    X(SET_INT,                     4,    SetInt)                 \
    X(SET_FLOAT,                   5,    SetFloat)               \
    X(RANDOM_INT,                  6,    RandomInt)              \
    X(RANDOM_INT_FROM,             7,    RandomIntFrom)          \
    X(RANDOM_FLOAT,                8,    RandomFloat)            \
    X(RANDOM_FLOAT_FROM,           9,    RandomFloatFrom)        \
    X(RANDOM_SIGN_INT,             10,   RandomSignInt)          \
    X(RANDOM_SIGN_FLOAT,           11,   RandomSignFloat)        \
    X(ADD_INT,                     12,   ArithInt)               \
    X(SUB_INT,                     13,   ArithInt)               \
    X(MUL_INT,                     14,   ArithInt)               \
    X(DIV_INT,                     15,   ArithInt)               \
    X(MOD_INT,                     16,   ArithInt)               \
    X(INCREMENT,                   17,   Increment)              \
    X(DECREMENT,                   18,   Increment)              \
    X(ADD_FLOAT,                   19,   ArithFloat)             \
    X(SUB_FLOAT,                   20,   ArithFloat)             \
    X(MUL_FLOAT,                   21,   ArithFloat)             \
    X(DIV_FLOAT,                   22,   ArithFloat)             \
    X(MOD_FLOAT,                   23,   ArithFloat)             \
    X(SIN,                         24,   Sin)                    \
    X(COS,                         25,   Cos)                    \
    X(ANGLE,                       26,   Angle)                  \
    X(INTERPOLATE,                 27,   SetInterp)              \
    X(JUMP_EQUAL_INT,              28,   JumpIfInt)              \
    X(JUMP_EQUAL_FLOAT,            29,   JumpIfFloat)            \
    X(JUMP_NOT_EQUAL_INT,          30,   JumpIfInt)              \
    X(JUMP_NOT_EQUAL_FLOAT,        31,   JumpIfFloat)            \
    X(JUMP_LESS_INT,               32,   JumpIfInt)              \
    X(JUMP_LESS_FLOAT,             33,   JumpIfFloat)            \
    X(JUMP_LESS_EQUAL_INT,         34,   JumpIfInt)              \
    X(JUMP_LESS_EQUAL_FLOAT,       35,   JumpIfFloat)            \
    X(JUMP_GREATER_INT,            36,   JumpIfInt)              \
    X(JUMP_GREATER_FLOAT,          37,   JumpIfFloat)            \
    X(JUMP_GREATER_EQUAL_INT,      38,   JumpIfInt)              \
    X(JUMP_GREATER_EQUAL_FLOAT,    39,   JumpIfFloat)            \
    X(NORMALIZE_ANGLE,             40,   NormalizeAngle)         \
    X(CALL,                        41,   CallSub)                \
    X(RETURN,                      42,   Return)                 \
    X(GET_BOSS_INT,                43,   GetBossInt)             \
    X(GET_BOSS_FLOAT,              44,   GetBossFloat)           \
    X(WAIT,                        45,   Wait)                   \
    X(SET_POS,                     46,   SetPos)                 \
    X(SET_VELOCITY,                47,   SetVelocity)            \
    X(SET_ANGULAR_VELOCITY,        48,   SetAngularVelocity)     \
    X(SET_SPEED,                   49,   SetSpeed)               \
    X(SET_ACCELERATION,            50,   SetAcceleration)        \
    X(RANDOM_FLOAT_BETWEEN,        51,   RandomFloatBetween)     \
    X(RANDOM_ANGLE_IN_BOUNDS,      52,   RandomAngleInBounds)    \
    X(AIM_AT_PLAYER,               53,   AimAtPlayer)            \
    X(MOVE_ANGLE,                  54,   MoveAngle)              \
    X(MOVE_TO,                     55,   MoveTo)                 \
    X(MOVE_CIRCLE,                 56,   MoveCircle)             \
    X(SET_CIRCLE_RADIUS,           57,   SetCircleRadius)        \
    X(SET_CIRCLE_ANGLE,            58,   SetCircleAngle)         \
    X(TIME_ANGLE_MOVE,             59,   TimeAngleMove)          \
    X(TIME_CIRCLE_MOVE,            60,   TimeCircleMove)         \
    X(TIME_MOVE_TO,                61,   TimeMoveTo)             \
    X(SET_BOUNDS,                  62,   SetBounds)              \
    X(CLEAR_BOUNDS,                63,   ClearBounds)            \
    X(FIRE_FAN_AT_PLAYER,          64,   Fire)                   \
    X(FIRE_FAN,                    65,   Fire)                   \
    X(FIRE_RING_AT_PLAYER,         66,   Fire)                   \
    X(FIRE_RING,                   67,   Fire)                   \
    X(FIRE_RING_OFFSET_AT_PLAYER,  68,   Fire)                   \
    X(FIRE_RING_OFFSET,            69,   Fire)                   \
    X(FIRE_RANDOM_ANGLE,           70,   Fire)                   \
    X(FIRE_RING_RANDOM_SPEED,      71,   Fire)                   \
    X(FIRE_RANDOM,                 72,   Fire)                   \
    X(SET_INTERVAL,                73,   SetInterval)            \
    X(SET_INTERVAL_RANDOM,         74,   SetInterval)            \
    X(HOLD_FIRE,                   75,   HoldFire)               \
    X(RELEASE_FIRE,                76,   ReleaseFire)            \
    X(FIRE_AGAIN,                  77,   FireAgain)              \
    X(SET_SHOT_OFFSET,             78,   SetShotOffset)          \
    X(SET_SHOT_COMMAND,            79,   SetShotCommand)         \
    X(CLEAR_BULLETS,               80,   ClearBullets)           \
    X(SET_SHOT_SOUND,              81,   SetShotSound)           \
    X(LASER,                       82,   SpawnLaser)             \
    X(LASER_AT_PLAYER,             83,   SpawnLaser)             \
    X(SET_LASER_INDEX,             84,   SetLaserIndex)          \
    X(TURN_LASER,                  85,   TurnLaser)              \
    X(AIM_LASER,                   86,   AimLaser)               \
    X(MOVE_LASER,                  87,   MoveLaser)              \
    X(TEST_LASER,                  88,   TestLaser)              \
    X(END_LASER,                   89,   EndLaser)               \
    X(START_SPELL_CARD,            90,   StartSpellCard)         \
    X(END_SPELL_CARD,              91,   EndSpellCard)           \
    X(SPAWN,                       92,   Spawn)                  \
    X(SPAWN_RELATIVE,              93,   Spawn)                  \
    X(CLEAR_ENEMIES,               94,   ClearEnemies)           \
    X(START_SCRIPT,                95,   StartScript)            \
    X(SET_TURNS,                   96,   SetTurns)               \
    X(START_SPRITE_SCRIPT,         97,   StartSpriteScript)      \
    X(SET_DEATH_EFFECTS,           98,   SetDeathEffects)        \
    X(SET_BOSS,                    99,   SetBoss)                \
    X(ADD_ORBIT,                   100,  AddOrbit)               \
    X(SET_HITBOX,                  101,  SetHitbox)              \
    X(SET_CONTACT_DAMAGE,          102,  SetContactDamage)       \
    X(SET_TAKES_DAMAGE,            103,  SetTakesDamage)         \
    X(SET_HIT_BY_SHOTS,            104,  SetHitByShots)          \
    X(PLAY_SOUND,                  105,  PlaySound)              \
    X(SET_DEATH,                   106,  SetDeath)               \
    X(SET_DEATH_SUB,               107,  SetDeathSub)            \
    X(SET_INTERRUPT,               108,  SetInterrupt)           \
    X(INTERRUPT,                   109,  InterruptSub)           \
    X(SET_LIFE,                    110,  SetLife)                \
    X(SET_CALLBACK_TIMER,          111,  SetCallbackTimer)       \
    X(SET_LIFE_CALLBACK,           112,  SetLifeCallback)        \
    X(SET_LIFE_CALLBACK_SUB,       113,  SetLifeCallbackSub)     \
    X(SET_TIME_CALLBACK,           114,  SetTimeCallback)        \
    X(SET_TIME_CALLBACK_SUB,       115,  SetTimeCallbackSub)     \
    X(SET_SHOOTABLE,               116,  SetShootable)           \
    X(SPAWN_EFFECT,                117,  SpawnEffect)            \
    X(SPAWN_MOVING_EFFECT,         118,  SpawnMovingEffect)      \
    X(DROP_ITEMS,                  119,  DropItems)              \
    X(SET_ROTATE_SPRITE,           120,  SetRotateSprite)        \
    X(CALL_FUNC,                   121,  CallFunc)               \
    X(SET_FRAME_FUNC,              122,  SetFrameFunc)           \
    X(ADD_TIME,                    123,  AddTime)                \
    X(DROP_ITEM,                   124,  DropItem)               \
    X(SET_STAGE_LABEL,             125,  SetStageLabel)          \
    X(SET_BOSS_LIVES,              126,  SetBossLives)           \
    X(NOP_127,                     127,  Nop)                    \
    X(INTERRUPT_SCRIPT,            128,  InterruptScript)        \
    X(INTERRUPT_SPRITE_SCRIPT,     129,  InterruptSpriteScript)  \
    X(SET_NO_CALL_STACK,           130,  SetNoCallStack)         \
    X(SET_RANK_GROWTH,             131,  SetRankGrowth)          \
    X(SET_HIDDEN,                  132,  SetHidden)              \
    X(DEATH_SUB_ON_TIMER,          133,  DeathSubOnTimer)        \
    X(FORGET_LASERS,               134,  ForgetLasers)           \
    X(SET_KEEP_SPELL_CARD,         135,  SetKeepSpellCard)       \
    X(SET_GRAZEABLE,               136,  SetGrazeable)           \
    X(SET_STAYS_OFF_SCREEN,        137,  SetStaysOffScreen)      \
    X(SET_TRAIL,                   138,  SetTrail)               \
    X(SET_BOSS_SECTION,            139,  SetBossSection)         \
    X(SET_EFFECT_COLOR,            140,  SetEffectColor)         \
    X(NOP_141,                     141,  Nop)                    \
    X(SET_INVULNERABLE,            142,  SetInvulnerable)        \
    X(CLEAR_BULLETS_IN_CIRCLE,     143,  ClearBulletsInCircle)   \
    X(SET_PERIODIC_CALL,           144,  SetPeriodicCall)        \
    X(INTERRUPT_BOSS,              145,  InterruptBoss)          \
    X(DELETE_BULLETS,              146,  DeleteBullets)          \
    X(READ_UNUSED,                 147,  ReadUnused)             \
    X(SET_LIFE_CALLBACK_AT,        148,  SetLifeCallbackAt)      \
    X(SET_SPELL_CIRCLE,            149,  SetSpellCircle)         \
    X(SET_SPRITE_ROTATION,         150,  SetSpriteRotation)      \
    X(POLAR,                       151,  Polar)                  \
    X(SET_LASER_ANGLE,             152,  SetLaserAngle)          \
    X(SET_EXTRA_HITBOX,            153,  SetExtraHitbox)         \
    X(DROP_POINT_ITEMS,            154,  DropPointItems)         \
    X(RANDOM_SIDE_ANGLE,           155,  RandomSideAngle)        \
    X(HIDE_LASER_ORIGIN,           156,  HideLaserOrigin)        \
    X(SET_LASER_LENGTH,            157,  SetLaserLength)         \
    X(SET_LASER_OFFSETS,           158,  SetLaserOffsets)        \
    X(LERP,                        159,  Lerp)                   \
    X(ADD_CHERRY,                  160,  AddCherry)              \
    X(SET_HALTED_BY_BOMB,          161,  SetHaltedByBomb)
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

// Holds one argument word, which an opcode reads as an int or a float.
typedef union {
    int32_t i;
    float f;
} ECL_ARG;

// Holds one parsed instruction. Normally bit n of param_mask marks word n
// as a variable. For opcodes 64 to 72, bits 0 and 1 are the two halves of
// word 0 (sprite, color), then bits 2 to 7 are words 1 to 6. For 82 and
// 83, bit 1 is the high half of word 0 (color), then bit n + 1 is word n.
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
    char *text; // the spell card name of opcode 90, in UTF-8
} ECL_INSTR;

// Holds the instructions of a subroutine. The last one has time -1 and
// never runs.
typedef struct {
    ECL_INSTR *instrs;
    int32_t count;
} ECL_SUB;

// Selects what an entry of a timeline does on its frame. The spawn
// entries do nothing while a boss is present. A spawn without its own
// values gives the enemy the life and score of its subroutine and an item
// from the drop table. A random spawn places the enemy at random in the
// player area on each axis whose position is -990 or less. The mirrored
// spawns 2 and 3 mirror the enemy before its first frame, 6 and 7 after
// it.
typedef enum {
    ECL_TIMELINE_SPAWN = 0,
    ECL_TIMELINE_SPAWN_DEFAULT = 1,
    ECL_TIMELINE_SPAWN_MIRRORED = 2,
    ECL_TIMELINE_SPAWN_MIRRORED_DEFAULT = 3,
    ECL_TIMELINE_SPAWN_RANDOM = 4,
    ECL_TIMELINE_SPAWN_RANDOM_DEFAULT = 5,
    ECL_TIMELINE_SPAWN_RANDOM_MIRRORED = 6,
    ECL_TIMELINE_SPAWN_RANDOM_MIRRORED_DEFAULT = 7,
    ECL_TIMELINE_START_MSG = 8, // starts dialogue arg + 10 * the character
    ECL_TIMELINE_WAIT_MSG = 9, // waits while Gui_MsgHoldsTimeline holds
    ECL_TIMELINE_INTERRUPT_BOSS = 10,
    ECL_TIMELINE_SET_POWER = 11, // sets the power to arg
    ECL_TIMELINE_WAIT_BOSS = 12, // waits while boss arg is active
} ECL_TIMELINE_OP;

// Holds one entry of a timeline. The last entry has a negative time.
typedef struct {
    int16_t time;
    int16_t opcode; // ECL_TIMELINE_OP
    int16_t arg; // the subroutine of a spawn
    union {
        // A negative life or score is the subroutine's own. The item is
        // as in Enemy_Spawn.
        struct {
            VEC3 pos;
            int32_t life;
            int32_t item;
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
// header, subroutine table, timelines or instructions run past its end,
// that has an opcode that is not an ECL_OP, whose instruction is shorter
// than its opcode reads, that jumps to a
// position that is not an instruction of its subroutine, that names a
// subroutine, pattern function or curve it does not have, or whose spell
// card has no CP932 name in its 48 bytes or a number past the last card,
// fails the load.
RESULT Ecl_Load(void);

// Frees the file loaded by Ecl_Load.
void Ecl_Free(void);

// Returns the number of timelines of the loaded file.
int32_t Ecl_GetTimelineCount(void);

// Returns timeline index of the loaded file, ended by a negative time.
const ECL_TIMELINE_ENTRY *Ecl_GetTimeline(int32_t index);

// Returns instruction pc of subroutine sub of the loaded file.
ECL_INSTR *Ecl_GetInstr(int16_t sub, int32_t pc);

// Returns whether sub names a subroutine of the loaded file.
bool Ecl_IsSub(int32_t sub);

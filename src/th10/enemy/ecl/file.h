#pragma once

#include "core/base/result.h"

#include <stdint.h>

// Loads a stage's ECL v2 files, the stage file and those it includes, and
// holds their subroutines as one table that calls look up by name, for the
// runner (ecl/vm.h) and the enemy pool.

// The ANM slot of each of the ECL_ANM_FILE_COUNT files a script picks
// from: file 0 is bullet.anm, the others the stage file's ANIM list.
#define ECL_ANM_FILE_COUNT 8
#define ECL_ANM_SLOT_BULLET 7
#define ECL_ANM_SLOT_FIRST_LISTED 9

// Lists the opcodes that have a handler: the name, the number, the handler
// of each, which ecl/vm.h declares as EnemyEcl_<handler>, and the word of
// its arguments that holds the length of the subroutine name it carries,
// or -1. A name is a length word and that many bytes, NUL-padded. The
// VM's own opcodes, 0 to 87, come first, then the enemy's that the port
// runs, 0x100 and up. The binary operators pop the right operand first
// and push the result; the comparisons push an int.
// DECREMENT pushes a variable's value, then stores it less 1.
// clang-format off
#define ECL_OPS(X)                                                    \
    X(NOP,                    0,   Nop,             -1)               \
    X(DELETE,                 1,   Delete,          -1)               \
    X(RETURN,                 10,  Return,          -1)               \
    X(CALL,                   11,  CallSub,         0)                \
    X(JUMP,                   12,  Jump,            -1)               \
    X(JUMP_ZERO,              13,  JumpIf,          -1)               \
    X(JUMP_NOT_ZERO,          14,  JumpIf,          -1)               \
    X(SPAWN_CHILD,            15,  SpawnChild,      0)                \
    X(SPAWN_CHILD_ID,         16,  SpawnChild,      0)                \
    X(KILL_CHILD,             17,  KillChild,       -1)               \
    X(PAUSE_CHILD,            18,  PauseChild,      -1)               \
    X(RESUME_CHILD,           19,  PauseChild,      -1)               \
    X(SET_CHILD_STATE,        20,  SetChildState,   -1)               \
    X(KILL_CHILDREN,          21,  KillChildren,    -1)               \
    X(DEBUG_PRINT,            30,  DebugPrint,      -1)               \
    X(STACK_ALLOC,            40,  StackAlloc,      -1)               \
    X(STACK_FREE,             41,  StackFree,       -1)               \
    X(PUSH_INT,               42,  PushInt,         -1)               \
    X(POP_INT,                43,  PopInt,          -1)               \
    X(PUSH_FLOAT,             44,  PushFloat,       -1)               \
    X(POP_FLOAT,              45,  PopFloat,        -1)               \
    X(ADD_INT,                50,  BinaryInt,       -1)               \
    X(ADD_FLOAT,              51,  BinaryFloat,     -1)               \
    X(SUB_INT,                52,  BinaryInt,       -1)               \
    X(SUB_FLOAT,              53,  BinaryFloat,     -1)               \
    X(MUL_INT,                54,  BinaryInt,       -1)               \
    X(MUL_FLOAT,              55,  BinaryFloat,     -1)               \
    X(DIV_INT,                56,  BinaryInt,       -1)               \
    X(DIV_FLOAT,              57,  BinaryFloat,     -1)               \
    X(MOD_INT,                58,  BinaryInt,       -1)               \
    X(EQUAL_INT,              59,  BinaryInt,       -1)               \
    X(EQUAL_FLOAT,            60,  BinaryFloat,     -1)               \
    X(NOT_EQUAL_INT,          61,  BinaryInt,       -1)               \
    X(NOT_EQUAL_FLOAT,        62,  BinaryFloat,     -1)               \
    X(LESS_INT,               63,  BinaryInt,       -1)               \
    X(LESS_FLOAT,             64,  BinaryFloat,     -1)               \
    X(LESS_EQUAL_INT,         65,  BinaryInt,       -1)               \
    X(LESS_EQUAL_FLOAT,       66,  BinaryFloat,     -1)               \
    X(GREATER_INT,            67,  BinaryInt,       -1)               \
    X(GREATER_FLOAT,          68,  BinaryFloat,     -1)               \
    X(GREATER_EQUAL_INT,      69,  BinaryInt,       -1)               \
    X(GREATER_EQUAL_FLOAT,    70,  BinaryFloat,     -1)               \
    X(NOT_INT,                71,  UnaryInt,        -1)               \
    X(NOT_FLOAT,              72,  UnaryFloat,      -1)               \
    X(OR,                     73,  BinaryInt,       -1)               \
    X(AND,                    74,  BinaryInt,       -1)               \
    X(BIT_XOR,                75,  BinaryInt,       -1)               \
    X(BIT_OR,                 76,  BinaryInt,       -1)               \
    X(BIT_AND,                77,  BinaryInt,       -1)               \
    X(DECREMENT,              78,  Decrement,       -1)               \
    X(SIN,                    79,  UnaryFloat,      -1)               \
    X(COS,                    80,  UnaryFloat,      -1)               \
    X(POLAR,                  81,  Polar,           -1)               \
    X(NORMALIZE_ANGLE,        82,  NormalizeAngle,  -1)               \
    X(WAIT,                   83,  Wait,            -1)               \
    X(NEGATE_INT,             84,  UnaryInt,        -1)               \
    X(NEGATE_FLOAT,           85,  UnaryFloat,      -1)               \
    X(LENGTH_SQUARED,         86,  LengthSquared,   -1)               \
    X(ANGLE,                  87,  Angle,           -1)               \
    X(SPAWN,                  0x100, Spawn,               0)          \
    X(SPAWN_ABS,              0x101, Spawn,               0)          \
    X(SELECT_ANM,             0x102, SelectAnm,           -1)         \
    X(SET_SPRITE,             0x103, SetSprite,           -1)         \
    X(SPAWN_MIRRORED,         0x104, Spawn,               0)          \
    X(SPAWN_ABS_MIRRORED,     0x105, Spawn,               0)          \
    X(SET_MAIN_SPRITE,        0x106, SetMainSprite,       -1)         \
    X(EFFECT_AT,              0x107, Effect,              -1)         \
    X(EFFECT,                 0x108, Effect,              -1)         \
    X(SPAWN_NO_BOSS,          0x109, Spawn,               0)          \
    X(SPAWN_ABS_NO_BOSS,      0x10a, Spawn,               0)          \
    X(SPAWN_MIRRORED_NO_BOSS, 0x10b, Spawn,               0)          \
    X(SPAWN_ABS_MIRRORED_NO_BOSS,0x10c,Spawn,             0)          \
    X(SET_SPRITE_ALT,         0x10d, SetSpriteAlt,        -1)         \
    X(MOVE_POS_ABS,           0x118, MovePos,             -1)         \
    X(MOVE_POS_TIME_ABS,      0x119, MovePosTime,         -1)         \
    X(MOVE_POS_REL,           0x11a, MovePos,             -1)         \
    X(MOVE_POS_TIME_REL,      0x11b, MovePosTime,         -1)         \
    X(MOVE_VEL_ABS,           0x11c, MoveVel,             -1)         \
    X(MOVE_VEL_TIME_ABS,      0x11d, MoveVelTime,         -1)         \
    X(MOVE_VEL_REL,           0x11e, MoveVel,             -1)         \
    X(MOVE_VEL_TIME_REL,      0x11f, MoveVelTime,         -1)         \
    X(MOVE_RANDOM_ABS,        0x124, MoveRandom,          -1)         \
    X(MOVE_RANDOM_REL,        0x125, MoveRandom,          -1)         \
    X(MOVE_TO_BOSS_ABS,       0x126, MoveToBoss,          -1)         \
    X(MOVE_TO_BOSS_REL,       0x127, MoveToBoss,          -1)         \
    X(MOVE_ADD_ABS,           0x128, MoveAdd,             -1)         \
    X(MOVE_ADD_REL,           0x129, MoveAdd,             -1)         \
    X(MOVE_ORIGIN_ABS,        0x12a, MoveOrigin,          -1)         \
    X(MOVE_ORIGIN_REL,        0x12b, MoveOrigin,          -1)         \
    X(SET_HITBOX,             0x140, SetHitbox,           -1)         \
    X(SET_CONTACT_BOX,        0x141, SetHitbox,           -1)         \
    X(SET_FLAGS,              0x142, SetFlags,            -1)         \
    X(CLEAR_FLAGS,            0x143, SetFlags,            -1)         \
    X(SET_BOUNDS,             0x144, SetBounds,           -1)         \
    X(CLEAR_BOUNDS,           0x145, SetBounds,           -1)         \
    X(SET_LIFE,               0x14b, SetLife,             -1)         \
    X(SET_BOSS,               0x14c, SetBoss,             -1)         \
    X(SET_INVULNERABLE_TIMER, 0x14f, SetInvulnerableTimer,-1)         \
    X(PLAY_SOUND,             0x150, PlaySound,           -1)         \
    X(SCREEN_EFFECT,          0x151, ShakeScreen,         -1)         \
    X(SET_SHOOT_RANGE,        0x15a, SetShotRange,        -1)         \
    X(SELECT_BY_DIFFICULTY_INT,0x163, SelectByDifficulty, -1)         \
    X(SELECT_BY_DIFFICULTY_FLOAT,0x164,SelectByDifficulty, -1)        \
    X(RESET_SHOOTER,          0x190, ResetShooter,        -1)         \
    X(FIRE,                   0x191, Fire,                -1)         \
    X(SET_SHOT_TYPE,          0x192, SetShotType,         -1)         \
    X(SET_SHOT_OFFSET,        0x193, SetShotOffset,       -1)         \
    X(SET_SHOT_ANGLE,         0x194, SetShotPair,         -1)         \
    X(SET_SHOT_SPEED,         0x195, SetShotPair,         -1)         \
    X(SET_SHOT_COUNT,         0x196, SetShotCount,        -1)         \
    X(SET_SHOT_AIM,           0x197, SetShotAim,          -1)         \
    X(SET_SHOT_SOUND,         0x198, SetShotSound,        -1)         \
    X(SET_SHOT_EX,            0x199, SetShotEx,           -1)         \
    X(BULLETS_TO_ITEMS,       0x19a, ClearAll,            -1)         \
    X(COPY_SHOOTER,           0x19b, CopyShooter,         -1)         \
    X(LASER_LINE,             0x19c, LaserLine,           -1)         \
    X(LASER_BEAM,             0x19d, LaserBeam,           -1)         \
    X(SET_LASER_POS,          0x19e, SetLaserVector,      -1)         \
    X(SET_LASER_VECTOR,       0x19f, SetLaserVector,      -1)         \
    X(SET_LASER_48,           0x1a0, SetLaserValue,       -1)         \
    X(SET_LASER_44,           0x1a1, SetLaserValue,       -1)         \
    X(SET_LASER_3C,           0x1a2, SetLaserValue,       -1)         \
    X(SET_LASER_440,          0x1a3, SetLaserValue,       -1)         \
    X(CLEAR_RADIUS_TO_ITEMS,  0x1a4, ClearRadius,         -1)         \
    X(CLEAR_RADIUS,           0x1a5, ClearRadius,         -1)         \
    X(SET_SHOT_COUNT_RANK_3,  0x1a9, SetShotCountByRank3, -1)         \
    X(LASER_LINE_UNFLAGGED,   0x1ac, LaserLine,           -1)         \
    X(LASER_BEAM_UNFLAGGED,   0x1ad, LaserBeam,           -1)         \
    X(ANGLE_TO_PLAYER,        0x1ae, AngleToPlayer,       -1)         \
    X(SET_SHOT_SPEED_DIFFICULTY,0x1b3, SetShotSpeedByDifficulty,-1)   \
    X(SET_SHOT_COUNT_DIFFICULTY,0x1b4, SetShotCountByDifficulty,-1)
// clang-format on

// Lists the enemy's opcodes, 0x100 and up, that the port does not run
// yet: the name, the number and the name word as in ECL_OPS. A file may
// hold them; running one fails the run (ecl/vm.h). In both lists the _ABS
// opcodes act on the absolute motion, the _REL ones on the relative
// motion that adds to it, and the _NO_BOSS spawns do nothing while boss 0
// is set.
// clang-format off
#define ECL_PENDING_OPS(X)                                            \
    X(SPAWN_3D,                  0x10e, 0)                            \
    X(SPAWN_3D_NO_BOSS,          0x10f, 0)                            \
    X(EFFECT_BACK_AT,            0x110, -1)                           \
    X(EFFECT_ROTATED,            0x111, -1)                           \
    X(MOVE_ORBIT_ABS,            0x120, -1)                           \
    X(MOVE_ORBIT_TIME_ABS,       0x121, -1)                           \
    X(MOVE_ORBIT_REL,            0x122, -1)                           \
    X(MOVE_ORBIT_TIME_REL,       0x123, -1)                           \
    X(CLEAR_EXTRA_DROPS,         0x146, -1)                           \
    X(ADD_EXTRA_DROP,            0x147, -1)                           \
    X(SET_DROP_SPREAD,           0x148, -1)                           \
    X(DROP_ITEMS,                0x149, -1)                           \
    X(SET_MAIN_DROP,             0x14a, -1)                           \
    X(RESET_TIMER,               0x14d, -1)                           \
    X(BIND_INTERRUPT,            0x14e, 3)                            \
    X(STAGE_CLEAR_BONUS,         0x152, -1)                           \
    X(WAIT_DIALOGUE,             0x153, -1)                           \
    X(WAIT_BOSS_CLEAR,           0x154, -1)                           \
    X(SET_INTERRUPT_CURSOR,      0x155, 1)                            \
    X(SPELL_START,               0x156, -1)                           \
    X(SPELL_END,                 0x157, -1)                           \
    X(SET_SCORE_MODE,            0x158, -1)                           \
    X(KILL_ALL_ENEMIES,          0x159, -1)                           \
    X(SET_LIFE_MARKER,           0x15b, -1)                           \
    X(SPELL_START_ALT,           0x15c, -1)                           \
    X(SELECT_BY_RANK_FLOAT_3,    0x15d, -1)                           \
    X(SELECT_BY_RANK_FLOAT_5,    0x15e, -1)                           \
    X(LERP_BY_RANK_FLOAT,        0x15f, -1)                           \
    X(SELECT_BY_RANK_INT_3,      0x160, -1)                           \
    X(SELECT_BY_RANK_INT_5,      0x161, -1)                           \
    X(LERP_BY_RANK_INT,          0x162, -1)                           \
    X(SPELL_START_DIFFICULTY,    0x165, -1)                           \
    X(SPELL_START_DIFFICULTY_1,  0x166, -1)                           \
    X(SPELL_START_DIFFICULTY_2,  0x167, -1)                           \
    X(SET_GUI_STATE,             0x168, -1)                           \
    X(SET_CONTACT_TIMER,         0x169, -1)                           \
    X(MARK_SPELL,                0x16a, -1)                           \
    X(STOP_SPELL_ANIMATION,      0x16b, -1)                           \
    X(SET_FLAG_19,               0x16c, -1)                           \
    X(MARK_LASERS,               0x16d, -1)                           \
    X(SET_COVERED_SCRIPT,        0x16e, -1)                           \
    X(SET_GAME_SPEED,            0x16f, -1)                           \
    X(WAIT_BY_DIFFICULTY,        0x170, -1)                           \
    X(SET_SHOT_SPEED_RANK_3,     0x1a6, -1)                           \
    X(SET_SHOT_SPEED_RANK_5,     0x1a7, -1)                           \
    X(SET_SHOT_SPEED_RANK_LERP,  0x1a8, -1)                           \
    X(SET_SHOT_COUNT_RANK_5,     0x1aa, -1)                           \
    X(SET_SHOT_COUNT_RANK_LERP,  0x1ab, -1)                           \
    X(LASER_LINE_EX,             0x1af, -1)                           \
    X(LASER_BEAM_EX,             0x1b0, -1)                           \
    X(LASER_LINE_EX_UNFLAGGED,   0x1b1, -1)                           \
    X(LASER_BEAM_EX_UNFLAGGED,   0x1b2, -1)
// clang-format on

// Selects what an instruction does.
#define ECL_OP_ENUM(name, value, handler, name_word) ECL_OP_##name = value,
#define ECL_PENDING_OP_ENUM(name, value, name_word) ECL_OP_##name = value,
typedef enum {
    ECL_OPS(ECL_OP_ENUM) ECL_PENDING_OPS(ECL_PENDING_OP_ENUM)
} ECL_OP;
#undef ECL_OP_ENUM
#undef ECL_PENDING_OP_ENUM

enum { ECL_OP_COUNT = ECL_OP_SET_SHOT_COUNT_DIFFICULTY + 1 };

// Holds one argument word, which an opcode reads as an int or a float.
typedef union {
    int32_t i;
    float f;
} ECL_ARG;

// Holds one instruction. Bit n of param_mask marks operand n as a
// variable: a non-negative value is a byte offset into the running VM's
// stack frame, -1 pops the scratch stack, and other negative values name
// the enemy's variables (ecl/vars.h). Instructions stay writable.
typedef struct {
    int32_t time;
    int16_t opcode;
    uint16_t size; // in bytes, with the 16-byte header
    uint16_t param_mask;
    uint8_t rank_mask; // runs only when it has the VM's rank bit
    uint8_t arg_count; // the operands, as the masks number them
    // The instruction a jump goes to, or the subroutine that the name of
    // the instruction names; -1 for neither.
    int32_t target;
    ECL_ARG *args; // the words after the header
    int32_t word_count;
} ECL_INSTR;

// Holds a subroutine: its name and its instructions, which run from first
// to first + count - 1 of the file's instruction array.
typedef struct {
    const char *name;
    int32_t first;
    int32_t count;
} ECL_SUB;

// Loads stageNN.ecl for stage and every file it includes, and the ANM files
// it lists into slots ECL_ANM_SLOT_FIRST_LISTED and up. A file whose
// magic is not SCPT, whose version is not 1, whose tables or
// instructions run past its end, that holds an opcode that is not an
// ECL_OP, that jumps to a place that is not an instruction of its
// subroutine, or that names a subroutine no loaded file has, fails the
// load; an empty name names none. Names are looked up in one table
// sorted by name, with a later file's name placed
// before an equal earlier one.
RESULT EnemyEcl_Load(int32_t stage);

// Frees what EnemyEcl_Load loaded.
void EnemyEcl_Free(void);

// Returns the subroutine called name, or -1 when there is none.
int32_t EnemyEcl_FindSub(const char *name);

// Returns subroutine sub, which must exist.
const ECL_SUB *EnemyEcl_GetSub(int32_t sub);

// Returns the number of subroutines of the loaded files.
int32_t EnemyEcl_GetSubCount(void);

// Returns instruction index of the loaded files' instruction array.
ECL_INSTR *EnemyEcl_GetInstr(int32_t index);

// Returns the ANM slot of file, one of the ECL_ANM_FILE_COUNT a script
// selects from, or -1 when the stage file lists none there.
int32_t EnemyEcl_GetAnmSlot(int32_t file);

// Returns whether opcode is one that ECL_OPS or ECL_PENDING_OPS lists.
bool EnemyEcl_IsOp(int32_t opcode);

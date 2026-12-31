#pragma once

#include "core/base/result.h"

#include <stdint.h>

// Loads a stage's ECL files, the stage file and those it includes, and
// holds their subroutines as one table that calls look up by name, for the
// runner (ecl/vm.h).

#define ECL_ANM_SLOT_BULLET 6
#define ECL_ANM_SLOT_FIRST_LISTED 8

// Names the VM's own opcodes, 0 to 88, and the enemy opcodes that the
// host runs. Instructions keep the other opcodes as numbers.
typedef enum {
    ECL_OP_NOP = 0,
    ECL_OP_DELETE = 1,
    ECL_OP_RETURN = 10,
    ECL_OP_CALL = 11,
    ECL_OP_JUMP = 12,
    ECL_OP_JUMP_ZERO = 13,
    ECL_OP_JUMP_NOT_ZERO = 14,
    ECL_OP_SPAWN_CHILD = 15,
    ECL_OP_SPAWN_CHILD_ID = 16,
    ECL_OP_KILL_CHILD = 17,
    ECL_OP_PAUSE_CHILD = 18,
    ECL_OP_RESUME_CHILD = 19,
    ECL_OP_SET_CHILD_STATE = 20,
    ECL_OP_KILL_CHILDREN = 21,
    ECL_OP_DEBUG_PRINT = 30,
    ECL_OP_STACK_ALLOC = 40,
    ECL_OP_STACK_FREE = 41,
    ECL_OP_PUSH_INT = 42,
    ECL_OP_POP_INT = 43,
    ECL_OP_PUSH_FLOAT = 44,
    ECL_OP_POP_FLOAT = 45,
    ECL_OP_ADD_INT = 50,
    ECL_OP_ADD_FLOAT = 51,
    ECL_OP_SUB_INT = 52,
    ECL_OP_SUB_FLOAT = 53,
    ECL_OP_MUL_INT = 54,
    ECL_OP_MUL_FLOAT = 55,
    ECL_OP_DIV_INT = 56,
    ECL_OP_DIV_FLOAT = 57,
    ECL_OP_MOD_INT = 58,
    ECL_OP_EQUAL_INT = 59,
    ECL_OP_EQUAL_FLOAT = 60,
    ECL_OP_NOT_EQUAL_INT = 61,
    ECL_OP_NOT_EQUAL_FLOAT = 62,
    ECL_OP_LESS_INT = 63,
    ECL_OP_LESS_FLOAT = 64,
    ECL_OP_LESS_EQUAL_INT = 65,
    ECL_OP_LESS_EQUAL_FLOAT = 66,
    ECL_OP_GREATER_INT = 67,
    ECL_OP_GREATER_FLOAT = 68,
    ECL_OP_GREATER_EQUAL_INT = 69,
    ECL_OP_GREATER_EQUAL_FLOAT = 70,
    ECL_OP_NOT_INT = 71,
    ECL_OP_NOT_FLOAT = 72,
    ECL_OP_OR = 73,
    ECL_OP_AND = 74,
    ECL_OP_BIT_XOR = 75,
    ECL_OP_BIT_OR = 76,
    ECL_OP_BIT_AND = 77,
    ECL_OP_DECREMENT = 78,
    ECL_OP_SIN = 79,
    ECL_OP_COS = 80,
    ECL_OP_POLAR = 81,
    ECL_OP_NORMALIZE_ANGLE = 82,
    ECL_OP_WAIT = 83,
    ECL_OP_NEGATE_INT = 84,
    ECL_OP_NEGATE_FLOAT = 85,
    ECL_OP_LENGTH_SQUARED = 86,
    ECL_OP_ANGLE = 87,
    ECL_OP_SQRT = 88,
    ECL_OP_SPAWN = 0x100,
    ECL_OP_SPAWN_ABS = 0x101,
    ECL_OP_SELECT_ANM = 0x102,
    ECL_OP_SET_SPRITE = 0x103,
    ECL_OP_SPAWN_MIRRORED = 0x104,
    ECL_OP_SPAWN_ABS_MIRRORED = 0x105,
    ECL_OP_SET_MAIN_SPRITE = 0x106,
    ECL_OP_EFFECT_AT = 0x107,
    ECL_OP_EFFECT = 0x108,
    ECL_OP_SPAWN_NO_BOSS = 0x109,
    ECL_OP_SPAWN_ABS_NO_BOSS = 0x10a,
    ECL_OP_SPAWN_MIRRORED_NO_BOSS = 0x10b,
    ECL_OP_SPAWN_ABS_MIRRORED_NO_BOSS = 0x10c,
    ECL_OP_SET_SPRITE_ALT = 0x10d,
    ECL_OP_SPAWN_3D = 0x10e,
    ECL_OP_SPAWN_3D_NO_BOSS = 0x10f,
    ECL_OP_EFFECT_BACK_AT = 0x110,
    ECL_OP_EFFECT_ROTATED = 0x111,
    ECL_OP_SET_SPRITE_ALT_OFFSET = 0x112,
    ECL_OP_INTERRUPT_SPRITE = 0x113,
    ECL_OP_RESET_MAIN_SPRITE = 0x114,
    ECL_OP_SET_SPRITE_ANGLE = 0x115,
    ECL_OP_MOVE_POS_ABS = 0x118,
    ECL_OP_MOVE_POS_TIME_ABS = 0x119,
    ECL_OP_MOVE_POS_REL = 0x11a,
    ECL_OP_MOVE_POS_TIME_REL = 0x11b,
    ECL_OP_MOVE_VEL_ABS = 0x11c,
    ECL_OP_MOVE_VEL_TIME_ABS = 0x11d,
    ECL_OP_MOVE_VEL_REL = 0x11e,
    ECL_OP_MOVE_VEL_TIME_REL = 0x11f,
    ECL_OP_MOVE_ORBIT_ABS = 0x120,
    ECL_OP_MOVE_ORBIT_TIME_ABS = 0x121,
    ECL_OP_MOVE_ORBIT_REL = 0x122,
    ECL_OP_MOVE_ORBIT_TIME_REL = 0x123,
    ECL_OP_MOVE_RANDOM_ABS = 0x124,
    ECL_OP_MOVE_RANDOM_REL = 0x125,
    ECL_OP_MOVE_TO_BOSS_ABS = 0x126,
    ECL_OP_MOVE_TO_BOSS_REL = 0x127,
    ECL_OP_MOVE_ADD_ABS = 0x128,
    ECL_OP_MOVE_ADD_REL = 0x129,
    ECL_OP_MOVE_ORIGIN_ABS = 0x12a,
    ECL_OP_MOVE_ORIGIN_REL = 0x12b,
    ECL_OP_MOVE_ELLIPSE_ABS = 0x12c,
    ECL_OP_MOVE_ELLIPSE_TIME_ABS = 0x12d,
    ECL_OP_MOVE_ELLIPSE_REL = 0x12e,
    ECL_OP_MOVE_ELLIPSE_TIME_REL = 0x12f,
    ECL_OP_SET_MIRRORED = 0x130,
    ECL_OP_MOVE_POS_HERMITE_ABS = 0x131,
    ECL_OP_MOVE_POS_HERMITE_REL = 0x132,
    ECL_OP_RESET_MOTION = 0x133,
    ECL_OP_SET_HITBOX = 0x140,
    ECL_OP_SET_CONTACT_BOX = 0x141,
    ECL_OP_SET_FLAGS = 0x142,
    ECL_OP_CLEAR_FLAGS = 0x143,
    ECL_OP_SET_BOUNDS = 0x144,
    ECL_OP_CLEAR_BOUNDS = 0x145,
    ECL_OP_CLEAR_EXTRA_DROPS = 0x146,
    ECL_OP_SET_EXTRA_DROP_COUNT = 0x147,
    ECL_OP_SET_DROP_SPREAD = 0x148,
    ECL_OP_DROP_ITEMS = 0x149,
    ECL_OP_SET_MAIN_DROP = 0x14a,
    ECL_OP_SET_LIFE = 0x14b,
    ECL_OP_SET_BOSS = 0x14c,
    ECL_OP_RESET_TIMER = 0x14d,
    ECL_OP_SET_INTERRUPT = 0x14e,
    ECL_OP_SET_INVULNERABLE_TIMER = 0x14f,
    ECL_OP_PLAY_SOUND = 0x150,
    ECL_OP_SHAKE_SCREEN = 0x151,
    ECL_OP_START_MSG = 0x152,
    ECL_OP_WAIT_MSG = 0x153,
    ECL_OP_WAIT_BOSS_CLEAR = 0x154,
    ECL_OP_SET_TIME_CALLBACK = 0x155,
    ECL_OP_SPELL_START = 0x156,
    ECL_OP_SPELL_END = 0x157,
    ECL_OP_SET_PROGRESS = 0x158,
    ECL_OP_KILL_ALL_ENEMIES = 0x159,
    ECL_OP_SET_SHOOT_RANGE = 0x15a,
    ECL_OP_SET_BOSS_SECTION = 0x15b,
    ECL_OP_SPELL_START_ALT = 0x15c,
    ECL_OP_SELECT_BY_RANK_FLOAT_3 = 0x15d,
    ECL_OP_SELECT_BY_RANK_FLOAT_5 = 0x15e,
    ECL_OP_LERP_BY_RANK_FLOAT = 0x15f,
    ECL_OP_SELECT_BY_RANK_INT_3 = 0x160,
    ECL_OP_SELECT_BY_RANK_INT_5 = 0x161,
    ECL_OP_LERP_BY_RANK_INT = 0x162,
    ECL_OP_SELECT_BY_DIFFICULTY_INT = 0x163,
    ECL_OP_SELECT_BY_DIFFICULTY_FLOAT = 0x164,
    ECL_OP_SPELL_START_DIFFICULTY = 0x165,
    ECL_OP_SPELL_START_DIFFICULTY_1 = 0x166,
    ECL_OP_SPELL_START_DIFFICULTY_2 = 0x167,
    ECL_OP_SET_BOSS_LIVES = 0x168,
    ECL_OP_SET_CONTACT_TIMER = 0x169,
    ECL_OP_FREEZE_SPELL_BONUS = 0x16a,
    ECL_OP_STOP_SPELL_RING = 0x16b,
    ECL_OP_SET_UNTARGETED = 0x16c,
    ECL_OP_FREE_LASERS = 0x16d,
    ECL_OP_SET_COVERED_SCRIPT = 0x16e,
    ECL_OP_SET_GAME_SPEED = 0x16f,
    ECL_OP_WAIT_BY_DIFFICULTY = 0x170,
    ECL_OP_SET_PURPLE_FLASH = 0x171,
    ECL_OP_SET_GROUP = 0x172,
    ECL_OP_KILL_ENEMY_GROUP = 0x173,
    ECL_OP_SET_ANM_LAYER_BASE = 0x174,
    ECL_OP_RESET_SHOOTER = 0x190,
    ECL_OP_FIRE = 0x191,
    ECL_OP_SET_SHOT_TYPE = 0x192,
    ECL_OP_SET_SHOT_OFFSET = 0x193,
    ECL_OP_SET_SHOT_ANGLE = 0x194,
    ECL_OP_SET_SHOT_SPEED = 0x195,
    ECL_OP_SET_SHOT_COUNT = 0x196,
    ECL_OP_SET_SHOT_AIM = 0x197,
    ECL_OP_SET_SHOT_SOUND = 0x198,
    ECL_OP_SET_SHOT_COMMAND = 0x199,
    ECL_OP_BULLETS_TO_ITEMS = 0x19a,
    ECL_OP_COPY_SHOOTER = 0x19b,
    ECL_OP_LASER_LINE = 0x19c,
    ECL_OP_LASER_BEAM = 0x19d,
    ECL_OP_SET_LASER_POS = 0x19e,
    ECL_OP_SET_LASER_SOURCE = 0x19f,
    ECL_OP_SET_LASER_SPEED = 0x1a0,
    ECL_OP_SET_LASER_WIDTH = 0x1a1,
    ECL_OP_SET_LASER_ANGLE = 0x1a2,
    ECL_OP_SET_LASER_TURN_SPEED = 0x1a3,
    ECL_OP_CLEAR_RADIUS_TO_ITEMS = 0x1a4,
    ECL_OP_CLEAR_RADIUS = 0x1a5,
    ECL_OP_SET_SHOT_SPEED_BY_RANK_3 = 0x1a6,
    ECL_OP_SET_SHOT_SPEED_BY_RANK_5 = 0x1a7,
    ECL_OP_LERP_SHOT_SPEED_BY_RANK = 0x1a8,
    ECL_OP_SET_SHOT_COUNT_BY_RANK_3 = 0x1a9,
    ECL_OP_SET_SHOT_COUNT_BY_RANK_5 = 0x1aa,
    ECL_OP_LERP_SHOT_COUNT_BY_RANK = 0x1ab,
    ECL_OP_LASER_LINE_OPAQUE = 0x1ac,
    ECL_OP_LASER_BEAM_OPAQUE = 0x1ad,
    ECL_OP_ANGLE_TO_PLAYER_FROM = 0x1ae,
    ECL_OP_LASER_LINE_EX = 0x1af,
    ECL_OP_LASER_BEAM_EX = 0x1b0,
    ECL_OP_LASER_LINE_EX_OPAQUE = 0x1b1,
    ECL_OP_LASER_BEAM_EX_OPAQUE = 0x1b2,
    ECL_OP_SET_SHOT_SPEED_BY_DIFFICULTY = 0x1b3,
    ECL_OP_SET_SHOT_COUNT_BY_DIFFICULTY = 0x1b4,
    ECL_OP_SET_SHOT_OFFSET_POLAR = 0x1b5,
    ECL_OP_SET_SHOT_SPAWN_DISTANCE = 0x1b6,
    ECL_OP_SET_SHOT_ORIGIN = 0x1b7,
    ECL_OP_SET_RIPPLE = 0x1b8,
    ECL_OP_SEEK_STAGE_SCRIPT = 0x1b9,
    ECL_OP_SET_PLAYER_ENABLED = 0x1ba,
    ECL_OP_SET_UPDATE_HOOK = 0x1bb,
    ECL_OP_SET_DAMAGE_HOOK = 0x1bc,
    ECL_OP_SET_CONTACT_HOOK = 0x1bd,
    ECL_OP_CLEAR_RADIUS_TO_ITEMS_BUT_COUNTDOWN = 0x1be,
    ECL_OP_CLEAR_RADIUS_BUT_COUNTDOWN = 0x1bf,
    ECL_OP_CANCEL_LASERS = 0x1c0,
    ECL_OP_CALL_UPDATE_HOOK = 0x1c1,
    ECL_OP_ADD_SCORE_POPUP = 0x1c2,
} ECL_OP;

// Holds one argument word, which an opcode reads as an int or a float.
typedef union {
    int32_t i;
    float f;
} ECL_ARG;

// Holds one instruction.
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
    // Points at the bytes of those words in the file, for names and type
    // tags.
    const uint8_t *payload;
    int32_t word_count;
} ECL_INSTR;

// Holds a subroutine: its name and its instructions, which run from first
// to first + count - 1 of the instruction array. The one at first + count
// is never due, so a VM that runs off the end waits for good.
typedef struct {
    const char *name;
    int32_t first;
    int32_t count;
} ECL_SUB;

// Frees the loaded files, then loads stageNN.ecl for stage, every file it
// includes and the ANM files it lists. A malformed file fails the load. A
// name that no loaded file has keeps target -1.
RESULT EnemyEcl_Load(int32_t stage);

// Loads like EnemyEcl_Load, from the stage file at path.
RESULT EnemyEcl_LoadFile(const char *path);

// Frees what EnemyEcl_Load loaded. The bullet ANM file stays loaded.
void EnemyEcl_Free(void);

// Returns the subroutine called name, or -1 when there is none.
int32_t EnemyEcl_FindSub(const char *name);

// Returns subroutine sub, which must exist.
const ECL_SUB *EnemyEcl_GetSub(int32_t sub);

// Returns the number of subroutines of the loaded files.
int32_t EnemyEcl_GetSubCount(void);

// Returns instruction index of the instruction array, which must exist.
ECL_INSTR *EnemyEcl_GetInstr(int32_t index);

// Returns the ANM slot of file, which a script selects, or -1 when the
// stage file lists none there. File 0 is bullet.anm.
int32_t EnemyEcl_GetAnmSlot(int32_t file);

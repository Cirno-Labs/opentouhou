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

// Selects what an instruction does.
typedef enum {
    ECL_OP_DELETE = 1,
    ECL_OP_JUMP = 2,
    ECL_OP_LOOP = 3, // decrements a counter and jumps while it is above 0
    ECL_OP_SET_INT = 4,
    ECL_OP_SET_FLOAT = 5,
    ECL_OP_RANDOM_INT = 6,
    ECL_OP_RANDOM_INT_FROM = 7,
    ECL_OP_RANDOM_FLOAT = 8,
    ECL_OP_RANDOM_FLOAT_FROM = 9,
    ECL_OP_GET_X = 10,
    ECL_OP_GET_Y = 11,
    ECL_OP_GET_Z = 12,
    ECL_OP_ADD_INT = 13,
    ECL_OP_SUB_INT = 14,
    ECL_OP_MUL_INT = 15,
    ECL_OP_DIV_INT = 16,
    ECL_OP_MOD_INT = 17,
    ECL_OP_INCREMENT = 18,
    ECL_OP_DECREMENT = 19,
    ECL_OP_ADD_FLOAT = 20,
    ECL_OP_SUB_FLOAT = 21,
    ECL_OP_MUL_FLOAT = 22,
    ECL_OP_DIV_FLOAT = 23,
    ECL_OP_MOD_FLOAT = 24,
    ECL_OP_ANGLE = 25,
    ECL_OP_NORMALIZE_ANGLE = 26,
    ECL_OP_COMPARE_INT = 27,
    ECL_OP_COMPARE_FLOAT = 28,
    ECL_OP_JUMP_LESS = 29,
    ECL_OP_JUMP_LESS_EQUAL = 30,
    ECL_OP_JUMP_EQUAL = 31,
    ECL_OP_JUMP_GREATER = 32,
    ECL_OP_JUMP_GREATER_EQUAL = 33,
    ECL_OP_JUMP_NOT_EQUAL = 34,
    ECL_OP_CALL = 35,
    ECL_OP_RETURN = 36,
    ECL_OP_CALL_LESS = 37,
    ECL_OP_CALL_LESS_EQUAL = 38,
    ECL_OP_CALL_EQUAL = 39,
    ECL_OP_CALL_GREATER = 40,
    ECL_OP_CALL_GREATER_EQUAL = 41,
    ECL_OP_CALL_NOT_EQUAL = 42,
    ECL_OP_SET_POS = 43,
    ECL_OP_SET_VELOCITY = 44,
    ECL_OP_SET_ANGLE_SPEED = 45,
    ECL_OP_SET_ANGULAR_VELOCITY = 46,
    ECL_OP_SET_SPEED = 47,
    ECL_OP_SET_ACCELERATION = 48,
    ECL_OP_RANDOM_ANGLE = 49,
    ECL_OP_RANDOM_ANGLE_IN_BOUNDS = 50,
    ECL_OP_AIM_AT_PLAYER = 51,
    ECL_OP_MOVE_ANGLE_OUT = 52,
    ECL_OP_MOVE_ANGLE_OUT4 = 53,
    ECL_OP_MOVE_ANGLE_IN = 54,
    ECL_OP_MOVE_ANGLE_IN4 = 55,
    ECL_OP_MOVE_TO_LINEAR = 56,
    ECL_OP_MOVE_TO_OUT = 57,
    ECL_OP_MOVE_TO_OUT4 = 58,
    ECL_OP_MOVE_TO_IN = 59,
    ECL_OP_MOVE_TO_IN4 = 60,
    ECL_OP_MOVE_TIME_OUT = 61,
    ECL_OP_MOVE_TIME_OUT4 = 62,
    ECL_OP_MOVE_TIME_IN = 63,
    ECL_OP_MOVE_TIME_IN4 = 64,
    ECL_OP_SET_BOUNDS = 65,
    ECL_OP_CLEAR_BOUNDS = 66,
    ECL_OP_FIRE_FIRST = 67, // to 75, one for each BULLET_AIM
    ECL_OP_FIRE_LAST = 75,
    ECL_OP_SET_INTERVAL = 76,
    ECL_OP_SET_INTERVAL_RANDOM = 77,
    ECL_OP_HOLD_FIRE = 78,
    ECL_OP_RELEASE_FIRE = 79,
    ECL_OP_FIRE_AGAIN = 80,
    ECL_OP_SET_SHOT_OFFSET = 81,
    ECL_OP_SET_SHOT_EXTRAS = 82,
    ECL_OP_CLEAR_BULLETS = 83,
    ECL_OP_SET_SHOT_SOUND = 84,
    ECL_OP_LASER = 85,
    ECL_OP_LASER_AT_PLAYER = 86,
    ECL_OP_SET_LASER_INDEX = 87,
    ECL_OP_TURN_LASER = 88,
    ECL_OP_AIM_LASER = 89,
    ECL_OP_MOVE_LASER = 90,
    ECL_OP_TEST_LASER = 91,
    ECL_OP_END_LASER = 92,
    ECL_OP_START_SPELL_CARD = 93,
    ECL_OP_END_SPELL_CARD = 94,
    ECL_OP_SPAWN = 95,
    ECL_OP_KILL_ALL = 96,
    ECL_OP_START_SCRIPT = 97,
    ECL_OP_SET_TURNS = 98,
    ECL_OP_START_SPRITE_SCRIPT = 99,
    ECL_OP_SET_DEATH_EFFECTS = 100,
    ECL_OP_SET_BOSS = 101,
    ECL_OP_ADD_ORBIT = 102,
    ECL_OP_SET_HITBOX = 103,
    ECL_OP_SET_CONTACT_DAMAGE = 104,
    ECL_OP_SET_TAKES_DAMAGE = 105,
    ECL_OP_PLAY_SOUND = 106,
    ECL_OP_SET_DEATH = 107,
    ECL_OP_SET_DEATH_SUB = 108,
    ECL_OP_SET_INTERRUPT = 109,
    ECL_OP_INTERRUPT = 110,
    ECL_OP_SET_LIFE = 111,
    ECL_OP_SET_CALLBACK_TIMER = 112,
    ECL_OP_SET_LIFE_CALLBACK = 113,
    ECL_OP_SET_LIFE_CALLBACK_SUB = 114,
    ECL_OP_SET_TIME_CALLBACK = 115,
    ECL_OP_SET_TIME_CALLBACK_SUB = 116,
    ECL_OP_SET_SHOOTABLE = 117,
    ECL_OP_SPAWN_EFFECT = 118,
    ECL_OP_DROP_ITEMS = 119,
    ECL_OP_SET_ROTATE_SPRITE = 120,
    ECL_OP_CALL_FUNC = 121,
    ECL_OP_SET_FRAME_FUNC = 122,
    ECL_OP_ADD_TIME = 123,
    ECL_OP_DROP_ITEM = 124,
    ECL_OP_RESUME_STAGE = 125,
    ECL_OP_SET_BOSS_LIVES = 126,
    ECL_OP_INTERRUPT_SCRIPT = 128,
    ECL_OP_INTERRUPT_SPRITE_SCRIPT = 129,
    ECL_OP_SET_NO_CALL_STACK = 130,
    ECL_OP_SET_RANK_GROWTH = 131,
    ECL_OP_SET_HIDDEN = 132,
    ECL_OP_DEATH_SUB_ON_TIMER = 133,
    ECL_OP_FORGET_LASERS = 134,
    ECL_OP_SET_KEEP_SPELL_CARD = 135,
} ECL_OP;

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

// Loads the enemy script file of g_GameManager.run.stage. A file whose
// subroutine table, timeline or instructions run past its end, that names
// a subroutine it does not have, that jumps to a position that is not an
// instruction, or whose spell card names are not CP932 text, fails the
// load.
RESULT Ecl_Load(void);

// Frees the file loaded by Ecl_Load.
void Ecl_Free(void);

// Returns the timeline of the loaded file.
const ECL_TIMELINE_ENTRY *Ecl_GetTimeline(void);

// Returns instruction pc of subroutine sub of the loaded file.
ECL_INSTR *Ecl_GetInstr(int16_t sub, int32_t pc);

// Returns whether sub names a subroutine of the loaded file.
bool Ecl_IsSub(int32_t sub);

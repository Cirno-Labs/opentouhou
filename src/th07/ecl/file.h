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

// Selects what an instruction does. Opcodes 0, 127, 141 and those above
// 161 do nothing.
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
    ECL_OP_RANDOM_SIGN_INT = 10,
    ECL_OP_RANDOM_SIGN_FLOAT = 11,
    ECL_OP_ADD_INT = 12,
    ECL_OP_SUB_INT = 13,
    ECL_OP_MUL_INT = 14,
    ECL_OP_DIV_INT = 15,
    ECL_OP_MOD_INT = 16,
    ECL_OP_INCREMENT = 17,
    ECL_OP_DECREMENT = 18,
    ECL_OP_ADD_FLOAT = 19,
    ECL_OP_SUB_FLOAT = 20,
    ECL_OP_MUL_FLOAT = 21,
    ECL_OP_DIV_FLOAT = 22,
    ECL_OP_MOD_FLOAT = 23,
    ECL_OP_SIN = 24,
    ECL_OP_COS = 25,
    ECL_OP_ANGLE = 26,
    ECL_OP_INTERPOLATE = 27,
    ECL_OP_JUMP_EQUAL_INT = 28,
    ECL_OP_JUMP_EQUAL_FLOAT = 29,
    ECL_OP_JUMP_NOT_EQUAL_INT = 30,
    ECL_OP_JUMP_NOT_EQUAL_FLOAT = 31,
    ECL_OP_JUMP_LESS_INT = 32,
    ECL_OP_JUMP_LESS_FLOAT = 33,
    ECL_OP_JUMP_LESS_EQUAL_INT = 34,
    ECL_OP_JUMP_LESS_EQUAL_FLOAT = 35,
    ECL_OP_JUMP_GREATER_INT = 36,
    ECL_OP_JUMP_GREATER_FLOAT = 37,
    ECL_OP_JUMP_GREATER_EQUAL_INT = 38,
    ECL_OP_JUMP_GREATER_EQUAL_FLOAT = 39,
    ECL_OP_NORMALIZE_ANGLE = 40,
    ECL_OP_CALL = 41,
    ECL_OP_RETURN = 42,
    ECL_OP_GET_BOSS_INT = 43,
    ECL_OP_GET_BOSS_FLOAT = 44,
    ECL_OP_WAIT = 45,
    ECL_OP_SET_POS = 46,
    ECL_OP_SET_VELOCITY = 47,
    ECL_OP_SET_ANGULAR_VELOCITY = 48,
    ECL_OP_SET_SPEED = 49,
    ECL_OP_SET_ACCELERATION = 50,
    ECL_OP_RANDOM_FLOAT_BETWEEN = 51,
    ECL_OP_RANDOM_ANGLE_IN_BOUNDS = 52,
    ECL_OP_AIM_AT_PLAYER = 53,
    ECL_OP_MOVE_ANGLE = 54,
    ECL_OP_MOVE_TO = 55,
    ECL_OP_MOVE_CIRCLE = 56,
    ECL_OP_SET_CIRCLE_RADIUS = 57,
    ECL_OP_SET_CIRCLE_ANGLE = 58,
    // 59 to 61 move in one mode for a number of frames.
    ECL_OP_TIME_ANGLE_MOVE = 59,
    ECL_OP_TIME_CIRCLE_MOVE = 60,
    ECL_OP_TIME_MOVE_TO = 61,
    ECL_OP_SET_BOUNDS = 62,
    ECL_OP_CLEAR_BOUNDS = 63,
    // 64 to 72 fire with each BULLET_AIM in order.
    ECL_OP_FIRE_FAN_AT_PLAYER = 64,
    ECL_OP_FIRE_FAN = 65,
    ECL_OP_FIRE_RING_AT_PLAYER = 66,
    ECL_OP_FIRE_RING = 67,
    ECL_OP_FIRE_RING_OFFSET_AT_PLAYER = 68,
    ECL_OP_FIRE_RING_OFFSET = 69,
    ECL_OP_FIRE_RANDOM_ANGLE = 70,
    ECL_OP_FIRE_RING_RANDOM_SPEED = 71,
    ECL_OP_FIRE_RANDOM = 72,
    ECL_OP_SET_INTERVAL = 73,
    ECL_OP_SET_INTERVAL_RANDOM = 74,
    ECL_OP_HOLD_FIRE = 75,
    ECL_OP_RELEASE_FIRE = 76,
    ECL_OP_FIRE_AGAIN = 77,
    ECL_OP_SET_SHOT_OFFSET = 78,
    ECL_OP_SET_SHOT_COMMAND = 79,
    ECL_OP_CLEAR_BULLETS = 80,
    ECL_OP_SET_SHOT_SOUND = 81,
    ECL_OP_LASER = 82,
    ECL_OP_LASER_AT_PLAYER = 83,
    ECL_OP_SET_LASER_INDEX = 84,
    ECL_OP_TURN_LASER = 85,
    ECL_OP_AIM_LASER = 86,
    ECL_OP_MOVE_LASER = 87,
    ECL_OP_TEST_LASER = 88,
    ECL_OP_END_LASER = 89,
    ECL_OP_START_SPELL_CARD = 90,
    ECL_OP_END_SPELL_CARD = 91,
    ECL_OP_SPAWN = 92,
    ECL_OP_SPAWN_RELATIVE = 93,
    ECL_OP_CLEAR_ENEMIES = 94,
    ECL_OP_START_SCRIPT = 95,
    ECL_OP_SET_TURNS = 96,
    ECL_OP_START_SPRITE_SCRIPT = 97,
    ECL_OP_SET_DEATH_EFFECTS = 98,
    ECL_OP_SET_BOSS = 99,
    ECL_OP_ADD_ORBIT = 100,
    ECL_OP_SET_HITBOX = 101,
    ECL_OP_SET_CONTACT_DAMAGE = 102,
    ECL_OP_SET_TAKES_DAMAGE = 103,
    ECL_OP_SET_HIT_BY_SHOTS = 104,
    ECL_OP_PLAY_SOUND = 105,
    ECL_OP_SET_DEATH = 106,
    ECL_OP_SET_DEATH_SUB = 107,
    ECL_OP_SET_INTERRUPT = 108,
    ECL_OP_INTERRUPT = 109,
    ECL_OP_SET_LIFE = 110,
    ECL_OP_SET_CALLBACK_TIMER = 111,
    ECL_OP_SET_LIFE_CALLBACK = 112,
    ECL_OP_SET_LIFE_CALLBACK_SUB = 113,
    ECL_OP_SET_TIME_CALLBACK = 114,
    ECL_OP_SET_TIME_CALLBACK_SUB = 115,
    ECL_OP_SET_SHOOTABLE = 116,
    ECL_OP_SPAWN_EFFECT = 117,
    ECL_OP_SPAWN_MOVING_EFFECT = 118,
    ECL_OP_DROP_ITEMS = 119,
    ECL_OP_SET_ROTATE_SPRITE = 120,
    ECL_OP_CALL_FUNC = 121,
    ECL_OP_SET_FRAME_FUNC = 122,
    ECL_OP_ADD_TIME = 123,
    ECL_OP_DROP_ITEM = 124,
    ECL_OP_SET_STAGE_LABEL = 125,
    ECL_OP_SET_BOSS_LIVES = 126,
    ECL_OP_INTERRUPT_SCRIPT = 128,
    ECL_OP_INTERRUPT_SPRITE_SCRIPT = 129,
    ECL_OP_SET_NO_CALL_STACK = 130,
    ECL_OP_SET_RANK_GROWTH = 131,
    ECL_OP_SET_HIDDEN = 132,
    ECL_OP_DEATH_SUB_ON_TIMER = 133,
    ECL_OP_FORGET_LASERS = 134,
    ECL_OP_SET_KEEP_SPELL_CARD = 135,
    ECL_OP_SET_GRAZEABLE = 136,
    ECL_OP_SET_STAYS_OFF_SCREEN = 137,
    ECL_OP_SET_TRAIL = 138,
    ECL_OP_SET_BOSS_SECTION = 139,
    ECL_OP_SET_EFFECT_COLOR = 140,
    ECL_OP_SET_INVULNERABLE = 142,
    ECL_OP_CLEAR_BULLETS_IN_CIRCLE = 143,
    ECL_OP_SET_PERIODIC_CALL = 144,
    ECL_OP_INTERRUPT_BOSS = 145,
    ECL_OP_DELETE_BULLETS = 146,
    ECL_OP_READ_UNUSED = 147, // reads a value that nothing uses
    ECL_OP_SET_LIFE_CALLBACK_AT = 148,
    ECL_OP_SET_SPELL_CIRCLE = 149,
    ECL_OP_SET_SPRITE_ROTATION = 150,
    ECL_OP_POLAR = 151, // sets x and y from an angle and a distance
    ECL_OP_SET_LASER_ANGLE = 152,
    ECL_OP_SET_EXTRA_HITBOX = 153,
    ECL_OP_DROP_POINT_ITEMS = 154,
    ECL_OP_RANDOM_SIDE_ANGLE = 155, // toward the side of the player
    ECL_OP_HIDE_LASER_ORIGIN = 156,
    ECL_OP_SET_LASER_LENGTH = 157,
    ECL_OP_SET_LASER_OFFSETS = 158,
    ECL_OP_LERP = 159,
    ECL_OP_ADD_CHERRY = 160,
    ECL_OP_SET_HALTED_BY_BOMB = 161,
} ECL_OP;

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

// Loads the enemy script file of g_GameManager.run.stage. A file whose
// header, subroutine table, timelines or instructions run past its end,
// whose instruction is shorter than its opcode reads, that jumps to a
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

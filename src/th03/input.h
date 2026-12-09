#pragma once

// Samples both controller slots and the original single/P1/P2 keyboard
// groups. Host input contains two consecutive INPUT_SAMPLE values.

#include "core/input/schema.h"

typedef enum {
    GAME_KEY_UP = 1,
    GAME_KEY_DOWN = 2,
    GAME_KEY_LEFT = 4,
    GAME_KEY_RIGHT = 8,
    GAME_KEY_BOMB = 0x10,
    GAME_KEY_SHOT = 0x20,
    GAME_KEY_UP_LEFT = 0x100,
    GAME_KEY_DOWN_LEFT = 0x200,
    GAME_KEY_UP_RIGHT = 0x400,
    GAME_KEY_DOWN_RIGHT = 0x800,
    GAME_KEY_CANCEL = 0x1000,
    GAME_KEY_OK = 0x2000,
    GAME_KEY_QUIT = 0x4000,
} GAME_KEY;

typedef struct {
    bool up;
    bool down;
    bool left;
    bool right;
    // Shoots in the single group only, like shot there.
    bool alt_shot;
    bool cancel;
    bool ok;
    // Quits the battle from the pause.
    bool quit;
    bool shot;
    bool bomb;
    bool p1_up;
    bool p1_down;
    bool p1_left;
    bool p1_right;
    bool p1_up_left;
    bool p1_up_right;
    bool p1_down_left;
    bool p1_down_right;
    bool p2_up;
    bool p2_down;
    bool p2_left;
    bool p2_right;
    bool p2_up_left;
    bool p2_up_right;
    bool p2_down_left;
    bool p2_down_right;
    bool p2_shot;
    bool p2_bomb;
    bool pad_up;
    bool pad_down;
    bool pad_left;
    bool pad_right;
    uint64_t frame_microseconds;
    uint64_t origin_microseconds;
} INPUT_SAMPLE;

typedef struct {
    uint16_t single;
    uint16_t players[2];
} INPUT_FRAME;

extern const INPUT_SCHEMA g_InputSchema;

// Holds the frame that the current tick runs with.
extern const INPUT_FRAME *const g_Input;

// Holds the input the original last read, as Input_Keep left it.
extern const INPUT_FRAME *const g_InputKept;

// Holds the two samples that the current tick runs with.
extern const INPUT_SAMPLE *const g_InputSamples;

// Stores this tick's two samples in g_InputSamples and senses their frame
// into g_Input. The frame keeps the raw single/P1/P2 groups, contradictory
// direction bits and dedicated diagonals. Controller movement belongs only
// to its player group.
void Input_Store(const INPUT_SAMPLE samples[2]);

// Returns the single group's held keys of one sample as GAME_KEY_* bits:
// the arrows, Player 2's keypad, shot, bomb, cancel, ok and quit.
uint16_t Input_Sense(const INPUT_SAMPLE *sample);

// Reports a key that skips the launcher logo; Player 2's keypad directions
// do not.
bool Input_HasLogoKey(const INPUT_SAMPLE *sample);

// Keeps frame as the input the original last read. Interface input merges
// single with players[0]; key-vs-key input keeps the groups separate.
// Unlike th04's, takes interface_input: the original reads its two
// players' groups in either of these two ways.
void Input_Keep(const INPUT_FRAME *frame, bool interface_input);

// Clears the kept input, as each original program starts with none.
void Input_Clear(void);

// Clears the kept single group.
void Input_ClearSingle(void);

#pragma once

// Samples native actions without normalizing opposite directions or keypad
// diagonals. Keeping a sample replaces the latch; accumulation replaces only
// focus.

#include "core/input/schema.h"
#include "pc98/vsync.h"

typedef enum {
    GAME_KEY_UP = 0x0001,
    GAME_KEY_DOWN = 0x0002,
    GAME_KEY_LEFT = 0x0004,
    GAME_KEY_RIGHT = 0x0008,
    GAME_KEY_BOMB = 0x0010,
    GAME_KEY_SHOT = 0x0020,
    GAME_KEY_UP_LEFT = 0x0100,
    GAME_KEY_UP_RIGHT = 0x0200,
    GAME_KEY_DOWN_LEFT = 0x0400,
    GAME_KEY_DOWN_RIGHT = 0x0800,
    GAME_KEY_CANCEL = 0x1000,
    GAME_KEY_OK = 0x2000,
    GAME_KEY_QUIT = 0x4000,
} GAME_KEY;

typedef struct {
    bool up;
    bool down;
    bool left;
    bool right;
    bool up_left;
    bool up_right;
    bool down_left;
    bool down_right;
    bool shot;
    bool space;
    bool bomb;
    bool cancel;
    bool ok;
    bool q;
    bool focus;
    bool pad_up;
    bool pad_down;
    bool pad_left;
    bool pad_right;
    uint64_t frame_microseconds;
    uint64_t origin_microseconds;
    uint64_t scanout_microseconds;
} INPUT_SAMPLE;

typedef struct {
    uint16_t actions;
    bool focus;
} INPUT_FRAME;

// Steps input_wait_for_change(0): spins while a key is held, then senses
// afresh after each VSync edge until one is pressed, never restarting
// count1. The spin sees a host frame's keys only once that frame's VSync
// came, and the previous frame's keys before.
typedef struct {
    // The spin is over: senses after each VSync edge.
    bool pressing;
    // A press was sensed from this host frame's keys.
    bool frame_sensed;
    VSYNC_WAIT edge;
    VSYNC_WAIT frame_edge;
    INPUT_SAMPLE frame_sample;
    INPUT_SAMPLE previous_sample;
} INPUT_KEY_WAIT;

extern const INPUT_SCHEMA g_InputSchema;

// Holds the latch as Input_Keep, Input_KeepSample and Input_Accumulate left
// it.
extern const INPUT_FRAME *const g_Input;

// Holds the sample that the current tick runs with.
extern const INPUT_SAMPLE *const g_InputSample;

// Returns the held keys as GAME_KEY_* bits, keeping contradictory bits.
uint16_t Input_Sense(const INPUT_SAMPLE *sample);

// Stores the sample of this tick, which the scenes read through
// g_InputSample.
void Input_Store(const INPUT_SAMPLE *sample);

// Replaces the latch with frame, as a demo does.
void Input_Keep(const INPUT_FRAME *frame);

// Replaces the latch with the sample's keys and focus.
void Input_KeepSample(const INPUT_SAMPLE *sample);

// Adds the sample's keys to the latch and replaces its focus.
void Input_Accumulate(const INPUT_SAMPLE *sample);

// Clears the latch. Each original executable has fresh key_det/shiftkey
// BSS: pushed calls share the latch, and only a process replacement
// clears it before startup.
void Input_Clear(void);

// Starts tracking host frames from the sample a scene begins with.
void Input_BeginKeyFrames(INPUT_KEY_WAIT *wait, const INPUT_SAMPLE *sample);

// Notes each new host frame's sample and keeps the one before it; call it
// on every scene update.
void Input_TrackKeyFrame(INPUT_KEY_WAIT *wait, const INPUT_SAMPLE *sample);

// Starts a key wait at its spin, or, released, at the sense after the next
// VSync edge.
void Input_StartKeyWait(INPUT_KEY_WAIT *wait, bool released);

// Runs the key wait up to its next VSync edge or spin turn; returns whether
// a key was pressed, which g_Input then holds. With sensed_frame, the spin
// also sees a frame's keys once a press was sensed from them, as the pause
// menu's does.
bool Input_StepKeyWait(
    INPUT_KEY_WAIT *wait, const INPUT_SAMPLE *sample, bool sensed_frame);

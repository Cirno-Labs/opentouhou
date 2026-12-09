#pragma once

#include "core/input.h"

#define INPUT_BOMB_WINDOW 20

typedef struct {
    bool up;
    bool down;
    bool left;
    bool right;
    bool keypad_up;
    bool keypad_down;
    bool keypad_left;
    bool keypad_right;
    bool shot;
    bool strike;
    bool ok;
    bool cancel;
    bool memory_enter;
    bool memory_leave;
    uint64_t frame_microseconds;
    uint64_t origin_microseconds;
} INPUT_SAMPLE;

extern const INPUT_SCHEMA g_InputSchema;

typedef enum {
    INPUT_NONE = 0,
    INPUT_RIGHT = 1,
    INPUT_LEFT = 2,
    INPUT_BOTH = 3,
} INPUT_HORIZONTAL;

typedef struct {
    INPUT_SAMPLE previous;
    uint8_t shot_presses;
    uint8_t strike_presses;
    int16_t bomb_frame;
    uint8_t horizontal;
    bool up;
    bool down;
    bool shot;
    bool strike;
    bool ok;
    bool paused;
    bool bomb;
    bool memory_enter;
    bool memory_leave;
} INPUT_FRAME;

extern const INPUT_FRAME *const g_Input;

typedef enum {
    INPUT_PRESS_UP,
    INPUT_PRESS_DOWN,
    INPUT_PRESS_HORIZONTAL,
    INPUT_PRESS_SHOT,
    INPUT_PRESS_STRIKE,
    INPUT_PRESS_OK,
    INPUT_PRESS_PAUSE,
    INPUT_PRESS_BOMB,
} INPUT_PRESS;

typedef enum {
    GAME_KEY_UP = 0x0001,
    GAME_KEY_DOWN = 0x0002,
    GAME_KEY_LEFT = 0x0004,
    GAME_KEY_RIGHT = 0x0008,
    GAME_KEY_SHOT = 0x0010,
    GAME_KEY_CANCEL = 0x0040,
    GAME_KEY_OK = 0x0080,
} GAME_KEY;

// Holds the sample that the current tick runs with.
extern const INPUT_SAMPLE *const g_InputSample;

// Stores the sample of this tick, which the scenes read through
// g_InputSample.
void Input_Store(const INPUT_SAMPLE *sample);

// Updates the gameplay flags, and in debug mode the memory-screen flags; bomb
// stays set until consumed. Returns whether Return was pressed while paused.
bool Input_SenseGame(const INPUT_SAMPLE *raw, bool debug);

// Senses the ending's arrows, Z/X, Return and Escape, without keypad, debug
// keys or bomb double taps.
void Input_SenseEnding(const INPUT_SAMPLE *raw);

// Clears every flag, count and history.
void Input_Clear(void);

// Clears held flags, pause, repeat history, double taps and the pending bomb.
void Input_ClearGame(void);

// Clears only horizontal, shot and ok, keeping the repeat history.
void Input_ClearMenu(void);

// Clears the flag of one press after it took effect. The flag is set again
// only when its physical source changes.
void Input_Consume(INPUT_PRESS press);

// Sets shot and ok as held, so that a wait for both ends when either key
// changes.
void Input_HoldConfirm(void);

// Advances the signed 16-bit bomb window after a gameplay frame.
void Input_AdvanceBombFrame(void);

// Returns the held menu keys as GAME_KEY_* bits, the arrows together with
// the keypad's.
uint16_t Input_Sense(const INPUT_SAMPLE *sample);

// Pushes the bomb window past its edge, so no double tap bombs for frames.
void Input_DisableBomb(int16_t frames);

// Sets the bomb window at its edge, so the next double tap counts afresh.
void Input_ResetBombWindow(void);

// Latches a key press (none if nullptr) or bound confirmation for the
// opening, ignoring modifiers. Misses taps that begin and end between polls.
void Input_LatchIntro(const INPUT_SAMPLE *raw, const INPUT_BINDING *key_press);

// Reports a key latched since the opening last cleared the key buffer.
bool Input_IntroPressed(void);

// Drops the latched key, as the opening clears the key buffer.
void Input_ClearIntro(void);

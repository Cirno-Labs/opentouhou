#pragma once

// The input that one frame samples: the PC-98 key groups the game reads,
// the keys it maps them to, the date and the clock samples.
//
// Clock samples are host times, within one frame, at which the game
// reached points that matter for its audio. The game logic steps per
// frame, but on the PC-98 the music plays on PMD's own timer, so which
// part of a song a frame meets depends on how much real time the frames
// before it took. A DOSBox-X capture records these times and a replay
// hands them back with the frame's input, so that music and effects
// start on the same audio sample as in the capture. Live play fills only
// the frame and scanout times. The music wait and the text layer's
// timing read them as well.

#include "core/input/schema.h"

// The points that a frame can pass several times. The nth sample of a kind
// within one frame has key n * INPUT_TIME_KIND_COUNT + kind.
typedef enum {
    // The frame's VSync.
    INPUT_TIME_FRAME,
    // The zero of the audio time: PMD's first write of 3Fh to port 18Ah.
    INPUT_TIME_ORIGIN,
    // PMD's function 6.
    INPUT_TIME_LOAD,
    // The return from PMD's song start.
    INPUT_TIME_START,
    // PMD's song stop.
    INPUT_TIME_STOP,
    // The game reads the song's measure.
    INPUT_TIME_MEASURE,
    INPUT_TIME_KIND_COUNT,
} INPUT_TIME_KIND;

// The remaining keys sit in ranges of their own above the kinds' keys,
// which case scripts store as numbers, so the values never change.

// The frame's scanout, once per frame.
#define INPUT_TIME_SCANOUT_KEY 65536

// The return from the frame's nth sound effect call is this plus n.
#define INPUT_TIME_EFFECT_KEY 131072

// The entry of the frame's nth sound effect call is this plus n, taken
// before a pending interrupt runs on the return.
#define INPUT_TIME_EFFECT_ENTRY_KEY 196608

typedef struct {
    uint32_t key;
    uint64_t microseconds;
} INPUT_TIME_SAMPLE;

typedef enum {
    GAME_KEY_UP = 0x0001,
    GAME_KEY_DOWN = 0x0002,
    GAME_KEY_LEFT = 0x0004,
    GAME_KEY_RIGHT = 0x0008,
    GAME_KEY_SHOT = 0x0010,
    GAME_KEY_BOMB = 0x0020,
    GAME_KEY_CANCEL = 0x0040,
    GAME_KEY_OK = 0x0080,
    GAME_KEY_QUIT = 0x0100,
    GAME_KEY_UP_LEFT = 0x1000,
    GAME_KEY_UP_RIGHT = 0x2000,
    GAME_KEY_DOWN_LEFT = 0x4000,
    GAME_KEY_DOWN_RIGHT = 0x8000,
} GAME_KEY;

// One frame's key state, with arrows and keypad apart.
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
    // Shoots like shot, but ends no wait.
    bool alt_shot;
    bool bomb;
    bool cancel;
    bool ok;
    // The quit key, which only sets GAME_KEY_QUIT; no scene acts on it.
    bool quit;
    // The letter and digit keys of BIOS groups 0, 3 and 5, which end a wait
    // and skip the logo. An action holds at most eight keys, so each group
    // has its own.
    bool advance_0;
    bool advance_3;
    bool advance_5;
    bool keypad_up;
    bool keypad_down;
    bool keypad_left;
    bool keypad_right;
    // The other keys of BIOS groups 1, 2, 4, 6 and 7, which only skip the
    // logo.
    bool skip_logo_1;
    bool skip_logo_2;
    bool skip_logo_4;
    bool skip_logo_6;
    bool skip_logo_7;
    // Local date as YYYYMMDD.
    uint32_t date;
    // The frame's clock samples: the times at which the
    // frame reached its audio points, from the host or a replay. Valid
    // until the tick returns.
    const INPUT_TIME_SAMPLE *clocks;
    size_t clock_count;
} INPUT_SAMPLE;

extern const INPUT_SCHEMA g_InputSchema;

// Holds the sample that the current tick runs with.
extern const INPUT_SAMPLE *const g_InputSample;

// Stores the sample of this tick, which the scenes read through
// g_InputSample.
void Input_Store(const INPUT_SAMPLE *sample);

// Returns the key mask, keeping contradictory bits; shot and alt_shot both
// shoot.
uint16_t Input_Sense(const INPUT_SAMPLE *sample);

// Reports a key that skips the logo; keypad directions do not.
bool Input_HasLogoKey(const INPUT_SAMPLE *sample);

// Reports a key that ends a wait: shot, bomb, cancel, ok or an advance key.
bool Input_HasWaitKey(const INPUT_SAMPLE *sample);

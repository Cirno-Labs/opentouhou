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
// within one frame has key n * TH02_CLOCK_KIND_COUNT + kind.
typedef enum {
    // The frame's VSync.
    TH02_CLOCK_FRAME,
    // The zero of the audio time: PMD's first write of 3Fh to port 18Ah.
    TH02_CLOCK_ORIGIN,
    // PMD's function 6.
    TH02_CLOCK_LOAD,
    // The return from PMD's song start.
    TH02_CLOCK_START,
    // PMD's song stop.
    TH02_CLOCK_STOP,
    // The game reads the song's measure.
    TH02_CLOCK_MEASURE,
    TH02_CLOCK_KIND_COUNT,
} TH02_CLOCK_KIND;

// The remaining keys sit in ranges of their own above the kinds' keys,
// which case scripts store as numbers, so the values never change.

// The frame's scanout, once per frame.
#define TH02_CLOCK_SCANOUT_KEY 65536

// The return from the frame's nth sound effect call is this plus n.
#define TH02_CLOCK_EFFECT_KEY 131072

// The entry of the frame's nth sound effect call is this plus n, taken
// before a pending interrupt runs on the return.
#define TH02_CLOCK_EFFECT_ENTRY_KEY 196608

typedef struct {
    uint32_t key;
    uint64_t microseconds;
} TH02_CLOCK_SAMPLE;

typedef enum {
    GAME_KEY_UP = 0x0001,
    GAME_KEY_DOWN = 0x0002,
    GAME_KEY_LEFT = 0x0004,
    GAME_KEY_RIGHT = 0x0008,
    GAME_KEY_SHOT = 0x0010,
    GAME_KEY_BOMB = 0x0020,
    GAME_KEY_CANCEL = 0x0040,
    GAME_KEY_OK = 0x0080,
    GAME_KEY_Q = 0x0100,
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
    bool space;
    bool bomb;
    bool cancel;
    bool ok;
    bool q;
    bool extra_group_0;
    bool extra_group_3;
    bool extra_group_5;
    bool keypad_up;
    bool keypad_down;
    bool keypad_left;
    bool keypad_right;
    bool extra_group_1;
    bool extra_group_2;
    bool extra_group_4;
    bool extra_group_6;
    bool extra_group_7;
    bool logo_aliases;
    // Local date as YYYYMMDD.
    uint32_t date;
    // The frame's clock samples (th02/clock.h): the times at which the
    // frame reached its audio points, from the host or a replay. Valid
    // until the tick returns.
    const TH02_CLOCK_SAMPLE *clocks;
    size_t clock_count;
} TH02_INPUT;

typedef enum {
    KEY_WAIT_RELEASE,
    KEY_WAIT_PRESS,
    KEY_WAIT_DONE,
} KEY_WAIT_PHASE;

typedef struct {
    KEY_WAIT_PHASE phase;
    uint8_t frames_left;
    bool pending;
} KEY_WAIT;

extern const INPUT_SCHEMA g_Th02InputSchema;

// Returns the key mask, keeping contradictory bits; Space and Z both shoot.
uint16_t Input_Sense(const TH02_INPUT *sample);

// Reports a key that skips the logo; keypad directions do not.
bool Input_LogoKey(const TH02_INPUT *sample);

// Reports a key in BIOS groups 5, 3 or 0, other than Space and movement.
bool Input_AnyWaitKey(const TH02_INPUT *sample);

// Starts a release-then-press wait that samples every second frame.
void Input_BeginWait(KEY_WAIT *wait, const TH02_INPUT *sample);
bool Input_AdvanceWait(KEY_WAIT *wait, const TH02_INPUT *sample);

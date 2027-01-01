#pragma once

#include <stddef.h>
#include <stdint.h>

// Describes retail 1.00a. It has no relocations, so addresses are absolute.

// RunFrame, RunAdaptiveFrame and RunFixedRateFrame call the update chain
// with its manager in EBX; no stack arguments are passed or removed.
#define RETAIL_RUN_CALC_CHAIN 0x00456cb0
// ExecuteUpdateChain's result6 dispatch restarts its iteration internally.
#define RETAIL_RESTART_CALC_SITE 0x00456e04
#define RETAIL_RESTART_CALC 0x00456ce0
#define RETAIL_RUN_FRAME_CALL 0x004466a0
#define RETAIL_RUN_ADAPTIVE_CALL 0x00446103
#define RETAIL_RUN_FIXED_CALL 0x004464e1
// UpdateRuntimeFrame calls PollKeyboardInput, a cdecl returning a U32.
#define RETAIL_READ_INPUT_CALL 0x00429062
#define RETAIL_READ_INPUT 0x004576b0
#define RETAIL_PRACTICE_KEYBOARD_CALL 0x0043d847
#define RETAIL_SCORES_KEYBOARD_CALL 0x0043ed01
#define RETAIL_READ_MENU_KEYBOARD 0x00458100
// UpdateMenuPage04's call of PollJoystickButtons, the only one: a call
// without arguments that returns the pad's buttons.
#define RETAIL_GET_PAD_BUTTONS_CALL 0x0043bb39
#define RETAIL_GET_PAD_BUTTONS 0x004575a0
// TitleMenuThread's last pointer read, before enabling updateChain.
#define RETAIL_TITLE_READY_SITE 0x0043957d
#define RETAIL_TITLE_PTR_ADDRESS 0x004a8ecc
// InitializeRuntimeGameScene's last call, PauseSecondaryGameplayObject,
// which enables the game's update and draw tasks; the game arrives in EAX.
#define RETAIL_GAME_READY_CALL 0x0041fded
#define RETAIL_ENABLE_GAME_TASKS 0x0040cfa0
// UpdateRuntimeFrame's call of ProcessSoundQueue, a cdecl that takes the
// queued sound commands only while the sound manager is enabled.
#define RETAIL_SOUND_UPDATE_CALL 0x00429058
#define RETAIL_SOUND_UPDATE 0x0044a340
// UpdateAnimationDocumentSlots, a cdecl that advances the first ANM file
// that a loading thread waits on; it returns nonzero when that fails.
#define RETAIL_ANM_LOAD_PENDING 0x004548d0
// DrawRuntimeFrameRate's call of AsciiManagerPrintSmall, which takes the
// manager in ECX, the position in EBX and the format and its arguments on
// the stack: "%2.1ffps" and the rate as a double.
#define RETAIL_ADD_FPS_CALL 0x00419f26
#define RETAIL_PRINT_SMALL 0x00401600
// GetFrameClockSeconds covers both QPC and timeGetTime pacing reads.
#define RETAIL_GET_TIME 0x00446920
#define RETAIL_GET_TIME_SIZE 260

// The buttons that PollJoystickButtons returns, 0x80 when down. The key
// configuration assigns the lowest down button of the first 31.
#define RETAIL_PAD_BUTTON_DOWN 0x80
#define RETAIL_PAD_ASSIGNABLE 31
// g_JoystickButtonState, which PollJoystickButtons fills and returns.
typedef struct {
    // Holds a byte per button: RETAIL_PAD_BUTTON_DOWN or 0.
    uint8_t buttons[0x80];
} RETAIL_PAD_BUTTONS;

// InputStateView: physical word, edges and all thirty-two hold counters.
typedef struct {
    uint32_t word;
    uint32_t previous;
    uint32_t repeated;
    uint32_t pressed;
    uint32_t released;
    uint32_t held_frames[32];
    uint8_t reserved_0094[0x98];
    uint32_t held;
} RETAIL_INPUT;
static_assert(offsetof(RETAIL_INPUT, held_frames) == 0x14);
static_assert(offsetof(RETAIL_INPUT, held) == 0x12c);
static_assert(sizeof(RETAIL_INPUT) == 0x130);
#define RETAIL_INPUT_AT ((RETAIL_INPUT *)0x004c92a8)

// A seed reset leaves the unused halfword as it is.
typedef struct {
    uint16_t seed;
    uint16_t reserved_0002;
    uint32_t generated;
} RETAIL_RNG;
static_assert(offsetof(RETAIL_RNG, generated) == 4);
static_assert(sizeof(RETAIL_RNG) == 8);
// The gameplay RNG, which also draws fans and random sprites, then the RNG
// of the scenes and effects.
#define RETAIL_RNG_AT ((RETAIL_RNG *)0x004c2f00)
#define RETAIL_EFFECT_RNG_AT ((RETAIL_RNG *)0x004c2ef8)
#define RETAIL_GAME_SPEED_AT ((const float *)0x004a7948)

// Hold only the leading fields of a chain element and of the title menu.
typedef struct {
    int32_t priority;
    volatile uint32_t flags;
} RETAIL_TASK;

typedef struct {
    uint8_t reserved_0000[0x0c];
    RETAIL_TASK *update_task;
} RETAIL_TITLE;
static_assert(offsetof(RETAIL_TASK, flags) == 4);
#ifdef _WIN32
static_assert(sizeof(void *) == 4);
static_assert(offsetof(RETAIL_TITLE, update_task) == 0x0c);
#endif
#define RETAIL_TITLE_PTR (*(RETAIL_TITLE *const *)RETAIL_TITLE_PTR_ADDRESS)
#define RETAIL_MODE_AT ((const int32_t *)0x004c37d4)
#define RETAIL_MODE_TITLE 4
#define RETAIL_MODE_GAME 7
#define RETAIL_MODE_ENDING 15
#define RETAIL_TASK_ACTIVE 2u

// The runtime's loading thread's pending flag, which StartRuntimeGameThread
// sets before it starts the game's thread and the thread clears at its end.
#define RETAIL_WORKER_PENDING_AT ((const volatile int32_t *)0x004c3a80)

// g_AsciiManager, and the color that its next string takes (0xAARRGGBB).
#define RETAIL_ASCII_PTR_AT ((uint8_t *const *)0x004a8d58)
#define RETAIL_ASCII_COLOR_OFFSET 0x18480
// The rates below which DrawRuntimeFrameRate colors its rate blue and
// pale blue.
#define RETAIL_FPS_LOW 30.0f
#define RETAIL_FPS_FAIR 40.0f
// The double that DrawRuntimeFrameRate adds to its rate before printing
// it.
#define RETAIL_FPS_BIAS 0.05

// A StageTimerView: current is the whole part of elapsed.
typedef struct {
    int32_t previous;
    int32_t current;
    float elapsed;
    const float *speed;
    uint32_t flags;
} RETAIL_FRAME_TIMER;
#ifdef _WIN32
static_assert(sizeof(RETAIL_FRAME_TIMER) == 0x14);
#endif

// The game, at *0x4a8e88: its update and draw tasks, the stage's timer
// and its flags word.
typedef struct {
    uint8_t reserved_0000[0x08];
    RETAIL_TASK *update_task;
    RETAIL_TASK *draw_task;
    RETAIL_FRAME_TIMER timer;
    uint8_t reserved_0024[0x3c];
    // Holds RETAIL_GAME_FAILED once the loading thread failed.
    uint32_t flags;
} RETAIL_GAME;
#ifdef _WIN32
static_assert(offsetof(RETAIL_GAME, timer) == 0x10);
static_assert(offsetof(RETAIL_GAME, flags) == 0x60);
#endif
#define RETAIL_GAME_FAILED 8u
#define RETAIL_GAME_PTR (*(RETAIL_GAME *const volatile *)0x004a8e88)

// The run's counters in the game's globals at 0x4a56e0: the score in
// tens and the point value in hundredths.
typedef struct {
    int32_t high_score;
    int32_t score;
    int32_t power;
    uint8_t reserved_000c[0x04];
    int32_t point;
    // Holds the gauge, 10000 when full.
    int32_t gauge;
    uint8_t reserved_0018[0x20];
    int32_t lives;
    // Counts the pieces of the next life.
    int32_t fragments;
    uint8_t reserved_0040[0x08];
    int32_t stage;
    uint8_t reserved_004c[0x10];
    int32_t continues;
    uint8_t reserved_0060[0x04];
    int32_t rank;
    int32_t power_max;
    uint8_t reserved_006c[0x04];
    // Counts the extends that the score gave.
    int32_t extends;
    int32_t graze;
} RETAIL_GLOBALS;
static_assert(offsetof(RETAIL_GLOBALS, point) == 0x10);
static_assert(offsetof(RETAIL_GLOBALS, lives) == 0x38);
static_assert(offsetof(RETAIL_GLOBALS, stage) == 0x48);
static_assert(offsetof(RETAIL_GLOBALS, continues) == 0x5c);
static_assert(offsetof(RETAIL_GLOBALS, rank) == 0x64);
static_assert(offsetof(RETAIL_GLOBALS, extends) == 0x70);
static_assert(offsetof(RETAIL_GLOBALS, graze) == 0x74);
#define RETAIL_GLOBALS_AT ((const RETAIL_GLOBALS *)0x004a56e0)
#define RETAIL_MUTABLE_GLOBALS_AT ((RETAIL_GLOBALS *)0x004a56e0)

// The game's two calls of UpdateSecondaryReplayStage, a cdecl that runs
// on the replay state that RETAIL_REPLAY_STATE_PTR points to at a stage's
// first calc: playback puts the stage record's player there, recording
// keeps the stage's state. The first starts a stage as its scene starts,
// the second a next stage after the one before it gave way.
#define RETAIL_START_STAGE_CALL 0x00420480
#define RETAIL_SWITCH_START_STAGE_CALL 0x004205bd
#define RETAIL_REPLAY_START_STAGE 0x00436da0
#define RETAIL_REPLAY_STATE_PTR (*(void *volatile *)0x004a8eb8)
// LoadReplayStageData, a stdcall that takes a replay state and a file name
// in the replay folder; it reads the file and points the state's stage
// records at its body, and returns 0, or -1 when it cannot read it.
#define RETAIL_REPLAY_LOAD 0x00436b60

// The replay state's fields that LoadReplayStageData sets and that the
// playback branch of UpdateSecondaryReplayStage reads: the mode, 1 for
// playback, and per stage number the pointer to its record. A stage
// record holds the stage's state, at the offsets of src/th11/replay.c.
typedef struct {
    uint8_t reserved_0000[0x10];
    int32_t mode;
    uint8_t reserved_0014[0x90];
    struct {
        uint8_t reserved_0000[0x10];
        const uint8_t *record;
        uint8_t reserved_0014[0x10];
    } stages[8];
    // Holds the body pointer at 0x1c4 and the file name at 0x1dc.
    uint8_t reserved_01c4[0x118];
} RETAIL_REPLAY_STATE;
#ifdef _WIN32
static_assert(offsetof(RETAIL_REPLAY_STATE, stages[0].record) == 0xb4);
static_assert(offsetof(RETAIL_REPLAY_STATE, stages[1].record) == 0xd8);
static_assert(sizeof(RETAIL_REPLAY_STATE) == 0x2dc);
#endif
#define RETAIL_REPLAY_PLAYBACK 1
#define RETAIL_STAGE_RNG_SEED 0x02
#define RETAIL_STAGE_SCORE 0x0c
#define RETAIL_STAGE_POWER 0x10
#define RETAIL_STAGE_POINT 0x14
#define RETAIL_STAGE_LIVES 0x18
#define RETAIL_STAGE_RANK 0x1c
#define RETAIL_STAGE_CONTINUES 0x28
#define RETAIL_STAGE_EXTENDS 0x2c

// The ending's text player, at *0x4a8d78 + 0x18: its flags, of which
// RETAIL_ENDING_LOADING is set while the thread of its opcode 7 loads an
// ANM file.
typedef struct {
    uint8_t reserved_0000[0x74];
    uint32_t flags;
} RETAIL_ENDING_SCRIPT;
static_assert(offsetof(RETAIL_ENDING_SCRIPT, flags) == 0x74);
typedef struct {
    uint8_t reserved_0000[0x18];
    RETAIL_ENDING_SCRIPT *script;
} RETAIL_ENDING;
#ifdef _WIN32
static_assert(offsetof(RETAIL_ENDING, script) == 0x18);
#endif
#define RETAIL_ENDING_LOADING 0x4
#define RETAIL_ENDING_PTR (*(RETAIL_ENDING *const volatile *)0x004a8d78)

// The sound manager, at 0x4c3e80: its enabled cell and its queue of music
// commands, a slot of which is free while its kind is 0. The game's
// loading thread waits for the first slot to be taken.
#define RETAIL_SOUND_COMMANDS 31
typedef struct {
    int32_t kind;
    uint8_t reserved_0004[0x108];
} RETAIL_SOUND_COMMAND;
static_assert(sizeof(RETAIL_SOUND_COMMAND) == 0x10c);
typedef struct {
    uint8_t reserved_0000[0x610];
    int32_t enabled;
    uint8_t reserved_0614[0x1974];
    RETAIL_SOUND_COMMAND commands[RETAIL_SOUND_COMMANDS];
} RETAIL_SOUND_MANAGER;
static_assert(offsetof(RETAIL_SOUND_MANAGER, enabled) == 0x610);
static_assert(offsetof(RETAIL_SOUND_MANAGER, commands) == 0x1f88);
#define RETAIL_SOUND_AT ((RETAIL_SOUND_MANAGER *)0x004c3e80)

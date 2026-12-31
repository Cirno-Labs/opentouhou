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
// TitleMenuThread's last pointer read, before enabling updateChain.
#define RETAIL_TITLE_READY_SITE 0x0043957d
#define RETAIL_TITLE_PTR_ADDRESS 0x004a8ecc
// UpdateRuntimeFrame's call of ProcessSoundQueue, a cdecl that takes the
// queued sound commands only while the sound manager is enabled.
#define RETAIL_SOUND_UPDATE_CALL 0x00429058
#define RETAIL_SOUND_UPDATE 0x0044a340
// GetFrameClockSeconds covers both QPC and timeGetTime pacing reads.
#define RETAIL_GET_TIME 0x00446920
#define RETAIL_GET_TIME_SIZE 260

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
#define RETAIL_TASK_ACTIVE 2u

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

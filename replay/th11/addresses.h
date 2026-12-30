#pragma once

#include <stddef.h>
#include <stdint.h>

// TH11 1.00a's fixed image. Sites and private register ABIs were checked
// against the pinned executable and match-units.toml's complete owners.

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

// RandomStateView's unused halfword is retained when resetting a seed.
typedef struct {
    uint16_t seed;
    uint16_t reserved_0002;
    uint32_t generated;
} RETAIL_RNG;
static_assert(offsetof(RETAIL_RNG, generated) == 4);
static_assert(sizeof(RETAIL_RNG) == 8);
// TextRandom supplies gameplay, including fan and random-sprite draws.
// AnimationSceneRandom supplies the scene/effect stream.
#define RETAIL_RNG_AT ((RETAIL_RNG *)0x004c2f00)
#define RETAIL_EFFECT_RNG_AT ((RETAIL_RNG *)0x004c2ef8)
#define RETAIL_GAME_SPEED_AT ((const float *)0x004a7948)

// Only the observed leading fields of ChainElement and TitleMenuView.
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

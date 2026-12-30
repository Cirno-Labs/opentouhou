#pragma once

#include <stddef.h>
#include <stdint.h>

// Describes retail 1.00a. It has no relocations, so addresses are absolute.

// Patch sites, each followed by the value it holds.
// GameFrameAdvance's call of RunCalcChain, a stdcall of (chain).
#define RETAIL_RUN_CALC_CHAIN_CALL 0x0043942f
#define RETAIL_RUN_CALC_CHAIN 0x00449c00
// Supervisor::OnUpdate's call of ReadInput, a fastcall of (binding set)
// that reads the keyboard and pads into a binding set and returns its
// word.
#define RETAIL_READ_INPUT_CALL 0x0041ffad
#define RETAIL_READ_INPUT 0x0044a5f0
// The practice stage select's call of Input_UpdateKeyboardState, a
// fastcall of (unused, 256-byte destination) that returns 1 when it read
// DirectInput scan codes and 0 for virtual keys.
#define RETAIL_PRACTICE_KEYBOARD_CALL 0x00431196
// The spell record's call of it, which reads the keys typed there.
#define RETAIL_SPELL_RECORD_KEYBOARD_CALL 0x004323c6
#define RETAIL_UPDATE_KEYBOARD_STATE 0x0044b010
// The game's two calls of Replay::StartStage, which takes the replay
// manager in EBX at a stage's first calc: playback puts the stage
// record's player there, recording keeps the stage's state. The first
// starts a next stage at the end of its switch, the second any other.
#define RETAIL_SWITCH_START_STAGE_CALL 0x00418278
#define RETAIL_START_STAGE_CALL 0x00418477
#define RETAIL_REPLAY_START_STAGE 0x0042a450
// Replay::BeginStage, which takes the replay manager in EBX as a stage's
// scene starts: playback puts the stage record's state into the game, the
// RNG's seed with a new count, the score, power, faith and the calcs left
// on its gauge, lives, rank, continues and the extends that the score gave.
#define RETAIL_REPLAY_BEGIN_STAGE 0x0042a6a0
// Replay::Load, which takes a replay manager in ESI and a file name in the
// replay folder on the stack, which it pops; it reads the file and points
// the manager's stage records at its body, and returns 0, or -1 when it
// cannot read it.
#define RETAIL_REPLAY_LOAD 0x0042a200

// Title::LoadThread's read of g_Title before it enables the title's
// update task, its last step.
#define RETAIL_TITLE_READY_SITE 0x0042ca89
#define RETAIL_TITLE_PTR_ADDRESS 0x0047784c
// FPS::Draw's call of AsciiManager::AddFormattedMarked, which takes the
// manager in ESI, the position in EBX and the format and its arguments on
// the stack: "%2.1ffps" and the rate as a double.
#define RETAIL_ADD_FPS_CALL 0x0041364e
#define RETAIL_ADD_FORMATTED_MARKED 0x00401690

// Game::Init's call of CallbackPair::RetireCallbacks, its last step, which
// enables the game's update and draw tasks; the pair arrives in EAX.
#define RETAIL_GAME_READY_CALL 0x00417c53
#define RETAIL_RETIRE_CALLBACKS 0x00409e20
// GameFrameAdvance's call of SoundManager::Update, a stdcall of (manager),
// which takes the manager's queued commands only while it has a
// DirectSound device.
#define RETAIL_SOUND_UPDATE_CALL 0x0043943b
#define RETAIL_SOUND_UPDATE 0x0043ddf0

// The code section, which the music hook searches for its calls.
#define RETAIL_TEXT 0x00401000
#define RETAIL_TEXT_SIZE 0x00064a81
// SoundManager::QueueCommand, which takes the manager in EAX, the path in
// EDX, then (kind, arg) on the stack, which it pops. The music functions
// and their inline copies all queue through it.
#define RETAIL_QUEUE_SOUND_COMMAND 0x0043e460
#define RETAIL_QUEUE_SOUND_COMMAND_CALLS 24
// The kinds of command: load path into slot arg, play slot arg or, for
// -1, path, stop, fade out over arg seconds, pause and resume. The staged
// th10.cfg keeps the music from preloading, so a stop takes the kind
// RETAIL_SOUND_COMMAND_STOP, never 4, which releases the preloaded music.
#define RETAIL_SOUND_COMMAND_LOAD 1
#define RETAIL_SOUND_COMMAND_PLAY 2
#define RETAIL_SOUND_COMMAND_STOP 3
#define RETAIL_SOUND_COMMAND_FADE_OUT 5
#define RETAIL_SOUND_COMMAND_PAUSE 6
#define RETAIL_SOUND_COMMAND_RESUME 7
// The slots of RETAIL_SOUND_COMMAND_LOAD.
#define RETAIL_MUSIC_SLOTS 0x10

// The ANM manager's step that the supervisor's calc (0x0041ff80) runs: a
// stdcall of (manager) that makes the textures of the first file that a
// loading thread waits on, returning nonzero when that fails, and the
// manager's pointer.
#define RETAIL_ANM_LOAD_PENDING 0x00447700
#define RETAIL_ANM_MANAGER_PTR (*(void *const volatile *)0x00491c10)

// Functions, each followed by its size.
// FrameTimer::GetDelta, which GameFrameAdvance reads the clock through.
#define RETAIL_GET_TIME 0x00439540
#define RETAIL_GET_TIME_SIZE 158

// The main task's modes, current_mode at 0x491fb4.
#define RETAIL_MODE_QUIT 3
#define RETAIL_MODE_TITLE 4
#define RETAIL_MODE_GAME 7
#define RETAIL_MODE_AT ((const int32_t *)0x00491fb4)

// A binding set of g_Input at 0x474e30: the menus' is the first.
typedef struct {
    uint16_t held;
    uint16_t previous;
    // Holds the buttons whose hold repeats this calc.
    uint16_t repeated;
    uint16_t pressed;
    uint16_t released;
    // Counts the calcs that each bit of held has been held.
    uint16_t held_frames[16];
    uint8_t pad_002a[0x40];
} RETAIL_INPUT;
static_assert(offsetof(RETAIL_INPUT, held_frames) == 0x0a);
static_assert(sizeof(RETAIL_INPUT) == 0x6a);
#define RETAIL_MENU_INPUT_AT ((RETAIL_INPUT *)0x00474e30)

// The calcs a button is held before it repeats, and between repeats.
#define RETAIL_REPEAT_START 26
#define RETAIL_REPEAT_PERIOD 8

// An RNG: the gameplay one at 0x4918b0, which a replay's stage seeds and
// a recording takes the stage's seed from, and the effects' at 0x4918a8,
// which ANM scripts draw from unless they ask for the gameplay one. The
// supervisor seeds both from the clock as it starts.
typedef struct {
    uint16_t seed;
    uint16_t pad_02;
    uint32_t generated;
} RETAIL_RNG;
static_assert(sizeof(RETAIL_RNG) == 0x08);
#define RETAIL_RNG_AT ((RETAIL_RNG *)0x004918b0)
#define RETAIL_EFFECT_RNG_AT ((RETAIL_RNG *)0x004918a8)

// g_AsciiManager, and the color that its next string takes (0xAARRGGBB).
#define RETAIL_ASCII_PTR_AT ((uint8_t *const *)0x004776e0)
#define RETAIL_ASCII_COLOR_OFFSET 0x8974
// The rates below which FPS::Draw colors its rate blue and pale blue.
#define RETAIL_FPS_LOW 30.0f
#define RETAIL_FPS_FAIR 40.0f

// g_GameSpeed, what timers and movement advance by per calc.
#define RETAIL_GAME_SPEED_AT ((const float *)0x00476f78)

// The option menu's settings in the configuration: the music and sound
// effect volumes, signed, and the hint mode.
#define RETAIL_BGM_VOLUME_AT ((const int8_t *)0x00491d68)
#define RETAIL_SE_VOLUME_AT ((const int8_t *)0x00491d69)
#define RETAIL_HINTS_AT ((const uint8_t *)0x00491d6a)

// A task of the calc chain.
typedef struct {
    int32_t priority;
    // Bit RETAIL_TASK_ACTIVE lets the chain run the task.
    uint32_t flags;
} RETAIL_TASK;
static_assert(offsetof(RETAIL_TASK, flags) == 0x04);
#define RETAIL_TASK_ACTIVE 0x2

// The title screen, at *0x47784c: the screen (a MENU_SCREEN), its phase
// and the menu cursor's selection.
typedef struct {
    uint8_t pad_00[0x0c];
    RETAIL_TASK *update_task;
    uint8_t pad_10[0x0c];
    int32_t screen;
    int32_t phase;
    int32_t selection;
} RETAIL_TITLE;
static_assert(offsetof(RETAIL_TITLE, update_task) == 0x0c);
static_assert(offsetof(RETAIL_TITLE, screen) == 0x1c);
static_assert(offsetof(RETAIL_TITLE, selection) == 0x24);
#define RETAIL_TITLE_PTR (*(RETAIL_TITLE *const *)RETAIL_TITLE_PTR_ADDRESS)

// A FrameTimer: current is the whole part of elapsed.
typedef struct {
    int32_t previous;
    int32_t current;
    float elapsed;
    const float *speed;
    uint32_t flags;
} RETAIL_FRAME_TIMER;
static_assert(sizeof(RETAIL_FRAME_TIMER) == 0x14);

// The run's choices and counters in the game's globals at 0x474c44: the
// score in tens, power in twentieths, faith in tens with its drain and its
// gauge's timer.
typedef struct {
    int32_t score;
    int16_t power;
    uint8_t pad_06[0x02];
    int32_t faith;
    int32_t faith_decay;
    RETAIL_FRAME_TIMER faith_gauge;
    int32_t character;
    int32_t shot_type;
    int32_t lives;
    int32_t difficulty;
    uint8_t pad_34[0x04];
    int32_t stage;
    uint8_t pad_3c[0x10];
    int32_t continues;
    uint8_t pad_50[0x04];
    int32_t rank;
    // Counts the extends that the score gave.
    int32_t score_extends;
} RETAIL_GLOBALS;
static_assert(offsetof(RETAIL_GLOBALS, faith_gauge) == 0x10);
static_assert(offsetof(RETAIL_GLOBALS, character) == 0x24);
static_assert(offsetof(RETAIL_GLOBALS, difficulty) == 0x30);
static_assert(offsetof(RETAIL_GLOBALS, stage) == 0x38);
static_assert(offsetof(RETAIL_GLOBALS, continues) == 0x4c);
static_assert(offsetof(RETAIL_GLOBALS, rank) == 0x54);
static_assert(offsetof(RETAIL_GLOBALS, score_extends) == 0x58);
#define RETAIL_GLOBALS_AT ((const RETAIL_GLOBALS *)0x00474c44)

// The replay manager's fields that Replay::Load sets and that the playback
// branches of Replay::BeginStage and Replay::StartStage read: the mode, 1
// for playback, and per stage number the pointer to its record, beside the
// stage's input cursors, which BeginStage rewinds. A stage record holds the
// stage's state, at the offsets of src/th10/replay.c.
typedef struct {
    uint8_t pad_00[0x10];
    int32_t mode;
    uint8_t pad_14[0x8c];
    struct {
        uint8_t pad_00[0x10];
        const uint8_t *record;
        uint8_t pad_14[0x10];
    } stages[8];
    // Holds the file name at 0x1d4 and the body pointer at 0x1c0.
    uint8_t pad_1c0[0x140];
} RETAIL_REPLAY_MANAGER;
static_assert(offsetof(RETAIL_REPLAY_MANAGER, stages[0].record) == 0xb0);
static_assert(offsetof(RETAIL_REPLAY_MANAGER, stages[1].record) == 0xd4);
static_assert(sizeof(RETAIL_REPLAY_MANAGER) == 0x300);
#define RETAIL_REPLAY_PLAYBACK 1

// The game, at *0x477810: its update and draw tasks, the stage's timer,
// and its flags, of which RETAIL_GAME_LOADING is set while its loading
// thread runs.
typedef struct {
    uint8_t pad_00[0x08];
    RETAIL_TASK *update_task;
    RETAIL_TASK *draw_task;
    RETAIL_FRAME_TIMER timer;
    uint8_t pad_24[0x34];
    uint32_t flags;
} RETAIL_GAME;
static_assert(offsetof(RETAIL_GAME, timer) == 0x10);
static_assert(offsetof(RETAIL_GAME, flags) == 0x58);
#define RETAIL_GAME_LOADING 0x4
#define RETAIL_GAME_PTR (*(RETAIL_GAME *const volatile *)0x00477810)

// The ending's script state, at *0x477700 + 0x18: its flags, of which
// RETAIL_ENDING_LOADING is set while the thread of its opcode 7 loads an
// ANM file.
typedef struct {
    uint8_t pad_00[0x74];
    uint32_t flags;
} RETAIL_ENDING_SCRIPT;
static_assert(offsetof(RETAIL_ENDING_SCRIPT, flags) == 0x74);
typedef struct {
    uint8_t pad_00[0x18];
    RETAIL_ENDING_SCRIPT *script;
} RETAIL_ENDING;
static_assert(offsetof(RETAIL_ENDING, script) == 0x18);
#define RETAIL_ENDING_LOADING 0x4
#define RETAIL_MODE_ENDING 14
#define RETAIL_ENDING_PTR (*(RETAIL_ENDING *const volatile *)0x00477700)

// The sound manager, at 0x492590: its DirectSound device, its queue of
// sound effects and its queue of music commands, a slot of which is free
// while its kind is 0. The game's loading thread waits for the first slot
// to be taken.
#define RETAIL_SOUND_COMMANDS 31
typedef struct {
    int32_t kind;
    uint8_t pad_04[0x108];
} RETAIL_SOUND_COMMAND;
static_assert(sizeof(RETAIL_SOUND_COMMAND) == 0x10c);
#define RETAIL_SOUND_QUEUE_SIZE 12
typedef struct {
    uint8_t pad_0000[0x610];
    void *direct_sound;
    uint8_t pad_0614[0xc];
    // Holds the sound effects to play, and -1 after the last.
    int32_t queue[RETAIL_SOUND_QUEUE_SIZE];
    uint8_t pad_0650[0x1938];
    RETAIL_SOUND_COMMAND commands[RETAIL_SOUND_COMMANDS];
} RETAIL_SOUND_MANAGER;
static_assert(offsetof(RETAIL_SOUND_MANAGER, direct_sound) == 0x610);
static_assert(offsetof(RETAIL_SOUND_MANAGER, queue) == 0x620);
static_assert(offsetof(RETAIL_SOUND_MANAGER, commands) == 0x1f88);
#define RETAIL_SOUND_AT ((RETAIL_SOUND_MANAGER *)0x00492590)

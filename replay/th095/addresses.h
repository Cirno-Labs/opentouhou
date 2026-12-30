#pragma once

#include <stddef.h>
#include <stdint.h>

// Describes retail 1.02a. It has no relocations, so addresses are absolute.

// Patch sites, each followed by the value it holds.
// GameWindow::Render's call of Chain::RunCalcChain, a thiscall on g_Chain.
#define RETAIL_RUN_CALC_CHAIN_CALL 0x0042080c
#define RETAIL_RUN_CALC_CHAIN 0x00418c40
// Supervisor::OnUpdate's call of Controller::GetInput, a fastcall of (slot)
// that reads the keyboard and pads into an input slot and returns its word.
#define RETAIL_GET_INPUT_CALL 0x00423482
#define RETAIL_GET_INPUT 0x00419ae0
// The front end's load thread's write of 0 to the worker's active flag,
// its last step, which lets the front end's update past its load.
#define RETAIL_TITLE_READY_SITE 0x004459fe
#define RETAIL_WORKER_ACTIVE_ADDRESS 0x004c4cc4
// The help menu's start of the worker that loads a page: the hook loads it
// at once instead.
#define RETAIL_LOAD_HELP_CALL 0x004520f2
#define RETAIL_START_WORKER 0x004255b0
// FrontEndController::Create's start of the worker that loads the front
// end, LoadThread at 0x445980, and LoadThread's wait for a pending screen
// capture.
#define RETAIL_LOAD_TITLE_CALL 0x00445dbf
#define RETAIL_LOAD_TITLE_CAPTURE_WAIT_SITE 0x004459ba
// PhotoGameTask::Create's start of the worker that loads a scene, Load.
#define RETAIL_LOAD_SCENE_CALL 0x00418086
#define RETAIL_LOAD_SCENE 0x00417d20
// The calls of Sleep, through the import below, in which that worker waits
// for the calc's thread: Load's wait for a pending screen capture and for
// the sound queue, AnmManager::ReadAnmEntries' wait for a slot's release
// and AnmManager::PreloadAnm's for the textures that each calc creates.
#define RETAIL_LOAD_SCENE_CAPTURE_WAIT_SITE 0x00417d72
#define RETAIL_LOAD_SCENE_SOUND_WAIT_SITE 0x00417d96
#define RETAIL_ANM_RELEASE_WAIT_SITE 0x00443102
#define RETAIL_ANM_PRELOAD_WAIT_SITE 0x0044335f
// The scene select's start of the worker that loads its previews,
// LoadSceneSelectionAssets at 0x44d0a0, which loops until it is stopped.
#define RETAIL_SELECT_WORKER_CALL 0x00449207
// That worker's three calls of Sleep, through the import at 0x495058: the
// wait while no request is queued, and the two waits for the select to
// take a loaded best shot.
#define RETAIL_SELECT_IDLE_SITE 0x0044d18d
#define RETAIL_SELECT_SCENE_WAIT_SITE 0x0044d41d
#define RETAIL_SELECT_EMPTY_WAIT_SITE 0x0044d535
#define RETAIL_SLEEP_IMPORT 0x00495058

// Supervisor::DrawFpsCounter's call of AsciiManager::AddFormatText, a
// cdecl of the manager, the position and the format and its arguments:
// "%2.1ffps" and the rate as a double.
#define RETAIL_ADD_FPS_CALL 0x0042381f
#define RETAIL_ADD_FORMAT_TEXT 0x00401610

// Functions, each followed by its size.
// GameWindow::GetTimestamp, which Render and the start-up's frame rate
// check read the clock through.
#define RETAIL_GET_TIMESTAMP 0x00420a10
#define RETAIL_GET_TIMESTAMP_SIZE 313

// The code section, which the music hooks search for their calls.
#define RETAIL_TEXT 0x00401000
#define RETAIL_TEXT_SIZE 0x000932a8

// Supervisor's music functions, thiscalls on g_Supervisor. Each _CALLS
// counts the calls of its function in RETAIL_TEXT. LoadMusic takes (slot,
// path) and PlayMusic takes (slot, unused). StopAudio stops the music and
// FadeOutMusic takes (seconds).
#define RETAIL_LOAD_MUSIC 0x004251f0
#define RETAIL_LOAD_MUSIC_CALLS 4
#define RETAIL_PLAY_MUSIC 0x004252f0
#define RETAIL_PLAY_MUSIC_CALLS 6
#define RETAIL_STOP_AUDIO 0x00425390
#define RETAIL_STOP_AUDIO_CALLS 1
#define RETAIL_FADE_OUT_MUSIC 0x00425410
#define RETAIL_FADE_OUT_MUSIC_CALLS 2
// The slots of LoadMusic.
#define RETAIL_MUSIC_SLOTS 0x10

// g_SoundPlayer at 0x4c4ee8.
#define RETAIL_SOUND_QUEUE_SIZE 12
typedef struct {
    uint8_t pad_0000[0x620];
    // Holds the sound effects to play, and -1 after the last.
    int32_t queue[RETAIL_SOUND_QUEUE_SIZE];
    // Counts the requests of each queued sound effect; below 0, it asks
    // to stop the sound instead.
    int32_t requests[RETAIL_SOUND_QUEUE_SIZE];
} RETAIL_SOUND_PLAYER;
static_assert(offsetof(RETAIL_SOUND_PLAYER, queue) == 0x620);
static_assert(offsetof(RETAIL_SOUND_PLAYER, requests) == 0x650);
#define RETAIL_SOUND_PLAYER_AT ((RETAIL_SOUND_PLAYER *)0x004c4ee8)

// The color that g_AsciiManager's next string takes (0xAARRGGBB), and the
// rates below which DrawFpsCounter colors its rate blue and pale blue.
#define RETAIL_ASCII_COLOR_AT ((uint32_t *)0x004b1fec)
#define RETAIL_FPS_LOW 30.0f
#define RETAIL_FPS_FAIR 40.0f

// The supervisor's worker's active flag at 0x4c4cc4: the front end's
// update waits in its load while it is set.
#define RETAIL_WORKER_ACTIVE_AT                                                \
    ((volatile int32_t *)RETAIL_WORKER_ACTIVE_ADDRESS)

// The worker's exit flag, which the supervisor sets to stop it and the
// worker sets as it ends.
#define RETAIL_WORKER_EXIT_AT ((volatile int32_t *)0x004c4cc0)

// The supervisor's scene, activeSceneState at 0x4c4a78, and its front end,
// frontEndController at 0x4c4df0. The photo game's scene replaces the
// front end once the select has faded.
#define RETAIL_SCENE_FRONT_END 2
#define RETAIL_SCENE_PHOTO_GAME 3
#define RETAIL_SCENE_AT ((const int32_t *)0x004c4a78)

// The front end: requestedState is its screen and state the screen's
// phase; groupCursor's current entry is the cursor of every menu but the
// scene select's scenes.
typedef struct {
    uint8_t pad_0000[0x20];
    int32_t cursor;
    uint8_t pad_0024[0x610c - 0x24];
    int32_t state;
    int32_t requested_state;
} RETAIL_FRONT_END;
static_assert(offsetof(RETAIL_FRONT_END, cursor) == 0x20);
static_assert(offsetof(RETAIL_FRONT_END, state) == 0x610c);
static_assert(offsetof(RETAIL_FRONT_END, requested_state) == 0x6110);
#define RETAIL_FRONT_END_MAIN_MENU 1
#define RETAIL_FRONT_END_PTR (*(RETAIL_FRONT_END *const *)0x004c4df0)

// The music and sound volumes in percent of the supervisor's config at
// 0x4c478c, which the option menu changes.
#define RETAIL_BGM_VOLUME_AT ((const int8_t *)0x004c4841)
#define RETAIL_SE_VOLUME_AT ((const int8_t *)0x004c4842)

// An input slot of g_ControllerInputSlots at 0x4be218: the menus' and the
// game's is the first.
typedef struct {
    uint16_t held;
    uint16_t previous;
    // Holds the buttons whose hold repeats this calc.
    uint16_t repeated;
    uint16_t pressed;
    uint16_t released;
    // Counts the calcs that each bit of held has been held.
    uint16_t held_frames[16];
    uint8_t pad_002a[0x64];
} RETAIL_INPUT;
static_assert(offsetof(RETAIL_INPUT, held_frames) == 0x0a);
static_assert(sizeof(RETAIL_INPUT) == 0x8e);
#define RETAIL_INPUT_AT ((RETAIL_INPUT *)0x004be218)

// The calcs a button is held before it repeats, and between repeats.
#define RETAIL_REPEAT_START 26
#define RETAIL_REPEAT_PERIOD 8

// An RNG: g_Rng at 0x4be208 and g_AnmAlternateRng at 0x4be210, both
// seeded from the clock as the supervisor starts.
typedef struct {
    uint16_t seed;
    uint16_t saved_seed;
    uint32_t generated;
} RETAIL_RNG;
static_assert(sizeof(RETAIL_RNG) == 0x08);
#define RETAIL_RNG_AT ((RETAIL_RNG *)0x004be208)
#define RETAIL_ANM_RNG_AT ((RETAIL_RNG *)0x004be210)

// g_AnmGameSpeed, what timers and movement advance by per calc.
#define RETAIL_GAME_SPEED_AT ((const float *)0x004bded8)

// g_AsciiManager's frameCounter, which its update counts every calc from
// the start-up on.
#define RETAIL_FRAME_AT ((int32_t *)0x004b201c)

// The supervisor's playfield viewport, viewportConfigurations[0] at
// 0x4c4854, whose camera the stage's script moves.
typedef struct {
    float x;
    float y;
    float z;
} RETAIL_FLOAT3;
#define RETAIL_PLAYFIELD_CAMERA_AT ((const RETAIL_FLOAT3 *)0x004c4854)

// A ZunTimer: current counts the calcs.
typedef struct {
    int32_t previous;
    float sub_frame;
    int32_t current;
} RETAIL_TIMER;
static_assert(sizeof(RETAIL_TIMER) == 0x0c);

// g_ActivePhotoGameTask at 0x4bdec8, the running scene: stage_timer counts
// its calcs from the end of its load, completion's timer, which the
// scene's ECL starts, counts down to its end, and score sums the scoring
// photos' scores.
typedef struct {
    uint8_t pad_0000[0x28];
    RETAIL_TIMER stage_timer;
    uint8_t pad_0034[0x108 - 0x34];
    RETAIL_TIMER completion_timer;
    int32_t score;
} RETAIL_PHOTO_GAME_TASK;
static_assert(offsetof(RETAIL_PHOTO_GAME_TASK, stage_timer) == 0x28);
static_assert(offsetof(RETAIL_PHOTO_GAME_TASK, completion_timer) == 0x108);
static_assert(offsetof(RETAIL_PHOTO_GAME_TASK, score) == 0x114);

// g_PhotoStage at 0x4c4e6c, the photos of the running scene: the last
// photo's slot, then the slots of 0x2214 bytes, each with its photo's
// score.
#define RETAIL_PHOTO_STAGE_PTR (*(const uint8_t *const *)0x004c4e6c)
#define RETAIL_PHOTO_STAGE_SLOT 0x40
#define RETAIL_PHOTO_STAGE_SLOTS 0x44
#define RETAIL_PHOTO_STAGE_SLOT_SIZE 0x2214
#define RETAIL_PHOTO_SLOT_SCORE 0x21b0
#define RETAIL_PHOTO_GAME_TASK_PTR                                             \
    (*(const RETAIL_PHOTO_GAME_TASK *const *)0x004bdec8)

// Aya's camera, in mode (PLAYER_CAMERA_STATE), at charge, with photo_index
// scoring photos of photo_limit and photos_taken in all, its viewfinder at
// finder.
typedef struct {
    int32_t mode;
    uint8_t pad_0004[0xb80 - 0x4];
    float charge;
    uint8_t pad_0b84[0xba8 - 0xb84];
    int32_t photo_index;
    int32_t photos_taken;
    int32_t photo_limit;
    uint8_t pad_0bb4[0xbc4 - 0xbb4];
    RETAIL_FLOAT3 finder;
} RETAIL_CAMERA;
static_assert(offsetof(RETAIL_CAMERA, charge) == 0xb80);
static_assert(offsetof(RETAIL_CAMERA, photo_index) == 0xba8);
static_assert(offsetof(RETAIL_CAMERA, finder) == 0xbc4);

// g_PhotoPlayer at 0x4c4e70: Aya, in mode (0 entering, 1 alive, 2 dying,
// 3 after the last photo), aiming as aim says (0 off, 1 aim held, 2 photo
// held too), with completion_timer counting the frames of the mode, at
// position, with her camera.
typedef struct {
    int32_t mode;
    uint8_t pad_0004[0x2d8 - 0x4];
    int32_t aim;
    uint8_t pad_02dc[0x420 - 0x2dc];
    RETAIL_TIMER completion_timer;
    uint8_t pad_042c[0x1e30 - 0x42c];
    RETAIL_FLOAT3 position;
    RETAIL_CAMERA camera;
} RETAIL_PLAYER;
static_assert(offsetof(RETAIL_PLAYER, aim) == 0x2d8);
static_assert(offsetof(RETAIL_PLAYER, completion_timer) == 0x420);
static_assert(offsetof(RETAIL_PLAYER, position) == 0x1e30);
static_assert(offsetof(RETAIL_PLAYER, camera) == 0x1e3c);
#define RETAIL_PLAYER_PTR (*(const RETAIL_PLAYER *const *)0x004c4e70)

// An enemy's script context: its time and subroutine.
typedef struct {
    uint8_t pad_0000[0x4];
    RETAIL_TIMER time;
    uint8_t pad_0010[0x22c - 0x10];
    int16_t sub;
} RETAIL_ECL_CONTEXT;
static_assert(offsetof(RETAIL_ECL_CONTEXT, time) == 0x4);
static_assert(offsetof(RETAIL_ECL_CONTEXT, sub) == 0x22c);

// An enemy of the pool: its main script context, its position and control,
// whose bit 0 is set while it is active.
typedef struct {
    uint8_t pad_0000[0x2dc];
    RETAIL_ECL_CONTEXT main;
    uint8_t pad_050c[0x28a0 - 0x2dc - sizeof(RETAIL_ECL_CONTEXT)];
    RETAIL_FLOAT3 position;
    uint8_t pad_28ac[0x2bf4 - 0x28ac];
    uint32_t control;
    uint8_t pad_2bf8[0x4cc0 - 0x2bf8];
} RETAIL_ENEMY;
static_assert(offsetof(RETAIL_ENEMY, main) == 0x2dc);
static_assert(offsetof(RETAIL_ENEMY, position) == 0x28a0);
static_assert(offsetof(RETAIL_ENEMY, control) == 0x2bf4);
static_assert(sizeof(RETAIL_ENEMY) == 0x4cc0);

// g_PhotoEnemyManager at 0x4bddc0, whose pool holds the scene's enemies.
#define RETAIL_ENEMY_COUNT 128
typedef struct {
    uint8_t pad_0000[0x4e00];
    RETAIL_ENEMY enemies[RETAIL_ENEMY_COUNT];
} RETAIL_ENEMY_MANAGER;
static_assert(offsetof(RETAIL_ENEMY_MANAGER, enemies) == 0x4e00);
#define RETAIL_ENEMY_MANAGER_PTR                                               \
    (*(const RETAIL_ENEMY_MANAGER *const *)0x004bddc0)

// A bullet of the pool: its position and its state, 0 while it is free.
typedef struct {
    uint8_t pad_0000[0x2d0];
    RETAIL_FLOAT3 position;
    uint8_t pad_02dc[0x352 - 0x2dc];
    uint16_t state;
    uint8_t pad_0354[0x65c - 0x354];
} RETAIL_BULLET;
static_assert(offsetof(RETAIL_BULLET, position) == 0x2d0);
static_assert(offsetof(RETAIL_BULLET, state) == 0x352);
static_assert(sizeof(RETAIL_BULLET) == 0x65c);

// g_PhotoBulletManager at 0x4bdd98: its pool and the count of the bullets
// in play at its last calc.
#define RETAIL_BULLET_COUNT 0x640
typedef struct {
    uint8_t pad_0000[0x4c];
    RETAIL_BULLET bullets[RETAIL_BULLET_COUNT + 1];
    uint8_t pad_27c5a8[0x27c5b4 - 0x27c5a8];
    int32_t active_count;
} RETAIL_BULLET_MANAGER;
static_assert(offsetof(RETAIL_BULLET_MANAGER, bullets) == 0x4c);
static_assert(offsetof(RETAIL_BULLET_MANAGER, active_count) == 0x27c5b4);
#define RETAIL_BULLET_MANAGER_PTR                                              \
    (*(const RETAIL_BULLET_MANAGER *const *)0x004bdd98)

// A laser of PhotoEffectManager's list: next links the list in spawn
// order, and position, angle and length place it.
typedef struct {
    uint32_t vtable;
    uint32_t previous;
    uint32_t next;
    int32_t state;
    RETAIL_TIMER timer;
    RETAIL_FLOAT3 position;
    RETAIL_FLOAT3 velocity;
    float angle;
    float length;
    float width;
    uint8_t pad_0040[0x50 - 0x40];
} RETAIL_LASER;
static_assert(offsetof(RETAIL_LASER, next) == 0x08);
static_assert(offsetof(RETAIL_LASER, position) == 0x1c);
static_assert(offsetof(RETAIL_LASER, angle) == 0x34);
static_assert(offsetof(RETAIL_LASER, length) == 0x38);
static_assert(sizeof(RETAIL_LASER) == 0x50);

// g_PhotoEffectManager at 0x4c45e0: the root of its list of lasers and
// their count.
typedef struct {
    RETAIL_LASER root;
    uint32_t last;
    int32_t count;
} RETAIL_LASER_MANAGER;
static_assert(offsetof(RETAIL_LASER_MANAGER, count) == 0x54);
#define RETAIL_LASER_MANAGER_PTR                                               \
    (*(const RETAIL_LASER_MANAGER *const *)0x004c45e0)

// The burst colours of small, medium and large bullets, 16, 8 and 4 words
// one table after another, g_PhotoBulletColors16 first; the large table is
// followed by a table of code addresses, which a large colour past 3 reads.
#define RETAIL_BULLET_BURST_COLORS 0x004a41e0

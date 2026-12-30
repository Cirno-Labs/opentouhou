#pragma once

#include <stddef.h>
#include <stdint.h>

// Describes retail 1.50a. It has no relocations, so addresses are absolute.

// Patch sites, each followed by the value it holds.
#define RETAIL_FORMAT_DATE_CALL 0x0041af43
#define RETAIL_FORMAT_DATE 0x0041a796
#define RETAIL_RUN_CALC_CHAIN_CALL 0x0042dca9
#define RETAIL_RUN_CALC_CHAIN 0x0042c700
#define RETAIL_PLAY_ON_UPDATE_2_SITE 0x00421723
#define RETAIL_PLAY_ON_UPDATE_2 0x00420470
#define RETAIL_MAIN_MENU_ON_UPDATE_SITE 0x0042ab67
#define RETAIL_MAIN_MENU_ON_UPDATE 0x0042a9cb
// App::OnUpdate's call of ReadInputs, a fastcall without arguments.
#define RETAIL_READ_INPUTS_CALL 0x0043112d
#define RETAIL_READ_INPUTS 0x0042e9c0
// GameManager::LoadingThread's call of App::FinishLoadingSprites, after
// its last wait for the calcs.
#define RETAIL_FINISH_LOADING_SPRITES_CALL 0x0041b570
#define RETAIL_FINISH_LOADING_SPRITES 0x004304a0
// MainMenu::LoadingThread's call of SpriteEngine::PreloadSurface, before
// it starts the title's fade in.
#define RETAIL_PRELOAD_TITLE_CALL 0x00424b5f
#define RETAIL_PRELOAD_SURFACE 0x0043ccd0
// DrawFps's call of AddString with the frame rate.
#define RETAIL_ADD_FPS_CALL 0x0043191d

// Restarts the update chain within the frame; returned by PlayOnUpdate2.
#define RETAIL_CHAIN_RESTART 6

// Functions, each followed by its size.
// GameWindow::GetTime, which RunFrame reads the clock through.
#define RETAIL_GET_TIME 0x0042cc90
#define RETAIL_GET_TIME_SIZE 123
#define RETAIL_MEASURE_REFRESH_RATE 0x0042f1a0
#define RETAIL_MEASURE_REFRESH_RATE_SIZE 517

// ReadButtons, a fastcall of (player) that reads a player's buttons and
// updates its PlayerInput. ReadInputs calls it for P1, P2 and the menus'.
#define RETAIL_READ_BUTTONS 0x0042b850
// AsciiText::AddString, a thiscall of (pos, text).
#define RETAIL_ADD_STRING 0x004342a0

// The code section, which the music hooks search for their calls.
#define RETAIL_TEXT 0x00401000
#define RETAIL_TEXT_SIZE 0x0008cada

// App's music functions, thiscalls on g_App. Each _CALLS counts the calls
// of its function in RETAIL_TEXT. PlayBgm plays the stream on from where
// StopMusic stopped it. PlayMusicById takes (id, arg), PlayMusic takes
// (path, heard) and FadeOutMusic takes (seconds).
#define RETAIL_PLAY_BGM 0x0042fcf0
#define RETAIL_PLAY_BGM_CALLS 1
#define RETAIL_STOP_MUSIC 0x0042fd30
#define RETAIL_STOP_MUSIC_CALLS 9
#define RETAIL_FADE_OUT_MUSIC 0x0042fe20
#define RETAIL_FADE_OUT_MUSIC_CALLS 4
#define RETAIL_PLAY_MUSIC_BY_ID 0x00431930
#define RETAIL_PLAY_MUSIC_BY_ID_CALLS 7
#define RETAIL_PLAY_MUSIC 0x00431a30
#define RETAIL_PLAY_MUSIC_CALLS 2
// SoundPlayer::QueueSoundCommand, a thiscall of (type, arg, path), and the
// types that pause and resume the music.
#define RETAIL_QUEUE_SOUND_COMMAND 0x0043ee40
#define RETAIL_QUEUE_SOUND_COMMAND_CALLS 19
#define RETAIL_SOUND_COMMAND_PAUSE 6
#define RETAIL_SOUND_COMMAND_RESUME 7

#define RETAIL_SCENE_TITLE 1

// MainMenu states and the title menu's sub-state once it takes input.
#define RETAIL_MAIN_MENU_TITLE 1
#define RETAIL_MAIN_MENU_TITLE_READY 1
#define RETAIL_MAIN_MENU_REPLAYS 11

// A PlayerInput of g_PlayerInputs at 0x4ace18, indexed by SIDE_ID: P1's,
// P2's and the menus'.
typedef struct {
    uint16_t held;
    uint16_t previous;
    // Holds the buttons whose hold repeats this frame.
    uint16_t repeated;
    uint16_t pressed;
    uint16_t released;
    // Counts the frames that each bit of held has been held.
    uint16_t held_frames[16];
    uint8_t pad_002a[0x64];
} RETAIL_PLAYER_INPUT;
static_assert(offsetof(RETAIL_PLAYER_INPUT, held_frames) == 0x0a);
static_assert(sizeof(RETAIL_PLAYER_INPUT) == 0x8e);
#define RETAIL_PLAYER_INPUTS_AT ((RETAIL_PLAYER_INPUT *)0x004ace18)

// The frames a button is held before it repeats, and between repeats.
#define RETAIL_REPEAT_START 26
#define RETAIL_REPEAT_PERIOD 8

// g_Rng at 0x4ace0c.
typedef struct {
    uint16_t seed;
    uint16_t saved_seed;
    int32_t generated;
} RETAIL_RNG;
static_assert(offsetof(RETAIL_RNG, generated) == 0x04);
#define RETAIL_RNG_AT ((RETAIL_RNG *)0x004ace0c)

// A Camera of g_App: where it is, before its offset.
typedef struct {
    float eye[3];
    uint8_t pad_0c[0xe4];
} RETAIL_CAMERA;
static_assert(sizeof(RETAIL_CAMERA) == 0xf0);

// g_App at 0x4b3100.
typedef struct {
    uint8_t pad_000[0x78];
    // The cameras of P1's and P2's play areas, and the whole screen's.
    RETAIL_CAMERA cameras[3];
    uint8_t pad_348[0x244];
    int32_t cur_scene;
    uint8_t pad_590[0x14];
    // Counts the frames left that draw the whole screen.
    int32_t redraw_frames;
    uint8_t pad_5a8[0x10];
    float game_speed;
    uint8_t pad_5bc[0xfc];
    // Set while the sub thread loads.
    int32_t sub_thread_running;
    // Set from the start of a load in the sub thread until App::OnUpdate
    // sees it end.
    int32_t loading_thread_state;
} RETAIL_APP;
static_assert(offsetof(RETAIL_APP, cameras) == 0x78);
static_assert(offsetof(RETAIL_APP, cur_scene) == 0x58c);
static_assert(offsetof(RETAIL_APP, redraw_frames) == 0x5a4);
static_assert(offsetof(RETAIL_APP, game_speed) == 0x5b8);
static_assert(offsetof(RETAIL_APP, sub_thread_running) == 0x6b8);
static_assert(offsetof(RETAIL_APP, loading_thread_state) == 0x6bc);
#define RETAIL_APP_AT ((RETAIL_APP *)0x004b3100)

// g_BgmInfos at 0x4a21d0, the pieces that PlayMusicById finds by their
// id.
#define RETAIL_BGM_INFO_COUNT 19
typedef struct {
    int32_t id;
    // Holds the MIDI file, such as "th09_01.mid".
    const char *path;
    int32_t gui_index;
    int32_t heard;
} RETAIL_BGM_INFO;
static_assert(sizeof(RETAIL_BGM_INFO) == 0x10);
#define RETAIL_BGM_INFOS_AT ((const RETAIL_BGM_INFO *)0x004a21d0)

// g_SoundPlayer at 0x4dc698.
#define RETAIL_SOUND_QUEUE_SIZE 12
typedef struct {
    uint8_t pad_0000[0x620];
    // Holds the sound effects to play, and -1 after the last.
    int32_t queue[RETAIL_SOUND_QUEUE_SIZE];
} RETAIL_SOUND_PLAYER;
static_assert(offsetof(RETAIL_SOUND_PLAYER, queue) == 0x620);
#define RETAIL_SOUND_PLAYER_AT ((RETAIL_SOUND_PLAYER *)0x004dc698)

// The redraw frames that the interface sets as a scene starts.
#define RETAIL_REDRAW_FRAMES 2

// The MainMenu that SetUpTitleScene allocates.
typedef struct {
    uint8_t pad_00000[0x28];
    int32_t sub_state;
    uint8_t pad_0002c[0x1b1fc];
    int32_t state;
    uint8_t pad_1b22c[0x0c];
    // Set while the title's loading thread runs.
    int32_t loading_state;
} RETAIL_MAIN_MENU;
static_assert(offsetof(RETAIL_MAIN_MENU, state) == 0x1b228);
static_assert(offsetof(RETAIL_MAIN_MENU, loading_state) == 0x1b238);

// g_MainMenu, the MainMenu that SetUpTitleScene allocated last. It points
// at freed memory once the title ends.
#define RETAIL_MAIN_MENU_PTR (*(RETAIL_MAIN_MENU *const *)0x004ac8c0)

// A Timer: it counts in current, and in current_f below a full frame.
typedef struct {
    int32_t previous;
    float current_f;
    int32_t current;
} RETAIL_TIMER;
static_assert(sizeof(RETAIL_TIMER) == 0x0c);

// A side's Stage, which Stage::RegisterChain allocates.
typedef struct {
    uint8_t pad_000[0xc58];
    RETAIL_TIMER script_time;
    int32_t script_index;
    // Counts the stage's updates.
    int32_t frames;
    uint8_t pad_c6c[0x04];
    float camera_pos[3];
} RETAIL_STAGE;
static_assert(offsetof(RETAIL_STAGE, script_time) == 0xc58);
static_assert(offsetof(RETAIL_STAGE, frames) == 0xc68);
static_assert(offsetof(RETAIL_STAGE, camera_pos) == 0xc70);

// A side's Player, which Player::RegisterChain allocates.
typedef struct {
    int32_t state;
    uint8_t pad_004[0x1b84];
    float pos[3];
    uint8_t pad_1b94[0x2e7f4];
    // The spell gauge, 1 to 400.
    float gauge;
} RETAIL_PLAYER;
static_assert(offsetof(RETAIL_PLAYER, pos) == 0x1b88);
static_assert(offsetof(RETAIL_PLAYER, gauge) == 0x30388);

// A Bullet of a BulletManager.
typedef struct {
    uint8_t pad_000[0xd4c];
    float pos[3];
    uint8_t pad_d58[0x66];
    // 0 while free, 6 for the spare after each set.
    uint16_t state;
    uint8_t pad_dc0[0x304];
} RETAIL_BULLET;
static_assert(offsetof(RETAIL_BULLET, pos) == 0xd4c);
static_assert(offsetof(RETAIL_BULLET, state) == 0xdbe);
static_assert(sizeof(RETAIL_BULLET) == 0x10c4);

// A side's BulletManager: two sets of bullets, each with a spare after
// its last.
typedef struct {
    uint8_t pad_00000[0x1a900];
    RETAIL_BULLET bullets[0xb0];
    RETAIL_BULLET bullets2[0x169];
} RETAIL_BULLET_MANAGER;
static_assert(
    offsetof(RETAIL_BULLET_MANAGER, bullets2) == 0x1a900 + 0xb0 * 0x10c4);

// An Enemy of an EnemyManager.
typedef struct {
    uint8_t pad_0000[0x2d74];
    float pos[3];
    uint8_t pad_2d80[0x5fc];
    uint32_t flags; // bit 0: active
    uint8_t pad_3380[0x20b0];
} RETAIL_ENEMY;
static_assert(offsetof(RETAIL_ENEMY, flags) == 0x337c);
static_assert(sizeof(RETAIL_ENEMY) == 0x5430);

// A side's EnemyManager, which EnemyManager::RegisterChain allocates.
typedef struct {
    uint8_t pad_0000[0x5758];
    RETAIL_ENEMY enemies[0x80];
} RETAIL_ENEMY_MANAGER;
static_assert(offsetof(RETAIL_ENEMY_MANAGER, enemies) == 0x5758);

// A GameSide of g_GameManager, indexed by SIDE_ID.
typedef struct {
    RETAIL_STAGE *stage;
    RETAIL_PLAYER *player;
    RETAIL_BULLET_MANAGER *bullets;
    void *effects;
    RETAIL_ENEMY_MANAGER *enemies;
    uint8_t pad_14[0x24];
} RETAIL_GAME_SIDE;
static_assert(sizeof(RETAIL_GAME_SIDE) == 0x38);

// g_GameManager at 0x4a7d90.
typedef struct {
    RETAIL_GAME_SIDE sides[3];
    uint8_t pad_0a8[0x4c];
    // The stage, an index into g_StageFiles.
    int32_t stage;
    uint8_t pad_0f8[0x2c];
    // Set while the match's loading thread runs, 2 when it failed.
    int32_t loading_thread_state;
    uint8_t pad_128[0x0c];
    // Bits 5 and 6 hold the loading thread at its end.
    uint32_t state_flags;
} RETAIL_GAME_MANAGER;
static_assert(offsetof(RETAIL_GAME_MANAGER, stage) == 0xf4);
static_assert(offsetof(RETAIL_GAME_MANAGER, loading_thread_state) == 0x124);
static_assert(offsetof(RETAIL_GAME_MANAGER, state_flags) == 0x134);
#define RETAIL_GAME_MANAGER_AT ((RETAIL_GAME_MANAGER *)0x004a7d90)

#define RETAIL_GAME_MANAGER_HOLD_LOADING 0x60

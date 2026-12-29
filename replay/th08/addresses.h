#pragma once

#include <stddef.h>
#include <stdint.h>

// Describes retail 1.00d. It has no relocations, so addresses are absolute.

// Patch sites, each followed by the value it holds.
#define RETAIL_RUN_CALC_CHAIN_CALL 0x00441f4d
#define RETAIL_RUN_CALC_CHAIN 0x0043ca50
#define RETAIL_PLAY_ON_UPDATE_2_SITE 0x004521be
#define RETAIL_PLAY_ON_UPDATE_2 0x00452490
#define RETAIL_MAIN_MENU_ON_UPDATE_SITE 0x004714d8
#define RETAIL_MAIN_MENU_ON_UPDATE 0x00467399
// GameManager::LoadingThread's call of App::FinishLoadingSprites, after
// its last wait for the calcs.
#define RETAIL_FINISH_LOADING_SPRITES_CALL 0x0043b886
#define RETAIL_FINISH_LOADING_SPRITES 0x00448972
// GameManager::LoadingThread's call of AsciiText::StartScripts, before
// its last wait for the calcs.
#define RETAIL_START_ASCII_SCRIPTS_CALL 0x0043b830
#define RETAIL_START_ASCII_SCRIPTS 0x00402600
// MainMenu::LoadingThread's call of SpriteEngine::PreloadSurface with the
// title's picture, before it starts the fade in.
#define RETAIL_PRELOAD_TITLE_CALL 0x004710c2
#define RETAIL_PRELOAD_SURFACE 0x00466a60
// DrawFps's call of AddString with the frame rate, before the one with
// the replay's speed.
#define RETAIL_ADD_FPS_CALL 0x00447220

// MainMenu::UpdateKeyConfig's call of GetPadButtons, the only one: a
// fastcall without arguments that returns the pad's buttons.
#define RETAIL_GET_PAD_BUTTONS_CALL 0x00469bb4
#define RETAIL_GET_PAD_BUTTONS 0x0043d7e0

// Restarts the update chain within the frame; returned by PlayOnUpdate2.
#define RETAIL_CHAIN_RESTART 6

// Functions, each followed by its size.
#define RETAIL_APP_ON_UPDATE 0x00445453
#define RETAIL_APP_ON_UPDATE_SIZE 1831
// GameWindow::GetTime, which RunFrame reads the clock through.
#define RETAIL_GET_TIME 0x00442190
#define RETAIL_GET_TIME_SIZE 112
#define RETAIL_MEASURE_REFRESH_RATE 0x00446232
#define RETAIL_MEASURE_REFRESH_RATE_SIZE 662

// ReadButtons, a fastcall without arguments, which App::OnUpdate calls
// twice.
#define RETAIL_READ_BUTTONS 0x0043d970
// AsciiText::AddString, a thiscall of (pos, text).
#define RETAIL_ADD_STRING 0x00402920

// The code section, which the music hooks search for their calls.
#define RETAIL_TEXT 0x00402000
#define RETAIL_TEXT_SIZE 0x000b1b78

// App's music functions, thiscalls on g_App. Each _CALLS counts the calls
// of its function in RETAIL_TEXT. LoadMidi takes (slot, path), PlayMidi
// takes (slot, bgm) and PlayMusic takes (path, bgm), where bgm is the
// track that the music room unlocks. FadeOutMusic takes (seconds).
#define RETAIL_LOAD_MIDI 0x00447d56
#define RETAIL_LOAD_MIDI_CALLS 8
#define RETAIL_PLAY_MIDI 0x00447e47
#define RETAIL_PLAY_MIDI_CALLS 7
#define RETAIL_PLAY_MUSIC 0x00447f21
#define RETAIL_PLAY_MUSIC_CALLS 3
#define RETAIL_STOP_MUSIC 0x00448081
#define RETAIL_STOP_MUSIC_CALLS 10
#define RETAIL_FADE_OUT_MUSIC 0x004480f8
#define RETAIL_FADE_OUT_MUSIC_CALLS 4
// SoundPlayer's fades in, down and up, thiscalls of (seconds), each called
// once.
#define RETAIL_FADE_IN_BGM 0x00406ac0
#define RETAIL_FADE_DOWN_BGM 0x00406b40
#define RETAIL_FADE_UP_BGM 0x00406bb0
// SoundPlayer::QueueSoundCommand, a thiscall of (type, arg, path), and the
// types that pause and resume the music.
#define RETAIL_QUEUE_SOUND_COMMAND 0x0045e1e0
#define RETAIL_QUEUE_SOUND_COMMAND_CALLS 19
#define RETAIL_SOUND_COMMAND_PAUSE 6
#define RETAIL_SOUND_COMMAND_RESUME 7
// The slots of LoadMidi.
#define RETAIL_MUSIC_SLOTS 0x20

#define RETAIL_SCENE_TITLE 1
// The scene that runs the game manager, stages and their ends.
#define RETAIL_SCENE_GAME 2
// The result screen, after a practice, an Extra clear or an ending.
#define RETAIL_SCENE_RESULT 6
#define RETAIL_SCENE_ENDING 9

// MainMenu states and the title menu's sub-state once it takes input.
#define RETAIL_MAIN_MENU_TITLE 0
#define RETAIL_MAIN_MENU_TITLE_READY 1
#define RETAIL_MAIN_MENU_REPLAYS 7

// The buttons the game plays by, g_PlayButtons.
#define RETAIL_PLAY_BUTTONS (*(uint16_t *)0x0164d52c)

// The buttons that GetPadButtons returns, 0x80 when down. The key
// configuration assigns the lowest down button of the first 32.
#define RETAIL_PAD_BUTTON_DOWN 0x80
#define RETAIL_PAD_ASSIGNABLE 32
typedef struct {
    uint8_t buttons[0x80];
} RETAIL_PAD_BUTTONS;

// g_Random at 0x164d520.
typedef struct {
    uint16_t seed;
    uint16_t saved_seed;
    int32_t generated;
} RETAIL_RNG;
static_assert(offsetof(RETAIL_RNG, generated) == 0x04);
#define RETAIL_RNG_AT ((RETAIL_RNG *)0x0164d520)

// g_AsciiText.frameCounter (0x4cce20 + 0x8284): the calcs that
// AsciiText::OnUpdate ran, which time the boss markers' flash. The
// start-up loading thread adds the element, so the calcs of start-up
// that it counts depend on the machine.
#define RETAIL_ASCII_FRAME_COUNTER (*(uint32_t *)0x004d50a4)

// g_App at 0x17ce758.
typedef struct {
    uint8_t pad_0000[0x158];
    int32_t cur_scene;
    // The scene to switch to when it differs from cur_scene.
    int32_t scene;
    uint8_t pad_0160[0x14];
    // Counts the frames left that draw the whole screen.
    int32_t redraw_frames;
    uint8_t pad_0178[0x10];
    float game_speed;
    uint8_t pad_018c[0x104];
    // Set while the sub thread loads.
    int32_t sub_thread_running;
    // Set from the start of a load in the sub thread until App::OnUpdate
    // sees it end.
    int32_t loading_thread_state;
} RETAIL_APP;
static_assert(offsetof(RETAIL_APP, cur_scene) == 0x158);
static_assert(offsetof(RETAIL_APP, scene) == 0x15c);
static_assert(offsetof(RETAIL_APP, redraw_frames) == 0x174);
static_assert(offsetof(RETAIL_APP, game_speed) == 0x188);
static_assert(offsetof(RETAIL_APP, sub_thread_running) == 0x290);
static_assert(offsetof(RETAIL_APP, loading_thread_state) == 0x294);
#define RETAIL_APP_AT ((RETAIL_APP *)0x017ce758)

// g_SoundPlayer at 0x18b8a68.
#define RETAIL_SOUND_QUEUE_SIZE 12
typedef struct {
    uint8_t pad_0000[0x620];
    // Holds the sound effects to play, and -1 after the last.
    int32_t queue[RETAIL_SOUND_QUEUE_SIZE];
} RETAIL_SOUND_PLAYER;
static_assert(offsetof(RETAIL_SOUND_PLAYER, queue) == 0x620);
#define RETAIL_SOUND_PLAYER_AT ((RETAIL_SOUND_PLAYER *)0x018b8a68)

// The redraw frames that the interface sets as a scene starts.
#define RETAIL_REDRAW_FRAMES 2

// g_GameManager at 0x160f508.
typedef struct {
    uint8_t pad_00000[0x38];
    // Set while the stage's loading thread runs, 2 when it failed.
    int32_t loading_thread_state;
    // Counts the calcs while the stage's loading thread runs.
    int32_t loading_frames;
    uint8_t pad_00040[0x3db6c];
    // Bits 5 and 6 hold the loading thread at its end; bit 3 is set in a
    // replay.
    uint32_t state_flags;
} RETAIL_GAME_MANAGER;
static_assert(offsetof(RETAIL_GAME_MANAGER, loading_thread_state) == 0x38);
static_assert(offsetof(RETAIL_GAME_MANAGER, loading_frames) == 0x3c);
static_assert(offsetof(RETAIL_GAME_MANAGER, state_flags) == 0x3dbac);
#define RETAIL_GAME_MANAGER_AT ((RETAIL_GAME_MANAGER *)0x0160f508)

#define RETAIL_GAME_MANAGER_HOLD_LOADING 0x60
#define RETAIL_GAME_MANAGER_REPLAY 0x08
// The calcs that the stage's loading thread waits for at its end, in a
// replay and otherwise: GameManager::LoadingThread's waits at 0x0043b859
// and 0x0043b86e.
#define RETAIL_LOAD_CALCS_REPLAY 0x50
#define RETAIL_LOAD_CALCS 0x1e

// The MainMenu that SetUpTitleScene allocates.
typedef struct {
    uint8_t pad_00000[0x0c];
    int32_t sub_state;
    uint8_t pad_00010[0x14418];
    int32_t state;
    uint8_t pad_1442c[0x08];
    // Set while the title's loading thread runs.
    int32_t loading_state;
} RETAIL_MAIN_MENU;
static_assert(offsetof(RETAIL_MAIN_MENU, state) == 0x14428);
static_assert(offsetof(RETAIL_MAIN_MENU, loading_state) == 0x14434);

// g_MainMenu, the MainMenu that SetUpTitleScene allocated last. It points
// at freed memory once the title ends.
#define RETAIL_MAIN_MENU_PTR (*(RETAIL_MAIN_MENU *const *)0x018bde08)

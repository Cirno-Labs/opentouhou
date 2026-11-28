#pragma once

// The program: its scene machine (opening, run, registration, game over,
// bonus, ending), the resident state each scene reads and writes, replay
// hooks, and the view a replay copies.

#include "th02/assets/archive.h"
#include "th02/assets/demos.h"
#include "th02/assets/fonts.h"
#include "th02/assets/music.h"
#include "th02/assets/saves.h"
#include "th02/assets/sprites.h"
#include "th02/audio.h"
#include "th02/bomb.h"
#include "th02/display/draw.h"
#include "th02/display/palette.h"
#include "th02/display/present.h"
#include "th02/display/text.h"
#include "th02/display/video.h"
#include "th02/effects.h"
#include "th02/gameplay.h"
#include "th02/high_score_entry.h"
#include "th02/hud.h"
#include "th02/input.h"
#include "th02/items.h"
#include "th02/opening/assets.h"
#include "th02/performance.h"
#include "th02/player.h"
#include "th02/score.h"
#include "th02/screens/bonus.h"
#include "th02/screens/ending.h"
#include "th02/screens/game_over.h"
#include "th02/screens/opening.h"
#include "th02/screens/options.h"
#include "th02/session.h"
#include "th02/stage.h"
#include "th02/wait.h"

#include "core/audio.h"
#include "core/base/arena.h"
#include "pc98/pmd.h"
#include "pc98/pmd_data.h"
#include "shell/game.h"

typedef enum {
    TH02_SCENE_OPENING,
    TH02_SCENE_GAMEPLAY,
    TH02_SCENE_ENDING,
    TH02_SCENE_REGISTRATION,
    TH02_SCENE_GAME_OVER,
    TH02_SCENE_BONUS,
    TH02_SCENE_STAGE_LEAVE,
    TH02_SCENE_ENDING_REGISTRATION,
} TH02_SCENE;

typedef struct {
    TH02_SCENE scene;
    int32_t frame;
    uint8_t stage;
    bool reduce_effects;
    bool ending_program;
} TH02_VIEW;

// Replay hooks: on_vsync runs before each reference VSync, and on_start
// sets the start values after shot selection, before MAIN or MAINE.
typedef struct {
    void (*on_vsync)(void *arg);
    void (*on_start)(void *arg, TH02_SESSION *session);
    // Runs on each boss damage reset; threshold is the smallest damage that
    // defeats the boss or advances its phase.
    void (*on_boss)(void *arg, int16_t *damage, int16_t threshold);
    void *arg;
} TH02_HOOKS;

extern TH02_HOOKS g_Th02Hooks;

// Everything the program loads, in one arena.
typedef struct {
    ARENA arena;
    OPENING_ASSETS opening;
    GAMEPLAY_ASSETS gameplay;
    MUSIC_ASSETS music;
    ENDING_ASSETS ending;
    PATTERN_BANK stage_patterns[6];
    STAGE_ASSETS stages[6];
    BOMB_ASSETS bombs[3];
    uint8_t bomb_tail[BOMB_TAIL_SIZE];
    DEMO_RECORD demos[3];
} PROGRAM_ASSETS;

// The music driver, its clock and the sound options.
typedef struct {
    PMD *pmd;
    MUSIC_WAIT music_wait;
    bool music_loaded;
    GAME_AUDIO *game;
    OPTIONS_MENU_SOUND sound;
} PROGRAM_AUDIO;

// Text RAM, the gaiji in use and the font.
typedef struct {
    TRAM_DISPLAY text;
    TRAM_CONSOLE console;
    GAIJI gaiji;
    GAIJI saved_gaiji;
    bool font_saved;
    TEXT_FONT font;
} PROGRAM_DISPLAY;

// The current scene and the run it plays, with the pending saves.
typedef struct {
    TH02_SCENE scene;
    MAIN_MENU_ACTION request;
    TH02_SESSION session;
    HIGH_SCORES scores;
    bool save_scores;
    bool save_settings;
    HUD_WIPE stage_leave;
} PROGRAM_SCENES;

typedef struct {
    PROGRAM_ASSETS assets;
    PROGRAM_AUDIO audio;
    PROGRAM_DISPLAY display;
    PROGRAM_SCENES scenes;
    bool failed;
    VSYNC_CLOCK clock;
    bool initialized;
    bool live_clock_enabled;
    TH02_CLOCK_SAMPLE live_clocks[3];
    uint64_t host_origin;
} PROGRAM;

// Writable view of the program's state for its parts and tests.
extern PROGRAM *const p_Program;

// The game's description; VSync phase survives program handoffs.
extern const GAME_DESC g_GameDesc;

// Reports whether a tick or shutdown failed since initialization.
bool Th02_Failed(void);

// Lets each tick sample the live wall clock and local
// date instead of leaving them to the caller. Only the real program's
// entry point calls this; a test, a replay or a capture never does.
void Th02_EnableLiveClock(void);

// Copies the state replays observe.
void Th02_View(TH02_VIEW *out);

// Starts the program at the launcher logo.
RESULT Program_Init(void);

// Runs one tick; returns false once the program stops.
bool Program_Tick(const void *input);

// Saves what is pending and releases everything.
void Program_Shutdown(void);

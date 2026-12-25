#include "th10/scenes/title.h"

#include "th10/anm.h"
#include "th10/ascii.h"
#include "th10/buttons.h"
#include "th10/loading.h"
#include "th10/menu.h"
#include "th10/progress.h"
#include "th10/replay.h"
#include "th10/scenes/replays.h"
#include "th10/scenes/scores.h"
#include "th10/session.h"
#include "th10/sound.h"

#include "core/base/hook.h"
#include "core/base/log.h"
#include "core/base/utils.h"
#include "core/io/reader.h"
#include "stg/replay_files.h"

#include <string.h>

#define M_CALC_PRIORITY 6
#define M_MUSIC "bgm/th10_02.wav"
#define M_SIG_SLOT 1
#define M_LOADING_FRAMES 300
#define M_LAYER 15

// title.anm's scripts: the title menu's entries, the logo, the prompt
// and the frame of the menus.
#define M_MENU_SCRIPT 0
#define M_LOGO_SCRIPT 88
#define M_PROMPT_SCRIPT 90
#define M_FRAME_SCRIPT 91
#define M_LEFT_SCRIPT 0x5a
#define M_RIGHT_SCRIPT 0x5b
#define M_V_SCRIPT 0

// The interrupts of the title menu's sprite: the entry at the cursor shows
// with M_ENTRY_SHOWN plus its index, the one entered with M_ENTRY_OPENED
// plus its index.
#define M_ENTRY_OPENED 0x11
#define M_ENTRY_SHOWN 7
#define M_CHOSEN 6
#define M_FADE 7
#define M_RESTART 3
// Shows the frame of the menus as the submenus have it, with the logo at
// the bottom left, at once.
#define M_FRAME_SUBMENU 9

#define M_IDLE_DEMO_CALCS 900

#define M_SE_START 32
#define M_SE_OK 10
#define M_SE_CANCEL 11
#define M_SE_MOVE 12

// The ANM files whose sprites the title clears as it enters.
static const int32_t m_ClearedSlots[] = { 6, 7, 2, 3, 0 };

static const char *const m_DemoPaths[TITLE_DEMO_COUNT] = {
    "demo/demo1.rpy",
    "demo/demo2.rpy",
    "demo/demo3.rpy",
    "demo/demo0.rpy",
};

// Names the title menu's entries.
typedef enum {
    M_ENTRY_START,
    M_ENTRY_EXTRA,
    M_ENTRY_PRACTICE,
    M_ENTRY_REPLAY,
    M_ENTRY_PLAYER_DATA,
    M_ENTRY_MUSIC_ROOM,
    M_ENTRY_OPTIONS,
    M_ENTRY_QUIT,
    M_ENTRY_COUNT,
} M_ENTRY;

// Names the phases of the opening and the title menu.
typedef enum {
    M_PHASE_ENTER = 0,
    M_PHASE_OPEN = 1,
    M_PHASE_ACTIVE = 2,
    M_PHASE_LEAVE = 4,
} M_PHASE;

// Names the screen that a title opens with.
typedef enum {
    M_OPEN_OPENING,
    M_OPEN_MENU,
} M_OPEN;

typedef struct {
    bool begun;
    bool started; // the update runs
    // Set for the first calc of a later title, which the update skips:
    // the original's loading thread hands it on in the calc after.
    bool held;
    bool after_score; // begun for the name entry that follows a clear
    ANM_ID background; // title_v.anm's sprite
} M_TITLE;

// Holds what lasts from one title to the next, as the original keeps it in
// the game's globals.
typedef struct {
    M_OPEN open;
    int32_t idle_calcs;
    int32_t next_demo;
    bool demo; // a demo plays, and the title comes back from it
    int32_t demo_difficulty; // the difficulty before the demo's
} M_IDLE;

static M_TITLE m_Title;
static M_IDLE m_Idle;

// Counts the calcs without input at the opening and the title menu and
// starts a demo after M_IDLE_DEMO_CALCS of them.
static void M_CountIdle(void)
{
    if (g_Menu->screen != MENU_SCREEN_OPENING
        && g_Menu->screen != MENU_SCREEN_MAIN) {
        return;
    }
    m_Idle.idle_calcs++;
    if ((g_Buttons->word & BUTTONS_MASK_wake) != 0) {
        m_Idle.idle_calcs = 0;
        return;
    }
    if (m_Idle.idle_calcs < M_IDLE_DEMO_CALCS) {
        return;
    }
    m_Idle.idle_calcs = 0;
    const char *const path = m_DemoPaths[m_Idle.next_demo];
    m_Idle.next_demo = (m_Idle.next_demo + 1) % TITLE_DEMO_COUNT;
    size_t size = 0;
    const uint8_t *const data = ReplayFiles_Find(path, &size);
    if (data == nullptr) {
        LOG_WARNING("demo %s is missing", path);
        return;
    }
    READER reader;
    Reader_OpenBuffer(&reader, data, size, nullptr);
    REPLAY_FILE *file = nullptr;
    const bool loaded =
        Result_Log(Replay_Load(&reader, &file), LOG_LEVEL_WARNING);
    Reader_Close(&reader);
    if (!loaded) {
        return;
    }
    SCENE_EVENT_START_ARGS args = {};
    args.kind = SCENE_EVENT_START_DEMO;
    strcpy(args.replay_path, path);
    while (args.stage < REPLAY_STAGE_SLOTS
           && file->stages[args.stage].record == nullptr) {
        args.stage++;
    }
    m_Idle.demo = true;
    m_Idle.demo_difficulty = g_Session->run.difficulty;
    m_Idle.open =
        g_Menu->screen == MENU_SCREEN_OPENING ? M_OPEN_OPENING : M_OPEN_MENU;
    Session_SetCharacter(file->character);
    Session_SetShotType(file->shot_type);
    Session_SetDifficulty(file->difficulty);
    Replay_Free(file);
    Scene_NotifyWith(SCENE_EVENT_START, &args, sizeof(args));
}

static void M_UpdateOpening(void)
{
    switch (g_Menu->phase) {
    case M_PHASE_ENTER:
        if (!Menu_IsShown(M_LOGO_SCRIPT)) {
            Menu_Spawn(M_LOGO_SCRIPT);
            Menu_Spawn(M_PROMPT_SCRIPT);
            m_Title.background = Anm_Spawn(
                ANM_SPAWN_PRIMARY_BACK, MENU_V_ANM_SLOT, M_V_SCRIPT, M_LAYER);
        }
        Menu_SetPhase(M_PHASE_OPEN);
        Menu_Select(0);
        [[fallthrough]];
    case M_PHASE_OPEN:
        if (g_Menu->timer.current > 10) {
            Menu_SetPhase(M_PHASE_ACTIVE);
        }
        break;
    case M_PHASE_ACTIVE:
        if (Buttons_IsPressed(BUTTONS_MASK_wake)) {
            Menu_Interrupt(M_PROMPT_SCRIPT, M_CHOSEN);
            Menu_SetPhase(M_PHASE_LEAVE);
            Sound_PlayEffect(M_SE_START);
            Anm_Interrupt(m_Title.background, 1);
        }
        break;
    case M_PHASE_LEAVE:
        if (g_Menu->timer.current >= 30) {
            Menu_SetScreen(MENU_SCREEN_MAIN);
        }
        break;
    }
}

// Shows the entry at the cursor on the title menu's sprite.
static void M_ShowEntry(void)
{
    Menu_InterruptNow(M_MENU_SCRIPT, M_RESTART);
    Menu_Interrupt(
        M_MENU_SCRIPT, (int16_t)(g_Menu->cursor.selection + M_ENTRY_SHOWN));
}

static void M_ChooseEntry(void)
{
    Menu_Interrupt(M_MENU_SCRIPT, M_CHOSEN);
    switch ((M_ENTRY)g_Menu->cursor.selection) {
    case M_ENTRY_START:
    case M_ENTRY_EXTRA:
    case M_ENTRY_PRACTICE:
    case M_ENTRY_REPLAY:
    case M_ENTRY_PLAYER_DATA:
        Sound_PlayEffect(M_SE_OK);
        Menu_Interrupt(M_LEFT_SCRIPT, M_FADE);
        Menu_Interrupt(M_RIGHT_SCRIPT, M_FADE);
        break;
    case M_ENTRY_MUSIC_ROOM:
        Sound_PlayEffect(M_SE_OK);
        Menu_Interrupt(M_LEFT_SCRIPT, M_FADE);
        Menu_Interrupt(M_RIGHT_SCRIPT, M_FADE);
        Sound_PlayEffect(M_SE_OK);
        break;
    case M_ENTRY_OPTIONS:
        Sound_PlayEffect(M_SE_OK);
        Menu_InterruptNow(M_LEFT_SCRIPT, M_RESTART);
        Menu_InterruptNow(M_RIGHT_SCRIPT, M_RESTART);
        break;
    case M_ENTRY_QUIT:
    case M_ENTRY_COUNT:
        Sound_PlayEffect(M_SE_CANCEL);
        break;
    }
    Menu_SetPhase(M_PHASE_LEAVE);
}

// Opens the difficulty select, from Normal when the last run was Extra.
static void M_OpenDifficulty(const bool practice)
{
    Session_SetPractice(practice);
    Menu_Release(M_LOGO_SCRIPT);
    Menu_SetScreen(MENU_SCREEN_DIFFICULTY);
    Menu_Push();
    if (g_Session->run.difficulty >= DIFFICULTY_EXTRA) {
        Session_SetDifficulty(DIFFICULTY_NORMAL);
    }
    Menu_Select(g_Session->run.difficulty);
    Scene_Notify(SCENE_EVENT_OPEN_SELECT);
}

static void M_OpenReplays(void)
{
    Menu_SetScreen(MENU_SCREEN_REPLAYS);
    Menu_Push();
    Scene_Notify(SCENE_EVENT_OPEN_REPLAYS);
}

static void M_OpenReplaySave(void)
{
    Menu_SetScreen(MENU_SCREEN_REPLAY_SAVE);
    Menu_Push();
    Scene_Notify(SCENE_EVENT_OPEN_REPLAY_SAVE);
}

// Opens the name entry over the title, which leaves the title at the
// replay save as it closes.
static void M_OpenNameEntry(void)
{
    Menu_SetScreen(MENU_SCREEN_NAME_ENTRY);
    Menu_Push();
    Scene_Notify(SCENE_EVENT_ENTER_NAME);
}

static void M_OpenEntry(void)
{
    switch ((M_ENTRY)g_Menu->cursor.selection) {
    case M_ENTRY_START:
        M_OpenDifficulty(false);
        break;
    case M_ENTRY_EXTRA:
        Session_SetPractice(false);
        Menu_Release(M_LOGO_SCRIPT);
        Menu_SetScreen(MENU_SCREEN_DIFFICULTY);
        Menu_Push();
        Menu_SaveDifficulty(g_Session->run.difficulty);
        Session_SetDifficulty(DIFFICULTY_EXTRA);
        Menu_Select(0);
        Scene_Notify(SCENE_EVENT_OPEN_SELECT);
        break;
    case M_ENTRY_PRACTICE:
        M_OpenDifficulty(true);
        break;
    case M_ENTRY_REPLAY:
        Menu_Release(M_LOGO_SCRIPT);
        M_OpenReplays();
        break;
    case M_ENTRY_PLAYER_DATA:
        Menu_Release(M_LOGO_SCRIPT);
        Menu_SetScreen(MENU_SCREEN_SPELL_RECORD);
        Menu_Push();
        Scene_Notify(SCENE_EVENT_OPEN_SCORES);
        break;
    case M_ENTRY_MUSIC_ROOM:
        Menu_Release(M_LOGO_SCRIPT);
        Menu_SetScreen(MENU_SCREEN_MUSIC_ROOM);
        Menu_Push();
        Scene_Notify(SCENE_EVENT_OPEN_MUSIC_ROOM);
        break;
    case M_ENTRY_OPTIONS:
        Menu_SetScreen(MENU_SCREEN_OPTIONS);
        Menu_Push();
        Scene_Notify(SCENE_EVENT_OPEN_OPTIONS);
        break;
    case M_ENTRY_QUIT:
    case M_ENTRY_COUNT:
        Menu_SetScreen(MENU_SCREEN_LEAVE);
        break;
    }
}

static void M_UpdateMenu(void)
{
    switch (g_Menu->phase) {
    case M_PHASE_ENTER:
        Menu_SetCount(M_ENTRY_COUNT);
        if (!Progress_HasAnyClear()) {
            Menu_Disable(M_ENTRY_EXTRA);
        }
        if (g_Session->run.practice) {
            Menu_Select(M_ENTRY_PRACTICE);
            Session_SetPractice(false);
        }
        if (!Menu_IsShown(M_LOGO_SCRIPT)) {
            Menu_Spawn(M_LOGO_SCRIPT);
        }
        Menu_Spawn(M_MENU_SCRIPT);
        Menu_SetPhase(M_PHASE_OPEN);
        [[fallthrough]];
    case M_PHASE_OPEN:
        if (g_Menu->timer.current > 10) {
            Menu_SetPhase(M_PHASE_ACTIVE);
            Menu_InterruptNow(M_MENU_SCRIPT, M_RESTART);
            Menu_Interrupt(
                M_MENU_SCRIPT,
                (int16_t)(g_Menu->cursor.selection + M_ENTRY_OPENED));
        }
        break;
    case M_PHASE_ACTIVE:
        if (Menu_MoveCursor()) {
            Sound_PlayEffect(M_SE_MOVE);
            M_ShowEntry();
        }
        if (Buttons_IsPressed(BUTTONS_MASK_cancel)) {
            if (g_Menu->cursor.selection == M_ENTRY_QUIT) {
                Sound_PlayEffect(M_SE_CANCEL);
                Menu_SetPhase(M_PHASE_LEAVE);
                break;
            }
            Sound_PlayEffect(M_SE_CANCEL);
            Menu_Select(M_ENTRY_QUIT);
            M_ShowEntry();
        }
        if (Buttons_IsPressed(BUTTONS_MASK_ok)) {
            M_ChooseEntry();
        }
        break;
    case M_PHASE_LEAVE:
        if (g_Menu->timer.current >= 20) {
            M_OpenEntry();
        }
        break;
    }
}

// Spawns the frame of the menus as a submenu entered straight from a game
// has it (0x0042CDF0).
static void M_SpawnSubmenuFrame(void)
{
    Menu_Spawn(M_FRAME_SCRIPT);
    Menu_Interrupt(M_FRAME_SCRIPT, M_FRAME_SUBMENU);
}

// Clears the loading screen's sprites, starts the title music unless a
// demo ended or the name entry opens, and opens the opening, the replay
// browser once a replay ended, the name entry after a clear, or
// the title menu.
static void M_Enter(void)
{
    for (size_t i = 0; i < ARRAY_SIZE(m_ClearedSlots); i++) {
        Anm_RemoveFile(m_ClearedSlots[i]);
    }
    Ascii_StopLoadingSprite();
    if (m_Idle.demo) {
        Session_SetDifficulty(m_Idle.demo_difficulty);
        Session_SetReplay(false);
        Session_SetDemo(false);
    } else if (!m_Title.after_score) {
        Sound_PlayMusic(M_MUSIC);
        Progress_MarkBgmHeard(0);
    }
    m_Idle.demo = false;
    if (m_Idle.open == M_OPEN_OPENING) {
        Menu_SetScreen(MENU_SCREEN_OPENING);
        m_Idle.open = M_OPEN_MENU;
        M_UpdateOpening();
        return;
    }
    if (g_Session->run.in_replay) {
        Session_SetReplay(false);
        Menu_SetCount(M_ENTRY_COUNT);
        Menu_Select(M_ENTRY_REPLAY);
        M_SpawnSubmenuFrame();
        M_OpenReplays();
        // The original runs the replay menu's first calc in this one. The
        // menu's element, pushed ahead of the title's, has run already.
        g_SceneReplays.update();
        return;
    }
    if (g_Session->run.difficulty == DIFFICULTY_EXTRA) {
        Menu_Select(M_ENTRY_EXTRA);
    }
    if (m_Title.after_score) {
        M_SpawnSubmenuFrame();
        M_OpenNameEntry();
        return;
    }
    Menu_SetScreen(MENU_SCREEN_MAIN);
    Menu_Spawn(M_FRAME_SCRIPT);
    M_UpdateMenu();
}

static RESULT M_Init(void)
{
    memset(&m_Title, 0, sizeof(m_Title));
    memset(&m_Idle, 0, sizeof(m_Idle));
    return OK;
}

static RESULT M_Begin(const SCENE from)
{
    memset(&m_Title, 0, sizeof(m_Title));
    Menu_Clear();
    MUST(Anm_LoadCached(MENU_ANM_SLOT, "title.anm"));
    MUST(Anm_LoadCached(MENU_V_ANM_SLOT, "title_v.anm"));
    m_Title.begun = true;
    m_Title.started = from != SCENE_NONE;
    m_Title.held = m_Title.started;
    m_Title.after_score = g_SceneStack->event == SCENE_EVENT_ENTER_NAME;
    return OK;
}

static CHAIN_STATUS M_Update(void)
{
    if (m_Title.held) {
        m_Title.held = false;
        return CHAIN_CONTINUE;
    }
    // The name entry over the title steps the screen's timer itself.
    if (!m_Title.started || g_Menu->ran || Scene_IsOpen(SCENE_SCORE_ENTRY)) {
        return CHAIN_CONTINUE;
    }
    M_CountIdle();
    switch (g_Menu->screen) {
    case MENU_SCREEN_ENTER:
        M_Enter();
        break;
    case MENU_SCREEN_OPENING:
        M_UpdateOpening();
        break;
    case MENU_SCREEN_MAIN:
        M_UpdateMenu();
        break;
    case MENU_SCREEN_LEAVE:
        Scene_Notify(SCENE_EVENT_SHUTDOWN);
        break;
    case MENU_SCREEN_REPLAY_SAVE:
        // The name entry left the screen here as it closed; it opens a calc
        // later, once this update stepped the timer.
        if (g_Menu->phase == SCORES_SAVE_PHASE_OPEN
            && g_Menu->timer.current > 0) {
            M_OpenReplaySave();
        }
        break;
    default:
        break;
    }
    if (!g_Menu->ran) {
        Menu_EndScreen();
    }
    return CHAIN_CONTINUE;
}

// Frees title.anm and title_v.anm, as the original's title does when it
// ends, which also marks the menus' sprites for removal: they run no more
// calcs, and draw no more effect values, in the scene that comes next.
// The original switches to the game in a calc of its own (0x004218D0),
// which runs the sprites that stay, the selects' leaves and the loading
// sprite among them, once more before the game's first calc; here both
// are one calc.
static void M_End(const SCENE next)
{
    Anm_Free(MENU_ANM_SLOT);
    Anm_Free(MENU_V_ANM_SLOT);
    if (next == SCENE_GAMEPLAY) {
        Anm_UpdateSecondary();
        Anm_UpdatePrimary();
    }
    m_Title.begun = false;
}

const SCENE_STRATEGY g_SceneTitle = {
    .init = M_Init,
    .begin = M_Begin,
    .update = M_Update,
    .end = M_End,
    .calc_priority = M_CALC_PRIORITY,
};

void Title_Poll(void)
{
    if (!m_Title.begun || m_Title.started
        || Loading_GetFrames() < M_LOADING_FRAMES) {
        return;
    }
    // Also marks the loading screen's sprite of sig.anm for removal.
    Anm_Free(M_SIG_SLOT);
    m_Title.started = true;
    Hook_Call(TITLE_EVENT_START, nullptr);
}

const char *Title_GetDemoPath(const int32_t index)
{
    return m_DemoPaths[index];
}

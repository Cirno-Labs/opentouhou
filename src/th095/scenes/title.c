#include "th095/scenes/title.h"

#include "th095/buttons.h"
#include "th095/loading.h"
#include "th095/menu.h"
#include "th095/sound.h"

#include "core/base/hook.h"
#include "core/base/utils.h"

#include <string.h>

#define M_CALC_PRIORITY 4
#define M_MUSIC "bgm/th09_00.wav"
#define M_OPEN_CALCS 30
#define M_MENU_X 64.0f
#define M_MENU_Y 130.0f
#define M_MENU_STEP_Y 38.0f

typedef enum {
    M_ENTRY_SCENE_SELECT,
    M_ENTRY_REPLAY,
    M_ENTRY_MUSIC_ROOM,
    M_ENTRY_OPTIONS,
    M_ENTRY_HELP,
    M_ENTRY_QUIT,
    M_ENTRY_COUNT,
} M_ENTRY;

// The menu's scripts: a streak, bright text and dim text for each entry.
typedef enum {
    M_ROW_STREAK = 0,
    M_ROW_BRIGHT = 6,
    M_ROW_DIM = 12,
} M_ROW;

typedef enum {
    M_ROW_DISMISS = 1,
    M_ROW_SELECT = 2, // and M_ROW_SELECT + 1 deselects
} M_ROW_INTERRUPT;

#define M_BACKGROUND_FADE 1

typedef enum {
    M_PHASE_ENTER = 0,
    M_PHASE_ACTIVE = 1,
} M_PHASE;

// Names the screens whose scene opens over the title; the title stops
// running them.
typedef struct {
    MENU_SCREEN screen;
    SCENE scene;
    SCENE_EVENT event;
} M_SUBMENU;

static const M_SUBMENU m_Submenus[] = {
    { MENU_SCREEN_OPTIONS, SCENE_OPTIONS, SCENE_EVENT_OPEN_OPTIONS },
    { MENU_SCREEN_MUSIC_ROOM, SCENE_MUSIC_ROOM, SCENE_EVENT_OPEN_MUSIC_ROOM },
    { MENU_SCREEN_HELP, SCENE_HELP, SCENE_EVENT_OPEN_HELP },
    { MENU_SCREEN_SELECT, SCENE_SELECT, SCENE_EVENT_OPEN_SELECT },
    { MENU_SCREEN_REPLAYS, SCENE_REPLAYS, SCENE_EVENT_OPEN_REPLAYS },
    // The select and the browser stay open after a pick until the stage
    // starts loading.
    { MENU_SCREEN_LAUNCH_STAGE, SCENE_SELECT, SCENE_EVENT_OPEN_SELECT },
    { MENU_SCREEN_LAUNCH_REPLAY, SCENE_REPLAYS, SCENE_EVENT_OPEN_REPLAYS },
};

// The menu's background takes the first M_BACKGROUND_SCRIPTS.
#define M_BACKGROUND_SCRIPTS 2
static const MENU_SCRIPT m_EnterScripts[] = {
    MENU_SCRIPT_BACKGROUND_LEFT,
    MENU_SCRIPT_BACKGROUND_RIGHT,
    MENU_SCRIPT_LOGO,
    MENU_SCRIPT_SUBTITLE,
};

// Set as the title begins after a scene of the photo game: it opens on the
// select, or on the replay browser after a replay, without the menu's
// background.
static bool m_AfterScene;
static bool m_AfterReplay;

// The calcs that the title waits for its load after a scene before it
// enters.
#define M_AFTER_SCENE_LOAD_CALCS 1
static int32_t m_LoadCalcs;

static const MENU_SCRIPT m_LateEnterScripts[] = {
    MENU_SCRIPT_COPYRIGHT,
    MENU_SCRIPT_GRAIN_TOP,
    MENU_SCRIPT_GRAIN_BOTTOM,
};

static void M_SpawnRows(const M_ROW row)
{
    for (int32_t entry = 0; entry < M_ENTRY_COUNT; entry++) {
        const VEC3 pos = { M_MENU_X, M_MENU_Y + M_MENU_STEP_Y * entry, 0.0f };
        Menu_SpawnAt(row + entry, pos);
    }
}

static void M_InterruptRows(const M_ROW row)
{
    for (int32_t entry = 0; entry < M_ENTRY_COUNT; entry++) {
        const bool selected = entry == g_Menu->cursor.selection;
        Menu_Interrupt(row + entry, (int16_t)(M_ROW_SELECT + !selected));
    }
}

static void M_ShowSelection(void)
{
    M_InterruptRows(M_ROW_STREAK);
    M_InterruptRows(M_ROW_BRIGHT);
    M_InterruptRows(M_ROW_DIM);
}

static void M_CloseMenu(void)
{
    for (int32_t script = M_ROW_STREAK; script < M_ROW_DIM + M_ENTRY_COUNT;
         script++) {
        Menu_Interrupt(script, M_ROW_DISMISS);
    }
    Menu_Interrupt(MENU_SCRIPT_BACKGROUND_LEFT, M_BACKGROUND_FADE);
    Menu_Interrupt(MENU_SCRIPT_BACKGROUND_RIGHT, M_BACKGROUND_FADE);
}

static void M_ChooseEntry(void)
{
    Sound_PlayEffect(SOUND_EFFECT_OK);
    switch ((M_ENTRY)g_Menu->cursor.selection) {
    case M_ENTRY_SCENE_SELECT:
        M_CloseMenu();
        Menu_SetScreen(MENU_SCREEN_SELECT);
        Scene_Notify(SCENE_EVENT_OPEN_SELECT);
        break;
    case M_ENTRY_REPLAY:
        M_CloseMenu();
        Menu_SetScreen(MENU_SCREEN_REPLAYS);
        Scene_Notify(SCENE_EVENT_OPEN_REPLAYS);
        break;
    case M_ENTRY_MUSIC_ROOM:
        M_CloseMenu();
        Menu_SetScreen(MENU_SCREEN_MUSIC_ROOM);
        break;
    case M_ENTRY_OPTIONS:
        M_CloseMenu();
        Menu_SetScreen(MENU_SCREEN_OPTIONS);
        break;
    case M_ENTRY_HELP:
        M_CloseMenu();
        Menu_SetScreen(MENU_SCREEN_HELP);
        break;
    case M_ENTRY_QUIT:
    case M_ENTRY_COUNT:
        Menu_SetScreen(MENU_SCREEN_LEAVE);
        break;
    }
}

static void M_UpdateMenu(void)
{
    switch ((M_PHASE)g_Menu->phase) {
    case M_PHASE_ENTER:
        Menu_SetCount(M_ENTRY_COUNT);
        M_SpawnRows(M_ROW_STREAK);
        M_SpawnRows(M_ROW_DIM);
        M_SpawnRows(M_ROW_BRIGHT);
        Menu_SetPhase(M_PHASE_ACTIVE);
        [[fallthrough]];
    case M_PHASE_ACTIVE:
        if (g_Menu->timer.current < M_OPEN_CALCS) {
            break;
        }
        if (g_Menu->timer.current == M_OPEN_CALCS) {
            M_ShowSelection();
        }
        if (Menu_MoveCursor()) {
            Sound_PlayEffect(SOUND_EFFECT_SELECT);
            M_ShowSelection();
        }
        if (Buttons_IsPressed(BUTTONS_MASK_ok)) {
            M_ChooseEntry();
            break;
        }
        if (Buttons_IsPressed(BUTTONS_MASK_cancel)) {
            Sound_PlayEffect(SOUND_EFFECT_CANCEL);
            if (g_Menu->cursor.selection == M_ENTRY_QUIT) {
                Menu_SetScreen(MENU_SCREEN_LEAVE);
                break;
            }
            Menu_Select(M_ENTRY_QUIT);
            M_ShowSelection();
        }
        break;
    }
}

// Starts the title's sprites and music, and opens the menu in the same
// calc, or the select or the browser in the next after a scene.
static void M_Enter(void)
{
    const size_t first = m_AfterScene ? M_BACKGROUND_SCRIPTS : 0;
    for (size_t i = first; i < ARRAY_SIZE(m_EnterScripts); i++) {
        Menu_Spawn(m_EnterScripts[i]);
    }
    Menu_SpawnVersion();
    for (size_t i = 0; i < ARRAY_SIZE(m_LateEnterScripts); i++) {
        Menu_Spawn(m_LateEnterScripts[i]);
    }
    Sound_PlayMusic(M_MUSIC);
    if (m_AfterScene && m_AfterReplay) {
        m_AfterScene = false;
        Menu_Select(M_ENTRY_REPLAY);
        Menu_SetScreen(MENU_SCREEN_REPLAYS);
        Scene_Notify(SCENE_EVENT_OPEN_REPLAYS);
        return;
    }
    if (m_AfterScene) {
        m_AfterScene = false;
        Menu_SetScreen(MENU_SCREEN_SELECT);
        Scene_Notify(SCENE_EVENT_OPEN_SELECT);
        return;
    }
    Menu_SetScreen(MENU_SCREEN_MAIN);
    M_UpdateMenu();
}

// Opens the scene of a submenu screen in the calc after the menu chose it,
// unless it opened in that calc, as the select and the browser do. Returns
// whether a submenu runs the screen.
static bool M_OpenSubmenu(void)
{
    for (size_t i = 0; i < ARRAY_SIZE(m_Submenus); i++) {
        const M_SUBMENU *const submenu = &m_Submenus[i];
        if (g_Menu->screen != submenu->screen) {
            continue;
        }
        if (!Scene_IsOpen(submenu->scene)) {
            Scene_Notify(submenu->event);
        }
        return true;
    }
    return false;
}

static RESULT M_Begin(const SCENE from)
{
    m_AfterScene = from == SCENE_GAMEPLAY;
    m_AfterReplay = g_SceneStack->event == SCENE_EVENT_QUIT_REPLAY;
    m_LoadCalcs = m_AfterScene ? M_AFTER_SCENE_LOAD_CALCS : 0;
    Menu_Clear();
    MUST(Anm_LoadCached(MENU_ANM_SLOT, "title.anm"));
    MUST(Anm_LoadCached(MENU_V_ANM_SLOT, "title_v.anm"));
    Loading_StopSprites();
    Hook_Call(TITLE_EVENT_START, nullptr);
    return OK;
}

static CHAIN_STATUS M_Update(void)
{
    if (m_LoadCalcs > 0) {
        m_LoadCalcs--;
        return CHAIN_CONTINUE;
    }
    if (M_OpenSubmenu()) {
        return CHAIN_CONTINUE;
    }
    switch (g_Menu->screen) {
    case MENU_SCREEN_ENTER:
        // After a scene the enter ends the load: the menu's timers start
        // in the next calc.
        if (m_AfterScene) {
            M_Enter();
            return CHAIN_CONTINUE;
        }
        M_Enter();
        break;
    case MENU_SCREEN_MAIN:
        M_UpdateMenu();
        break;
    case MENU_SCREEN_LEAVE:
        Scene_Notify(SCENE_EVENT_SHUTDOWN);
        break;
    default:
        break;
    }
    Menu_EndScreen();
    return CHAIN_CONTINUE;
}

const SCENE_STRATEGY g_SceneTitle = {
    .begin = M_Begin,
    .update = M_Update,
    .calc_priority = M_CALC_PRIORITY,
};

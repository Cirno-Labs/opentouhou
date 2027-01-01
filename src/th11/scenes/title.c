#include "th11/scenes/title.h"

#include "th11/anm.h"
#include "th11/ascii.h"
#include "th11/buttons.h"
#include "th11/loading.h"
#include "th11/menu.h"
#include "th11/progress.h"
#include "th11/replay.h"
#include "th11/sound.h"

#include "core/base/hook.h"
#include "core/base/log.h"
#include "core/io/reader.h"
#include "stg/replay_files.h"

#include <string.h>

typedef enum {
    M_ENTRY_START,
    M_ENTRY_EXTRA,
    M_ENTRY_PRACTICE,
    M_ENTRY_REPLAYS,
    M_ENTRY_SCORES,
    M_ENTRY_MUSIC,
    M_ENTRY_OPTIONS,
    M_ENTRY_QUIT,
    M_ENTRY_COUNT,
} M_ENTRY;

typedef enum {
    M_PHASE_ENTER,
    M_PHASE_OPEN,
    M_PHASE_ACTIVE,
    M_PHASE_CONFIRM,
    M_PHASE_CLOSE,
} M_PHASE;

typedef enum {
    M_ENTRY_COLD,
    M_ENTRY_RETURN,
    M_ENTRY_REPLAY_RETURN,
    M_ENTRY_NAME,
} M_ENTRY_MODE;

typedef struct {
    bool begun;
    bool started;
    // Holds the menu back for one frame after another scene.
    bool held_back;
    // Set once the timers have run in the current calc.
    bool timed;
    bool opening;
    bool music;
    int32_t music_delay;
    ANM_ID primary;
    ANM_ID background;
} M_TITLE;

typedef struct {
    M_ENTRY_MODE entry;
    int32_t idle;
    int32_t demo_index;
    bool demo;
    int32_t previous_difficulty;
} M_PERSISTENT;

static M_TITLE m_Title;
static M_PERSISTENT m_Persistent;
static const int32_t m_ClearedSlots[] = { 5, 6, 2, 0 };
static const char *const m_DemoPaths[TITLE_DEMO_COUNT] = {
    "demo/demo3.rpy",
    "demo/demo2.rpy",
    "demo/demo1.rpy",
    "demo/demo0.rpy",
};

static void M_LockEntries(void)
{
    if (Progress_HasAnyClear()) {
        return;
    }
    const ANM_FILE *const file = Anm_GetFile(MENU_ANM_SLOT);
    for (ANM_VM *vm = Anm_Find(m_Title.primary); vm != nullptr;
         vm = vm->next_child) {
        if (file != nullptr && file->script_count > 12
            && (vm->script == &file->scripts[4]
                || vm->script == &file->scripts[12])) {
            vm->pending_interrupt = 29;
        }
    }
}

static void M_ShowSelection(const int16_t base)
{
    Anm_InterruptNow(m_Title.primary, 3);
    Anm_Interrupt(
        m_Title.primary,
        (int16_t)(g_Menu->cursors[MENU_CURSOR_PRIMARY].selection + base));
    M_LockEntries();
}

static void M_Close(const bool confirm)
{
    const int32_t selection = g_Menu->cursors[MENU_CURSOR_PRIMARY].selection;
    if (confirm) {
        Anm_Interrupt(m_Title.primary, 6);
    }
    Sound_PlayEffect(
        selection == M_ENTRY_QUIT ? SOUND_EFFECT_CANCEL : SOUND_EFFECT_OK);
    if (selection <= M_ENTRY_MUSIC) {
        Menu_Release(83);
        Menu_Release(84);
        Anm_Interrupt(m_Title.background, 1);
        m_Title.background = 0;
        if (selection == M_ENTRY_MUSIC) {
            Sound_PlayEffect(SOUND_EFFECT_OK);
        }
    }
    Menu_SetPhase(M_PHASE_CLOSE);
}

static void M_OpenEntry(void)
{
    const M_ENTRY entry = g_Menu->cursors[MENU_CURSOR_PRIMARY].selection;
    MENU_CHOICES choices = *g_MenuChoices;
    if (entry == M_ENTRY_QUIT) {
        Menu_SetScreen(MENU_SCREEN_LEAVE);
        return;
    }
    if (entry != M_ENTRY_OPTIONS) {
        Menu_Release(79);
    }
    Menu_Push(MENU_CURSOR_PRIMARY);
    switch (entry) {
    case M_ENTRY_START:
    case M_ENTRY_EXTRA:
    case M_ENTRY_PRACTICE:
        choices.practice = entry == M_ENTRY_PRACTICE;
        if (entry == M_ENTRY_EXTRA) {
            choices.saved_difficulty = choices.difficulty;
            choices.preferred_difficulty = SCORE_DIFFICULTY_EXTRA;
            choices.difficulty = SCORE_DIFFICULTY_EXTRA;
            Menu_Select(MENU_CURSOR_PRIMARY, 0);
        } else {
            if (choices.preferred_difficulty >= SCORE_DIFFICULTY_EXTRA) {
                choices.preferred_difficulty = 1;
            }
            choices.difficulty = choices.preferred_difficulty;
            Menu_Select(MENU_CURSOR_PRIMARY, choices.difficulty);
        }
        Menu_SetChoices(&choices);
        Menu_SetScreen(MENU_SCREEN_DIFFICULTY);
        Scene_Notify(SCENE_EVENT_OPEN_SELECT);
        break;
    case M_ENTRY_REPLAYS:
        Menu_SetScreen(MENU_SCREEN_REPLAYS);
        Scene_Notify(SCENE_EVENT_OPEN_REPLAYS);
        break;
    case M_ENTRY_SCORES:
        Menu_SetScreen(MENU_SCREEN_SCORES);
        Scene_Notify(SCENE_EVENT_OPEN_SCORES);
        break;
    case M_ENTRY_MUSIC:
        Menu_SetScreen(MENU_SCREEN_MUSIC_ROOM);
        Scene_Notify(SCENE_EVENT_OPEN_MUSIC_ROOM);
        break;
    case M_ENTRY_OPTIONS:
        Menu_SetScreen(MENU_SCREEN_OPTIONS);
        Scene_Notify(SCENE_EVENT_OPEN_OPTIONS);
        break;
    case M_ENTRY_QUIT:
    case M_ENTRY_COUNT:
        break;
    }
}

static void M_UpdateMenu(void)
{
    switch (g_Menu->phase) {
    case M_PHASE_ENTER: {
        Menu_SetCount(MENU_CURSOR_PRIMARY, M_ENTRY_COUNT);
        if (!Progress_HasAnyClear()) {
            Menu_Disable(MENU_CURSOR_PRIMARY, M_ENTRY_EXTRA);
        }
        if (g_MenuChoices->practice) {
            Menu_Select(MENU_CURSOR_PRIMARY, M_ENTRY_PRACTICE);
            MENU_CHOICES choices = *g_MenuChoices;
            choices.practice = false;
            Menu_SetChoices(&choices);
        }
        Menu_SetPhase(M_PHASE_OPEN);
        if (m_Title.opening) {
            Menu_Spawn(79);
            Menu_Spawn(83);
            m_Title.opening = false;
        } else {
            if (!Menu_IsShown(79) && !Menu_IsShown(80)) {
                Menu_Spawn(80);
            }
            if (!Menu_IsShown(83) && !Menu_IsShown(84)) {
                Menu_Spawn(84);
            }
            Menu_SetTimer(70);
        }
        [[fallthrough]];
    }
    case M_PHASE_OPEN:
        if (g_Menu->timer.current == 70) {
            m_Title.primary =
                Anm_Spawn(ANM_SPAWN_PRIMARY_BACK, MENU_ANM_SLOT, 0, 22);
            if (Anm_Find(m_Title.background) == nullptr) {
                m_Title.background =
                    Anm_Spawn(ANM_SPAWN_PRIMARY_BACK, MENU_V_ANM_SLOT, 0, 22);
            }
            M_LockEntries();
        }
        if (g_Menu->timer.current > 80) {
            Menu_SetPhase(M_PHASE_ACTIVE);
            M_ShowSelection(17);
        }
        break;
    case M_PHASE_ACTIVE: {
        const int32_t previous = g_Menu->cursors[MENU_CURSOR_PRIMARY].selection;
        if (Buttons_IsRepeated(BUTTONS_MASK_up)) {
            Menu_MoveCursorBy(MENU_CURSOR_PRIMARY, -1);
        }
        if (Buttons_IsRepeated(BUTTONS_MASK_down)) {
            Menu_MoveCursorBy(MENU_CURSOR_PRIMARY, 1);
        }
        if (previous != g_Menu->cursors[MENU_CURSOR_PRIMARY].selection) {
            Sound_PlayEffect(SOUND_EFFECT_SELECT);
            M_ShowSelection(7);
        }
        if (Buttons_IsPressed(BUTTONS_MASK_cancel)) {
            if (g_Menu->cursors[MENU_CURSOR_PRIMARY].selection
                == M_ENTRY_QUIT) {
                M_Close(false);
                break;
            }
            Sound_PlayEffect(SOUND_EFFECT_CANCEL);
            Menu_Select(MENU_CURSOR_PRIMARY, M_ENTRY_QUIT);
            M_ShowSelection(7);
        }
        if (Buttons_IsPressed(BUTTONS_MASK_ok)) {
            M_Close(true);
        }
        break;
    }
    case M_PHASE_CLOSE:
        if (g_Menu->timer.current >= 20) {
            M_OpenEntry();
        }
        break;
    case M_PHASE_CONFIRM:
        break;
    }
}

static void M_CountIdle(void)
{
    if (g_Menu->screen != MENU_SCREEN_MAIN) {
        return;
    }
    m_Persistent.idle++;
    if ((g_Buttons->word & 0xffffu) != 0) {
        m_Persistent.idle = 0;
    }
    if (m_Persistent.idle < 1800) {
        return;
    }
    m_Persistent.idle = 0;
    const char *const path = m_DemoPaths[m_Persistent.demo_index];
    m_Persistent.demo_index = (m_Persistent.demo_index + 1) % TITLE_DEMO_COUNT;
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
    while (args.stage < REPLAY_STAGE_SLOTS
           && file->stages[args.stage].record == nullptr) {
        args.stage++;
    }
    if (args.stage == REPLAY_STAGE_SLOTS) {
        LOG_WARNING("demo %s has no stage", path);
        Replay_Free(file);
        return;
    }
    args.character = file->character;
    args.partner = file->partner;
    args.difficulty = file->difficulty;
    strcpy(args.replay_path, path);
    MENU_CHOICES choices = *g_MenuChoices;
    m_Persistent.previous_difficulty = choices.difficulty;
    choices.character = file->character;
    choices.partner = file->partner;
    choices.difficulty = file->difficulty;
    Menu_SetChoices(&choices);
    Replay_Free(file);
    m_Persistent.demo = true;
    m_Persistent.entry = M_ENTRY_RETURN;
    Scene_NotifyWith(SCENE_EVENT_START, &args, sizeof(args));
}

static void M_Enter(void)
{
    for (size_t i = 0; i < sizeof(m_ClearedSlots) / sizeof(*m_ClearedSlots);
         i++) {
        Anm_RemoveFile(m_ClearedSlots[i]);
    }
    Ascii_StopLoadingSprite();
    if (m_Persistent.demo) {
        MENU_CHOICES choices = *g_MenuChoices;
        choices.difficulty = m_Persistent.previous_difficulty;
        Menu_SetChoices(&choices);
        m_Persistent.demo = false;
    } else if (m_Persistent.entry != M_ENTRY_NAME) {
        m_Title.music = true;
    }
    if (m_Persistent.entry == M_ENTRY_NAME
        || m_Persistent.entry == M_ENTRY_REPLAY_RETURN) {
        const bool name = m_Persistent.entry == M_ENTRY_NAME;
        const MENU_SCREEN screen =
            name ? MENU_SCREEN_NAME_ENTRY : MENU_SCREEN_REPLAYS;
        const SCENE_EVENT event =
            name ? SCENE_EVENT_ENTER_NAME : SCENE_EVENT_OPEN_REPLAYS;
        const SCENE scene = name ? SCENE_SCORE_ENTRY : SCENE_REPLAYS;
        Menu_SetCount(MENU_CURSOR_PRIMARY, 10);
        Menu_Select(MENU_CURSOR_PRIMARY, name ? 0 : 3);
        Menu_Push(MENU_CURSOR_PRIMARY);
        Menu_SetScreen(screen);
        m_Persistent.entry = M_ENTRY_RETURN;
        Scene_Notify(event);
        // Runs the opened screen's update in this calc.
        if (Scene_IsOpen(scene)) {
            SceneStrategy_UpdateTop();
        }
        return;
    }
    m_Title.opening = m_Persistent.entry == M_ENTRY_COLD;
    if (!m_Title.opening
        && g_MenuChoices->difficulty == SCORE_DIFFICULTY_EXTRA) {
        Menu_Select(MENU_CURSOR_PRIMARY, M_ENTRY_EXTRA);
    }
    m_Persistent.entry = M_ENTRY_RETURN;
    Menu_SetScreen(MENU_SCREEN_MAIN);
    M_UpdateMenu();
}

static RESULT M_Begin(const SCENE from)
{
    memset(&m_Title, 0, sizeof(m_Title));
    RESULT result = Anm_LoadCached(MENU_ANM_SLOT, "title.anm");
    if (IS_OK(result)) {
        result = Anm_LoadCached(MENU_V_ANM_SLOT, "title_v.anm");
    }
    if (IS_OK(result)) {
        result = Menu_Init();
    }
    if (!IS_OK(result)) {
        Menu_Shutdown();
        Anm_Free(MENU_ANM_SLOT);
        Anm_Free(MENU_V_ANM_SLOT);
        return result;
    }
    m_Title.begun = true;
    m_Title.started = from != SCENE_NONE;
    m_Title.held_back = m_Title.started;
    if (g_SceneStack->event == SCENE_EVENT_ENTER_NAME) {
        m_Persistent.entry = M_ENTRY_NAME;
    }
    return OK;
}

static CHAIN_STATUS M_Update(void)
{
    if (m_Title.held_back) {
        m_Title.held_back = false;
        return CHAIN_CONTINUE;
    }
    Title_UpdateTimers();
    if (!m_Title.started || g_Menu->ran) {
        return CHAIN_CONTINUE;
    }
    switch (g_Menu->screen) {
    case MENU_SCREEN_ENTER:
        M_Enter();
        break;
    case MENU_SCREEN_MAIN:
        M_UpdateMenu();
        break;
    case MENU_SCREEN_REPLAY_SAVE:
        if (!Scene_IsOpen(SCENE_REPLAY_SAVE)) {
            Scene_Notify(SCENE_EVENT_OPEN_REPLAY_SAVE);
        }
        break;
    case MENU_SCREEN_LEAVE:
        Sound_StopMusic();
        Scene_Notify(SCENE_EVENT_SHUTDOWN);
        break;
    default:
        break;
    }
    if (!g_Menu->ran) {
        Menu_EndScreen();
    }
    return CHAIN_CONTINUE;
}

static void M_BeginCalc(void)
{
    m_Title.timed = false;
}

static void M_End(const SCENE next)
{
    Menu_Shutdown();
    Anm_Free(MENU_ANM_SLOT);
    Anm_Free(MENU_V_ANM_SLOT);
    memset(&m_Title, 0, sizeof(m_Title));
}

const SCENE_STRATEGY g_SceneTitle = {
    .begin = M_Begin,
    .update = M_Update,
    .begin_calc = M_BeginCalc,
    .end = M_End,
    .calc_priority = 6,
};

void Title_Reset(void)
{
    memset(&m_Persistent, 0, sizeof(m_Persistent));
    Menu_ResetChoices();
}

void Title_Poll(void)
{
    if (!m_Title.begun || m_Title.started || g_Loading->frames < 180) {
        return;
    }
    Anm_Free(1);
    m_Title.started = true;
    Hook_Call(TITLE_EVENT_START, nullptr);
}

void Title_UpdateTimers(void)
{
    if (!m_Title.started || g_Menu->ran || m_Title.timed) {
        return;
    }
    m_Title.timed = true;
    M_CountIdle();
    if (m_Title.music && ++m_Title.music_delay >= 5) {
        Sound_PrepareMusic(0, "bgm/th11_00.wav");
        Sound_PlayPreparedMusic(0);
        Progress_MarkBgmHeard(0);
        m_Title.music = false;
        m_Title.music_delay = 0;
    }
}

const char *Title_GetDemoPath(const int32_t index)
{
    return index >= 0 && index < TITLE_DEMO_COUNT //
        ? m_DemoPaths[index]
        : nullptr;
}

void Title_SetReplayReturn(void)
{
    m_Persistent.entry = M_ENTRY_REPLAY_RETURN;
}

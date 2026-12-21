#include "th09/scenes/title.h"

#include "th09/anm.h"
#include "th09/buttons.h"
#include "th09/game_time.h"
#include "th09/menu.h"
#include "th09/progress.h"
#include "th09/replay.h"
#include "th09/scene.h"
#include "th09/scenes/options.h"
#include "th09/screen_effect.h"
#include "th09/session.h"
#include "th09/sound.h"
#include "th09/strings.h"

#include "core/base/assert.h"
#include "core/base/color.h"
#include "core/base/log.h"
#include "stg/replay_files.h"

#include <string.h>

#define M_CALC_PRIORITY 4
#define M_DRAW_PRIORITY 3
#define M_IDLE_FRAMES 1500
#define M_ENTRIES 8
#define M_FIRST_ENTRY 1
// The Extra entry is open once the Extra story of this character is.
#define M_EXTRA_CHARACTER 12
#define M_LOCKED_COLOR COLOR_ARGB(0x30, 0x90, 0x80, 0x40)
#define M_LOCKED_MENU_COLOR COLOR_ARGB(0xb0, 0xb0, 0xb0, 0x40)

// Names the original's states that the title runs or returns from. The
// selects and the options run pushed over the title while it is in their
// state; M_STATE_LEAVE removes the title.
typedef enum {
    M_STATE_BOOT,
    M_STATE_TITLE,
    M_STATE_SELECT,
    M_STATE_OPTIONS,
    M_STATE_SCORES,
    M_STATE_REPLAYS,
    M_STATE_MUSIC_ROOM,
    M_STATE_SCORE_ENTRY,
    M_STATE_LEAVE,
} M_STATE;

static const M_STATE m_ReturnStates[] = {
    [MENU_RETURN_MENU] = M_STATE_TITLE,
    [MENU_RETURN_MENU_NOW] = M_STATE_TITLE,
    [MENU_RETURN_LEAVE] = M_STATE_LEAVE,
};

// Names the entries of the title menu.
typedef enum {
    M_ENTRY_START,
    M_ENTRY_EXTRA_START,
    M_ENTRY_MATCH,
    M_ENTRY_REPLAY,
    M_ENTRY_RESULT,
    M_ENTRY_MUSIC_ROOM,
    M_ENTRY_OPTION,
    M_ENTRY_QUIT,
} M_ENTRY;

// Names the steps of the title menu.
typedef enum {
    M_SUB_ENTER,
    M_SUB_MENU,
    M_SUB_QUIT,
    M_SUB_OPEN_OPTIONS,
} M_SUB_STATE;

typedef struct {
    int32_t cursor;
    int32_t prev_cursor;
    M_STATE state;
    M_STATE prev_state;
    int32_t sub_state;
    int32_t state_frames;
    int32_t input_lockout;
    int32_t idle_frames;
    // Set after a replay that the replay menu started, to open that menu
    // again as the title menu shows.
    bool to_replays;
    bool to_score_entry;
    bool to_match_select;
    bool added;
} M_TITLE;

static const STRING m_TitleHelp[M_ENTRIES] = {
    STRING_HELP_MENU_START,  STRING_HELP_MENU_EXTRA_START,
    STRING_HELP_MENU_MATCH,  STRING_HELP_MENU_REPLAY,
    STRING_HELP_MENU_RESULT, STRING_HELP_MENU_MUSIC_ROOM,
    STRING_HELP_MENU_OPTION, STRING_HELP_MENU_QUIT,
};

static M_TITLE m_Title;
static const char *const m_DemoPaths[TITLE_DEMO_COUNT] = {
    "demo/demorpy0.rpy",
    "demo/demorpy1.rpy",
    "demo/demorpy2.rpy",
};

static int32_t m_DemoIndex; // the demo that comes next

static bool M_IsExtraOpen(void)
{
    return g_Progress->play_stats.extra_open[M_EXTRA_CHARACTER] != 0;
}

static void M_SetState(M_TITLE *const title, const M_STATE state)
{
    title->prev_state = title->state;
    title->state = state;
    title->state_frames = 0;
    title->input_lockout = 0;
    title->sub_state = M_SUB_ENTER;
}

static CHAIN_STATUS M_Count(M_TITLE *const title)
{
    title->state_frames++;
    title->input_lockout++;
    return CHAIN_CONTINUE;
}

// Quits after a file failed to load. The original removes the title and
// leaves the game in no scene.
static CHAIN_STATUS M_FailLoad(const RESULT result)
{
    Result_Log(result, LOG_LEVEL_ERROR);
    Scene_Notify(SCENE_EVENT_SHUTDOWN);
    return CHAIN_REMOVE;
}

static void M_Push(
    M_TITLE *const title, const M_STATE state, const SCENE_EVENT event)
{
    M_SetState(title, state);
    // The scene starts from the cursor and sets the return as it pops.
    Menu_SetReturn(MENU_RETURN_NONE, title->cursor);
    Scene_Notify(event);
}

// Opens the select of the title menu's entry at the cursor: the story,
// the Extra story or the match select. Each side starts with 10 lives.
static void M_OpenSelect(M_TITLE *const title)
{
    Sound_PlayEffect(SOUND_EFFECT_OK);
    M_Push(title, M_STATE_SELECT, SCENE_EVENT_OPEN_SELECT);
    Menu_Interrupt(5);
    Session_SetLives(SIDE_P1, 10);
    Session_SetLives(SIDE_P2, 10);
}

// Starts the next demo, a match on Lunatic, and leaves the title. The
// replay sets who plays each side. Returns false when the demo's file is
// missing, which the original finds only as the match loads.
static bool M_StartDemo(M_TITLE *const title)
{
    const char *const path = m_DemoPaths[m_DemoIndex];
    size_t size = 0;
    if (ReplayFiles_Find(path, &size) == nullptr) {
        LOG_ERROR("no demo replay %s", path);
        title->idle_frames = 0;
        return false;
    }
    m_DemoIndex = (m_DemoIndex + 1) % TITLE_DEMO_COUNT;
    SCENE_EVENT_START_ARGS start = { .kind = SCENE_EVENT_START_DEMO };
    const size_t path_size = strlen(path) + 1;
    ASSERT(path_size <= sizeof(start.replay_path));
    memcpy(start.replay_path, path, path_size);
    Session_SetRound(SESSION_MATCH_ROUND);
    Session_SetDifficulty(DIFFICULTY_LUNATIC);
    Session_SetCpu(SIDE_P1, false);
    Session_SetCpu(SIDE_P2, true);
    Session_SetMode(SESSION_MODE_MATCH);
    Scene_NotifyWith(SCENE_EVENT_START, &start, sizeof(start));
    return true;
}

static CHAIN_STATUS M_EnterTitle(M_TITLE *const title)
{
    if (title->input_lockout == 0) {
        const M_STATE prev = title->prev_state;
        if (prev == M_STATE_BOOT || prev == M_STATE_MUSIC_ROOM
            || prev == M_STATE_SCORE_ENTRY) {
            Menu_PlayMusic(0);
        }
        if (prev == M_STATE_BOOT || prev == M_STATE_SELECT
            || prev == M_STATE_SCORES || prev == M_STATE_REPLAYS
            || prev == M_STATE_MUSIC_ROOM || prev == M_STATE_SCORE_ENTRY) {
            const RESULT result = Anm_LoadSurface(0, "title/title00.png");
            if (!IS_OK(result)) {
                return M_FailLoad(result);
            }
        }
        Menu_StartSprites();
        if (title->to_score_entry) {
            title->to_score_entry = false;
            M_Push(title, M_STATE_SCORE_ENTRY, SCENE_EVENT_SCORE_ENTRY);
            return CHAIN_CONTINUE;
        }
        Menu_Interrupt(2);
        Menu_StepSprites();
        if (!M_IsExtraOpen()) {
            Menu_GetSprite(M_FIRST_ENTRY + M_ENTRY_EXTRA_START)->color =
                M_LOCKED_COLOR;
        }
        if (title->to_match_select) {
            title->to_match_select = false;
            title->cursor = M_ENTRY_MATCH;
            M_Push(title, M_STATE_SELECT, SCENE_EVENT_RESELECT_MATCH);
            Menu_Interrupt(5);
            return CHAIN_CONTINUE;
        }
        Menu_ShowChoice(M_FIRST_ENTRY, M_ENTRIES, title->cursor);
        if (title->to_replays) {
            title->to_replays = false;
            M_Push(title, M_STATE_REPLAYS, SCENE_EVENT_OPEN_REPLAYS);
            Menu_Interrupt(5);
            return CHAIN_CONTINUE;
        }
    }
    // The original renders one help text a calc, without counting frames.
    if (title->input_lockout < M_ENTRIES) {
        Menu_RenderHelpText(
            title->input_lockout, m_TitleHelp[title->input_lockout]);
        title->input_lockout++;
        return CHAIN_CONTINUE;
    }
    title->prev_cursor = -1;
    title->input_lockout = 0;
    title->state_frames = 0;
    title->sub_state = M_SUB_MENU;
    title->idle_frames = 0;
    return CHAIN_AGAIN;
}

// Runs the title menu's entry at the cursor. Returns CHAIN_AGAIN when the
// title menu stays and its calc goes on.
static CHAIN_STATUS M_ConfirmTitleEntry(M_TITLE *const title)
{
    switch (title->cursor) {
    case M_ENTRY_START:
    case M_ENTRY_MATCH:
        M_OpenSelect(title);
        return CHAIN_CONTINUE;
    case M_ENTRY_EXTRA_START:
        if (M_IsExtraOpen()) {
            M_OpenSelect(title);
        } else {
            Sound_PlayEffect(SOUND_EFFECT_INVALID);
        }
        return CHAIN_CONTINUE;
    case M_ENTRY_REPLAY:
        Sound_PlayEffect(SOUND_EFFECT_OK);
        M_Push(title, M_STATE_REPLAYS, SCENE_EVENT_OPEN_REPLAYS);
        Menu_Interrupt(5);
        Menu_InterruptHelp(2);
        return CHAIN_CONTINUE;
    case M_ENTRY_RESULT:
        Sound_PlayEffect(SOUND_EFFECT_OK);
        M_Push(title, M_STATE_SCORES, SCENE_EVENT_OPEN_SCORES);
        Menu_Interrupt(5);
        return CHAIN_CONTINUE;
    case M_ENTRY_MUSIC_ROOM:
        Sound_PlayEffect(SOUND_EFFECT_OK);
        M_Push(title, M_STATE_MUSIC_ROOM, SCENE_EVENT_OPEN_MUSIC_ROOM);
        Menu_Interrupt(5);
        Menu_InterruptHelp(2);
        return CHAIN_CONTINUE;
    case M_ENTRY_OPTION:
        Sound_PlayEffect(SOUND_EFFECT_OK);
        Options_Preview();
        title->cursor = 0;
        title->sub_state = M_SUB_OPEN_OPTIONS;
        title->state_frames = 0;
        title->input_lockout = 0;
        break;
    case M_ENTRY_QUIT:
        title->sub_state = M_SUB_QUIT;
        title->state_frames = 0;
        Menu_Interrupt(1);
        break;
    default:
        break;
    }
    return CHAIN_AGAIN;
}

static CHAIN_STATUS M_UpdateTitleMenu(M_TITLE *const title)
{
    const int32_t moved = Menu_MoveCursor(&title->cursor, M_ENTRIES);
    if (moved != 0) {
        if (!M_IsExtraOpen() && title->cursor == M_ENTRY_EXTRA_START) {
            title->cursor += moved;
        }
        Menu_ShowChoice(M_FIRST_ENTRY, M_ENTRIES, title->cursor);
    }
    if (title->prev_cursor != title->cursor) {
        Menu_ShowHelp(title->cursor);
    }
    title->prev_cursor = title->cursor;
    if (!M_IsExtraOpen()) {
        Menu_GetSprite(M_FIRST_ENTRY + M_ENTRY_EXTRA_START)->color =
            M_LOCKED_MENU_COLOR;
    }
    if (title->input_lockout < 10) {
        return M_Count(title);
    }
    if (g_Buttons[SIDE_SHARED].word != 0) {
        title->idle_frames = 0;
    }
    title->idle_frames++;
    if (title->idle_frames > M_IDLE_FRAMES && M_StartDemo(title)) {
        return CHAIN_REMOVE;
    }
    if (Buttons_IsPressed(SIDE_SHARED, BUTTONS_MASK_ok)) {
        const CHAIN_STATUS status = M_ConfirmTitleEntry(title);
        if (status != CHAIN_AGAIN) {
            return status;
        }
    }
    if (Buttons_IsPressed(SIDE_SHARED, BUTTONS_MASK_cancel)) {
        ANM_VM *vm = Menu_GetSprite(M_FIRST_ENTRY + title->cursor);
        Anm_SetSprite(vm, vm->base_sprite + 1);
        title->cursor = M_ENTRY_QUIT;
        vm = Menu_GetSprite(M_FIRST_ENTRY + title->cursor);
        Anm_SetSprite(vm, vm->base_sprite);
        Sound_PlayEffect(SOUND_EFFECT_CANCEL);
    }
    return M_Count(title);
}

static CHAIN_STATUS M_UpdateTitle(M_TITLE *const title)
{
    switch (title->sub_state) {
    case M_SUB_ENTER: {
        // The original falls through to the menu once the help is drawn.
        const CHAIN_STATUS status = M_EnterTitle(title);
        if (status != CHAIN_AGAIN) {
            return status;
        }
        return M_UpdateTitleMenu(title);
    }
    case M_SUB_MENU:
        return M_UpdateTitleMenu(title);
    case M_SUB_QUIT:
        if (title->state_frames >= 60) {
            Scene_Notify(SCENE_EVENT_SHUTDOWN);
            return CHAIN_REMOVE;
        }
        break;
    case M_SUB_OPEN_OPTIONS:
        if (title->state_frames >= 30) {
            M_Push(title, M_STATE_OPTIONS, SCENE_EVENT_OPEN_OPTIONS);
            return CHAIN_CONTINUE;
        }
        break;
    default:
        break;
    }
    return M_Count(title);
}

static CHAIN_STATUS M_UpdatePushed(M_TITLE *const title)
{
    // A scene that popped in this calc asked for the state that runs from
    // the next calc, or for leaving in this one.
    if (g_Menu->return_to == MENU_RETURN_NONE) {
        return CHAIN_CONTINUE;
    }
    if (g_Menu->return_to == MENU_RETURN_LEAVE) {
        return CHAIN_REMOVE;
    }
    title->cursor = g_Menu->cursor;
    if (title->state == M_STATE_SCORE_ENTRY
        && g_Session->run.mode == SESSION_MODE_EXTRA) {
        title->cursor = M_ENTRY_EXTRA_START;
    }
    M_SetState(title, m_ReturnStates[g_Menu->return_to]);
    // The original's options run the title menu in the calc they leave.
    if (g_Menu->return_to == MENU_RETURN_MENU_NOW) {
        return M_UpdateTitle(title);
    }
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_Update(void)
{
    M_TITLE *const title = &m_Title;
    CHAIN_STATUS status = CHAIN_CONTINUE;
    switch (title->state) {
    case M_STATE_TITLE:
        status = M_UpdateTitle(title);
        break;
    case M_STATE_SELECT:
    case M_STATE_OPTIONS:
    case M_STATE_SCORES:
    case M_STATE_REPLAYS:
    case M_STATE_MUSIC_ROOM:
    case M_STATE_SCORE_ENTRY:
        status = M_UpdatePushed(title);
        break;
    case M_STATE_BOOT:
    case M_STATE_LEAVE:
        return CHAIN_REMOVE;
    }
    if (status == CHAIN_REMOVE) {
        return CHAIN_REMOVE;
    }
    Menu_Step();
    return status;
}

static void M_Draw(void)
{
    Anm_CopySurfaceToBackBuffer(0, 0, 0, 0, 0);
    Menu_Draw();
}

static RESULT M_Init(void)
{
    m_DemoIndex = 0;
    return OK;
}

// Runs the original's InitTitleScene and its loading thread.
static RESULT M_Begin(const SCENE from)
{
    M_TITLE *const title = &m_Title;
    memset(title, 0, sizeof(*title));
    Menu_Clear();
    GameTime_Resume();
    // After a replay or a demo the sides take their first characters
    // again, and after a replay of the replay menu the title opens that
    // menu.
    if (g_Session->run.in_replay) {
        Session_SetCharacter(SIDE_P1, CHARACTER_REIMU);
        Session_SetCharacter(SIDE_P2, CHARACTER_MARISA);
    }
    title->to_score_entry = g_SceneStack->event == SCENE_EVENT_SCORE_ENTRY;
    title->to_replays = g_Session->run.in_replay && !g_Session->run.in_demo;
    title->to_match_select = !title->to_score_entry && !g_Session->run.in_replay
        && !g_Session->run.in_demo && g_Session->run.mode == SESSION_MODE_MATCH;
    if (!g_Session->run.in_replay && !g_Session->run.in_demo
        && g_Session->run.mode == SESSION_MODE_EXTRA) {
        title->cursor = M_ENTRY_EXTRA_START;
    }
    M_SetState(title, M_STATE_TITLE);
    MUST(Anm_Load(ANM_SLOT_TITLE, "title01.anm", MENU_FIRST_SPRITE));
    MUST(Anm_Load(
        ANM_SLOT_RESULT_TEXT, "resulttext.anm", MENU_FIRST_RESULT_TEXT_SPRITE));
    Menu_StartHelp();
    ScreenEffect_FadeIn(70, 0xffffff);
    title->added = true;
    return OK;
}

static void M_End(const SCENE to)
{
    M_TITLE *const title = &m_Title;
    Anm_Free(ANM_SLOT_TITLE);
    Anm_Free(ANM_SLOT_RESULT_TEXT);
    Anm_FreeSurface(0);
    title->added = false;
}

const char *Title_GetDemoPath(const int32_t index)
{
    ASSERT(index >= 0 && index < TITLE_DEMO_COUNT);
    return m_DemoPaths[index];
}

bool Title_IsIdle(void)
{
    return m_Title.added && m_Title.state == M_STATE_TITLE
        && m_Title.sub_state == M_SUB_MENU;
}

const SCENE_STRATEGY g_SceneTitle = {
    .init = M_Init,
    .begin = M_Begin,
    .update = M_Update,
    .draw = M_Draw,
    .end = M_End,
    .calc_priority = M_CALC_PRIORITY,
    .draw_priority = M_DRAW_PRIORITY,
};

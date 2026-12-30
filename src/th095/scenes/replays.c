#include "th095/scenes/replays.h"

#include "th095/ascii.h"
#include "th095/buttons.h"
#include "th095/menu.h"
#include "th095/replay.h"
#include "th095/saves.h"
#include "th095/scenes/gameplay.h"
#include "th095/session.h"
#include "th095/sound.h"
#include "th095/strings.h"

#include "core/base/color.h"
#include "core/base/log.h"
#include "core/base/memory.h"
#include "core/base/string.h"

#include <stdio.h>
#include <string.h>
#include <time.h>

#define M_CALC_PRIORITY 4
#define M_DRAW_PRIORITY 1
// The calcs from the begin until the browser has read the replays.
#define M_READING_CALCS 2

#define M_OPEN_CALCS 30
#define M_LAUNCH_CALCS 40 // the stage's load runs while the browser fades

// title.anm's scripts: the heading and the hint under the list, which
// leave on interrupt 1, as every script does on M_DISMISS_FOR_SCENE.
#define M_SCRIPT_HEADING 0x1f
#define M_SCRIPT_HINT 0x47
#define M_HINT_DISMISS 1
#define M_DISMISS_FOR_SCENE 1

#define M_PAGE_COUNT 4
#define M_ROW_COUNT SAVED_REPLAY_SLOT_COUNT
static_assert(M_PAGE_COUNT * M_ROW_COUNT == SAVED_REPLAY_COUNT);

#define M_LIST_X 104.0f
#define M_LIST_Y 88.0f
#define M_LINE_HEIGHT 18.0f
#define M_UNSELECTED_COLOR COLOR_ARGB(0xff, 0x40, 0x40, 0x40)
// The user's four characters follow "th95_ud" in a user replay's name.
#define M_USER_ID_OFFSET 7
#define M_USER_ID_SIZE 4

typedef enum {
    M_PHASE_ENTER = 0,
    M_PHASE_ACTIVE = 1,
} M_PHASE;

// The menu's cursor holds the page; the row is the browser's own.
typedef struct {
    int32_t row;
    int32_t picked; // the slot that confirm played
    // The calcs since the browser began. It begins in the title's calc
    // that picks it and reads the replays in its own first calc; the list
    // shows every row empty in both.
    int32_t calcs;
} M_REPLAYS;

static M_REPLAYS m_Replays;

// The slot of the replay that the browser last played, which it opens on.
static int32_t m_LastSlot;

static RESULT M_Init(void)
{
    memset(&m_Replays, 0, sizeof(m_Replays));
    m_LastSlot = 0;
    return OK;
}

static int32_t M_Slot(void)
{
    return g_Menu->cursor.selection * M_ROW_COUNT + m_Replays.row;
}

static void M_Enter(void)
{
    Menu_Push();
    Menu_SetCount(M_PAGE_COUNT);
    Menu_Select(m_LastSlot / M_ROW_COUNT);
    Menu_SetPhase(M_PHASE_ACTIVE);
    Menu_EnterSubmenu(M_SCRIPT_HEADING);
    Menu_Spawn(M_SCRIPT_HINT);
    m_Replays.row = m_LastSlot % M_ROW_COUNT;
    m_LastSlot = 0;
}

// Turns the page with left and right, wrapping, and returns whether it
// turned.
static bool M_TurnPage(void)
{
    const int32_t previous = g_Menu->cursor.selection;
    if (Buttons_IsRepeated(BUTTONS_MASK_left)) {
        Menu_MoveCursorBy(-1);
    }
    if (Buttons_IsRepeated(BUTTONS_MASK_right)) {
        Menu_MoveCursorBy(1);
    }
    return g_Menu->cursor.selection != previous;
}

// Moves over the rows with up and down, wrapping, and returns whether the
// row changed.
static bool M_MoveRow(void)
{
    const int32_t previous = m_Replays.row;
    if (Buttons_IsRepeated(BUTTONS_MASK_up)) {
        m_Replays.row = (m_Replays.row + M_ROW_COUNT - 1) % M_ROW_COUNT;
    }
    if (Buttons_IsRepeated(BUTTONS_MASK_down)) {
        m_Replays.row = (m_Replays.row + 1) % M_ROW_COUNT;
    }
    return m_Replays.row != previous;
}

static void M_Pick(void)
{
    const int32_t slot = M_Slot();
    if (!Saves_GetSlot(slot)->valid) {
        Sound_PlayEffect(SOUND_EFFECT_INVALID);
        return;
    }
    Sound_PlayEffect(SOUND_EFFECT_OK);
    Menu_Pop();
    Menu_SetScreen(MENU_SCREEN_LAUNCH_REPLAY);
    m_Replays.picked = slot;
    m_LastSlot = slot;
}

static void M_Leave(void)
{
    Sound_PlayEffect(SOUND_EFFECT_CANCEL);
    Menu_Pop();
    Menu_SetScreen(MENU_SCREEN_MAIN);
    Menu_Interrupt(M_SCRIPT_HINT, M_HINT_DISMISS);
    Menu_LeaveSubmenu(M_SCRIPT_HEADING);
    Scene_Notify(SCENE_EVENT_DONE);
}

static void M_UpdateActive(void)
{
    if (g_Menu->timer.current < M_OPEN_CALCS) {
        return;
    }
    if (M_TurnPage()) {
        Sound_PlayEffect(SOUND_EFFECT_SELECT);
    }
    if (M_MoveRow()) {
        Sound_PlayEffect(SOUND_EFFECT_SELECT);
    }
    if (Buttons_IsPressed(BUTTONS_MASK_ok)) {
        M_Pick();
        if (g_Menu->screen != MENU_SCREEN_REPLAYS) {
            return;
        }
    }
    if (Buttons_IsPressed(BUTTONS_MASK_cancel)) {
        M_Leave();
    }
}

static void M_DismissForScene(void)
{
    for (int32_t i = 0; i < MENU_SCRIPT_COUNT; i++) {
        Menu_Interrupt(i, M_DISMISS_FOR_SCENE);
    }
    Menu_InterruptVersion(M_DISMISS_FOR_SCENE);
}

// Runs the screen after the pick: the replay's scene starts to load in
// its second calc, and the browser gives way to it once it has faded.
static void M_UpdateLaunch(void)
{
    if (g_Menu->timer.current == 1) {
        Sound_FadeOutMusic(2.0f);
        Replay_Select(Saves_GetSlot(m_Replays.picked)->path);
        Result_Log(Gameplay_Load(), LOG_LEVEL_ERROR);
    } else if (g_Menu->timer.current == M_LAUNCH_CALCS) {
        M_DismissForScene();
        Sound_PlayMusic(Session_GetMusicPath());
        Scene_Notify(SCENE_EVENT_START_SCENE);
    }
}

static RESULT M_Begin(const SCENE from)
{
    memset(&m_Replays, 0, sizeof(m_Replays));
    return OK;
}

static CHAIN_STATUS M_Update(void)
{
    // The calc that begins the browser is the title's.
    if (m_Replays.calcs++ == 0) {
        return CHAIN_CONTINUE;
    }
    if (g_Menu->screen == MENU_SCREEN_LAUNCH_REPLAY) {
        M_UpdateLaunch();
    } else if (g_Menu->screen == MENU_SCREEN_REPLAYS) {
        if (g_Menu->phase == M_PHASE_ENTER) {
            M_Enter();
        }
        M_UpdateActive();
    }
    Menu_EndScreen();
    return CHAIN_CONTINUE;
}

// Writes the level of a row into text: Extra's name, or the level from 1.
static void M_FormatLevel(
    char *const text, const size_t size, const int32_t level)
{
    if (level == SCORE_LEVEL_EXTRA) {
        snprintf(text, size, "%s", g_Strings[STRING_LEVEL_EXTRA]);
    } else {
        snprintf(text, size, "%2d", level + 1);
    }
}

// Writes the user's four characters of a user replay's path into text.
static void M_FormatUserId(
    char text[M_USER_ID_SIZE + 1], const SAVED_REPLAY *const replay)
{
    const char *const slash = strrchr(replay->path, '/');
    const char *const name = slash != nullptr ? slash + 1 : replay->path;
    memset(text, 0, M_USER_ID_SIZE + 1);
    if (strlen(name) >= M_USER_ID_OFFSET + M_USER_ID_SIZE) {
        memcpy(text, name + M_USER_ID_OFFSET, M_USER_ID_SIZE);
    }
}

// Adds the row of slot, empty when empty is set or the slot holds no
// replay.
static void M_AddRow(const VEC3 pos, const int32_t slot, const bool empty)
{
    const bool numbered = slot < SAVED_REPLAY_SLOT_COUNT;
    const SAVED_REPLAY *const replay = empty ? nullptr : Saves_GetSlot(slot);
    if (replay == nullptr || !replay->valid) {
        if (numbered) {
            Ascii_AddFormat(pos, g_Strings[STRING_MENU_REPLAY_EMPTY], slot + 1);
        } else {
            // The text is a printf format that takes no arguments.
            char *const text =
                Str_Format(g_Strings[STRING_MENU_REPLAY_USER_EMPTY]);
            Ascii_AddString(pos, text);
            Mem_Free(text);
        }
        return;
    }
    const REPLAY_SUMMARY *const summary = &replay->summary;
    const time_t date = summary->date;
    const struct tm *const local = localtime(&date);
    char level[8];
    M_FormatLevel(level, sizeof(level), summary->level);
    char scene[8];
    snprintf(scene, sizeof(scene), "%d", summary->scene + 1);
    const double slowdown = (double)summary->slowdown;
    if (numbered) {
        Ascii_AddFormat(
            pos, g_Strings[STRING_MENU_REPLAY], slot + 1, summary->name, level,
            scene, local->tm_year % 100, local->tm_mon + 1, local->tm_mday,
            local->tm_hour, local->tm_min, summary->score, slowdown);
        return;
    }
    char user[M_USER_ID_SIZE + 1];
    M_FormatUserId(user, replay);
    Ascii_AddFormat(
        pos, g_Strings[STRING_MENU_REPLAY_USER], user, summary->name, level,
        scene, local->tm_year % 100, local->tm_mon + 1, local->tm_mday,
        local->tm_hour, local->tm_min, summary->score, slowdown);
}

static void M_DrawList(const int32_t page, const bool empty)
{
    VEC3 pos = { M_LIST_X, M_LIST_Y, 0.0f };
    for (int32_t row = 0; row < M_ROW_COUNT; row++) {
        const bool selected = row == m_Replays.row;
        Ascii_SetColor(selected ? COLOR_WHITE : M_UNSELECTED_COLOR);
        M_AddRow(pos, page * M_ROW_COUNT + row, empty);
        pos.y += M_LINE_HEIGHT;
    }
    Ascii_SetColor(COLOR_WHITE);
}

static void M_Draw(void)
{
    if (g_Menu->screen != MENU_SCREEN_REPLAYS) {
        return;
    }
    M_DrawList(g_Menu->cursor.selection, m_Replays.calcs <= M_READING_CALCS);
}

const SCENE_STRATEGY g_SceneReplays = {
    .init = M_Init,
    .begin = M_Begin,
    .update = M_Update,
    .draw = M_Draw,
    .calc_priority = M_CALC_PRIORITY,
    .draw_priority = M_DRAW_PRIORITY,
};

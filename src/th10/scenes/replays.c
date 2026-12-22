#include "th10/scenes/replays.h"

#include "th10/anm.h"
#include "th10/ascii.h"
#include "th10/buttons.h"
#include "th10/menu.h"
#include "th10/sound.h"
#include "th10/strings.h"

#include "core/base/color.h"

#include <string.h>

#define M_CALC_PRIORITY 6
#define M_DRAW_PRIORITY 3
#define M_LAYER 15

// title.anm's scripts: the frame of the title's menus, the replay menu and
// the arrows beside the title menu; ascii.anm's script under the frame.
#define M_FRAME_SCRIPT 94
#define M_MENU_SCRIPT 101
#define M_LEFT_SCRIPT 0x5a
#define M_RIGHT_SCRIPT 0x5b
#define M_ASCII_FRAME_SCRIPT 8

#define M_ARROWS_RETURN 8

#define M_SE_CANCEL 11
#define M_SE_MOVE 12

#define M_SLOT_COUNT 25
#define M_OPEN_CALCS 6
#define M_LEAVE_CALCS 6
#define M_ROW_X 58.0f
#define M_ROW_Y 80.0f
#define M_ROW_HEIGHT 15.0f
#define M_COLOR_SELECTED COLOR_ARGB(0xff, 0xff, 0xff, 0x00)
#define M_COLOR_ROW COLOR_ARGB(0xff, 0x80, 0x80, 0x80)

typedef enum {
    M_PHASE_ENTER = 0,
    M_PHASE_OPEN = 1,
    M_PHASE_SLOTS = 2,
    M_PHASE_LEAVE = 5,
} M_PHASE;

typedef struct {
    ANM_ID ascii_frame;
} M_REPLAYS;

static M_REPLAYS m_Replays;

static void M_Open(void)
{
    Menu_SetCount(M_SLOT_COUNT);
    Menu_Select(0);
    if (!Menu_IsShown(M_FRAME_SCRIPT)) {
        Menu_Spawn(M_FRAME_SCRIPT);
        m_Replays.ascii_frame = Anm_Spawn(
            ANM_SPAWN_PRIMARY_BACK, ASCII_SLOT, M_ASCII_FRAME_SCRIPT, M_LAYER);
    }
    Menu_Spawn(M_MENU_SCRIPT);
    Menu_SetPhase(M_PHASE_OPEN);
}

// Returns to the title menu.
static void M_Close(void)
{
    Menu_Release(M_MENU_SCRIPT);
    Menu_Interrupt(M_LEFT_SCRIPT, M_ARROWS_RETURN);
    Menu_Interrupt(M_RIGHT_SCRIPT, M_ARROWS_RETURN);
    Menu_Release(M_FRAME_SCRIPT);
    Anm_Interrupt(m_Replays.ascii_frame, 1);
    m_Replays.ascii_frame = 0;
    Menu_SetScreen(MENU_SCREEN_MAIN);
    Menu_Pop();
    Scene_Notify(SCENE_EVENT_DONE);
}

static RESULT M_Begin(const SCENE from)
{
    memset(&m_Replays, 0, sizeof(m_Replays));
    return OK;
}

static CHAIN_STATUS M_Update(void)
{
    if (g_Menu->screen != MENU_SCREEN_REPLAYS) {
        return CHAIN_CONTINUE;
    }
    switch ((M_PHASE)g_Menu->phase) {
    case M_PHASE_ENTER:
        M_Open();
        [[fallthrough]];
    case M_PHASE_OPEN:
        if (g_Menu->timer.current > M_OPEN_CALCS) {
            Menu_SetPhase(M_PHASE_SLOTS);
        }
        break;
    case M_PHASE_SLOTS:
        if (Menu_MoveCursor()) {
            Sound_PlayEffect(M_SE_MOVE);
        }
        if (Buttons_IsPressed(BUTTONS_MASK_cancel)) {
            Menu_SetPhase(M_PHASE_LEAVE);
            Sound_PlayEffect(M_SE_CANCEL);
        }
        break;
    case M_PHASE_LEAVE:
        if (g_Menu->timer.current >= M_LEAVE_CALCS) {
            M_Close();
        }
        break;
    }
    Menu_EndScreen();
    return CHAIN_CONTINUE;
}

// Queues the rows of the slots while the cursor moves over them, the one
// at the cursor in yellow.
static void M_Draw(void)
{
    if (g_Menu->screen != MENU_SCREEN_REPLAYS
        || g_Menu->phase != M_PHASE_SLOTS) {
        return;
    }
    Ascii_SetShadow(true);
    VEC3 pos = { M_ROW_X, M_ROW_Y, 0.0f };
    for (int32_t slot = 0; slot < M_SLOT_COUNT; slot++) {
        const bool selected = slot == g_Menu->cursor.selection;
        Ascii_SetColor(selected ? M_COLOR_SELECTED : M_COLOR_ROW);
        Ascii_AddFormat(pos, g_Strings[STRING_MENU_REPLAY_EMPTY], slot + 1);
        pos.y += M_ROW_HEIGHT;
    }
    Ascii_SetColor(COLOR_WHITE);
    Ascii_SetShadow(false);
}

const SCENE_STRATEGY g_SceneReplays = {
    .begin = M_Begin,
    .update = M_Update,
    .draw = M_Draw,
    .calc_priority = M_CALC_PRIORITY,
    .draw_priority = M_DRAW_PRIORITY,
};

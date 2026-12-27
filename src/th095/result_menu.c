#include "th095/result_menu.h"

#include "th095/anm.h"
#include "th095/buttons.h"
#include "th095/frame_timer.h"
#include "th095/game_time.h"
#include "th095/render.h"
#include "th095/sound.h"

#include "core/base/color.h"

#include <string.h>

// Holds pause.anm.
#define M_ANM_SLOT 10

// pause.anm's scripts, one per VM: the copies of the play area, then the
// menus' titles and choices in their cursor order.
typedef enum {
    M_VM_PAUSE_CAPTURE = 0,
    M_VM_FAILED_CAPTURE = 1,
    M_VM_CLEARED_CAPTURE = 2,
    M_VM_PAUSE_TITLE = 3,
    M_VM_PAUSE_RESUME = 4, // then retry and quit
    M_VM_FAILED_TITLE = 7,
    M_VM_FAILED_RETRY = 8, // then quit and save replay
    M_VM_CLEARED_TITLE = 11,
    M_VM_CLEARED_RETRY = 12, // then next scene, return, save replay
    M_VM_PLAYBACK_PAUSE_RESUME = 16, // then replay and end
    M_VM_PLAYBACK_REPLAY = 19, // then end
    M_VM_COUNT = 21,
} M_VM;

// The interrupts of pause.anm's VMs: all fade out on 1; the choice under
// the cursor brightens on 2 and the others dim on 3.
#define M_INTERRUPT_FADE_OUT 1
#define M_INTERRUPT_SELECT 2

#define M_INPUT_DELAY_FRAMES 10
// The play area, in screen pixels, and the copy of it in pause.anm's
// first texture.
#define M_PLAY_AREA_LEFT 128
#define M_PLAY_AREA_TOP 16
#define M_PLAY_AREA_WIDTH 384
#define M_PLAY_AREA_HEIGHT 448
#define M_CAPTURE_SIZE 128
#define M_DISABLED_COLOR COLOR_ARGB(0x80, 0x00, 0x00, 0x00)
#define M_NO_DISABLED -1

// The VMs of a menu: the copy of the play area, the title and the first
// choice.
typedef struct {
    M_VM capture;
    M_VM title;
    M_VM first;
} M_KIND;

typedef struct {
    int32_t current;
    int32_t previous;
    int32_t count;
    int32_t disabled; // a choice the cursor skips, or M_NO_DISABLED
} M_CURSOR;

typedef struct {
    ANM_VM vms[M_VM_COUNT];
    bool started[M_VM_COUNT];
    M_VM first; // the open menu's first choice
    // Counts the frames since the menu opened or since its choice.
    FRAME_TIMER timer;
    M_CURSOR cursor;
    float saved_speed;
    bool copying; // the copy of the play area waits for its read
} M_MENU;

static const M_KIND m_Kinds[] = {
    [RESULT_MENU_PAUSE] = {
        M_VM_PAUSE_CAPTURE, M_VM_PAUSE_TITLE, M_VM_PAUSE_RESUME,
    },
    [RESULT_MENU_FAILED] = {
        M_VM_FAILED_CAPTURE, M_VM_FAILED_TITLE, M_VM_FAILED_RETRY,
    },
    [RESULT_MENU_CLEARED] = {
        M_VM_CLEARED_CAPTURE, M_VM_CLEARED_TITLE, M_VM_CLEARED_RETRY,
    },
    [RESULT_MENU_PAUSE_PLAYBACK] = {
        M_VM_PAUSE_CAPTURE, M_VM_PAUSE_TITLE, M_VM_PLAYBACK_PAUSE_RESUME,
    },
    [RESULT_MENU_FAILED_PLAYBACK] = {
        M_VM_FAILED_CAPTURE, M_VM_FAILED_TITLE, M_VM_PLAYBACK_REPLAY,
    },
    [RESULT_MENU_CLEARED_PLAYBACK] = {
        M_VM_CLEARED_CAPTURE, M_VM_CLEARED_TITLE, M_VM_PLAYBACK_REPLAY,
    },
};

static M_MENU m_Menu;

static void M_StartVm(const M_VM vm)
{
    Anm_StartScript(&m_Menu.vms[vm], M_ANM_SLOT, vm);
    m_Menu.started[vm] = true;
}

static void M_FadeOutFrom(const M_VM first)
{
    for (int32_t i = first; i < M_VM_COUNT; i++) {
        m_Menu.vms[i].pending_interrupt = M_INTERRUPT_FADE_OUT;
    }
}

// Starts the title of kind and puts the cursor on current of count
// choices.
static void M_StartTitle(
    const RESULT_MENU_KIND kind, const int32_t current, const int32_t count)
{
    const M_KIND *const vms = &m_Kinds[kind];
    M_StartVm(vms->title);
    m_Menu.first = vms->first;
    m_Menu.cursor = (M_CURSOR) {
        .current = current,
        .previous = current,
        .count = count,
        .disabled = M_NO_DISABLED,
    };
}

RESULT ResultMenu_Load(void)
{
    memset(&m_Menu, 0, sizeof(m_Menu));
    return Anm_Load(M_ANM_SLOT, "pause.anm");
}

void ResultMenu_Remove(void)
{
    Anm_RemoveFile(M_ANM_SLOT);
    memset(&m_Menu, 0, sizeof(m_Menu));
}

void ResultMenu_Open(
    const RESULT_MENU_KIND kind, const int32_t current, const int32_t count)
{
    const M_KIND *const vms = &m_Kinds[kind];
    FrameTimer_Reset(&m_Menu.timer);
    m_Menu.saved_speed = GameTime_GetSpeed();
    GameTime_Resume();
    const GFX_RECT source = {
        M_PLAY_AREA_LEFT,
        M_PLAY_AREA_TOP,
        M_PLAY_AREA_WIDTH,
        M_PLAY_AREA_HEIGHT,
    };
    const GFX_RECT dest = { 0, 0, M_CAPTURE_SIZE, M_CAPTURE_SIZE };
    m_Menu.copying =
        Anm_RequestScreenCopy(ANM_SLOT_TEXTURE(M_ANM_SLOT, 0), source, dest);
    M_StartVm(vms->capture);
    M_StartTitle(kind, current, count);
}

void ResultMenu_Reopen(
    const RESULT_MENU_KIND kind, const int32_t current, const int32_t count)
{
    FrameTimer_Reset(&m_Menu.timer);
    M_StartTitle(kind, current, count);
}

void ResultMenu_Close(void)
{
    GameTime_SlowDown(m_Menu.saved_speed);
}

void ResultMenu_StartChoice(const int32_t choice)
{
    M_StartVm(m_Menu.first + choice);
}

void ResultMenu_DisableChoice(const int32_t choice)
{
    m_Menu.cursor.disabled = choice;
    m_Menu.vms[m_Menu.first + choice].color = M_DISABLED_COLOR;
}

// Moves the cursor by amount, wrapping, past the disabled choice.
static void M_MoveCursor(const int32_t amount)
{
    M_CURSOR *const cursor = &m_Menu.cursor;
    do {
        cursor->current += amount;
        while (cursor->current >= cursor->count) {
            cursor->current -= cursor->count;
        }
        while (cursor->current < 0) {
            cursor->current += cursor->count;
        }
    } while (cursor->current == cursor->disabled);
}

static void M_ShowCursor(void)
{
    for (int32_t i = 0; i < m_Menu.cursor.count; i++) {
        const bool off = i != m_Menu.cursor.current;
        m_Menu.vms[m_Menu.first + i].pending_interrupt =
            (int16_t)(M_INTERRUPT_SELECT + off);
    }
}

bool ResultMenu_UpdateCursor(void)
{
    const int32_t frames = m_Menu.timer.current;
    if (frames < M_INPUT_DELAY_FRAMES) {
        return true;
    }
    if (frames == M_INPUT_DELAY_FRAMES) {
        M_ShowCursor();
    }
    m_Menu.cursor.previous = m_Menu.cursor.current;
    if (Buttons_IsRepeated(BUTTONS_MASK_up)) {
        M_MoveCursor(-1);
    }
    if (Buttons_IsRepeated(BUTTONS_MASK_down)) {
        M_MoveCursor(1);
    }
    if (m_Menu.cursor.current != m_Menu.cursor.previous) {
        M_ShowCursor();
        Sound_PlayEffect(SOUND_EFFECT_SELECT);
    }
    return false;
}

void ResultMenu_Choose(const int32_t choice)
{
    m_Menu.cursor.current = choice;
    FrameTimer_Reset(&m_Menu.timer);
}

void ResultMenu_FadeOut(void)
{
    M_FadeOutFrom(M_VM_PAUSE_TITLE);
}

void ResultMenu_FadeOutAll(void)
{
    M_FadeOutFrom(0);
}

void ResultMenu_MakeCopy(void)
{
    if (m_Menu.copying) {
        m_Menu.copying = false;
        Result_Log(Anm_MakeScreenCopy(), LOG_LEVEL_WARNING);
    }
}

void ResultMenu_Step(void)
{
    for (int32_t i = 0; i < M_VM_COUNT; i++) {
        if (m_Menu.started[i]) {
            Anm_Step(&m_Menu.vms[i]);
        }
    }
    FrameTimer_Tick(&m_Menu.timer, GameTime_GetSpeed());
}

void ResultMenu_Draw(void)
{
    for (int32_t i = 0; i < M_VM_COUNT; i++) {
        if (m_Menu.started[i]) {
            Anm_DrawSprite(&m_Menu.vms[i], Render_GetDraw());
        }
    }
}

int32_t ResultMenu_GetChoice(void)
{
    return m_Menu.cursor.current;
}

int32_t ResultMenu_GetFrames(void)
{
    return m_Menu.timer.current;
}

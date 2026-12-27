#include "th095/result_menu.h"

#include "th095/buttons.h"
#include "th095/game_time.h"
#include "th095/render.h"
#include "th095/sound.h"

#include "core/base/color.h"

#include <string.h>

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

typedef struct {
    float saved_speed;
    bool copying; // the copy of the play area waits for its read
} M_PRIVATE;

static RESULT_MENU m_Menu;
static M_PRIVATE m_Private;

const RESULT_MENU *const g_ResultMenu = &m_Menu;

RESULT ResultMenu_Load(void)
{
    memset(&m_Menu, 0, sizeof(m_Menu));
    memset(&m_Private, 0, sizeof(m_Private));
    return Anm_Load(RESULT_MENU_ANM_SLOT, "pause.anm");
}

void ResultMenu_Remove(void)
{
    Anm_RemoveFile(RESULT_MENU_ANM_SLOT);
    memset(&m_Menu, 0, sizeof(m_Menu));
    memset(&m_Private, 0, sizeof(m_Private));
}

void ResultMenu_StartVm(const RESULT_MENU_VM vm)
{
    Anm_StartScript(&m_Menu.vms[vm], RESULT_MENU_ANM_SLOT, vm);
    m_Menu.started[vm] = true;
}

void ResultMenu_Open(
    const RESULT_MENU_VM capture, const RESULT_MENU_VM title,
    const int32_t current, const int32_t count)
{
    FrameTimer_Reset(&m_Menu.timer);
    m_Private.saved_speed = GameTime_GetSpeed();
    GameTime_Resume();
    const GFX_RECT source = {
        M_PLAY_AREA_LEFT,
        M_PLAY_AREA_TOP,
        M_PLAY_AREA_WIDTH,
        M_PLAY_AREA_HEIGHT,
    };
    const GFX_RECT dest = { 0, 0, M_CAPTURE_SIZE, M_CAPTURE_SIZE };
    m_Private.copying = Anm_RequestScreenCopy(
        ANM_SLOT_TEXTURE(RESULT_MENU_ANM_SLOT, 0), source, dest);
    ResultMenu_StartVm(capture);
    ResultMenu_StartVm(title);
    m_Menu.cursor = (RESULT_MENU_CURSOR) {
        .current = current,
        .previous = current,
        .count = count,
        .disabled = RESULT_MENU_NO_DISABLED,
    };
}

void ResultMenu_Close(void)
{
    GameTime_SlowDown(m_Private.saved_speed);
}

void ResultMenu_DisableChoice(const RESULT_MENU_VM first, const int32_t choice)
{
    m_Menu.cursor.disabled = choice;
    m_Menu.vms[first + choice].color = M_DISABLED_COLOR;
}

// Moves the cursor by amount, wrapping, past the disabled choice.
static void M_MoveCursor(const int32_t amount)
{
    RESULT_MENU_CURSOR *const cursor = &m_Menu.cursor;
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

static void M_ShowCursor(const RESULT_MENU_VM first)
{
    for (int32_t i = 0; i < m_Menu.cursor.count; i++) {
        const bool off = i != m_Menu.cursor.current;
        m_Menu.vms[first + i].pending_interrupt =
            (int16_t)(M_INTERRUPT_SELECT + off);
    }
}

bool ResultMenu_UpdateCursor(const RESULT_MENU_VM first)
{
    const int32_t frames = m_Menu.timer.current;
    if (frames < M_INPUT_DELAY_FRAMES) {
        return true;
    }
    if (frames == M_INPUT_DELAY_FRAMES) {
        M_ShowCursor(first);
    }
    m_Menu.cursor.previous = m_Menu.cursor.current;
    if (Buttons_IsRepeated(BUTTONS_MASK_up)) {
        M_MoveCursor(-1);
    }
    if (Buttons_IsRepeated(BUTTONS_MASK_down)) {
        M_MoveCursor(1);
    }
    if (m_Menu.cursor.current != m_Menu.cursor.previous) {
        M_ShowCursor(first);
        Sound_PlayEffect(SOUND_EFFECT_SELECT);
    }
    return false;
}

void ResultMenu_Choose(const int32_t choice)
{
    m_Menu.cursor.current = choice;
    FrameTimer_Reset(&m_Menu.timer);
}

void ResultMenu_FadeOutFrom(const RESULT_MENU_VM first)
{
    for (int32_t i = first; i < RESULT_MENU_VM_COUNT; i++) {
        m_Menu.vms[i].pending_interrupt = M_INTERRUPT_FADE_OUT;
    }
}

void ResultMenu_MakeCopy(void)
{
    if (m_Private.copying) {
        m_Private.copying = false;
        Result_Log(Anm_MakeScreenCopy(), LOG_LEVEL_WARNING);
    }
}

void ResultMenu_Step(void)
{
    for (int32_t i = 0; i < RESULT_MENU_VM_COUNT; i++) {
        if (m_Menu.started[i]) {
            Anm_Step(&m_Menu.vms[i]);
        }
    }
    FrameTimer_Tick(&m_Menu.timer, GameTime_GetSpeed());
}

void ResultMenu_Draw(void)
{
    for (int32_t i = 0; i < RESULT_MENU_VM_COUNT; i++) {
        if (m_Menu.started[i]) {
            Anm_DrawSprite(&m_Menu.vms[i], Render_GetDraw());
        }
    }
}

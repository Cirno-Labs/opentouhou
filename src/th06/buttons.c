#include "th06/buttons.h"

#include "core/base/utils.h"
#include "shell/game.h"

#include <stddef.h>
#include <string.h>

enum {
    M_MAX_BINDINGS = 16,
};

static const INPUT_ACTION m_Actions[] = {
#define M_BUTTON(field_, bit_, keyboard_, gamepad_, joystick_)                 \
    INPUT_BUTTON(BUTTONS_SAMPLE, field_, keyboard_, gamepad_, joystick_),
#define M_STICK(field_, gamepad_, joystick_)                                   \
    INPUT_STICK(BUTTONS_SAMPLE, field_, gamepad_, joystick_),
    BUTTONS_ACTIONS(M_BUTTON, M_STICK)
#undef M_BUTTON
#undef M_STICK
};

const INPUT_SCHEMA g_InputSchema =
    INPUT_SCHEMA_OF(BUTTONS_SAMPLE, m_Actions, 1);

static BUTTONS m_Buttons;
const BUTTONS *const g_Buttons = &m_Buttons;

static BUTTONS_SAMPLE m_Input;

static void M_Update(void)
{
    const uint16_t previous = m_Buttons.previous_word;
    bool repeat = false;
    if (previous == m_Buttons.word) {
        if (m_Buttons.held_frames >= 30) {
            if (m_Buttons.held_frames % 8 == 0) {
                repeat = true;
            }
            if (m_Buttons.held_frames >= 38) {
                m_Buttons.held_frames = 30;
            }
        }
        m_Buttons.held_frames++;
    } else {
        m_Buttons.held_frames = 0;
    }

    const uint16_t pressed = m_Buttons.word & (uint16_t)~previous;
    const uint16_t repeated = pressed | (repeat ? m_Buttons.word : 0);
    m_Buttons.held = Buttons_DecodeWord(m_Buttons.word);
    m_Buttons.pressed = Buttons_DecodeWord(pressed);
    m_Buttons.repeated = Buttons_DecodeWord(repeated);
}

uint16_t Buttons_EncodeWord(const BUTTONS_SAMPLE *const input)
{
    uint16_t word = 0;
#define M_BIT(field_, ...)                                                     \
    if (input->field_) {                                                       \
        word |= BUTTONS_MASK_##field_;                                         \
    }
#define M_NO_BIT(...)
    BUTTONS_ACTIONS(M_BIT, M_NO_BIT)
#undef M_BIT
#undef M_NO_BIT
    return word;
}

BUTTONS_SAMPLE Buttons_DecodeWord(const uint16_t word)
{
    BUTTONS_SAMPLE input = {};
#define M_BIT(field_, ...) input.field_ = (word & BUTTONS_MASK_##field_) != 0;
#define M_NO_BIT(...)
    BUTTONS_ACTIONS(M_BIT, M_NO_BIT)
#undef M_BIT
#undef M_NO_BIT
    return input;
}

static bool M_SamePadBinding(const INPUT_BINDING a, const INPUT_BINDING b)
{
    return a.device != INPUT_DEVICE_KEYBOARD && a.device == b.device
        && a.count == b.count
        && memcmp(a.codes, b.codes, a.count * sizeof(a.codes[0])) == 0;
}

void Buttons_Latch(const BUTTONS_SAMPLE *const input)
{
    m_Input = *input;
}

void Buttons_SetSharedFocus(const bool shared)
{
    m_Buttons.shared_focus = shared;
}

void Buttons_ReadSharedFocus(void)
{
    INPUT_BINDING shoot[M_MAX_BINDINGS];
    INPUT_BINDING focus[M_MAX_BINDINGS];
    const size_t shoot_count =
        MIN(Shell_GetBindings(BUTTONS_ACTION_shoot, shoot, M_MAX_BINDINGS),
            (size_t)M_MAX_BINDINGS);
    const size_t focus_count =
        MIN(Shell_GetBindings(BUTTONS_ACTION_focus, focus, M_MAX_BINDINGS),
            (size_t)M_MAX_BINDINGS);
    m_Buttons.shared_focus = false;
    for (size_t i = 0; i < focus_count; i++) {
        for (size_t j = 0; j < shoot_count; j++) {
            m_Buttons.shared_focus |= M_SamePadBinding(focus[i], shoot[j]);
        }
    }
}

void Buttons_Update(void)
{
    BUTTONS_SAMPLE read = m_Input;
    if (m_Buttons.shared_focus) {
        BUTTONS_SAMPLE keyboard;
        BUTTONS_SAMPLE gamepad;
        BUTTONS_SAMPLE joystick;
        Shell_GetDeviceInput(INPUT_DEVICE_KEYBOARD, &keyboard);
        Shell_GetDeviceInput(INPUT_DEVICE_GAMEPAD, &gamepad);
        Shell_GetDeviceInput(INPUT_DEVICE_JOYSTICK, &joystick);
        const bool shoot = gamepad.shoot || joystick.shoot;
        int32_t *const frames = &m_Buttons.shot_held_frames;
        if (shoot) {
            *frames = MIN(*frames + 1, 16);
        } else {
            *frames = *frames > 8 ? *frames - 8 : 0;
        }
        read.focus = keyboard.focus || (shoot && *frames >= 8);
    }
    m_Buttons.previous_word = m_Buttons.word;
    m_Buttons.word = Buttons_EncodeWord(&read);
    M_Update();
    m_Buttons.held.move_x = m_Input.move_x;
    m_Buttons.held.move_y = m_Input.move_y;
}

void Buttons_Play(const uint16_t replay_word)
{
    m_Buttons.word =
        (m_Buttons.word & (uint16_t)~BUTTONS_MASK_recorded) | replay_word;
    M_Update();
}

bool Buttons_IsPressed(const uint16_t mask)
{
    return (m_Buttons.word & mask) != 0
        && (m_Buttons.word & mask) != (m_Buttons.previous_word & mask);
}

bool Buttons_IsRepeated(const uint16_t mask)
{
    return Buttons_IsPressed(mask)
        || (Buttons_EncodeWord(&m_Buttons.repeated) & mask) != 0;
}

void Buttons_Clear(void)
{
    m_Buttons.held = (BUTTONS_SAMPLE) {};
    m_Buttons.pressed = (BUTTONS_SAMPLE) {};
    m_Buttons.repeated = (BUTTONS_SAMPLE) {};
    m_Buttons.word = 0;
    m_Buttons.previous_word = 0;
}

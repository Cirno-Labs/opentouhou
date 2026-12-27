#include "th095/buttons.h"

#include "core/base/utils.h"

#include <string.h>

#define M_REPEAT_START 26
#define M_REPEAT_PERIOD 8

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

static BUTTONS m_PlayButtons;
const BUTTONS *const g_PlayButtons = &m_PlayButtons;

static BUTTONS_SAMPLE m_Input;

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
    if (input->focus) {
        word |= BUTTONS_MASK_aim;
    }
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

void Buttons_Latch(const BUTTONS_SAMPLE *const input)
{
    m_Input = *input;
}

static void M_Step(BUTTONS *const buttons, const uint16_t word)
{
    buttons->previous_word = buttons->word;
    buttons->word = word;
    buttons->repeated = 0;
    for (int32_t i = 0; i < (int32_t)ARRAY_SIZE(buttons->held_frames); i++) {
        uint16_t *const held = &buttons->held_frames[i];
        if ((buttons->word & (1u << i)) == 0) {
            *held = 0;
            continue;
        }
        (*held)++;
        if (*held >= M_REPEAT_START) {
            buttons->repeated |= (uint16_t)(1u << i);
            *held -= M_REPEAT_PERIOD;
        }
    }
    const uint16_t changed = buttons->word ^ buttons->previous_word;
    buttons->pressed = changed & buttons->word;
    buttons->released = changed & (uint16_t)~buttons->word;
}

void Buttons_Update(void)
{
    M_Step(&m_Buttons, Buttons_EncodeWord(&m_Input));
}

void Buttons_TakeLive(void)
{
    M_Step(&m_PlayButtons, m_Buttons.word);
}

void Buttons_Play(
    const uint16_t word, const uint16_t pressed, const uint16_t released)
{
    m_PlayButtons.previous_word = m_PlayButtons.word;
    m_PlayButtons.word = word;
    m_PlayButtons.pressed = pressed;
    m_PlayButtons.released = released;
}

void Buttons_ClearPlay(void)
{
    memset(&m_PlayButtons, 0, sizeof(m_PlayButtons));
}

bool Buttons_IsPressed(const uint16_t mask)
{
    return (m_Buttons.pressed & mask) != 0;
}

bool Buttons_IsRepeated(const uint16_t mask)
{
    return ((m_Buttons.pressed | m_Buttons.repeated) & mask) != 0;
}

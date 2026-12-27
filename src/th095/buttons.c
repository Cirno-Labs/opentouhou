#include "th095/buttons.h"

#include "core/base/utils.h"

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

void Buttons_Update(void)
{
    m_Buttons.previous_word = m_Buttons.word;
    m_Buttons.word = Buttons_EncodeWord(&m_Input);
    m_Buttons.repeated = 0;
    for (int32_t i = 0; i < (int32_t)ARRAY_SIZE(m_Buttons.held_frames); i++) {
        uint16_t *const held = &m_Buttons.held_frames[i];
        if ((m_Buttons.word & (1u << i)) == 0) {
            *held = 0;
            continue;
        }
        (*held)++;
        if (*held >= M_REPEAT_START) {
            m_Buttons.repeated |= (uint16_t)(1u << i);
            *held -= M_REPEAT_PERIOD;
        }
    }
    const uint16_t changed = m_Buttons.word ^ m_Buttons.previous_word;
    m_Buttons.pressed = changed & m_Buttons.word;
    m_Buttons.released = changed & (uint16_t)~m_Buttons.word;
}

bool Buttons_IsPressed(const uint16_t mask)
{
    return (m_Buttons.pressed & mask) != 0;
}

bool Buttons_IsRepeated(const uint16_t mask)
{
    return ((m_Buttons.pressed | m_Buttons.repeated) & mask) != 0;
}

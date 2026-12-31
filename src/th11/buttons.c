#include "th11/buttons.h"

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
#define M_DIGIT(field_, mask_, digit_)                                         \
    INPUT_BUTTON(BUTTONS_SAMPLE, field_, #digit_, nullptr, nullptr),
        BUTTONS_DIGITS(M_DIGIT)
#undef M_DIGIT
#undef M_BUTTON
#undef M_STICK
};

static const INPUT_CLOCK_FIELD m_Clocks[] = {
    INPUT_CLOCK(BUTTONS_SAMPLE, frame_microseconds, INPUT_CLOCK_FRAME),
    INPUT_CLOCK(BUTTONS_SAMPLE, origin_microseconds, INPUT_CLOCK_HOST_ORIGIN),
};

const INPUT_SCHEMA g_InputSchema =
    INPUT_SCHEMA_WITH_CLOCKS_OF(BUTTONS_SAMPLE, m_Actions, m_Clocks, 1);

static BUTTONS m_Buttons;
const BUTTONS *const g_Buttons = &m_Buttons;

static BUTTONS m_PlayButtons;
const BUTTONS *const g_PlayButtons = &m_PlayButtons;

static BUTTONS_SAMPLE m_Input;
static uint16_t m_KeyPress;
static uint32_t m_AutoFocusFrames;

static void M_Step(BUTTONS *const buttons, const uint32_t word)
{
    buttons->previous_word = buttons->word;
    buttons->word = word;
    buttons->repeated = 0;
    buttons->held = 0;
    for (int32_t i = 0; i < (int32_t)ARRAY_SIZE(buttons->held_frames); i++) {
        uint32_t *const held = &buttons->held_frames[i];
        if ((buttons->word & (1u << i)) == 0) {
            *held = 0;
            continue;
        }
        (*held)++;
        if (*held >= 8) {
            buttons->held |= 1u << i;
        }
        if (*held >= M_REPEAT_START) {
            buttons->repeated |= (1u << i);
            *held -= M_REPEAT_PERIOD;
        }
    }
    const uint32_t changed = buttons->word ^ buttons->previous_word;
    buttons->pressed = changed & buttons->word;
    buttons->released = changed & ~buttons->word;
}

uint32_t Buttons_EncodeWord(const BUTTONS_SAMPLE *const input)
{
    uint32_t word = 0;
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

BUTTONS_SAMPLE Buttons_DecodeWord(const uint32_t word)
{
    BUTTONS_SAMPLE input = {};
#define M_BIT(field_, ...) input.field_ = (word & BUTTONS_MASK_##field_) != 0;
#define M_NO_BIT(...)
    BUTTONS_ACTIONS(M_BIT, M_NO_BIT)
#define M_DIGIT(field_, bit_, digit_) input.field_ = (word & (bit_)) != 0;
    BUTTONS_DIGITS(M_DIGIT)
#undef M_DIGIT
#undef M_BIT
#undef M_NO_BIT
    return input;
}

void Buttons_Latch(const BUTTONS_SAMPLE *const input)
{
    m_Input = *input;
}

void Buttons_LatchKeyPress(const INPUT_BINDING *const key_press)
{
    const bool keyboard = key_press != nullptr
        && key_press->device == INPUT_DEVICE_KEYBOARD && key_press->count > 0
        && key_press->count <= INPUT_CHORD_MAX;
    m_KeyPress = keyboard ? key_press->codes[key_press->count - 1] : 0;
}

uint16_t Buttons_GetKeyPress(void)
{
    return m_KeyPress;
}

void Buttons_Update(void)
{
    M_Step(&m_Buttons, Buttons_EncodeWord(&m_Input));
}

void Buttons_TakeLive(const bool auto_focus)
{
    uint32_t word = m_Buttons.word & BUTTONS_MASK_play;
    if (auto_focus) {
        if ((word & BUTTONS_MASK_focus) != 0) {
            word |= BUTTONS_MASK_cycle_mode;
        }
        if ((word & BUTTONS_MASK_shoot) != 0) {
            m_AutoFocusFrames++;
            if (m_AutoFocusFrames >= 8) {
                word |= BUTTONS_MASK_focus;
                m_AutoFocusFrames = 8;
            }
        } else {
            m_AutoFocusFrames = 0;
        }
    } else {
        const uint32_t shoot = (word & BUTTONS_MASK_shoot) != 0
            ? m_PlayButtons.held_frames[0]
            : 999u;
        const uint32_t focus = (word & BUTTONS_MASK_focus) != 0
            ? m_PlayButtons.held_frames[3]
            : 999u;
        if (shoot < 5 && focus < 5) {
            word |= BUTTONS_MASK_cycle_mode;
        }
    }
    M_Step(&m_PlayButtons, word);
}

void Buttons_Play(
    const uint16_t word, const uint16_t pressed, const uint16_t released)
{
    m_PlayButtons.previous_word = m_PlayButtons.word;
    m_PlayButtons.word = word;
    m_PlayButtons.pressed = pressed;
    m_PlayButtons.released = released;
}

void Buttons_ClearPlayFrame(void)
{
    m_PlayButtons.word = 0;
    m_PlayButtons.pressed = 0;
    m_PlayButtons.released = 0;
}

void Buttons_ClearPlay(void)
{
    m_AutoFocusFrames = 0;
    memset(&m_PlayButtons, 0, sizeof(m_PlayButtons));
}

bool Buttons_IsPressed(const uint32_t mask)
{
    return (m_Buttons.pressed & mask) != 0;
}

bool Buttons_IsRepeated(const uint32_t mask)
{
    return ((m_Buttons.pressed | m_Buttons.repeated) & mask) != 0;
}

int32_t Buttons_GetDigit(void)
{
#define M_DIGIT(field_, mask_, digit_)                                         \
    if (m_Input.field_) {                                                      \
        return digit_;                                                         \
    }
    BUTTONS_DIGITS(M_DIGIT)
#undef M_DIGIT
    return 0;
}

#include "th08/buttons.h"

#include "th08/settings.h"

#include "core/base/utils.h"
#include "core/host.h"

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

static uint16_t M_Read(
    const BUTTONS_SAMPLE *const input, const bool shoot_focuses)
{
    BUTTONS_SAMPLE read = *input;
    if (shoot_focuses) {
        BUTTONS_SAMPLE gamepad;
        BUTTONS_SAMPLE joystick;
        Host_GetDeviceInput(INPUT_DEVICE_GAMEPAD, &gamepad);
        Host_GetDeviceInput(INPUT_DEVICE_JOYSTICK, &joystick);
        const bool shoot = gamepad.shoot || joystick.shoot;
        int32_t *const frames = &m_Buttons.shot_held_frames;
        bool focus = false;
        if (shoot) {
            *frames = MIN(*frames + 1, 20);
            focus = *frames >= 10;
        } else if (*frames > 10) {
            *frames -= 10;
            focus = true;
        } else {
            *frames = 0;
        }
        read.focus = input->focus || focus;
    }
    return Buttons_EncodeWord(&read);
}

static void M_StepRepeat(const bool same)
{
    m_Buttons.repeat = false;
    if (same) {
        if (m_Buttons.held_frames >= 30) {
            if (m_Buttons.held_frames % 8 == 0) {
                m_Buttons.repeat = true;
            }
            if (m_Buttons.held_frames >= 38) {
                m_Buttons.held_frames = 30;
            }
        }
        m_Buttons.held_frames++;
    } else {
        m_Buttons.held_frames = 0;
    }
}

void Buttons_Latch(const BUTTONS_SAMPLE *const input)
{
    m_Input = *input;
}

void Buttons_Update(void)
{
    m_Buttons.previous_word = m_Buttons.word;
    m_Buttons.word = M_Read(&m_Input, g_Settings->shoot_focuses);
    M_StepRepeat(m_Buttons.previous_word == m_Buttons.word);
}

void Buttons_Merge(void)
{
    m_Buttons.word |= M_Read(&m_Input, g_Settings->shoot_focuses);
}

void Buttons_Play(const uint16_t word)
{
    m_Buttons.previous_play_word = m_Buttons.play_word;
    m_Buttons.play_word = word;
    M_StepRepeat(m_Buttons.previous_play_word == m_Buttons.play_word);
}

void Buttons_TakeLive(void)
{
    m_Buttons.previous_play_word = m_Buttons.play_word;
    m_Buttons.play_word = m_Buttons.word;
}

void Buttons_HoldPlay(void)
{
    m_Buttons.previous_play_word = m_Buttons.play_word;
}

void Buttons_ClearPlay(void)
{
    m_Buttons.previous_play_word = 0;
    m_Buttons.play_word = 0;
}

bool Buttons_IsPressed(const uint16_t mask)
{
    return (m_Buttons.word & mask) != 0
        && (m_Buttons.word & mask) != (m_Buttons.previous_word & mask);
}

bool Buttons_IsRepeated(const uint16_t mask)
{
    return Buttons_IsPressed(mask)
        || ((m_Buttons.word & mask) != 0 && m_Buttons.repeat);
}

void Buttons_Clear(void)
{
    m_Buttons.word = 0;
    m_Buttons.previous_word = 0;
    m_Buttons.repeat = false;
}

void Buttons_Load(const int32_t calcs)
{
    Buttons_Clear();
    for (int32_t calc = 0; calc < calcs; calc++) {
        Buttons_Update();
    }
}

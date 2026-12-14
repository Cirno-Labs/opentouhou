#include "th09/buttons.h"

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
    INPUT_SCHEMA_OF(BUTTONS_SAMPLE, m_Actions, BUTTONS_PLAYER_COUNT);

static BUTTONS m_Buttons[SIDE_COUNT];

const BUTTONS *const g_Buttons = m_Buttons;

static BUTTONS m_SystemMatch;

const BUTTONS *const g_SystemMatchButtons = &m_SystemMatch;

static BUTTONS_SAMPLE m_Input[BUTTONS_PLAYER_COUNT];

// Set while a replay plays the match's buttons.
static bool m_Playing;

// Set while P1 and P2 read what both players hold.
static bool m_Joined;

// Set by side from Buttons_Clear until its next update.
static bool m_Cleared[SIDE_COUNT];

static uint16_t M_Read(const SIDE_ID side)
{
    if (m_Cleared[side]) {
        return 0;
    }
    if (side != SIDE_SHARED && !m_Joined) {
        return Buttons_EncodeWord(&m_Input[side]);
    }
    uint16_t word = 0;
    for (int32_t i = 0; i < BUTTONS_PLAYER_COUNT; i++) {
        word |= Buttons_EncodeWord(&m_Input[i]);
    }
    return word;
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

void Buttons_Latch(const BUTTONS_SAMPLE input[BUTTONS_PLAYER_COUNT])
{
    for (int32_t i = 0; i < BUTTONS_PLAYER_COUNT; i++) {
        m_Input[i] = input[i];
    }
}

// Steps buttons on word: its held counts, repeats, and pressed and released
// buttons.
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

void Buttons_Update(const SIDE_ID side)
{
    m_Cleared[side] = false;
    const uint16_t word = M_Read(side);
    if (side == SIDE_SHARED) {
        M_Step(&m_Buttons[side], word);
    }
    if (m_Playing) {
        return;
    }
    M_Step(side == SIDE_SHARED ? &m_SystemMatch : &m_Buttons[side], word);
}

void Buttons_SetPlaying(const bool playing)
{
    m_Playing = playing;
}

void Buttons_Clear(const SIDE_ID side)
{
    m_Buttons[side] = (BUTTONS) {};
    m_Cleared[side] = true;
}

void Buttons_SetJoined(const bool joined)
{
    m_Joined = joined;
}

void Buttons_Play(const SIDE_ID side, const uint16_t word)
{
    M_Step(side == SIDE_SHARED ? &m_SystemMatch : &m_Buttons[side], word);
}

uint16_t Buttons_ReadLive(const SIDE_ID side)
{
    return M_Read(side);
}

bool Buttons_IsPressed(const SIDE_ID side, const uint16_t mask)
{
    return (m_Buttons[side].pressed & mask) != 0;
}

bool Buttons_IsRepeated(const SIDE_ID side, const uint16_t mask)
{
    const BUTTONS *const buttons = &m_Buttons[side];
    return ((buttons->pressed | buttons->repeated) & mask) != 0;
}

#include "th01/input.h"

#include "core/base/assert.h"
#include "core/input/names.h"
#include "pc98/zun/math16.h"

#include <string.h>

static const INPUT_ACTION m_Actions[] = {
    INPUT_BUTTON(
        INPUT_SAMPLE, up, "up", "dpad_up, left_stick_up",
        "joy_hat_up, joy_axis_1-"),
    INPUT_BUTTON(
        INPUT_SAMPLE, down, "down", "dpad_down, left_stick_down",
        "joy_hat_down, joy_axis_1+"),
    INPUT_BUTTON(
        INPUT_SAMPLE, left, "left", "dpad_left, left_stick_left",
        "joy_hat_left, joy_axis_0-"),
    INPUT_BUTTON(
        INPUT_SAMPLE, right, "right", "dpad_right, left_stick_right",
        "joy_hat_right, joy_axis_0+"),
    INPUT_BUTTON(INPUT_SAMPLE, keypad_up, "keypad_8", nullptr, nullptr),
    INPUT_BUTTON(INPUT_SAMPLE, keypad_down, "keypad_2", nullptr, nullptr),
    INPUT_BUTTON(INPUT_SAMPLE, keypad_left, "keypad_4", nullptr, nullptr),
    INPUT_BUTTON(INPUT_SAMPLE, keypad_right, "keypad_6", nullptr, nullptr),
    INPUT_BUTTON(INPUT_SAMPLE, shot, "z", "south", "joy_button_0"),
    INPUT_BUTTON(INPUT_SAMPLE, strike, "x", "east", "joy_button_1"),
    INPUT_BUTTON(
        INPUT_SAMPLE, ok, "return, keypad_enter", "start", "joy_button_2"),
    INPUT_BUTTON(INPUT_SAMPLE, cancel, "escape", "back", "joy_button_3"),
    INPUT_BUTTON(INPUT_SAMPLE, memory_enter, "page_up", nullptr, nullptr),
    INPUT_BUTTON(INPUT_SAMPLE, memory_leave, "page_down", nullptr, nullptr),
};

static const INPUT_CLOCK_FIELD m_Clocks[] = {
    INPUT_CLOCK(INPUT_SAMPLE, frame_microseconds, INPUT_CLOCK_FRAME),
    INPUT_CLOCK(INPUT_SAMPLE, origin_microseconds, INPUT_CLOCK_HOST_ORIGIN),
};

const INPUT_SCHEMA g_InputSchema =
    INPUT_SCHEMA_WITH_CLOCKS_OF(INPUT_SAMPLE, m_Actions, m_Clocks, 1);

static INPUT_SAMPLE m_Sample;
const INPUT_SAMPLE *const g_InputSample = &m_Sample;

static INPUT_FRAME m_Input;
const INPUT_FRAME *const g_Input = &m_Input;

// A key latched since the opening last cleared the key buffer.
static bool m_IntroPressed;

static bool M_ChangedPair(
    const bool first, const bool second, bool *const previous_first,
    bool *const previous_second)
{
    const bool changed = first != *previous_first || second != *previous_second;
    *previous_first = first;
    *previous_second = second;
    return changed;
}

static void M_Horizontal(
    const bool first, const bool second, bool *const previous_first,
    bool *const previous_second, const uint8_t flag)
{
    if (M_ChangedPair(first, second, previous_first, previous_second)) {
        if (first || second) {
            m_Input.horizontal |= flag;
        } else {
            m_Input.horizontal &= (uint8_t)~flag;
        }
    }
}

static void M_DoubleTap(uint8_t *const pressed, uint8_t *const other)
{
    if (m_Input.bomb_frame < INPUT_BOMB_WINDOW) {
        *pressed = (uint8_t)(*pressed + 1);
    } else {
        m_Input.bomb_frame = 0;
        *pressed = 1;
        *other = 0;
    }
}

void Input_Store(const INPUT_SAMPLE *const sample)
{
    m_Sample = *sample;
}

bool Input_SenseGame(const INPUT_SAMPLE *const raw, const bool debug)
{
    INPUT_SAMPLE *const previous = &m_Input.previous;
    if (M_ChangedPair(
            raw->up, raw->keypad_up, &previous->up, &previous->keypad_up)) {
        m_Input.up = raw->up || raw->keypad_up;
    }
    if (M_ChangedPair(
            raw->down, raw->keypad_down, &previous->down,
            &previous->keypad_down)) {
        m_Input.down = raw->down || raw->keypad_down;
    }
    M_Horizontal(
        raw->left, raw->keypad_left, &previous->left, &previous->keypad_left,
        INPUT_LEFT);
    M_Horizontal(
        raw->right, raw->keypad_right, &previous->right,
        &previous->keypad_right, INPUT_RIGHT);
    if (raw->shot != previous->shot) {
        m_Input.shot = raw->shot;
        if (raw->shot) {
            M_DoubleTap(&m_Input.shot_presses, &m_Input.strike_presses);
        }
    }
    previous->shot = raw->shot;
    if (raw->strike != previous->strike) {
        m_Input.strike = raw->strike;
        if (raw->strike) {
            M_DoubleTap(&m_Input.strike_presses, &m_Input.shot_presses);
        }
    }
    previous->strike = raw->strike;
    if (raw->cancel && !previous->cancel) {
        m_Input.paused = !m_Input.paused;
    }
    previous->cancel = raw->cancel;
    bool player_hit = false;
    if (raw->ok != previous->ok) {
        m_Input.ok = raw->ok;
        player_hit = raw->ok && m_Input.paused && m_Input.shot;
    }
    previous->ok = raw->ok;
    if ((m_Input.shot_presses >= 2 && m_Input.strike_presses >= 2)
        || (m_Input.horizontal == INPUT_BOTH && m_Input.shot)) {
        m_Input.bomb = true;
        m_Input.shot_presses = 0;
        m_Input.strike_presses = 0;
    }
    if (debug) {
        if (raw->memory_enter != previous->memory_enter) {
            m_Input.memory_enter = raw->memory_enter;
        }
        previous->memory_enter = raw->memory_enter;
        if (raw->memory_leave != previous->memory_leave) {
            m_Input.memory_leave = raw->memory_leave;
        }
        previous->memory_leave = raw->memory_leave;
    }
    return player_hit;
}

void Input_SenseEnding(const INPUT_SAMPLE *const raw)
{
    INPUT_SAMPLE *const previous = &m_Input.previous;
    if (raw->up != previous->up) {
        m_Input.up = raw->up;
    }
    if (raw->down != previous->down) {
        m_Input.down = raw->down;
    }
    if (raw->left != previous->left) {
        m_Input.horizontal = raw->left
            ? m_Input.horizontal | INPUT_LEFT
            : m_Input.horizontal & (uint8_t)~INPUT_LEFT;
    }
    if (raw->right != previous->right) {
        m_Input.horizontal = raw->right
            ? m_Input.horizontal | INPUT_RIGHT
            : m_Input.horizontal & (uint8_t)~INPUT_RIGHT;
    }
    if (raw->shot != previous->shot) {
        m_Input.shot = raw->shot;
    }
    if (raw->strike != previous->strike) {
        m_Input.strike = raw->strike;
    }
    if (raw->cancel && !previous->cancel) {
        m_Input.paused = !m_Input.paused;
    }
    if (raw->ok != previous->ok) {
        m_Input.ok = raw->ok;
    }
    previous->up = raw->up;
    previous->down = raw->down;
    previous->left = raw->left;
    previous->right = raw->right;
    previous->shot = raw->shot;
    previous->strike = raw->strike;
    previous->cancel = raw->cancel;
    previous->ok = raw->ok;
}

static void M_ResetRepeat(void)
{
    m_Input.previous = (INPUT_SAMPLE) {
        .memory_enter = m_Input.previous.memory_enter,
        .memory_leave = m_Input.previous.memory_leave,
    };
    m_Input.shot_presses = 0;
    m_Input.strike_presses = 0;
    m_Input.bomb = false;
}

void Input_Clear(void)
{
    memset(&m_Input, 0, sizeof(m_Input));
}

void Input_ClearGame(void)
{
    const INPUT_SAMPLE previous = m_Input.previous;
    const int16_t bomb_frame = m_Input.bomb_frame;
    memset(&m_Input, 0, sizeof(m_Input));
    m_Input.previous = previous;
    m_Input.bomb_frame = bomb_frame;
    M_ResetRepeat();
}

void Input_ClearMenu(void)
{
    m_Input.horizontal = INPUT_NONE;
    m_Input.shot = false;
    m_Input.ok = false;
}

void Input_Consume(const INPUT_PRESS press)
{
    switch (press) {
    case INPUT_PRESS_UP:
        m_Input.up = false;
        break;
    case INPUT_PRESS_DOWN:
        m_Input.down = false;
        break;
    case INPUT_PRESS_HORIZONTAL:
        m_Input.horizontal = INPUT_NONE;
        break;
    case INPUT_PRESS_SHOT:
        m_Input.shot = false;
        break;
    case INPUT_PRESS_STRIKE:
        m_Input.strike = false;
        break;
    case INPUT_PRESS_OK:
        m_Input.ok = false;
        break;
    case INPUT_PRESS_PAUSE:
        m_Input.paused = false;
        break;
    case INPUT_PRESS_BOMB:
        m_Input.bomb = false;
        break;
    }
}

void Input_HoldConfirm(void)
{
    m_Input.shot = true;
    m_Input.ok = true;
}

void Input_AdvanceBombFrame(void)
{
    m_Input.bomb_frame = Math16_Wrap(m_Input.bomb_frame + 1);
}

void Input_DisableBomb(const int16_t frames)
{
    m_Input.bomb_frame = frames;
}

void Input_ResetBombWindow(void)
{
    m_Input.bomb_frame = INPUT_BOMB_WINDOW;
}

uint16_t Input_Sense(const INPUT_SAMPLE *const sample)
{
    uint16_t keys = 0;
    keys |= sample->up || sample->keypad_up ? GAME_KEY_UP : 0;
    keys |= sample->down || sample->keypad_down ? GAME_KEY_DOWN : 0;
    keys |= sample->left || sample->keypad_left ? GAME_KEY_LEFT : 0;
    keys |= sample->right || sample->keypad_right ? GAME_KEY_RIGHT : 0;
    keys |= sample->shot ? GAME_KEY_SHOT : 0;
    keys |= sample->cancel ? GAME_KEY_CANCEL : 0;
    keys |= sample->ok ? GAME_KEY_OK : 0;
    return keys;
}

bool Input_IntroPressed(void)
{
    return m_IntroPressed;
}

void Input_ClearIntro(void)
{
    m_IntroPressed = false;
}

void Input_LatchIntro(
    const INPUT_SAMPLE *const raw, const INPUT_BINDING *const key_press)
{
    if (raw->shot || raw->strike || raw->ok || raw->cancel) {
        m_IntroPressed = true;
    }
    if (key_press == nullptr || key_press->device != INPUT_DEVICE_KEYBOARD
        || key_press->count == 0 || key_press->count > INPUT_CHORD_MAX) {
        return;
    }
    const uint16_t trigger = key_press->codes[key_press->count - 1];
    if (trigger != 0 && trigger < 256
        && (trigger < KEY_LEFT_MODIFIERS
            || trigger >= KEY_RIGHT_MODIFIERS + KEY_MODIFIER_COUNT)
        && trigger != 0x39 && trigger != 0x47 && trigger != 0x53) {
        m_IntroPressed = true;
    }
}

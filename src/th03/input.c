#include "th03/input.h"

#include <string.h>

static const INPUT_ACTION m_Actions[] = {
    INPUT_BUTTON(INPUT_SAMPLE, up, "up", nullptr, nullptr),
    INPUT_BUTTON(INPUT_SAMPLE, down, "down", nullptr, nullptr),
    INPUT_BUTTON(INPUT_SAMPLE, left, "left", nullptr, nullptr),
    INPUT_BUTTON(INPUT_SAMPLE, right, "right", nullptr, nullptr),
    INPUT_BUTTON(INPUT_SAMPLE, alt_shot, "space", nullptr, nullptr),
    INPUT_BUTTON(INPUT_SAMPLE, cancel, "escape", "back", nullptr),
    INPUT_BUTTON(INPUT_SAMPLE, ok, "return, keypad_enter", "start", nullptr),
    INPUT_BUTTON(INPUT_SAMPLE, quit, "q", nullptr, nullptr),
    INPUT_BUTTON(INPUT_SAMPLE, shot, "z", "south", "joy_button_0"),
    INPUT_BUTTON(INPUT_SAMPLE, bomb, "x", "east", "joy_button_1"),
    INPUT_BUTTON(INPUT_SAMPLE, p1_up, "t", nullptr, nullptr),
    INPUT_BUTTON(INPUT_SAMPLE, p1_down, "b", nullptr, nullptr),
    INPUT_BUTTON(INPUT_SAMPLE, p1_left, "f", nullptr, nullptr),
    INPUT_BUTTON(INPUT_SAMPLE, p1_right, "h", nullptr, nullptr),
    INPUT_BUTTON(INPUT_SAMPLE, p1_up_left, "r", nullptr, nullptr),
    INPUT_BUTTON(INPUT_SAMPLE, p1_up_right, "y", nullptr, nullptr),
    INPUT_BUTTON(INPUT_SAMPLE, p1_down_left, "v", nullptr, nullptr),
    INPUT_BUTTON(INPUT_SAMPLE, p1_down_right, "n", nullptr, nullptr),
    INPUT_BUTTON(INPUT_SAMPLE, p2_up, "keypad_8", nullptr, nullptr),
    INPUT_BUTTON(INPUT_SAMPLE, p2_down, "keypad_2", nullptr, nullptr),
    INPUT_BUTTON(INPUT_SAMPLE, p2_left, "keypad_4", nullptr, nullptr),
    INPUT_BUTTON(INPUT_SAMPLE, p2_right, "keypad_6", nullptr, nullptr),
    INPUT_BUTTON(INPUT_SAMPLE, p2_up_left, "keypad_7", nullptr, nullptr),
    INPUT_BUTTON(INPUT_SAMPLE, p2_up_right, "keypad_9", nullptr, nullptr),
    INPUT_BUTTON(INPUT_SAMPLE, p2_down_left, "keypad_1", nullptr, nullptr),
    INPUT_BUTTON(INPUT_SAMPLE, p2_down_right, "keypad_3", nullptr, nullptr),
    INPUT_BUTTON(INPUT_SAMPLE, p2_shot, "left", nullptr, nullptr),
    INPUT_BUTTON(INPUT_SAMPLE, p2_bomb, "right", nullptr, nullptr),
    INPUT_BUTTON(
        INPUT_SAMPLE, pad_up, nullptr, "dpad_up, left_stick_up",
        "joy_hat_up, joy_axis_1-"),
    INPUT_BUTTON(
        INPUT_SAMPLE, pad_down, nullptr, "dpad_down, left_stick_down",
        "joy_hat_down, joy_axis_1+"),
    INPUT_BUTTON(
        INPUT_SAMPLE, pad_left, nullptr, "dpad_left, left_stick_left",
        "joy_hat_left, joy_axis_0-"),
    INPUT_BUTTON(
        INPUT_SAMPLE, pad_right, nullptr, "dpad_right, left_stick_right",
        "joy_hat_right, joy_axis_0+"),
};

static const INPUT_CLOCK_FIELD m_Clocks[] = {
    INPUT_CLOCK(INPUT_SAMPLE, frame_microseconds, INPUT_CLOCK_FRAME),
    INPUT_CLOCK(INPUT_SAMPLE, origin_microseconds, INPUT_CLOCK_HOST_ORIGIN),
};

static INPUT_FRAME m_Input;
const INPUT_FRAME *const g_Input = &m_Input;

static INPUT_FRAME m_Kept;
const INPUT_FRAME *const g_InputKept = &m_Kept;

static INPUT_SAMPLE m_Samples[2];

const INPUT_SAMPLE *const g_InputSamples = m_Samples;

const INPUT_SCHEMA g_InputSchema =
    INPUT_SCHEMA_WITH_CLOCKS_OF(INPUT_SAMPLE, m_Actions, m_Clocks, 2);

static uint16_t M_Pad(const INPUT_SAMPLE *const sample)
{
    return (sample->pad_up ? GAME_KEY_UP : 0)
        | (sample->pad_down ? GAME_KEY_DOWN : 0)
        | (sample->pad_left ? GAME_KEY_LEFT : 0)
        | (sample->pad_right ? GAME_KEY_RIGHT : 0);
}

// Returns Player 2's keypad directions, which the single group shares.
static uint16_t M_Keypad(const INPUT_SAMPLE *const sample)
{
    return (sample->p2_up ? GAME_KEY_UP : 0)
        | (sample->p2_down ? GAME_KEY_DOWN : 0)
        | (sample->p2_left ? GAME_KEY_LEFT : 0)
        | (sample->p2_right ? GAME_KEY_RIGHT : 0)
        | (sample->p2_up_left ? GAME_KEY_UP_LEFT : 0)
        | (sample->p2_up_right ? GAME_KEY_UP_RIGHT : 0)
        | (sample->p2_down_left ? GAME_KEY_DOWN_LEFT : 0)
        | (sample->p2_down_right ? GAME_KEY_DOWN_RIGHT : 0);
}

uint16_t Input_Sense(const INPUT_SAMPLE *const sample)
{
    return M_Keypad(sample) | (sample->shot ? GAME_KEY_SHOT : 0)
        | (sample->bomb ? GAME_KEY_BOMB : 0) | (sample->up ? GAME_KEY_UP : 0)
        | (sample->down ? GAME_KEY_DOWN : 0)
        | (sample->left ? GAME_KEY_LEFT : 0)
        | (sample->right ? GAME_KEY_RIGHT : 0)
        | (sample->alt_shot ? GAME_KEY_SHOT : 0)
        | (sample->cancel ? GAME_KEY_CANCEL : 0)
        | (sample->ok ? GAME_KEY_OK : 0) | (sample->quit ? GAME_KEY_QUIT : 0);
}

void Input_Store(const INPUT_SAMPLE samples[2])
{
    memcpy(m_Samples, samples, sizeof(m_Samples));
    const INPUT_SAMPLE *const first = &samples[0];
    const INPUT_SAMPLE *const second = &samples[1];
    const uint16_t p1 = (first->p1_up ? GAME_KEY_UP : 0)
        | (first->p1_down ? GAME_KEY_DOWN : 0)
        | (first->p1_left ? GAME_KEY_LEFT : 0)
        | (first->p1_right ? GAME_KEY_RIGHT : 0)
        | (first->p1_up_left ? GAME_KEY_UP_LEFT : 0)
        | (first->p1_up_right ? GAME_KEY_UP_RIGHT : 0)
        | (first->p1_down_left ? GAME_KEY_DOWN_LEFT : 0)
        | (first->p1_down_right ? GAME_KEY_DOWN_RIGHT : 0)
        | (first->shot ? GAME_KEY_SHOT : 0) | (first->bomb ? GAME_KEY_BOMB : 0)
        | M_Pad(first);
    const uint16_t keypad = M_Keypad(first);
    const uint16_t single = Input_Sense(first);
    const uint16_t p2 = keypad | M_Pad(second)
        | (first->p2_shot || second->shot ? GAME_KEY_SHOT : 0)
        | (first->p2_bomb || second->bomb ? GAME_KEY_BOMB : 0);
    m_Input.single = single;
    m_Input.players[0] = p1;
    m_Input.players[1] = p2;
}

bool Input_HasLogoKey(const INPUT_SAMPLE *const sample)
{
    return sample->up || sample->down || sample->left || sample->right
        || sample->alt_shot || sample->cancel || sample->ok || sample->quit
        || sample->shot || sample->bomb || sample->p1_up || sample->p1_down
        || sample->p1_left || sample->p1_right || sample->p1_up_left
        || sample->p1_up_right || sample->p1_down_left || sample->p1_down_right
        || sample->p2_shot || sample->p2_bomb || sample->pad_up
        || sample->pad_down || sample->pad_left || sample->pad_right;
}

void Input_Keep(const INPUT_FRAME *const frame, const bool interface_input)
{
    m_Kept = *frame;
    if (interface_input) {
        m_Kept.single |= frame->players[0];
    }
}

void Input_Clear(void)
{
    memset(&m_Kept, 0, sizeof(m_Kept));
}

void Input_ClearSingle(void)
{
    m_Kept.single = 0;
}

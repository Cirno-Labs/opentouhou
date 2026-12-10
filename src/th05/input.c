#include "th05/input.h"

#include "th05/wait.h"

#include <string.h>

static INPUT_FRAME m_Latch;
static INPUT_SAMPLE m_Sample;

const INPUT_FRAME *const g_Input = &m_Latch;
const INPUT_SAMPLE *const g_InputSample = &m_Sample;

static const INPUT_ACTION m_Actions[] = {
    INPUT_BUTTON(INPUT_SAMPLE, up, "up, keypad_8", nullptr, nullptr),
    INPUT_BUTTON(INPUT_SAMPLE, down, "down, keypad_2", nullptr, nullptr),
    INPUT_BUTTON(INPUT_SAMPLE, left, "left, keypad_4", nullptr, nullptr),
    INPUT_BUTTON(INPUT_SAMPLE, right, "right, keypad_6", nullptr, nullptr),
    INPUT_BUTTON(INPUT_SAMPLE, up_left, "keypad_7", nullptr, nullptr),
    INPUT_BUTTON(INPUT_SAMPLE, up_right, "keypad_9", nullptr, nullptr),
    INPUT_BUTTON(INPUT_SAMPLE, down_left, "keypad_1", nullptr, nullptr),
    INPUT_BUTTON(INPUT_SAMPLE, down_right, "keypad_3", nullptr, nullptr),
    INPUT_BUTTON(INPUT_SAMPLE, shot, "z", "south", "joy_button_0"),
    INPUT_BUTTON(INPUT_SAMPLE, space, "space", nullptr, nullptr),
    INPUT_BUTTON(INPUT_SAMPLE, bomb, "x", "east", "joy_button_1"),
    INPUT_BUTTON(INPUT_SAMPLE, cancel, "escape", "back", nullptr),
    INPUT_BUTTON(INPUT_SAMPLE, ok, "return, keypad_enter", "start", nullptr),
    INPUT_BUTTON(INPUT_SAMPLE, q, "q", nullptr, nullptr),
    INPUT_BUTTON(INPUT_SAMPLE, focus, "shift", "left_shoulder", "joy_button_2"),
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
    INPUT_CLOCK(INPUT_SAMPLE, scanout_microseconds, INPUT_CLOCK_FRAME),
};

const INPUT_SCHEMA g_InputSchema =
    INPUT_SCHEMA_WITH_CLOCKS_OF(INPUT_SAMPLE, m_Actions, m_Clocks, 1);

uint16_t Input_Sense(const INPUT_SAMPLE *const sample)
{
    return (sample->up || sample->pad_up ? GAME_KEY_UP : 0)
        | (sample->down || sample->pad_down ? GAME_KEY_DOWN : 0)
        | (sample->left || sample->pad_left ? GAME_KEY_LEFT : 0)
        | (sample->right || sample->pad_right ? GAME_KEY_RIGHT : 0)
        | (sample->up_left ? GAME_KEY_UP_LEFT : 0)
        | (sample->up_right ? GAME_KEY_UP_RIGHT : 0)
        | (sample->down_left ? GAME_KEY_DOWN_LEFT : 0)
        | (sample->down_right ? GAME_KEY_DOWN_RIGHT : 0)
        | (sample->shot || sample->space ? GAME_KEY_SHOT : 0)
        | (sample->bomb ? GAME_KEY_BOMB : 0)
        | (sample->cancel ? GAME_KEY_CANCEL : 0)
        | (sample->ok ? GAME_KEY_OK : 0) | (sample->q ? GAME_KEY_QUIT : 0);
}

void Input_Store(const INPUT_SAMPLE *const sample)
{
    m_Sample = *sample;
}

void Input_KeepSample(const INPUT_SAMPLE *const sample)
{
    m_Latch.actions = Input_Sense(sample);
    m_Latch.focus = sample->focus;
}

void Input_Accumulate(const INPUT_SAMPLE *const sample)
{
    m_Latch.actions |= Input_Sense(sample);
    m_Latch.focus = sample->focus;
}

void Input_Keep(const INPUT_FRAME *const frame)
{
    m_Latch = *frame;
}

void Input_Clear(void)
{
    memset(&m_Latch, 0, sizeof(m_Latch));
}

void Input_BeginKeyFrames(
    INPUT_KEY_WAIT *const wait, const INPUT_SAMPLE *const sample)
{
    memset(wait, 0, sizeof(*wait));
    wait->frame_sample = *sample;
    wait->previous_sample = *sample;
    Wait_BeginEdge(&wait->frame_edge);
}

void Input_TrackKeyFrame(
    INPUT_KEY_WAIT *const wait, const INPUT_SAMPLE *const sample)
{
    if (sample->frame_microseconds == wait->frame_sample.frame_microseconds) {
        return;
    }
    wait->previous_sample = wait->frame_sample;
    wait->frame_sample = *sample;
    wait->frame_sensed = false;
    Wait_BeginEdge(&wait->frame_edge);
}

void Input_StartKeyWait(INPUT_KEY_WAIT *const wait, const bool released)
{
    wait->pressing = released;
    if (released) {
        Wait_BeginEdge(&wait->edge);
    }
}

bool Input_StepKeyWait(
    INPUT_KEY_WAIT *const wait, const INPUT_SAMPLE *const sample,
    const bool sensed_frame)
{
    if (wait->pressing) {
        if (!Wait_EdgeReady(&wait->edge)) {
            return false;
        }
        Input_KeepSample(sample);
        wait->frame_sensed = true;
        if (m_Latch.actions != 0) {
            return true;
        }
    } else {
        const bool sensed = sensed_frame && wait->frame_sensed;
        const bool synced = sensed || Wait_EdgeReady(&wait->frame_edge);
        Input_KeepSample(synced ? sample : &wait->previous_sample);
        if (m_Latch.actions != 0) {
            return false;
        }
        wait->pressing = true;
    }
    Wait_BeginEdge(&wait->edge);
    return false;
}

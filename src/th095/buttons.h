#pragma once

#include "core/input.h"

#include <stdint.h>

// Lists th095's actions: each button with its bit in the button word, then
// the stick, with their default bindings on the keyboard, a gamepad and a
// joystick.

// photo takes a photo; aim, while held, keeps the camera aiming. focus is the
// keyboard's second aim key: it sets aim's bit as well as its own, which
// nothing reads. pick shows the rates on the scene select and picks the best
// shot on the result screen; lock locks a scene's best shot. snapshot is the
// original's screenshot button, which replays record; the host's hotkey
// saves the screen. A pad has no focus, and skips with aim's button.
// clang-format off
#define BUTTONS_ACTIONS(BUTTON, STICK)                                                                                                   \
    BUTTON(aim,          0x1,    "x",                                   "east",                         "joy_button_1")               \
    BUTTON(photo,        0x2,    "z",                                   "south",                        "joy_button_0")               \
    BUTTON(focus,        0x4,    "left_shift, right_shift",             nullptr,                        nullptr)                      \
    BUTTON(menu,         0x8,    "escape",                              "start",                        "joy_button_2")               \
    BUTTON(up,           0x10,   "up, keypad_8, keypad_7, keypad_9",    "dpad_up, left_stick_up",       "joy_hat_up, joy_axis_1-")    \
    BUTTON(down,         0x20,   "down, keypad_2, keypad_1, keypad_3",  "dpad_down, left_stick_down",   "joy_hat_down, joy_axis_1+")  \
    BUTTON(left,         0x40,   "left, keypad_4, keypad_7, keypad_1",  "dpad_left, left_stick_left",   "joy_hat_left, joy_axis_0-")  \
    BUTTON(right,        0x80,   "right, keypad_6, keypad_9, keypad_3", "dpad_right, left_stick_right", "joy_hat_right, joy_axis_0+") \
    BUTTON(skip,         0x100,  "left_ctrl, right_ctrl",               "east",                         "joy_button_1")               \
    BUTTON(quit,         0x200,  "q",                                   nullptr,                        nullptr)                      \
    BUTTON(pick,         0x400,  "s",                                   nullptr,                        nullptr)                      \
    BUTTON(snapshot,     0x800,  "home, p",                             nullptr,                        nullptr)                      \
    BUTTON(confirm,      0x1000, "return",                              nullptr,                        nullptr)                      \
    BUTTON(lock,         0x8000, "l",                                   nullptr,                        nullptr)                      \
    STICK(move,                                                         "left_stick",                   "joy_axis_0, joy_axis_1")
// clang-format on

typedef struct {
#define M_BUTTON_FIELD(field_, ...) bool field_;
#define M_STICK_FIELD(field_, ...)                                             \
    float field_##_x;                                                          \
    float field_##_y;
    BUTTONS_ACTIONS(M_BUTTON_FIELD, M_STICK_FIELD)
#undef M_BUTTON_FIELD
#undef M_STICK_FIELD
} BUTTONS_SAMPLE;

// The index of each action in the input schema, for Host_GetBindings.
typedef enum {
#define M_ACTION_INDEX(field_, ...) BUTTONS_ACTION_##field_,
    BUTTONS_ACTIONS(M_ACTION_INDEX, M_ACTION_INDEX)
#undef M_ACTION_INDEX
} BUTTONS_ACTION;

// Holds each button's bit in the button word, and the masks that menus
// share: ok confirms a choice, cancel backs out and any is every button.
typedef enum {
#define M_BUTTON_MASK(field_, mask_, ...) BUTTONS_MASK_##field_ = mask_,
#define M_STICK_MASK(...)
    BUTTONS_ACTIONS(M_BUTTON_MASK, M_STICK_MASK)
#undef M_BUTTON_MASK
#undef M_STICK_MASK
        BUTTONS_MASK_ok = BUTTONS_MASK_photo | BUTTONS_MASK_confirm,
    BUTTONS_MASK_cancel = BUTTONS_MASK_aim | BUTTONS_MASK_menu,
    BUTTONS_MASK_any = 0xffff,
} BUTTONS_MASK;

extern const INPUT_SCHEMA g_InputSchema;

// Holds the buttons of the current calc, derived from the raw input.
typedef struct {
    uint16_t word;
    uint16_t previous_word;
    // Holds the buttons that went down this calc, and those that came up.
    uint16_t pressed;
    uint16_t released;
    // Holds the buttons whose hold repeats this calc: on the 26th calc
    // held, and every 8 calcs after.
    uint16_t repeated;
    // Counts the calcs that each bit of word has been held.
    uint16_t held_frames[16];
} BUTTONS;

extern const BUTTONS *const g_Buttons;

// Holds the buttons that Aya and her camera act on, which the replay sets
// each calc from the live buttons or from the recording.
extern const BUTTONS *const g_PlayButtons;

// Stores the sample the host read for this tick, from Game_Tick. The
// scene's calc later turns it into buttons with Buttons_Update.
void Buttons_Latch(const BUTTONS_SAMPLE *input);

// Reads the latched sample into the word, then steps the held counts,
// repeats, and pressed and released buttons.
void Buttons_Update(void);

// Takes the live buttons as the play buttons, and steps them as
// Buttons_Update steps the live ones, as recording does.
void Buttons_TakeLive(void);

// Sets the play buttons to a recorded calc's, as playback does.
void Buttons_Play(uint16_t word, uint16_t pressed, uint16_t released);

// Zeroes the play buttons, as a replay starts.
void Buttons_ClearPlay(void);

// Returns whether a button of mask went down this calc.
bool Buttons_IsPressed(uint16_t mask);

// Returns whether a button of mask went down this calc, or its hold
// repeats.
bool Buttons_IsRepeated(uint16_t mask);

// Converts to and from the button word that replays store. focus sets aim's
// bit too, so a decoded focus also holds aim.
uint16_t Buttons_EncodeWord(const BUTTONS_SAMPLE *input);
BUTTONS_SAMPLE Buttons_DecodeWord(uint16_t word);

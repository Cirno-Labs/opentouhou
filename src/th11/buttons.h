#pragma once

#include "core/input.h"

#include <stdint.h>

// Reads the host's input into the live buttons, and keeps the play
// buttons that gameplay acts on, which replays record and play back.

// Lists th11's actions: each button with its bit in the button word, then
// the stick, with their default bindings on the keyboard, a gamepad and a
// joystick. Replays record the low 16 bits of the word.

// clang-format off
#define BUTTONS_ACTIONS(BUTTON, STICK)                                                                                                   \
    BUTTON(shoot,             0x1,      "z",                                   "south",                        "joy_button_0")               \
    BUTTON(bomb,              0x2,      "x",                                   "east",                         "joy_button_1")               \
    BUTTON(focus,             0x8,      "left_shift, right_shift",             "west",                         "joy_button_2")               \
    BUTTON(menu,              0x100,    "escape",                              "start",                        "joy_button_3")               \
    BUTTON(up,                0x10,     "up, keypad_8, keypad_7, keypad_9",    "dpad_up, left_stick_up",       "joy_hat_up, joy_axis_1-")    \
    BUTTON(down,              0x20,     "down, keypad_2, keypad_1, keypad_3",  "dpad_down, left_stick_down",   "joy_hat_down, joy_axis_1+")  \
    BUTTON(left,              0x40,     "left, keypad_4, keypad_7, keypad_1",  "dpad_left, left_stick_left",   "joy_hat_left, joy_axis_0-")  \
    BUTTON(right,             0x80,     "right, keypad_6, keypad_9, keypad_3", "dpad_right, left_stick_right", "joy_hat_right, joy_axis_0+") \
    BUTTON(skip,              0x200,    "left_ctrl, right_ctrl",               "north",                        "joy_button_4")               \
    BUTTON(quit,              0x10000,  "q",                                   nullptr,                        nullptr)                      \
    BUTTON(unlock_end,        0x20000,  "s",                                   nullptr,                        nullptr)                      \
    BUTTON(snapshot,          0x40000,  "home, p",                             nullptr,                        nullptr)                      \
    BUTTON(confirm,           0x80000,  "return",                              nullptr,                        nullptr)                      \
    BUTTON(cheat,             0x100000, "d",                                   nullptr,                        nullptr)                      \
    BUTTON(retry,             0x200000, "r",                                   nullptr,                        nullptr)                      \
    BUTTON(cycle_window_size, 0x800000, "f10",                                 nullptr,                        nullptr)                      \
    STICK(move,                                                               "left_stick",                   "joy_axis_0, joy_axis_1")
// clang-format on

// Lists the digit keys that the practice select reads from the keyboard as
// they are, outside the button word: each with its bit in the replay
// harness's script word and its key. They follow the actions in the input
// schema.
// clang-format off
#define BUTTONS_DIGITS(DIGIT)     \
    DIGIT(digit_1, 0x400000,   1) \
    DIGIT(digit_2, 0x1000000,  2) \
    DIGIT(digit_3, 0x2000000,  3) \
    DIGIT(digit_4, 0x4000000,  4) \
    DIGIT(digit_5, 0x8000000,  5) \
    DIGIT(digit_6, 0x10000000, 6) \
    DIGIT(digit_7, 0x20000000, 7) \
    DIGIT(digit_8, 0x40000000, 8) \
    DIGIT(digit_9, 0x80000000, 9)
// clang-format on

// Holds what the host read for one tick.
typedef struct {
    // Holds the time the tick's frame began, in microseconds.
    uint64_t frame_microseconds;
    // Holds the host clock's origin, in microseconds.
    uint64_t origin_microseconds;
#define M_BUTTON_FIELD(field_, ...) bool field_;
#define M_STICK_FIELD(field_, ...)                                             \
    float field_##_x;                                                          \
    float field_##_y;
    BUTTONS_ACTIONS(M_BUTTON_FIELD, M_STICK_FIELD)
    BUTTONS_DIGITS(M_BUTTON_FIELD)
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
typedef enum : uint32_t {
#define M_BUTTON_MASK(field_, mask_, ...) BUTTONS_MASK_##field_ = mask_,
#define M_STICK_MASK(...)
    BUTTONS_ACTIONS(M_BUTTON_MASK, M_STICK_MASK)
#undef M_BUTTON_MASK
#undef M_STICK_MASK
        BUTTONS_MASK_ok = BUTTONS_MASK_shoot | BUTTONS_MASK_confirm,
    // Set in the play buttons when shoot and focus go down within five
    // calculations of each other, or while focus is held with auto focus.
    BUTTONS_MASK_cycle_mode = 0x400,
    BUTTONS_MASK_cancel = BUTTONS_MASK_bomb | BUTTONS_MASK_menu,
    // Holds the buttons that gameplay acts on and replays record.
    BUTTONS_MASK_play = 0xffff,
    // Holds the buttons that keep the title from idling into a demo and
    // that end a demo.
    BUTTONS_MASK_wake = BUTTONS_MASK_shoot | BUTTONS_MASK_bomb
        | BUTTONS_MASK_menu | BUTTONS_MASK_quit | BUTTONS_MASK_unlock_end
        | BUTTONS_MASK_confirm,
    BUTTONS_MASK_any = 0xffffffffu,
} BUTTONS_MASK;

extern const INPUT_SCHEMA g_InputSchema;

typedef struct {
    uint32_t word;
    uint32_t previous_word;
    uint32_t pressed;
    uint32_t released;
    // Holds the buttons whose hold repeats this calculation.
    uint32_t repeated;
    // Holds the buttons held for 8 calculations or more.
    uint32_t held;
    // Counts the calculations each bit of the word has been held.
    uint32_t held_frames[32];
} BUTTONS;

// Holds the buttons of the current calculation, from the host's input.
extern const BUTTONS *const g_Buttons;

// Holds the buttons that gameplay acts on, which the replay sets each
// calculation.
extern const BUTTONS *const g_PlayButtons;

// Stores the sample the host read for this tick, from Game_Tick.
void Buttons_Latch(const BUTTONS_SAMPLE *input);

// Stores the keyboard press the host gave this tick, for the screens that
// read keys outside the bindings. nullptr, or a press of another device,
// stores none.
void Buttons_LatchKeyPress(const INPUT_BINDING *key_press);

// Returns the keyboard code of the latched key press, its chord's trigger,
// or 0 when this tick has none.
uint16_t Buttons_GetKeyPress(void);

// Reads the latched sample into the word, then steps the held counts,
// repeats, and pressed and released buttons.
void Buttons_Update(void);

// Takes the live buttons of BUTTONS_MASK_play as the play buttons, sets
// BUTTONS_MASK_cycle_mode in them, and steps them as Buttons_Update steps
// the live ones. With auto_focus, holding shoot for 8 calculations also
// holds focus.
void Buttons_TakeLive(bool auto_focus);

// Sets the play buttons to a recorded calculation's three words, as
// playback does, without stepping the held counts.
void Buttons_Play(uint16_t word, uint16_t pressed, uint16_t released);

// Zeroes the three words of the play buttons and keeps their held counts.
void Buttons_ClearPlayFrame(void);

// Zeroes the play buttons and the auto focus count, as a replay starts.
void Buttons_ClearPlay(void);

// Returns whether a button of mask went down this calculation.
bool Buttons_IsPressed(uint32_t mask);

// Returns whether a button of mask went down this calculation, or its
// hold repeats.
bool Buttons_IsRepeated(uint32_t mask);

// Converts to and from the button word. Encoding leaves out the digits;
// decoding reads them from the replay harness's script word.
uint32_t Buttons_EncodeWord(const BUTTONS_SAMPLE *input);
BUTTONS_SAMPLE Buttons_DecodeWord(uint32_t word);

// Returns the lowest digit key, 1 to 9, that the latched sample holds, or 0
// when it holds none.
int32_t Buttons_GetDigit(void);

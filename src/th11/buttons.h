#pragma once

#include "core/input.h"

#include <stdint.h>

// Owns sampled physical input and the recorded gameplay input. Physical
// buttons use 32 bits; original replay frames store three 16-bit words.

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

// Samples held digits separately from the physical button word.
// clang-format off
#define BUTTONS_DIGITS(DIGIT) \
    DIGIT(digit_1, 0x00400000u, 1) \
    DIGIT(digit_2, 0x01000000u, 2) \
    DIGIT(digit_3, 0x02000000u, 3) \
    DIGIT(digit_4, 0x04000000u, 4) \
    DIGIT(digit_5, 0x08000000u, 5) \
    DIGIT(digit_6, 0x10000000u, 6) \
    DIGIT(digit_7, 0x20000000u, 7) \
    DIGIT(digit_8, 0x40000000u, 8) \
    DIGIT(digit_9, 0x80000000u, 9)
// clang-format on

typedef struct {
    uint64_t frame_microseconds;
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

typedef enum {
#define M_ACTION_INDEX(field_, ...) BUTTONS_ACTION_##field_,
    BUTTONS_ACTIONS(M_ACTION_INDEX, M_ACTION_INDEX)
#undef M_ACTION_INDEX
} BUTTONS_ACTION;

typedef enum : uint32_t {
#define M_BUTTON_MASK(field_, mask_, ...) BUTTONS_MASK_##field_ = mask_,
#define M_STICK_MASK(...)
    BUTTONS_ACTIONS(M_BUTTON_MASK, M_STICK_MASK)
#undef M_BUTTON_MASK
#undef M_STICK_MASK
        BUTTONS_MASK_ok = BUTTONS_MASK_shoot | BUTTONS_MASK_confirm,
    BUTTONS_MASK_cycle_mode = 0x400,
    BUTTONS_MASK_cancel = BUTTONS_MASK_bomb | BUTTONS_MASK_menu,
    BUTTONS_MASK_play = 0xffff,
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
    uint32_t repeated;
    uint32_t held;
    uint32_t held_frames[32];
} BUTTONS;

extern const BUTTONS *const g_Buttons;
extern const BUTTONS *const g_PlayButtons;

// Stores the host sample for the next Buttons_Update.
void Buttons_Latch(const BUTTONS_SAMPLE *input);

// Stores a keyboard chord's trigger, or clears it for nullptr or other devices.
void Buttons_LatchKeyPress(const INPUT_BINDING *key_press);

// Returns the stored keyboard trigger code, or 0 when none was supplied.
uint16_t Buttons_GetKeyPress(void);

// Derives physical edges, held masks and repeats from the latched sample.
void Buttons_Update(void);

// Samples the physical low word into gameplay input and derives its edges.
void Buttons_TakeLive(bool auto_focus);

// Installs the three words of one recorded frame without deriving edges.
void Buttons_Play(uint16_t word, uint16_t pressed, uint16_t released);

// Clears only the current three replay words, retaining counters and history.
void Buttons_ClearPlayFrame(void);

// Clears the recorded gameplay input and retained auto-focus hold.
void Buttons_ClearPlay(void);

// Returns whether any physical button of mask went down this tick.
bool Buttons_IsPressed(uint32_t mask);

// Includes a fresh press and the physical hold repeats.
bool Buttons_IsRepeated(uint32_t mask);

// Encodes physical actions, excluding the raw harness digit bits.
uint32_t Buttons_EncodeWord(const BUTTONS_SAMPLE *input);

// Decodes physical actions and raw harness digit bits into a sample.
BUTTONS_SAMPLE Buttons_DecodeWord(uint32_t word);

// Returns the lowest held digit 1..9, or 0.
int32_t Buttons_GetDigit(void);

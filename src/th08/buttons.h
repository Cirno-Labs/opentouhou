#pragma once

#include "core/input.h"

#include <stdint.h>

// Lists th08's actions: each button with its bit in the button word, then
// the stick, with their default bindings on the keyboard, a gamepad and a
// joystick.

// snapshot is the original's screenshot button, which replays record; the
// host's hotkey saves the screen. cheat enters the score screen's cheat
// sequence; retry restarts from the pause menu.
// clang-format off
#define BUTTONS_ACTIONS(BUTTON, STICK)                                                                                                   \
    BUTTON(shoot,        0x1,    "z",                                   "south",                        "joy_button_0")               \
    BUTTON(bomb,         0x2,    "x",                                   "east",                         "joy_button_1")               \
    BUTTON(focus,        0x4,    "left_shift, right_shift",             "west",                         "joy_button_2")               \
    BUTTON(menu,         0x8,    "escape",                              "start",                        "joy_button_4")               \
    BUTTON(up,           0x10,   "up, keypad_8, keypad_7, keypad_9",    "dpad_up, left_stick_up",       "joy_hat_up, joy_axis_1-")    \
    BUTTON(down,         0x20,   "down, keypad_2, keypad_1, keypad_3",  "dpad_down, left_stick_down",   "joy_hat_down, joy_axis_1+")  \
    BUTTON(left,         0x40,   "left, keypad_4, keypad_7, keypad_1",  "dpad_left, left_stick_left",   "joy_hat_left, joy_axis_0-")  \
    BUTTON(right,        0x80,   "right, keypad_6, keypad_9, keypad_3", "dpad_right, left_stick_right", "joy_hat_right, joy_axis_0+") \
    BUTTON(skip,         0x100,  "left_ctrl, right_ctrl",               "north",                        "joy_button_3")               \
    BUTTON(quit,         0x200,  "q",                                   nullptr,                        nullptr)                      \
    BUTTON(unlock_end,   0x400,  "s",                                   nullptr,                        nullptr)                      \
    BUTTON(snapshot,     0x800,  "home, p",                             nullptr,                        nullptr)                      \
    BUTTON(confirm,      0x1000, "return",                              nullptr,                        nullptr)                      \
    BUTTON(cheat,        0x2000, "d",                                   nullptr,                        nullptr)                      \
    BUTTON(retry,        0x4000, "r",                                   nullptr,                        nullptr)                      \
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
        BUTTONS_MASK_ok = BUTTONS_MASK_shoot | BUTTONS_MASK_confirm,
    BUTTONS_MASK_cancel = BUTTONS_MASK_bomb | BUTTONS_MASK_menu,
    BUTTONS_MASK_any = 0xffff,
} BUTTONS_MASK;

extern const INPUT_SCHEMA g_InputSchema;

// Holds a frame's buttons, as the original derives them from the raw
// input. Gameplay acts on play_word, which the replay sets from the live
// word or from the recording.
typedef struct {
    uint16_t word;
    uint16_t previous_word;
    uint16_t play_word;
    uint16_t previous_play_word;
    int32_t held_frames;
    bool repeat; // this calc repeats
    // Counts a pad's held shoot, for the focus that shoot_focuses gives.
    int32_t shot_held_frames;
} BUTTONS;

// Holds the buttons of the current calc.
extern const BUTTONS *const g_Buttons;

// Stores the sample the host read for this tick, from Game_Tick. The
// scene's calc later turns it into held and pressed buttons with
// Buttons_Update.
void Buttons_Latch(const BUTTONS_SAMPLE *input);

// Reads input into the word, then steps the repeat. With the shoot_focuses
// setting, a pad's held shoot also focuses, from the gamepad and joystick
// input of Host_GetDeviceInput.
void Buttons_Update(void);

// Adds the buttons of input to the word, without a new previous word or
// repeat, as the original does on the calc after one that slow mode drops.
// The shoot count steps as in Buttons_Update.
void Buttons_Merge(void);

// Sets the play word to word, and steps held_frames and repeat on it as
// Buttons_Update does on the live word, as replay playback does.
void Buttons_Play(uint16_t word);

// Moves the play word to the previous one and takes the live word as
// the play word.
void Buttons_TakeLive(void);

// Takes the play word as held the calc before as well.
void Buttons_HoldPlay(void);

// Zeroes the play word and the previous one, as a replay starts.
void Buttons_ClearPlay(void);

// Returns whether the masked word is nonzero and changed this calc.
bool Buttons_IsPressed(uint16_t mask);

// Returns whether Buttons_IsPressed holds for mask, or a bit of mask is
// down on a calc that repeats.
bool Buttons_IsRepeated(uint16_t mask);

// Clears the words and the repeat, as a scene switch does. held_frames
// and shot_held_frames stay.
void Buttons_Clear(void);

// Clears the buttons, then reads them calcs times, as the original's
// calcs that load a scene do. The last read is the new scene's first.
void Buttons_Load(int32_t calcs);

// Converts to and from the button word that replays store.
uint16_t Buttons_EncodeWord(const BUTTONS_SAMPLE *input);
BUTTONS_SAMPLE Buttons_DecodeWord(uint16_t word);

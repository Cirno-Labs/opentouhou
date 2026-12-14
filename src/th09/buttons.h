#pragma once

#include "th09/side.h"

#include "core/input.h"

#include <stdint.h>

// Lists th09's actions: each button with its bit in the button word, then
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
    BUTTON(menu,         0x8,    "escape",                              "start",                        "joy_button_3")               \
    BUTTON(up,           0x10,   "up, keypad_8, keypad_7, keypad_9",    "dpad_up, left_stick_up",       "joy_hat_up, joy_axis_1-")    \
    BUTTON(down,         0x20,   "down, keypad_2, keypad_1, keypad_3",  "dpad_down, left_stick_down",   "joy_hat_down, joy_axis_1+")  \
    BUTTON(left,         0x40,   "left, keypad_4, keypad_7, keypad_1",  "dpad_left, left_stick_left",   "joy_hat_left, joy_axis_0-")  \
    BUTTON(right,        0x80,   "right, keypad_6, keypad_9, keypad_3", "dpad_right, left_stick_right", "joy_hat_right, joy_axis_0+") \
    BUTTON(skip,         0x100,  "left_ctrl, right_ctrl",               "north",                        "joy_button_4")               \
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

// Holds the number of players whose samples the host reads, P1 and P2,
// each with the bindings of its own [input] sections. The keyboard's
// defaults go to P1 only.
#define BUTTONS_PLAYER_COUNT 2

extern const INPUT_SCHEMA g_InputSchema;

// Holds an input's buttons of the current calc, as the original derives
// them from the raw input.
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

// Holds the three inputs, by side: P1 and P2 read their players' samples,
// and SIDE_SHARED, the input that the menus read, reads both.
extern const BUTTONS *const g_Buttons;

// Holds the system input's buttons as the match reads them, the
// original's second set: the dialogue reads these, which a replay plays
// as it plays P1's and P2's, while the menus read g_Buttons[SIDE_SHARED].
extern const BUTTONS *const g_SystemMatchButtons;

// Stores the samples that the host read for this tick, one per player,
// from Game_Tick. Buttons_Update later turns them into buttons.
void Buttons_Latch(const BUTTONS_SAMPLE input[BUTTONS_PLAYER_COUNT]);

// Reads the latched samples of side into its word, then steps its held
// counts, repeats, and pressed and released buttons.
void Buttons_Update(SIDE_ID side);

// Starts or ends replay playback: while it plays, Buttons_Update leaves
// the match's buttons to Buttons_Play, and steps only the menus' system
// input.
void Buttons_SetPlaying(bool playing);

// Starts or ends a match in which P1 and P2 both read what both players
// hold, as the system input does: any match but one of two humans.
void Buttons_SetJoined(bool joined);

// Clears the buttons of side, P1 or P2, as the CPU does as it plays the
// side: its live word reads 0 until the next Buttons_Update.
void Buttons_Clear(SIDE_ID side);

// Steps the match's buttons of side on word in place of the players'
// input, as Buttons_Update steps them, as replay playback does.
void Buttons_Play(SIDE_ID side, uint16_t word);

// Returns the word that side's players hold in the samples latched for
// this tick, which Buttons_Update reads, also while a replay plays.
uint16_t Buttons_ReadLive(SIDE_ID side);

// Returns whether a button of mask went down on side this calc.
bool Buttons_IsPressed(SIDE_ID side, uint16_t mask);

// Returns whether a button of mask went down on side this calc, or its
// hold repeats.
bool Buttons_IsRepeated(SIDE_ID side, uint16_t mask);

// Converts to and from the button word that replays store.
uint16_t Buttons_EncodeWord(const BUTTONS_SAMPLE *input);
BUTTONS_SAMPLE Buttons_DecodeWord(uint16_t word);

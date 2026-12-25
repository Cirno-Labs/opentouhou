#pragma once

#include "th10/anm.h"
#include "th10/frame_timer.h"

#include "core/base/result.h"
#include "core/math/vec.h"

#include <stdint.h>

// Runs the spell card in play: its bonus, its capture, the ring around
// boss 0, the stage's spell background and the banner of its name, bonus
// and history.

#define SPELL_CARD_NAME_SIZE 0x80
#define SPELL_CARD_BONUS_DIGITS 8
// The captures in two digits, a slash, then the attempts in two.
#define SPELL_CARD_HISTORY_DIGITS 5
#define SPELL_CARD_BANNER_COUNT 3

typedef struct {
    bool active;
    bool capture; // the bonus is still to win
    bool dimmed; // the player stands under the banner, which fades
    bool bonus_frozen; // the bonus stops falling and a time-out keeps it
    int32_t card; // its index in the spell card history
    char name[SPELL_CARD_NAME_SIZE]; // in Shift-JIS
    // Falls from start_bonus from the fifth second on, to a tenth of it at
    // the end of the card's frames.
    int32_t bonus;
    int32_t start_bonus;
    int32_t frames; // the time limit of the card
    FRAME_TIMER timer; // counts the frames since the card started
    // The bar, the name and the bonus bar of the banner, from ascii.anm and
    // text.anm.
    ANM_ID banners[SPELL_CARD_BANNER_COUNT];
    ANM_ID ring; // around boss 0, from bullet.anm
    VEC3 ring_pos; // follows boss 0 by a 20th of the distance a frame
    // The stage's spell background and its caption, from the stage's enemy
    // ANM file.
    ANM_VM background;
    ANM_VM caption;
    // The digits of the bonus, the highest first, and of the history, from
    // front.anm.
    ANM_VM bonus_digits[SPELL_CARD_BONUS_DIGITS];
    ANM_VM history_digits[SPELL_CARD_HISTORY_DIGITS];
} SPELL_CARD;

extern const SPELL_CARD *const g_SpellCard;

// Clears g_SpellCard, and adds the update element (priority 22) and the
// draw elements of the background and caption (priority 14) and of the
// digits (priority 37).
RESULT SpellCard_Register(void);

// Removes the elements and lets the banner go.
void SpellCard_Remove(void);

// Starts spell card card named name, in Shift-JIS, with a time limit of
// frames, around boss 0. base is the card that the script names before
// its difficulty, for the engine config's name. Counts the attempt in
// the progress outside replays, shows the banner and plays its sound,
// starts the ring and the stage's spell background, and sets the bonus
// from g_Session's stage and faith. Boss 0 must be set.
void SpellCard_Start(
    int32_t card, int32_t base, const char *name, int32_t frames);

// Ends the active spell card, its banner and its ring, and shows the
// stage's objects again. A capture adds a tenth of the bonus to the score,
// shows the bonus caption, counts the capture in the progress outside
// replays and plays its sound; a lost card shows the failed caption.
void SpellCard_End(void);

// Loses the capture and the bonus, and hides the bonus digits but the
// third, from the second second of the card on: the player was hit or
// died. Runs whether a card is active or not.
void SpellCard_LoseCapture(void);

// Loses the capture like SpellCard_LoseCapture unless the bonus is frozen,
// as an interrupt runs on the boss's timer.
void SpellCard_TimeOut(void);

// Holds the bonus, and keeps it through a time-out, while frozen is set.
void SpellCard_FreezeBonus(bool frozen);

// Lets the ring around boss 0 go before the card ends.
void SpellCard_StopRing(void);

#pragma once

#include "th11/anm.h"
#include "th11/frame_timer.h"

#include "core/base/result.h"
#include "core/math/vec.h"

#include <stdint.h>

// Runs the spell card in play: its bonus, its capture, the ring around
// the boss, the stage's spell background and the banner of its name, bonus
// and history. Records each card's completion time in the replay.

#define SPELL_CARD_NAME_SIZE 64
#define SPELL_CARD_BANNER_COUNT 3
// Counts the completion times that one stage record holds.
#define SPELL_CARD_TIME_COUNT 21

typedef struct {
    bool active;
    // Keeps the bonus still to win.
    bool capture;
    // Fades the banner while the player stands under it.
    bool dimmed;
    // Stops the bonus from falling and keeps it through a time-out.
    bool bonus_frozen;
    // Marks the ring as removed before the card ends.
    bool ring_stopped;
    // Marks a bomb that ran in the card's first second; it loses no
    // capture and clears when the bomb ends.
    bool bomb_pending;
    // Marks clock_started as holding the time of the card's first drawn
    // frame.
    bool clock_set;
    // Holds the bar, the name and the bonus bar of the banner.
    ANM_ID banners[SPELL_CARD_BANNER_COUNT];
    // Follows the boss by a 20th of the distance a frame.
    ANM_ID ring;
    // Shows the stage's spell background, from the stage's enemy ANM file.
    ANM_VM background;
    // Shows the caption over the spell background.
    ANM_VM caption;
    // Counts the frames since the card started, at the game speed.
    FRAME_TIMER timer;
    // Holds the name in Shift-JIS.
    char name[SPELL_CARD_NAME_SIZE];
    // Holds the card's index in the spell card history.
    int32_t card;
    // Holds the bonus that a capture now pays. From the fifth second on, it
    // falls evenly to a tenth of start_bonus by the end of frames.
    int32_t bonus;
    // Holds the bonus at the card's start, kept below 100 million.
    int32_t start_bonus;
    // Holds the time limit of the card.
    int32_t frames;
    // Counts the updates since the card started, whatever the game speed.
    int32_t active_frames;
    // Holds active_frames of the card that ended last.
    int32_t completed_frames;
    // Holds the clock time, in seconds, of the card's first drawn frame.
    double clock_started;
    // Holds the index of the next completion time in the stage record.
    int32_t record_index;
    // Holds the last completion time as SpellTime_Encode writes it.
    int32_t record_code;
    // Holds the centre of the ring, in play area coordinates.
    VEC3 ring_pos;
    // Marks the elements as added to the chain. Completion times are
    // settled only then.
    bool registered;
} SPELL_CARD;

extern const SPELL_CARD *const g_SpellCard;

// Clears g_SpellCard and adds the update element (priority 22) and the
// draw element (priority 9), both disabled. The banner dims while
// player_pos is near the top. Reports failure when a common script is
// missing.
RESULT SpellCard_Register(const VEC3 *player_pos);

// Removes the elements and lets the banner go. Awards no bonus.
void SpellCard_Remove(void);

// Enables or pauses both elements.
void SpellCard_SetEnabled(bool enabled);

// Starts spell card card named name, in Shift-JIS, with a time limit of
// frames. The ring follows boss_pos until the card ends.
// base is the card that the script names, before its difficulty: the
// engine config's name for card falls back to the one for base.
void SpellCard_Start(
    int32_t card, int32_t base, const char *name, int32_t frames,
    const VEC3 *boss_pos);

// Ends the active spell card and awards its bonus if it is captured.
void SpellCard_End(void);

// Loses the capture and the bonus from the second second of the card on:
// the player was hit or died. Before that, a running bomb only marks
// bomb_pending.
void SpellCard_LoseCapture(void);

// Loses the capture like SpellCard_LoseCapture unless the bonus is frozen.
void SpellCard_TimeOut(void);

// Holds the bonus, and keeps it through a time-out, while frozen is set.
void SpellCard_FreezeBonus(bool frozen);

// Lets the ring around boss 0 go before the card ends.
void SpellCard_StopRing(void);

// Call at the start of a tick: reads that tick's clock, in seconds. After a
// card ends, writes its completion time to the recorded stage record, or reads
// it from the replayed one. Reports failure when the clock is not finite
// or the record is full or missing.
RESULT SpellCard_SettleTime(double frame_seconds);

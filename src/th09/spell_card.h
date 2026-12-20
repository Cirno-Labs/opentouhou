#pragma once

#include "th09/anm.h"
#include "th09/side.h"

#include "core/base/result.h"
#include "stg/timer.h"

#include <stdint.h>

// Runs the boss attacks that land on each side: the enemies that the
// other side's character sends from its ECL, and their banner. Each start
// holds both sides for a moment (g_Session->match.held).

#define SPELL_CARD_NAME_SIZE 0x80
// The levels and kind sprites of the banner.
#define SPELL_CARD_LEVEL_SPRITE_COUNT 5

// Names a boss attack by the gauge level that sends it. The boss runs
// until its enemy dies, the attacks below it for 192 frames.
typedef enum {
    SPELL_CARD_LEVEL_2 = 0,
    SPELL_CARD_LEVEL_3 = 1,
    SPELL_CARD_BOSS = 2,
    SPELL_CARD_LEVEL_COUNT,
} SPELL_CARD_LEVEL;

// Where a running attack's name stands: its start waits for its enemy to
// show it, at the next update.
typedef enum {
    SPELL_CARD_NAME_NONE = 0,
    SPELL_CARD_NAME_WAITING = 1,
    SPELL_CARD_NAME_DUE = 2,
} SPELL_CARD_NAME;

// One attack in its slot: the boss's, or the one of the levels below.
typedef struct {
    bool active;
    SPELL_CARD_LEVEL level;
    SPELL_CARD_NAME name;
} SPELL_CARD_SLOT;

// A side's boss attacks, and what its own player sent the other side.
typedef struct {
    // The name of the last attack started, from the sender's shot type,
    // and the engine config's name for it in UTF-8, or nullptr.
    char name[SPELL_CARD_NAME_SIZE];
    const char *config_name;
    // Counts from each start and each hold; past 30 the side's hold ends,
    // past 192 the attack below the boss.
    TIMER frames;
    SPELL_CARD_SLOT attack;
    SPELL_CARD_SLOT boss;
    ANM_VM banner;
    ANM_VM banner_name;
    // The sender's level in two digits, the kind, and their frames.
    ANM_VM levels[SPELL_CARD_LEVEL_SPRITE_COUNT];
    // What this side sent, for the round bonus: attacks below the boss,
    // bosses, and bosses sent while one ran on this side, which ends it.
    struct {
        int32_t attacks;
        int32_t bosses;
        int32_t counters;
    } sent;
} SPELL_CARD;

// The spell cards of SIDE_P1 and SIDE_P2.
extern const SPELL_CARD *const g_SpellCards;

// Clears side's spell card and adds its update element (priority 0x11 +
// side) and draw element (0x18 + side).
RESULT SpellCard_Register(SIDE_ID side);

// Removes side's two elements.
void SpellCard_Remove(SIDE_ID side);

// Starts the boss attack of level on side, sent by the other side's
// player: names it from that player's shot type, spawns subroutine level
// of the character ECL and shows the banner with the sender's level,
// which it then raises. A boss starts nothing while side has one; while
// the sender has one, it ends that boss. Tints both stages, shows the
// sender's attack faces and holds both sides until side's frames pass 30.
void SpellCard_Start(SIDE_ID side, SPELL_CARD_LEVEL level);

// Has the name that waits in side's slot below the boss, or in its boss
// slot, show at the next update. Returns whether one waited.
bool SpellCard_ShowName(SIDE_ID side, bool boss);

// Holds both sides until side's frames pass 30, ending the other side's
// hold, as a decided round does for its loser.
void SpellCard_Hold(SIDE_ID side);

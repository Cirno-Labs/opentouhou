#pragma once

#include "core/base/result.h"
#include "core/math/vec.h"

#include <stdint.h>

// Shows a scene's spell card banner and holds the clear color while the
// card's background covers the play area.

// The bytes of a card's name, as the script stores it.
#define SPELL_CARD_NAME_SIZE 0x30

typedef enum {
    SPELL_CARD_INACTIVE = 0,
    SPELL_CARD_ACTIVE = 1,
    SPELL_CARD_FINISHING = 2, // the banner leaves for 40 frames
} SPELL_CARD_STATE;

typedef struct {
    SPELL_CARD_STATE state;
    // The last card's name in CP932, kept after it ends until the scene
    // ends, for the comments of the photos.
    char name[SPELL_CARD_NAME_SIZE];
} SPELL_CARD;

extern const SPELL_CARD *const g_SpellCard;

// Clears the card and adds the update element (calc priority 16).
RESULT SpellCard_Register(void);

// Removes the element and the banner, and forgets the name.
void SpellCard_Remove(void);

// Starts a card named by the SPELL_CARD_NAME_SIZE bytes of encoded, each
// XORed with 0xaa, its banner placed on the screen at `at`. An active
// card goes first.
void SpellCard_Start(const uint8_t *encoded, VEC3 at);

// Lets the active card's banner leave, and starts the clears again.
void SpellCard_End(void);

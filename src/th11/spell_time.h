#pragma once

#include <stdint.h>

// Encodes the spell card completion times that replay stage records hold,
// checks them and decodes them for the HUD.

// Replaces an invalid time read from a replay. It decodes as 999.99.
#define SPELL_TIME_INVALID_CODE 0x06ae9c24

typedef struct {
    int32_t seconds;
    int32_t hundredths;
} SPELL_TIME;

// Encodes the two fields with wrapping 32-bit arithmetic.
int32_t SpellTime_Encode(int32_t seconds, int32_t hundredths);

// Returns whether code's check field matches its time fields.
bool SpellTime_IsValid(int32_t code);

// Decodes code, returning 999.99 when its checksum fails.
SPELL_TIME SpellTime_Decode(int32_t code);

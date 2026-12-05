#pragma once

// Keeps both BCD scores, combo totals and records, and the two story
// extends. Combo expiry and extends advance only on actual battle draws.

#include "th03/assets/loaders/fonts.h"
#include "th03/session.h"

// Resets scores and combos for a new battle, keeping player zero's story
// score. Round retries keep all score and combo state.
void Score_Begin(const SESSION *session);

// Copies the selected player's score into the session and clears the other.
void Score_Commit(SESSION *session, uint8_t player);

// Adds to the seven decimal low digits, carrying into the unclamped high byte.
void Score_Add(uint8_t player, uint16_t points);

// Adds a chain bonus when hits >= 2 and returns the current total. Keeps
// full-byte hit records but caps the displayed count at 99 and bonus at 65535.
uint16_t Score_AddCombo(uint8_t player, uint8_t hits, uint16_t bonus);

// Draws both scores and the credit digit, then grants at most one extend.
// Returns true to request sound 8. Run before the current draw's combos.
bool Score_Draw(SESSION *session, const TEXT_GLYPH gaiji[256]);

// Writes combo labels and points, advances the 80-draw timeout, and
// awards expired bonuses. Clears only label masks on the last draw,
// retaining text attributes and that draw's numeric points.
void Score_DrawCombos(const TEXT_GLYPH gaiji[256], uint16_t result_frame);

// Supplies the winner's maximum combo for result rewards.
uint8_t Score_GetComboRecord(uint8_t player);

// Stops story extends before final-stage result rewards are added.
void Score_DisableExtends(void);

// Returns the live score, including the unclamped high decimal digit.
uint32_t Score_GetValue(uint8_t player);

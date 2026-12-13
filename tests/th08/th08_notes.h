#pragma once

// Starts th08's translator notes for tests, with the engine config that
// lays the text out as nmlgc/base_tsa does and a notes region.

// Loads that engine config with the members more, such as
// "spell_names: {'1': 'Moon'}", or "" for none, and starts the notes with
// the built-in fonts. Call after the data is mounted.
void Th08Notes_Start(const char *more);

// Stops the notes and puts the original's engine config back.
void Th08Notes_Stop(void);

// Returns whether a translator note shows in a tick.
bool Th08Notes_Shows(void);

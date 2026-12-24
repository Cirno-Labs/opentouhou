#pragma once

// Gives a game's tests its text: g_Strings hold the defaults of the game's
// strings.h until a test loads a translation.

// Loads the game's text again: the defaults, with the [strings] of
// translation, unless nullptr, read as the only translation.txt.
void TestStrings_Load(const char *translation);

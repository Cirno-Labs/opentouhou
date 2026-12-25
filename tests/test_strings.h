#pragma once

#include "core/text/translation.h"

// Gives a game's tests its text: g_Strings hold the defaults of the game's
// strings.h until a test loads a translation.

// Loads the game's text again: the defaults, with strings, unless
// nullptr, read as the only strings.toml.
void TestStrings_Load(const char *strings);

// Reads text as the only file of a translation, at path among the
// translation's files, and returns the translation, for a test that
// applies it to a game's assets. Translation_Free releases it.
TRANSLATION *TestStrings_ReadFile(const char *path, const char *text);

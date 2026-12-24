#pragma once

#include "core/host.h"
#include "core/vfs/types.h"

// Gives a game's tests its text: the game's strings.txt, which the build
// embeds in each test, is loaded before the first case runs.

// Loads the game's text again, with text, unless nullptr, as a copy of
// strings.txt above the game's own.
void TestStrings_Load(const char *text);

// Mounts the game's strings.txt in files as the copy that the program
// carries, for a test that runs the program's init on its own files.
void TestStrings_Mount(VFS *files);

// Points host's get_files at files that hold only the program's copy of
// strings.txt, made on the first call, for a test that runs the
// program's init with no other files.
void TestStrings_UseInHost(HOST *host);

#pragma once

#include "core/base/result.h"
#include "core/host/sdl/run.h"
#include "core/ini.h"
#include "core/os/folders.h"
#include "core/vfs/types.h"

// Finds the game's folders and sets up the virtual filesystems a game
// reads its data from and writes its saves to, and mounts mods over them.
// The folders follow the rule in src/core/os/folders.h.

// Finds the folders of the game game_id from the command line's input, as
// Folders_Load does.
RESULT SdlHost_FindFolders(const FOLDERS_INPUT *input, const char *game_id);

// Returns the folders that SdlHost_FindFolders found.
const FOLDERS *SdlHost_GetFolders(void);

// Mounts the data folder, checks that it holds the data files of desc,
// mounts the built-in files below it, and mounts the user folder.
RESULT SdlHost_OpenFiles(const GAME_DESC *desc);

// Returns the entry of the data files that SdlHost_OpenFiles found missing,
// or nullptr.
const char *SdlHost_GetMissingDataFile(void);

// The priority of the mods' source above the game's files.
#define SDLHOST_MODS_PRIORITY 100

// Opens the mods of desc, as Mods_Open does with the settings in ini, and
// mounts them above the game's files. Logs a failure; the game then starts
// without mods.
void SdlHost_MountMods(const GAME_DESC *desc, const INI *ini);

// Closes the files and the mods in them, and forgets the folders.
void SdlHost_CloseFiles(void);

// Returns the game's data files: the data folder, which is the --data
// argument or the program folder, read-only, at priority 0. The game
// mounts its archives above it, and the host mounts mods above those.
// Valid from before init to after shutdown.
VFS *SdlHost_GetFiles(void);

// Returns the files that the game keeps, such as scores and replays: the
// user folder, which is the --user-dir argument, the program folder's
// userdata/ in portable mode or the platform's user folder, writable, at
// priority 0, or an empty VFS that refuses writes when there is no user
// folder. Valid from before init to after shutdown.
VFS *SdlHost_GetUserFiles(void);

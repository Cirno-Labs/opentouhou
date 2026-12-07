#pragma once

#include "core/base/result.h"
#include "core/host/sdl/run.h"
#include "core/ini.h"
#include "core/os/folders.h"
#include "core/patch/stack.h"
#include "core/vfs/types.h"

// Finds the game's folders and sets up the virtual filesystems a game
// reads its data from and writes its saves to, and the patches over them.
// The folders follow the rule in src/core/os/folders.h.

// Finds the folders of the game game_id from the command line's input, as
// Folders_Find does.
RESULT SdlHost_FindFolders(const FOLDERS_INPUT *input, const char *game_id);

// Returns the folders that SdlHost_FindFolders found.
const FOLDERS *SdlHost_GetFolders(void);

// Mounts the data folder, checks that it holds the data files of desc,
// mounts the built-in files below it, and mounts the user folder.
RESULT SdlHost_OpenFiles(const GAME_DESC *desc);

// Returns the entry of the data files that SdlHost_OpenFiles found missing,
// or nullptr.
const char *SdlHost_GetMissingDataFile(void);

// Opens the patches of desc that the [patches] settings of ini choose.
// Logs a failure.
void SdlHost_OpenPatches(const GAME_DESC *desc, const INI *ini);

// Closes the patches and the files, and forgets the folders.
void SdlHost_CloseFiles(void);

// Returns the game's data files: the data folder, which is the --data
// argument or the program folder, read-only, at priority 0. The game
// mounts its archives and patches above it. Valid from before init to
// after shutdown.
VFS *SdlHost_GetFiles(void);

// Returns the files that the game keeps, such as scores and replays: the
// user folder, which is the --user-dir argument, the program folder's
// userdata/ in portable mode or the platform's user folder, writable, at
// priority 0, or an empty VFS that refuses writes when there is no user
// folder. Valid from before init to after shutdown.
VFS *SdlHost_GetUserFiles(void);

// Returns the patches of the game, from the shared patches folder, in the
// order in which they apply. the SDL host opens them before the game's init
// and closes them after its shutdown. core/patch/select.h selects them from
// the [patches] settings, which Patch_ReadChoice reads from config.ini, and
// the preferred locales. Returns nullptr when the game takes no patches, or
// when the folder cannot be read.
const PATCH_STACK *SdlHost_GetPatches(void);

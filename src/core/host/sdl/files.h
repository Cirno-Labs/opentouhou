#pragma once

#include "core/base/result.h"
#include "core/host/sdl/run.h"
#include "core/ini.h"
#include "core/os/folders.h"
#include "core/vfs/types.h"

// Finds the game's folders, sets up the virtual filesystems a game reads
// its data from and writes its saves to, and mounts mods over them.

// Finds the folders of the game game_id from the command line's input, as
// Folders_Load does.
RESULT SdlHost_FindFolders(const FOLDERS_INPUT *input, const char *game_id);

// Uses the one .hdi or .zip in the program folder that holds the first data
// file of desc as the data folder, when the command line names no data
// folder and the program folder lacks that file. Reports failure when
// several files hold it.
RESULT SdlHost_FindData(const GAME_DESC *desc);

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

// Closes the files and the mods in them, and forgets the folders and the
// missing data file.
void SdlHost_CloseFiles(void);

// Returns the game's data files, as HOST's get_files does. Valid from
// before init to after shutdown.
VFS *SdlHost_GetFiles(void);

// Returns the files that the game keeps, as HOST's get_user_files does.
// Valid from before init to after shutdown.
VFS *SdlHost_GetUserFiles(void);

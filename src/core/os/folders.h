#pragma once

#include "core/base/result.h"

// Decides where a game finds its data and keeps its files: the program
// folder, the data folder, the user folder and the shared folders.

// Names the file that turns on portable mode.
#define FOLDERS_PORTABLE_FILE "portable.txt"

typedef enum {
    // The platform's user folder for the game, and its shared folders.
    FOLDERS_DEFAULT,
    // FOLDERS_PORTABLE_FILE is in the program folder: <program
    // folder>/userdata and <program folder>/<name>.
    FOLDERS_PORTABLE,
    // --user-dir DIR: the user folder is DIR, the shared folders the
    // platform's.
    FOLDERS_USER_DIR,
    // Both: DIR and <program folder>/<name>.
    FOLDERS_USER_DIR_PORTABLE,
} FOLDERS_MODE;

// Holds what the folders come from. Each member is nullptr when not given.
typedef struct {
    // The folder of the executable, as Path_GetExeDir gives it.
    const char *exe_dir;

    // $APPIMAGE.
    const char *appimage;

    // $APPDIR.
    const char *appdir;

    // argv[0].
    const char *program;

    // The --data argument.
    const char *data_dir;

    // The --user-dir argument.
    const char *user_dir;
} FOLDERS_INPUT;

// Holds the folders. Each string is nullptr when it could not be found.
typedef struct {
    FOLDERS_MODE mode;

    // The folder that the player put the game into: the folder of the
    // .AppImage file, of a macOS bundle, or of the executable.
    char *program_dir;

    // The file name of the program, without its folder.
    char *program_name;

    // The data folder or zip, from --data or else the program folder.
    char *data_dir;
    char *user_dir;
} FOLDERS;

// Finds the folders of game game_id and creates the user folder. Reports
// failure when the user folder cannot be found or created; the other
// folders are set even then.
RESULT Folders_Load(
    const FOLDERS_INPUT *input, const char *game_id, FOLDERS *out);

// Returns the shared folder called name, such as
// ~/.local/share/opentouhou/<name> or <program folder>/<name> in portable
// mode, and creates it. Every game of one installation shares it. Mem_Free
// releases *out. On failure, *out is nullptr.
RESULT Folders_GetSharedDir(
    const FOLDERS *folders, const char *name, char **out);

// Returns the shared folder called name that the games of input's program
// folder use, and creates it, without finding a game's folders, for a
// tool. Mem_Free releases *out. On failure, *out is nullptr.
RESULT Folders_FindSharedDir(
    const FOLDERS_INPUT *input, const char *name, char **out);

// Returns the name of a mode, as --help prints it.
const char *Folders_GetModeName(FOLDERS_MODE mode);

// Releases the strings of folders.
void Folders_Free(FOLDERS *folders);

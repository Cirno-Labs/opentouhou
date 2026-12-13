#pragma once

#include "core/base/result.h"

// Decides where a game finds its data and keeps its files: the program
// folder, the data folder, the user folder and the shared folders.

// Names the file that turns on portable mode.
#define FOLDERS_PORTABLE_FILE "portable.txt"

typedef enum {
    // The user folder and the shared folders are the platform's
    // (Path_GetUserDir, per game, and Path_GetSharedDir).
    FOLDERS_DEFAULT,
    // FOLDERS_PORTABLE_FILE is in the program folder: <program
    // folder>/userdata and <program folder>/<name>. Nothing is written
    // into the program folder itself, so the original game's files stay
    // untouched.
    FOLDERS_PORTABLE,
    // --user-dir DIR: the user folder is DIR, the shared folders the
    // platform's.
    FOLDERS_USER_DIR,
    // Both: DIR and <program folder>/<name>.
    FOLDERS_USER_DIR_PORTABLE,
} FOLDERS_MODE;

// Holds what the folders come from. Each member is nullptr when it is not
// given.
typedef struct {
    // Holds the folder of the executable, as Path_GetExeDir gives it.
    const char *exe_dir;
    // Holds $APPIMAGE and $APPDIR.
    const char *appimage;
    const char *appdir;
    // Holds argv[0].
    const char *program;
    // Holds the --data and the --user-dir arguments.
    const char *data_dir;
    const char *user_dir;
} FOLDERS_INPUT;

// Holds the folders. Each string is nullptr when it could not be found.
typedef struct {
    FOLDERS_MODE mode;
    // Holds the folder that the player put the game into: inside an
    // AppImage, the folder of the .AppImage file ($APPIMAGE counts only
    // while the executable is inside $APPDIR, so one left behind by another
    // AppImage has no effect); inside a macOS bundle, the folder that holds
    // the bundle; elsewhere, the folder of the executable.
    char *program_dir;
    // Holds the file name of the program, without its folder: the
    // .AppImage file's inside an AppImage, argv[0]'s elsewhere.
    char *program_name;
    // Holds the --data argument, which may name a zip of the data folder,
    // or the program folder without one.
    char *data_dir;
    char *user_dir;
} FOLDERS;

// Finds the folders of game game_id and creates the user folder. Reports
// failure when the user folder cannot be found or created; the other
// folders are set then too.
RESULT Folders_Load(
    const FOLDERS_INPUT *input, const char *game_id, FOLDERS *out);

// Returns the shared folder called name for the mode of folders, and
// creates it, as Path_GetSharedDir does. It depends only on portable
// mode, so every game of one installation shares it. Mem_Free releases
// *out. On failure, *out is nullptr.
//
// Folders_GetSharedDir(folders, name, &dir) gives
//   normal:   ~/.local/share/opentouhou/<name>
//   portable: <program folder>/<name>
RESULT Folders_GetSharedDir(
    const FOLDERS *folders, const char *name, char **out);

// Returns the shared folder called name that the games of input's program
// folder use, and creates it, as Folders_GetSharedDir does. It is for a
// tool without a game: it finds no game's folders and creates no user
// folder. Mem_Free releases *out. On failure, *out is nullptr.
//
// Folders_FindSharedDir(&input, name, &dir) gives the same folder as
// Folders_GetSharedDir gives the games.
RESULT Folders_FindSharedDir(
    const FOLDERS_INPUT *input, const char *name, char **out);

// Returns the name of a mode, as --help prints it.
const char *Folders_GetModeName(FOLDERS_MODE mode);

// Releases the strings of folders.
void Folders_Free(FOLDERS *folders);

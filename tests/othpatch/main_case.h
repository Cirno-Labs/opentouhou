#pragma once

// Runs othpatch in a test directory of its own, against a server of
// file:// URLs, for the tests of othpatch/main and othpatch/upgrade.

#include "othpatch/main.h"

typedef struct {
    char *dir;
    char *server;
    // Holds the file:// URL of server.
    char *server_url;
    char *patches;
    char *program;
    char *repo;
    char *releases;
    // Hold the releases of oth06 and of othpatch in the index, as the JSON
    // text of the members of each array.
    char *game_entries;
    char *othpatch_entries;
    // Holds the version of the running othpatch.
    const char *version;
    // Holds the answer to the question of othpatch, or nullptr for a run
    // without a terminal.
    const char *answer;
    // Tells othpatch what its output is.
    MAIN_OUTPUT terminal;
    // Holds the size of the game package in MB, as othpatch prints it.
    char package_size[16];
    char *output;
} MAIN_CASE;

#define MAIN_CASE_OTHPATCH_SECTION                                             \
    "\n"                                                                       \
    "Checking for othpatch updates...\n"                                       \
    "You already have the newest othpatch (0.1.0).\n"

#define MAIN_CASE_ALL_DONE "\nAll done. Go yukkuri!\n"

#define MAIN_CASE_SOMETHING_FAILED "\nSomething failed, see above.\n"

// Writes the release index of the test to the server.
void MainCase_WriteIndex(const MAIN_CASE *test);

// Prepares a test whose othpatch is in a folder of its own, with the file
// beside_path beside it, or with nothing beside it when beside_path is
// nullptr.
MAIN_CASE MainCase_PrepareBeside(const char *name, const char *beside_path);

MAIN_CASE MainCase_Prepare(const char *name);

// Writes <root>/<repo>/<patch>/patch.js with a title and the given
// members after it, such as "\"dependencies\": [\"base\"]", or none.
void MainCase_AddTitledPatch(
    const char *root, const char *repo, const char *patch, const char *title,
    const char *members);

// Writes the files.js of a patch with one file per entry of files, each
// "<path>" with the path as its contents, and writes the files.
void MainCase_AddFiles(
    const char *root, const char *repo, const char *patch,
    const char *const *files, int count);

// Adds the network of a thpatch with two language packs, of one file each,
// that depend on a base patch of two files in another repository.
void MainCase_AddNetwork(const MAIN_CASE *test);

// Runs othpatch with --dir, --repo and --releases of the test before the
// arguments, and keeps what it writes in test->output.
int MainCase_Run(MAIN_CASE *test, int count, ...);

// Checks that the output has text, with each "%1$s" replaced by the
// config.ini of the test, each "%2$s" by its patches folder and each "%3$s"
// by the size of its game package.
void MainCase_CheckOutput(const MAIN_CASE *test, const char *text);

void MainCase_CheckNoOutput(const MAIN_CASE *test, const char *text);

// Checks that the output is text, expanded as MainCase_CheckOutput does.
void MainCase_CheckAll(const MAIN_CASE *test, const char *text);

void MainCase_Close(MAIN_CASE *test);

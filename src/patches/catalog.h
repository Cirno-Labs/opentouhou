#pragma once

#include "patches/fetch.h"
#include "patches/format.h"

#include "core/base/arena.h"
#include "core/base/array.h"
#include "core/base/result.h"
#include "core/base/types.h"

// Loads the listing of one game's patches on a patch server, and finds its
// patches with the patches that they need.

// Holds one patch of the listing, from its patch.ini.
typedef struct {
    const char *name;

    // Holds the title, or the name when patch.ini has none.
    const char *title;

    // Holds the code of a language pack, or nullptr for any other patch.
    const char *language;

    // Holds the games that the patch has files for; empty means every game.
    PATCH_NAMES games;
} PATCH_LISTED;

// Holds one patch of the server.
typedef struct {
    const char *name;

    // Holds patch.ini, parsed.
    const PATCH_MANIFEST *manifest;

    // Holds the URL of the archive of the patch, <listing url><name>.zip.
    const char *url;

    // Holds the date and the size of the archive from the listing, such as
    // "27-Dec-2026 10:00 1234", or nullptr when the listing gives none. A
    // new archive on the server has a new stamp.
    const char *stamp;
} PATCH_REMOTE;

typedef ARRAY(const PATCH_REMOTE *) PATCH_REMOTE_LIST;

// Holds the listing of one game's patches on the server.
typedef struct {
    // Holds the URL of the listing, <server>newest/<game>/.
    const char *url;

    // Holds the patches in byte order of the names.
    const PATCH_LISTED *listed;
    int32_t listed_count;

    // Holds the patch of each entry of listed, at the same index.
    const PATCH_REMOTE *remotes;

    // Holds every allocation of the catalog and of what it returns.
    ARENA *arena;
} PATCH_CATALOG;

// Fetches the listing <url>newest/<game>/ of the server at url, with or
// without a trailing '/', and for each archive <name>.zip that it links
// to, as nginx's autoindex lists them, reads the copy of its patch.ini
// beside it, <name>.ini, so no archive is fetched. A patch
// whose patch.ini cannot be fetched or read is left out with a warning.
// Releasing arena releases the catalog and what it returns.
RESULT PatchCatalog_Load(
    const char *url, const char *game, PATCH_FETCH_FN fetch, ARENA *arena,
    const PATCH_CATALOG **out);

// Returns the patch name, or nullptr when the server has no such patch.
const PATCH_LISTED *PatchCatalog_Find(
    const PATCH_CATALOG *catalog, const char *name);

// Returns the language pack whose language matches tag, as Patch_LanguageIs
// compares them, or nullptr when the server has none. Of several, the first in
// byte order of the names wins.
const PATCH_LISTED *PatchCatalog_FindLanguage(
    const PATCH_CATALOG *catalog, const char *tag);

// Adds the patch name to list, after each patch that it needs, unless the list
// holds them already. A loop of needs is cut where it closes. On failure, such
// as a patch that the server lacks, the list is as it was.
RESULT PatchCatalog_AddPatch(
    const PATCH_CATALOG *catalog, const char *name, PATCH_REMOTE_LIST *list);

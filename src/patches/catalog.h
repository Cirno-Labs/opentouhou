#pragma once

#include "patches/fetch.h"
#include "patches/format.h"

#include "core/base/arena.h"
#include "core/base/array.h"
#include "core/base/result.h"
#include "core/base/types.h"

// Loads the index of a patch server, and finds its patches with the
// patches that they need.

// Holds the index of the server.
typedef struct {
    // Holds the URL of the server, ending with '/'.
    const char *url;

    // Holds the sections of patches.ini, in byte order of the names.
    const PATCH_LISTED *listed;
    int32_t listed_count;

    // Fetches patch.ini for PatchCatalog_AddPatch.
    PATCH_FETCH_FN fetch;

    // Holds every allocation of the catalog and of what it returns.
    ARENA *arena;
} PATCH_CATALOG;

// Holds one patch of the server.
typedef struct {
    const char *name;

    // Holds the title from patches.ini.
    const char *title;

    // Holds patch.ini, parsed.
    const PATCH_MANIFEST *manifest;

    // Holds patch.ini as it was fetched.
    const uint8_t *text;

    // Holds the size of text.
    size_t size;

    // Holds the URL of the files of the patch, <server url><name>/.
    const char *url;
} PATCH_REMOTE;

typedef ARRAY(const PATCH_REMOTE *) PATCH_REMOTE_LIST;

// Fetches patches.ini from url, the URL of the server with or without a
// trailing '/'. Releasing arena releases the catalog and what it returns. A
// patches.ini or patch.ini larger than 1 MiB cannot be fetched.
RESULT PatchCatalog_Load(
    const char *url, PATCH_FETCH_FN fetch, ARENA *arena,
    const PATCH_CATALOG **out);

// Returns the section of patches.ini for the patch name, or nullptr when
// the server has no such patch.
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

#include "core/io/path.h"

#include "core/base/string.h"
#include "core/io/file.h"

#include <SDL3/SDL.h>
#include <string.h>

#define M_ORGANIZATION "opentouhou"

#ifdef _WIN32
    #define M_SEPARATOR "\\"
#else
    #define M_SEPARATOR "/"
#endif

char *Path_Join(
    const ALLOCATOR *const allocator, const char *const a, const char *const b)
{
    const size_t a_length = strlen(a);
    const size_t b_length = strlen(b);
    const bool separated =
        a_length == 0 || a[a_length - 1] == '/' || a[a_length - 1] == '\\';
    const size_t separator_length = separated ? 0 : 1;
    char *const path =
        Allocator_Alloc(allocator, a_length + separator_length + b_length + 1);
    memcpy(path, a, a_length);
    if (!separated) {
        path[a_length] = '/';
    }
    memcpy(path + a_length + separator_length, b, b_length + 1);
    return path;
}

bool Path_IsAbsolute(const char *const path)
{
    if (path[0] == '/' || path[0] == '\\') {
        return true;
    }
    const bool letter = (path[0] >= 'A' && path[0] <= 'Z')
        || (path[0] >= 'a' && path[0] <= 'z');
    return letter && path[1] == ':' && (path[2] == '/' || path[2] == '\\');
}

const char *Path_GetName(const char *const path)
{
    const char *name = path;
    for (const char *c = path; *c != '\0'; c++) {
        if (*c == '/' || *c == '\\') {
            name = c + 1;
        }
    }
    return name;
}

const char *Path_GetExeDir(void)
{
    return SDL_GetBasePath();
}

RESULT Path_GetUserDir(const char *const game_id, char **const out)
{
    *out = nullptr;
    char *const pref_path = SDL_GetPrefPath(M_ORGANIZATION, game_id);
    FAIL_IF(
        pref_path == nullptr, "Cannot find the user directory: %s",
        SDL_GetError());
    *out = Str_Dup(pref_path);
    SDL_free(pref_path);
    return OK;
}

RESULT Path_GetSharedDir(
    const char *const name, const char *const portable_dir, char **const out)
{
    *out = nullptr;
    if (portable_dir == nullptr) {
        MUST(Path_GetUserDir(name, out), "the %s folder", name);
        return OK;
    }
    char *const dir = Path_Join(&g_HeapAllocator, portable_dir, name);
    const RESULT result = File_MakeDir(dir);
    if (IS_OK(result)) {
        *out = Str_Format("%s" M_SEPARATOR, dir);
    }
    Mem_Free(dir);
    MUST(result, "the %s folder", name);
    return OK;
}

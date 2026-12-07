#include "core/patch/stack.h"

#include "core/base/arena.h"
#include "core/base/assert.h"
#include "core/base/hash_map.h"
#include "core/base/log.h"
#include "core/base/memory.h"
#include "core/base/string.h"
#include "core/base/utils.h"
#include "core/io/file.h"
#include "core/io/path.h"
#include "core/io/reader.h"
#include "core/json.h"
#include "core/text/font_registry.h"
#include "core/vfs/normalize.h"

#include <string.h>

// Holds the paths on disk of one file of a patch: under its plain name and
// under its build-specific name. Either can be nullptr.
typedef struct {
    char *plain;
    char *build;
} PATCH_FILE;

// Maps a file key to its PATCH_FILE. A key is the file's name, or for
// PATCH_LAYOUT_PATHS its path below the game directory, in lowercase and
// without the build.
typedef HASH_MAP(const char *, PATCH_FILE) PATCH_FILES;

typedef struct {
    PATCH_INFO info;
    PATCH_FILES root;
    PATCH_FILES game;
} PATCH;

struct PATCH_STACK {
    ARENA arena;
    PATCH_SELECTION *selection;
    PATCH *patches;
    int32_t count;
    PATCH_GAME game;
    char *game_id;
    bool changes_gameplay;
};

typedef HASH_MAP(const char *, bool) M_KEY_SET;

typedef struct {
    VFS_SOURCE base;
    const PATCH_STACK *stack;
    const ALLOCATOR *allocator;
} M_SOURCE;

#define M_ARENA_CAPACITY (64 * 1024 * 1024)
// Caps how deep a game directory may nest, so that a symbolic link cycle
// cannot walk forever.
#define M_MAX_DEPTH 32

// Returns the key of a file name: the name in lowercase, without the
// build after its first part. *is_build tells whether the name had it.
static char *M_KeyOfName(
    const char *const name, const char *const build, bool *const is_build)
{
    char *const key = Str_Dup(name);
    Str_ToLower(key);
    *is_build = false;
    char *const dot = strchr(key, '.');
    const size_t build_length = strlen(build);
    if (dot != nullptr && build_length > 0
        && strncmp(dot + 1, build, build_length) == 0
        && (dot[1 + build_length] == '.' || dot[1 + build_length] == '\0')) {
        memmove(
            dot, dot + 1 + build_length, strlen(dot + 1 + build_length) + 1);
        *is_build = true;
    }
    return key;
}

static void M_Record(
    PATCH_FILES *const files, const char *const key, char *const disk_path,
    const bool is_build)
{
    PATCH_FILE *const file = HashMap_GetOrPut(files, key);
    char **const slot = is_build ? &file->build : &file->plain;
    Mem_Free(*slot);
    *slot = disk_path;
}

static void M_IndexDir(
    PATCH_FILES *const files, const char *const disk_dir,
    const char *const prefix, const char *const build, const bool recursive,
    const int depth)
{
    FILE_LIST list;
    if (depth > M_MAX_DEPTH
        || !Result_Ignore(File_ListDir(disk_dir, &g_HeapAllocator, &list))) {
        return;
    }
    for (int32_t i = 0; i < list.count; i++) {
        const char *const name = list.items[i];
        char *const disk_path = Path_Join(&g_HeapAllocator, disk_dir, name);
        FILE_TYPE type;
        if (!Result_Ignore(File_GetType(disk_path, &type))) {
            Mem_Free(disk_path);
            continue;
        }
        if (type == FILE_TYPE_DIR) {
            if (recursive) {
                char *const sub_prefix = Str_Format("%s%s/", prefix, name);
                Str_ToLower(sub_prefix);
                M_IndexDir(
                    files, disk_path, sub_prefix, build, true, depth + 1);
                Mem_Free(sub_prefix);
            }
            Mem_Free(disk_path);
            continue;
        }
        bool is_build;
        char *const name_key = M_KeyOfName(name, build, &is_build);
        char *const key = Str_Format("%s%s", prefix, name_key);
        M_Record(files, key, disk_path, is_build);
        Mem_Free(key);
        Mem_Free(name_key);
    }
    File_FreeList(&list);
}

static void M_FreeFiles(PATCH_FILES *const files)
{
    for (int32_t i = 0; HashMap_Next(files, &i); i++) {
        Mem_Free(files->values[i].plain);
        Mem_Free(files->values[i].build);
    }
    HashMap_Free(files);
}

// Returns whether name is a bitmap font or a ROM dump, which the font
// registry keeps by file name.
static bool M_IsFontFile(const char *const name)
{
    const char *const dot = strrchr(name, '.');
    return dot != nullptr
        && (Str_EqualIgnoreCase(dot, ".bdf") || Str_EqualIgnoreCase(dot, ".bmp")
            || Str_EqualIgnoreCase(dot, ".rom"));
}

static RESULT M_AddFont(const PATCH *const patch, const char *const name)
{
    char *const key = Str_Dup(name);
    Str_ToLower(key);
    const PATCH_FILE *const file = HashMap_Get(&patch->root, key);
    Mem_Free(key);
    FAIL_IF(
        file == nullptr, "The patch %s has no font file %s", patch->info.id,
        name);
    const char *const path = file->build != nullptr ? file->build : file->plain;
    READER reader;
    MUST(Reader_OpenFile(&reader, path));
    const size_t size = Reader_Remaining(&reader);
    void *const data = Reader_ReadAlloc(&reader, size, &g_HeapAllocator);
    RESULT result = Reader_Result(&reader);
    Reader_Close(&reader);
    const char *const slash = strrchr(name, '/');
    if (IS_OK(result) && M_IsFontFile(name)) {
        FontRegistry_AddFile(
            slash != nullptr ? slash + 1 : name, path, data, size);
    } else if (IS_OK(result)) {
        result = FontRegistry_Add(path, data, size);
    }
    Mem_Free(data);
    return result;
}

// Adds the font files of the patch.js object "fonts" to the font registry,
// as thcrap's patch_fonts_load does. Only the keys matter.
static void M_AddFonts(const PATCH *const patch, const PATCH_ENTRY *const entry)
{
    const JSON_VALUE *const fonts = Json_Get(entry->patch_js, "fonts");
    if (fonts == nullptr || fonts->type != JSON_OBJECT) {
        return;
    }
    for (int32_t i = 0; i < fonts->object.count; i++) {
        Result_Log(
            M_AddFont(patch, fonts->object.members[i].key), LOG_LEVEL_WARNING);
    }
}

static void M_AddPatch(PATCH_STACK *const stack, const PATCH_ENTRY *const entry)
{
    PATCH *const patch = &stack->patches[stack->count++];
    *patch = (PATCH) {
        .info = {
            .id = entry->id,
            .title = Json_GetString(Json_Get(entry->patch_js, "title"), entry->id),
            .dir = entry->dir,
        },
    };
    HashMap_Create(&patch->root, &g_HeapAllocator);
    HashMap_Create(&patch->game, &g_HeapAllocator);
    M_IndexDir(&patch->root, patch->info.dir, "", stack->game.build, false, 0);
    M_AddFonts(patch, entry);
    char *const game_dir =
        Path_Join(&g_HeapAllocator, patch->info.dir, stack->game_id);
    M_IndexDir(
        &patch->game, game_dir, "", stack->game.build,
        stack->game.layout == PATCH_LAYOUT_PATHS, 0);
    Mem_Free(game_dir);

    int32_t ignored = 0;
    for (int32_t i = 0; HashMap_Next(&patch->game, &i); i++) {
        const char *const key = patch->game.keys[i];
        if (Str_EndsWith(key, ".jdiff") || stack->game.classify == nullptr) {
            continue;
        }
        const PATCH_FILE_KIND kind = stack->game.classify(key);
        if (kind == PATCH_FILE_GAMEPLAY) {
            stack->changes_gameplay = true;
        } else if (kind == PATCH_FILE_IGNORED) {
            ignored++;
        }
    }
    if (ignored > 0) {
        LOG_INFO(
            "The patch %s has %d files that are not used yet", patch->info.id,
            ignored);
    }
}

static void M_Log(const PATCH_SELECTION *const selection)
{
    char *const text = Patch_DescribeSelection(selection);
    for (char *line = text; *line != '\0';) {
        char *const end = strchr(line, '\n');
        *end = '\0';
        LOG_INFO("%s", line);
        line = end + 1;
    }
    Mem_Free(text);
}

// Returns the key of the game file at path, as a new string that Mem_Free
// releases, or nullptr when path is not a valid game path.
static char *M_GetGameKey(
    const PATCH_STACK *const stack, const char *const path)
{
    char *normalized;
    if (!Result_Ignore(
            VfsNormalize_Path(path, &g_HeapAllocator, &normalized))) {
        return nullptr;
    }
    const char *key = normalized;
    if (stack->game.layout == PATCH_LAYOUT_FLAT) {
        const char *const slash = strrchr(normalized, '/');
        if (slash != nullptr) {
            key = slash + 1;
        }
    }
    char *const copy = Str_Dup(key);
    Allocator_Free(&g_HeapAllocator, normalized, strlen(normalized) + 1);
    return copy;
}

// Returns whether the game file of key is one the game takes from patches:
// not a .jdiff file and not PATCH_FILE_IGNORED.
static bool M_IsOverlaid(const PATCH_STACK *const stack, const char *const key)
{
    return !Str_EndsWith(key, ".jdiff")
        && (stack->game.classify == nullptr
            || stack->game.classify(key) != PATCH_FILE_IGNORED);
}

RESULT Patch_OpenStack(
    const char *const dir, const char *const game_id,
    const PATCH_GAME *const game, const PATCH_CHOICE *const choice,
    PATCH_STACK **const out)
{
    *out = nullptr;
    PATCH_SELECTION *selection;
    MUST(Patch_Select(dir, game_id, choice, &selection));
    M_Log(selection);
    if (Patch_IsLanguageMissing(selection)) {
        LOG_WARNING(
            "[patches] language = %s names no installed language pack, so "
            "the game uses the original language",
            choice->language);
    }
    PATCH_STACK *const stack = Mem_AllocZ(sizeof(*stack));
    Arena_Create(&stack->arena, "patch stack", M_ARENA_CAPACITY);
    stack->selection = selection;
    stack->game_id = Str_Dup(game_id);
    stack->game = *game;
    stack->game.build = Str_Dup(game->build != nullptr ? game->build : "");
    Str_ToLower((char *)stack->game.build);
    const int32_t count = Patch_GetLoadCount(selection);
    stack->patches = Mem_AllocArrZ((size_t)MAX(count, 1), sizeof(PATCH));
    for (int32_t i = 0; i < count; i++) {
        M_AddPatch(stack, Patch_GetLoad(selection, i));
    }
    *out = stack;
    return OK;
}

void Patch_CloseStack(PATCH_STACK *const stack)
{
    if (stack == nullptr) {
        return;
    }
    for (int32_t i = 0; i < stack->count; i++) {
        PATCH *const patch = &stack->patches[i];
        M_FreeFiles(&patch->root);
        M_FreeFiles(&patch->game);
    }
    Mem_Free(stack->patches);
    Mem_Free((char *)stack->game.build);
    Mem_Free(stack->game_id);
    Arena_Free(&stack->arena);
    Patch_FreeSelection(stack->selection);
    Mem_Free(stack);
}

int32_t Patch_GetCount(const PATCH_STACK *const stack)
{
    return stack != nullptr ? stack->count : 0;
}

const PATCH_INFO *Patch_Get(const PATCH_STACK *const stack, const int32_t index)
{
    ASSERT(stack != nullptr && index >= 0 && index < stack->count);
    return &stack->patches[index].info;
}

bool Patch_ChangesGameplay(const PATCH_STACK *const stack)
{
    return stack != nullptr && stack->changes_gameplay;
}

static char *M_Lowercase(const char *const text)
{
    char *const copy = Str_Dup(text);
    for (char *c = copy; *c != '\0'; c++) {
        if (*c >= 'A' && *c <= 'Z') {
            *c = (char)(*c - 'A' + 'a');
        }
    }
    return copy;
}

// Returns the disk path of the game file of key in the last patch that has
// it, or nullptr.
static const char *M_FindGameFile(
    const PATCH_STACK *const stack, const char *const key)
{
    for (int32_t i = stack->count - 1; i >= 0; i--) {
        const PATCH_FILE *const file =
            HashMap_Get(&stack->patches[i].game, key);
        if (file == nullptr) {
            continue;
        }
        if (file->build != nullptr) {
            return file->build;
        }
        if (file->plain != nullptr) {
            return file->plain;
        }
    }
    return nullptr;
}

static const char *M_FindOverlaid(
    const PATCH_STACK *const stack, const char *const path)
{
    char *const key = M_GetGameKey(stack, path);
    if (key == nullptr) {
        return nullptr;
    }
    const char *const found =
        M_IsOverlaid(stack, key) ? M_FindGameFile(stack, key) : nullptr;
    Mem_Free(key);
    return found;
}

static bool M_Contains(const VFS_SOURCE *const base, const char *const path)
{
    const M_SOURCE *const source = (const M_SOURCE *)base;
    return M_FindOverlaid(source->stack, path) != nullptr;
}

static RESULT M_Open(
    VFS_SOURCE *const base, const char *const path, const VFS_MODE mode,
    READER *const out)
{
    const M_SOURCE *const source = (const M_SOURCE *)base;
    const char *const disk_path = M_FindOverlaid(source->stack, path);
    FAIL_IF(disk_path == nullptr, "%s: not found in the patches", path);
    if (mode == VFS_STREAM) {
        MUST(Reader_OpenFile(out, disk_path));
        return OK;
    }
    READER file;
    MUST(Reader_OpenFile(&file, disk_path));
    const size_t size = Reader_Size(&file);
    void *const data = Reader_ReadAlloc(&file, size, source->allocator);
    const RESULT result = Reader_Result(&file);
    Reader_Close(&file);
    MUST(result, "%s", disk_path);
    Reader_OpenOwnedBuffer(out, data, size, source->allocator, disk_path);
    return OK;
}

static void M_List(
    const VFS_SOURCE *const base, const char *const dir,
    void (*const visit)(void *user, const char *name), void *const user)
{
    const M_SOURCE *const source = (const M_SOURCE *)base;
    const PATCH_STACK *const stack = source->stack;
    M_KEY_SET visited;
    HashMap_Create(&visited, &g_HeapAllocator);
    for (int32_t i = stack->count - 1; i >= 0; i--) {
        const PATCH_FILES *const files = &stack->patches[i].game;
        for (int32_t j = 0; HashMap_Next(files, &j); j++) {
            const char *const key = files->keys[j];
            bool found;
            HashMap_GetOrPut(&visited, key, &found);
            const char *const name = VfsNormalize_NameBelow(key, dir);
            if (!found && name != nullptr && M_IsOverlaid(stack, key)) {
                visit(user, name);
            }
        }
    }
    HashMap_Free(&visited);
}

static void M_Close(VFS_SOURCE *const base)
{
    M_SOURCE *const source = (M_SOURCE *)base;
    Allocator_Free(source->allocator, source, sizeof(*source));
}

static const VFS_SOURCE_FUNCS m_Funcs = {
    .contains = M_Contains,
    .open = M_Open,
    .list = M_List,
    .close = M_Close,
};

static void M_MergeFile(
    JSON_VALUE **const tree, const char *const path,
    const ALLOCATOR *const allocator)
{
    if (path == nullptr) {
        return;
    }
    JSON_VALUE *const value = Patch_ReadJsonFile(path, allocator);
    if (value == nullptr) {
        return;
    }
    if (*tree == nullptr || (*tree)->type != JSON_OBJECT
        || value->type != JSON_OBJECT) {
        *tree = value;
        return;
    }
    Json_Merge(*tree, value, allocator);
}

VFS_SOURCE *Patch_CreateSource(
    const PATCH_STACK *const stack, const ALLOCATOR *const allocator)
{
    M_SOURCE *const source = Allocator_AllocZ(allocator, sizeof(*source));
    source->base.funcs = &m_Funcs;
    source->base.name = "patches";
    source->stack = stack;
    source->allocator = allocator;
    return &source->base;
}

RESULT Patch_VisitFiles(
    const PATCH_STACK *const stack, const char *const path,
    RESULT (*const visit)(void *user, READER *reader), void *const user)
{
    if (stack == nullptr) {
        return OK;
    }
    char *const key = M_GetGameKey(stack, path);
    if (key == nullptr) {
        return OK;
    }
    RESULT result = OK;
    for (int32_t i = 0; i < stack->count && IS_OK(result); i++) {
        const PATCH_FILE *const file =
            HashMap_Get(&stack->patches[i].game, key);
        if (file == nullptr || !M_IsOverlaid(stack, key)) {
            continue;
        }
        const char *const names[] = { file->plain, file->build };
        for (size_t j = 0; j < ARRAY_SIZE(names) && IS_OK(result); j++) {
            if (names[j] == nullptr) {
                continue;
            }
            READER reader;
            result = Reader_OpenFile(&reader, names[j]);
            if (IS_OK(result)) {
                result = visit(user, &reader);
                if (IS_OK(result)) {
                    result = Reader_Result(&reader);
                }
                Reader_Close(&reader);
            }
        }
    }
    Mem_Free(key);
    return result;
}

JSON_VALUE *Patch_LoadJson(
    const PATCH_STACK *const stack, const PATCH_SCOPE scope,
    const char *const name, const ALLOCATOR *const allocator)
{
    if (stack == nullptr) {
        return nullptr;
    }
    char *const key = M_Lowercase(name);
    JSON_VALUE *tree = nullptr;
    for (int32_t i = 0; i < stack->count; i++) {
        const PATCH *const patch = &stack->patches[i];
        const PATCH_FILE *const file =
            HashMap_Get(scope == PATCH_ROOT ? &patch->root : &patch->game, key);
        if (file != nullptr) {
            M_MergeFile(&tree, file->plain, allocator);
            M_MergeFile(&tree, file->build, allocator);
        }
    }
    Mem_Free(key);
    return tree;
}

JSON_VALUE *Patch_LoadSettings(
    const PATCH_STACK *const stack, const ALLOCATOR *const allocator)
{
    if (stack == nullptr) {
        return nullptr;
    }
    JSON_VALUE *const global =
        Patch_LoadJson(stack, PATCH_ROOT, "global.js", allocator);
    char *const name = Str_Format("%s.js", stack->game_id);
    JSON_VALUE *const game = Patch_LoadJson(stack, PATCH_ROOT, name, allocator);
    Mem_Free(name);
    if (global == nullptr || global->type != JSON_OBJECT) {
        return game != nullptr ? game : global;
    }
    Json_Merge(global, game, allocator);
    return global;
}

JSON_VALUE *Patch_LoadDiff(
    const PATCH_STACK *const stack, const char *const path,
    const ALLOCATOR *const allocator)
{
    if (stack == nullptr) {
        return nullptr;
    }
    char *const key = M_GetGameKey(stack, path);
    if (key == nullptr) {
        return nullptr;
    }
    char *const name = Str_Format("%s.jdiff", key);
    JSON_VALUE *const tree =
        Patch_LoadJson(stack, PATCH_GAME_DIR, name, allocator);
    Mem_Free(name);
    Mem_Free(key);
    return tree;
}

bool Patch_Touches(const PATCH_STACK *const stack, const char *const path)
{
    if (stack == nullptr) {
        return false;
    }
    char *const key = M_GetGameKey(stack, path);
    if (key == nullptr) {
        return false;
    }
    char *const diff = Str_Format("%s.jdiff", key);
    const bool touches =
        (M_IsOverlaid(stack, key) && M_FindGameFile(stack, key) != nullptr)
        || M_FindGameFile(stack, diff) != nullptr;
    Mem_Free(diff);
    Mem_Free(key);
    return touches;
}

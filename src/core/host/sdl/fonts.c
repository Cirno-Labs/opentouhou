#include "core/host/sdl/fonts.h"

#include "core/archive.h"
#include "core/archive/formats/zip.h"
#include "core/base/array.h"
#include "core/base/log.h"
#include "core/base/memory.h"
#include "core/base/string.h"
#include "core/text/font_registry.h"
#include "core/vfs.h"

#include <stdint.h>
#include <string.h>

extern const uint8_t g_SdlHostBuiltinFiles[];
extern const size_t g_SdlHostBuiltinFilesSize;

RESULT SdlHost_MountBuiltinFiles(VFS *const files)
{
    READER reader;
    Reader_OpenBuffer(
        &reader, g_SdlHostBuiltinFiles, g_SdlHostBuiltinFilesSize,
        "built-in files");
    ARCHIVE *archive;
    MUST(Archive_Open(&g_ZipFormat, &reader, &g_HeapAllocator, &archive));
    Vfs_MountSource(files, "", Archive_ToSource(archive, ""), INT32_MIN);
    return OK;
}

typedef ARRAY(char *) M_NAMES;

static const char *const m_FontExtensions[] = {
    ".ttf", ".ttc", ".otf", ".otc", nullptr,
};

static const char *const m_FileExtensions[] = {
    ".bdf",
    ".bmp",
    ".rom",
    nullptr,
};

static bool M_HasExtension(
    const char *const name, const char *const *const list)
{
    const char *const dot = strrchr(name, '.');
    for (int32_t i = 0; dot != nullptr && list[i] != nullptr; i++) {
        if (Str_EqualIgnoreCase(dot, list[i])) {
            return true;
        }
    }
    return false;
}

static void M_Collect(void *const user, const char *const name)
{
    M_NAMES *const names = user;
    if (M_HasExtension(name, m_FontExtensions)
        || M_HasExtension(name, m_FileExtensions)) {
        Array_Append(names, Str_Dup(name));
    }
}

static RESULT M_Add(
    VFS *const files, const char *const path, const char *const name)
{
    READER reader;
    MUST(Vfs_Open(files, path, VFS_IN_MEMORY, &reader));
    const size_t size = Reader_Remaining(&reader);
    const void *const data = Reader_Borrow(&reader, size);
    RESULT result = Reader_Result(&reader);
    if (IS_OK(result)) {
        if (M_HasExtension(name, m_FontExtensions)) {
            result = FontRegistry_Add(path, data, size);
        } else {
            FontRegistry_AddFile(name, path, data, size);
        }
    }
    Reader_Close(&reader);
    return result;
}

RESULT SdlHost_ResetFonts(const bool use_system)
{
    FontRegistry_Reset(use_system);
    VFS *const files = Vfs_Create(&g_HeapAllocator);
    const RESULT result = SdlHost_MountBuiltinFiles(files);
    if (IS_OK(result)) {
        SdlHost_AddFontDir(files, "fonts");
    }
    Vfs_Destroy(files);
    return result;
}

void SdlHost_AddFontDir(VFS *const files, const char *const dir)
{
    M_NAMES names;
    Array_Create(&names, &g_HeapAllocator);
    Vfs_List(files, dir, M_Collect, &names);
    for (int32_t i = 0; i < names.count; i++) {
        char *const path = Str_Format("%s/%s", dir, names.items[i]);
        Result_Log(M_Add(files, path, names.items[i]), LOG_LEVEL_WARNING);
        Mem_Free(path);
        Mem_Free(names.items[i]);
    }
    Array_Free(&names);
}

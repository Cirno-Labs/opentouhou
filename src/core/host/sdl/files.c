#include "core/host/sdl/files.h"

#include "core/base/log.h"
#include "core/base/memory.h"
#include "core/host/sdl/data.h"
#include "core/host/sdl/fonts.h"
#include "core/io/reader.h"
#include "core/mods.h"
#include "core/vfs.h"

#include <stddef.h>

static FOLDERS m_Folders;
static bool m_DataGiven;
static VFS *m_Files;
static VFS *m_UserFiles;
static const char *m_MissingDataFile;

RESULT SdlHost_FindFolders(
    const FOLDERS_INPUT *const input, const char *const game_id)
{
    m_DataGiven = input->data_dir != nullptr;
    return Folders_Load(input, game_id, &m_Folders);
}

RESULT SdlHost_FindData(const GAME_DESC *const desc)
{
    if (m_DataGiven || desc->data_file_count == 0
        || m_Folders.program_dir == nullptr) {
        return OK;
    }
    const char *const marker = desc->data_files[0];
    if (SdlHost_HoldsData(m_Folders.data_dir, marker)) {
        return OK;
    }
    char *found;
    MUST(SdlHost_FindDataBeside(m_Folders.program_dir, marker, &found));
    if (found != nullptr) {
        LOG_INFO("Found the game's data in %s", found);
        Mem_Free(m_Folders.data_dir);
        m_Folders.data_dir = found;
    }
    return OK;
}

const FOLDERS *SdlHost_GetFolders(void)
{
    return &m_Folders;
}

static RESULT M_CheckData(const GAME_DESC *const desc)
{
    m_Files = Vfs_Create(&g_HeapAllocator);
    const int32_t count = desc->data_file_count;
    const char *const marker = count > 0 ? desc->data_files[0] : nullptr;
    RESULT result = SdlHost_MountData(m_Files, m_Folders.data_dir, marker);
    if (!IS_OK(result) && count > 0) {
        m_MissingDataFile = desc->data_files[0];
        return Result_Prefix(result, "%s", m_MissingDataFile);
    }
    for (int32_t i = 0; IS_OK(result) && i < count; i++) {
        const char *const name = desc->data_files[i];
        READER file;
        result = Vfs_Open(m_Files, name, VFS_STREAM, &file);
        if (IS_OK(result)) {
            Reader_Close(&file);
        } else {
            m_MissingDataFile = name;
            result = Result_Prefix(result, "%s", name);
        }
    }
    return result;
}

RESULT SdlHost_OpenFiles(const GAME_DESC *const desc)
{
    MUST(M_CheckData(desc), "%s failed to start", desc->id);
    MUST(SdlHost_MountBuiltinFiles(m_Files));
    m_UserFiles = Vfs_Create(&g_HeapAllocator);
    if (m_Folders.user_dir != nullptr) {
        MUST(Vfs_MountDir(m_UserFiles, "", m_Folders.user_dir, 0, true));
    }
    return OK;
}

const char *SdlHost_GetMissingDataFile(void)
{
    return m_MissingDataFile;
}

void SdlHost_MountMods(const GAME_DESC *const desc, const INI *const ini)
{
    VFS_SOURCE *source = nullptr;
    const RESULT opened =
        Mods_Open(desc->id, &m_Folders, ini, m_Files, &source);
    Result_Log(opened, LOG_LEVEL_ERROR);
    if (source != nullptr) {
        Vfs_MountSource(m_Files, "", source, SDLHOST_MODS_PRIORITY);
    }
}

void SdlHost_CloseFiles(void)
{
    if (m_Files != nullptr) {
        Vfs_Destroy(m_Files);
        m_Files = nullptr;
    }
    if (m_UserFiles != nullptr) {
        Vfs_Destroy(m_UserFiles);
        m_UserFiles = nullptr;
    }
    Folders_Free(&m_Folders);
    m_MissingDataFile = nullptr;
}

VFS *SdlHost_GetFiles(void)
{
    return m_Files;
}

VFS *SdlHost_GetUserFiles(void)
{
    return m_UserFiles;
}

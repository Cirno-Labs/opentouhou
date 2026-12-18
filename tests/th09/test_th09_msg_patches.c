#include "tests/test.h"
#include "th09/data.h"
#include "th09/gui/msg.h"
#include "th09/session.h"

#include "core/archive.h"
#include "core/base/memory.h"
#include "core/base/string.h"
#include "core/host.h"
#include "core/host/null.h"
#include "core/io/reader.h"
#include "core/mods.h"
#include "core/vfs.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

TEST(every_retail_character_message_file_accepts_its_translation)
{
    const char *const dir = getenv("TH09_DATA");
    const char *const mods = getenv("TH09_MODS");
    if (dir == nullptr || mods == nullptr) {
        TEST_SKIP("TH09_DATA and TH09_MODS name no original data and mods");
    }
    CHECK(Result_Log(NullHost_OpenFiles(dir, nullptr), LOG_LEVEL_ERROR));
    CHECK(Result_Log(Data_Mount(), LOG_LEVEL_ERROR));
    VFS *const files = Host_GetFiles();
    VFS_SOURCE *source = nullptr;
    CHECK(Result_Log(
        Mods_OpenStack("th09", mods, "thpatch/lang_en", files, &source),
        LOG_LEVEL_ERROR));
    CHECK(source != nullptr);
    Vfs_MountSource(files, "", source, 20);
    char *const path = Str_Format("%s/th09.dat", dir);
    READER reader;
    CHECK(Result_Log(Reader_OpenFile(&reader, path), LOG_LEVEL_ERROR));
    Mem_Free(path);
    ARCHIVE *archive = nullptr;
    CHECK(Result_Log(
        Archive_Open(&g_DataFormat, &reader, &g_HeapAllocator, &archive),
        LOG_LEVEL_ERROR));
    int32_t count = 0;
    int32_t translated = 0;
    for (int32_t i = 0; i < Archive_GetCount(archive); i++) {
        const ARCHIVE_ENTRY *const entry = Archive_GetEntry(archive, i);
        const char *const name = ArchiveEntry_GetName(entry);
        if (!Str_EndsWith(name, ".msg")) {
            continue;
        }
        uint8_t *original = nullptr;
        CHECK(Result_Log(
            Archive_Read(archive, entry, &original), LOG_LEVEL_ERROR));
        CHECK(Result_Log(
            Vfs_Open(files, name, VFS_IN_MEMORY, &reader), LOG_LEVEL_ERROR));
        const size_t size = Reader_Remaining(&reader);
        uint8_t *const patched =
            Reader_ReadAlloc(&reader, size, &g_HeapAllocator);
        Reader_Close(&reader);
        if (size != ArchiveEntry_GetSize(entry)
            || memcmp(original, patched, size) != 0) {
            translated++;
        }
        int character = -1;
        CHECK(sscanf(name, "pl%d", &character) == 1);
        CHECK(character >= 0 && character < CHARACTER_COUNT);
        Session_SetMode(SESSION_MODE_STORY);
        if (strstr(name, "_match") != nullptr) {
            Session_SetMode(SESSION_MODE_MATCH);
        }
        Session_SetCharacter(SIDE_P1, (CHARACTER)character);
        Session_SetCharacter(SIDE_P2, (CHARACTER)character);
        CHECK(Result_Log(Gui_LoadMsg(), LOG_LEVEL_ERROR));
        Gui_FreeMsg();
        Mem_Free(patched);
        Mem_Free(original);
        count++;
    }
    CHECK(count >= 30);
    CHECK(translated >= 30);
    printf(
        "TH09 messages: %d files loaded, %d translated\n", count, translated);
    Archive_Close(archive);
    NullHost_CloseFiles();
}

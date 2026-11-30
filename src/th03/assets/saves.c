#include "th03/assets/saves.h"

static RESULT M_ReadUnlocks(READER *const reader, bool *const out)
{
    FAIL_IF(Reader_Remaining(reader) != 824, "Invalid YUME.NEM size");
    bool unlocked = false;
    for (size_t rank = 0; rank < 4; rank++) {
        uint8_t section[206];
        Reader_ReadBytes(reader, section, sizeof(section));
        MUST(Reader_Result(reader));
        const uint8_t key1 = section[204];
        const uint8_t key2 = section[205];
        for (size_t i = 0; i < 203; i++) {
            const uint8_t next = section[i + 1];
            const uint8_t rotated = (uint8_t)((next >> 3) | (next << 5));
            section[i] = (uint8_t)(section[i] + key1 + (rotated ^ key2));
        }
        section[203] = (uint8_t)(section[203] + key1 + key2);
        uint32_t checksum = 0;
        for (size_t i = 2; i < sizeof(section); i++) {
            checksum += section[i];
        }
        FAIL_IF(
            (uint16_t)checksum != (uint16_t)(section[0] | section[1] << 8),
            "Invalid YUME.NEM checksum in rank %zu", rank);
        unlocked |= section[82] == 99;
    }
    *out = unlocked;
    return OK;
}

static RESULT M_ReadSettings(READER *const reader, SETTINGS *const out)
{
    FAIL_IF(Reader_Remaining(reader) != 8, "Invalid YUME.CFG size");
    SETTINGS settings = {};
    settings.music = Reader_ReadU8(reader);
    settings.keys = Reader_ReadU8(reader);
    settings.rank = Reader_ReadU8(reader);
    Reader_Skip(reader, 5);
    MUST(Reader_Result(reader));
    FAIL_IF(settings.music > 2, "Invalid YUME.CFG music mode");
    FAIL_IF(settings.keys > 2, "Invalid YUME.CFG key mode");
    FAIL_IF(settings.rank > 3, "Invalid YUME.CFG rank");
    *out = settings;
    return OK;
}

RESULT Saves_LoadUnlocks(
    VFS *const original_files, VFS *const user_files, bool *const unlocked)
{
    *unlocked = false;
    VFS *const files =
        Vfs_Exists(user_files, "yume.nem") ? user_files : original_files;
    READER reader;
    MUST(Vfs_Open(files, "yume.nem", VFS_IN_MEMORY, &reader));
    const RESULT result = M_ReadUnlocks(&reader, unlocked);
    Reader_Close(&reader);
    return result;
}

RESULT Saves_ImportSettings(
    VFS *const original_files, const VFS *const user_files,
    SETTINGS *const settings)
{
    if (Vfs_Exists(user_files, "config.ini")
        || !Vfs_Exists(original_files, "yume.cfg")) {
        return OK;
    }
    READER reader;
    MUST(Vfs_Open(original_files, "yume.cfg", VFS_STREAM, &reader));
    const RESULT result = M_ReadSettings(&reader, settings);
    Reader_Close(&reader);
    return result;
}

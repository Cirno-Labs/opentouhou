#include "th04/settings.h"

static const char *const m_Ranks[] = {
    "easy", "normal", "hard", "lunatic", nullptr,
};

static const char *const m_Music[] = { "off", "fm26", "fm86", nullptr };

static const char *const m_Effects[] = { "off", "fm", "beep", nullptr };

static const CONFIG_OPTION m_Options[] = {
    CONFIG_ENUM(SETTINGS, "game", "rank", rank, 1, m_Ranks),
    CONFIG_INT(SETTINGS, "game", "lives", lives, 3, 1, 6),
    CONFIG_INT(SETTINGS, "game", "bombs", bombs, 2, 0, 2),
    CONFIG_ENUM(SETTINGS, "game", "music", bgm, 2, m_Music),
    CONFIG_ENUM(SETTINGS, "game", "sound_effects", sound_effects, 1, m_Effects),
    CONFIG_BOOL(SETTINGS, "game", "turbo", turbo, true),
    CONFIG_BOOL(SETTINGS, "game", "setup_complete", setup_complete, false),
    CONFIG_BOOL(SETTINGS, "fixes", "bold_text", fix_bold_text, true),
};

static const SETTINGS m_OriginalDefaults = {
    .rank = 1,
    .lives = 3,
    .bombs = 2,
    .bgm = 1,
    .sound_effects = 1,
    .turbo = true,
};

SETTINGS g_Settings = {
    .rank = 1,
    .lives = 3,
    .bombs = 2,
    .bgm = 2,
    .sound_effects = 1,
    .turbo = true,
    .fix_bold_text = true,
};

const CONFIG_SCHEMA g_SettingsSchema = CONFIG_SCHEMA_OF(SETTINGS, m_Options);

RESULT Settings_ImportOriginal(
    VFS *const original_files, const VFS *const user_files)
{
    if (Vfs_Exists(user_files, "config.ini")) {
        return OK;
    }
    SETTINGS settings = m_OriginalDefaults;
    settings.fix_bold_text = g_Settings.fix_bold_text;
    if (Vfs_Exists(original_files, "miko.cfg")) {
        READER reader;
        MUST(Vfs_Open(original_files, "miko.cfg", VFS_STREAM, &reader));
        uint8_t bytes[10] = {};
        const bool complete = Reader_Remaining(&reader) >= sizeof(bytes);
        if (complete) {
            Reader_ReadBytes(&reader, bytes, sizeof(bytes));
        }
        const RESULT result = Reader_Result(&reader);
        Reader_Close(&reader);
        MUST(result);
        uint8_t checksum = 0;
        for (size_t i = 0; i < 6; i++) {
            checksum = (uint8_t)(checksum + bytes[i]);
        }
        if (complete && checksum == bytes[9]
            && (bytes[0] < 4 || bytes[0] == 255) && bytes[5] < 2) {
            settings.rank = bytes[0] == 255 ? 1 : bytes[0];
            settings.lives = bytes[1] == 0 || bytes[1] > 6 ? 3 : bytes[1];
            settings.bombs = bytes[2] > 2 ? 2 : bytes[2];
            settings.bgm = bytes[3] >= 3 ? 0 : bytes[3];
            settings.sound_effects = bytes[4] >= 3 ? 0 : bytes[4];
            settings.turbo = bytes[5] != 0;
            settings.setup_complete = bytes[0] != 255;
        }
    }
    g_Settings = settings;
    return OK;
}

void Settings_Load(const INI *const ini)
{
    Config_Load(&g_SettingsSchema, ini, &g_Settings);
}

void Settings_Save(INI *const ini)
{
    Config_Save(&g_SettingsSchema, ini, &g_Settings);
}

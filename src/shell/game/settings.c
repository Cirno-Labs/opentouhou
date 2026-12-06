#include "shell/game/settings.h"

#include "core/base/log.h"
#include "core/base/memory.h"
#include "core/io/path.h"
#include "shell/game/input.h"
#include "shell/game/window.h"

static const GAME_DESC *m_Desc;
// Holds config.ini's path, or nullptr when the user directory could not be
// found.
static char *m_IniPath;
static INI *m_Ini;
// Holds the loaded settings as the game writes them, so that the save can
// tell which ones changed.
static INI *m_LoadedSettings;
static SHELL_SETTINGS m_Settings;
static bool m_SaveRequested;

static const char *const m_Scalings[] = {
    "sharp",
    "smooth",
    "integer",
    nullptr,
};

static const char *const m_ScreenshotResolutions[] = {
    "native",
    "window",
    nullptr,
};

static const char *const m_ScreenshotFormats[] = { "png", "jpg", nullptr };

static const CONFIG_OPTION m_Options[] = {
    CONFIG_BOOL(SHELL_SETTINGS, "video", "fullscreen", fullscreen, false),
    CONFIG_BOOL(SHELL_SETTINGS, "video", "interpolation", interpolation, true),
    CONFIG_ENUM(
        SHELL_SETTINGS, "video", "scaling", scaling, SHELL_SCALING_SHARP,
        m_Scalings),
    CONFIG_ENUM(
        SHELL_SETTINGS, "screenshot", "resolution", screenshot_resolution, 0,
        m_ScreenshotResolutions),
    CONFIG_ENUM(
        SHELL_SETTINGS, "screenshot", "format", screenshot_format, 0,
        m_ScreenshotFormats),
    CONFIG_INT(
        SHELL_SETTINGS, "screenshot", "jpeg_quality", screenshot_jpeg_quality,
        90, 1, 100),
};

const CONFIG_SCHEMA g_ShellSettingsSchema =
    CONFIG_SCHEMA_OF(SHELL_SETTINGS, m_Options);

RESULT Shell_LoadSettings(
    const GAME_DESC *const desc, const char *const user_dir)
{
    m_Desc = desc;
    if (user_dir != nullptr) {
        m_IniPath = Path_Join(&g_HeapAllocator, user_dir, "config.ini");
    }
    if (m_IniPath != nullptr) {
        const RESULT result = Ini_Load(m_IniPath, &g_HeapAllocator, &m_Ini);
        Result_Log(result, LOG_LEVEL_ERROR);
    }
    if (m_Ini == nullptr) {
        MUST(Ini_Parse("", 0, &g_HeapAllocator, &m_Ini));
    }
    Config_Load(&g_ShellSettingsSchema, m_Ini, &m_Settings);
    if (desc->load_settings != nullptr) {
        desc->load_settings(m_Ini);
    }
    return OK;
}

const INI *Shell_GetConfig(void)
{
    return m_Ini;
}

static void M_WriteSettings(INI *const ini)
{
    SHELL_SETTINGS settings = m_Settings;
    settings.fullscreen = Shell_IsFullscreen();
    Config_Save(&g_ShellSettingsSchema, ini, &settings);
    if (m_Desc->save_settings != nullptr) {
        m_Desc->save_settings(ini);
    }
    Shell_SaveInput(ini);
}

RESULT Shell_RecordLoadedSettings(void)
{
    MUST(Ini_Parse("", 0, &g_HeapAllocator, &m_LoadedSettings));
    M_WriteSettings(m_LoadedSettings);
    return OK;
}

const SHELL_SETTINGS *Shell_GetSettings(void)
{
    return &m_Settings;
}

// Reads config.ini again so that an edit made while the game ran, such as
// by othpatch, stays.
static void M_SaveSettings(void)
{
    if (m_IniPath == nullptr || m_LoadedSettings == nullptr) {
        return;
    }
    INI *current;
    const RESULT parsed = Ini_Parse("", 0, &g_HeapAllocator, &current);
    if (!Result_Log(parsed, LOG_LEVEL_ERROR)) {
        return;
    }
    M_WriteSettings(current);
    INI *disk = nullptr;
    Result_Log(Ini_Load(m_IniPath, &g_HeapAllocator, &disk), LOG_LEVEL_ERROR);
    INI *const target = disk != nullptr ? disk : m_Ini;
    Ini_MergeChanges(target, m_LoadedSettings, current);
    if (Result_Log(Ini_Save(target, m_IniPath), LOG_LEVEL_ERROR)) {
        Ini_Free(m_LoadedSettings);
        m_LoadedSettings = current;
        current = nullptr;
    }
    Ini_Free(disk);
    Ini_Free(current);
}

void Shell_RequestSaveSettings(void)
{
    m_SaveRequested = true;
}

void Shell_ApplySaveRequest(void)
{
    if (m_SaveRequested) {
        m_SaveRequested = false;
        M_SaveSettings();
    }
}

void Shell_CloseSettings(void)
{
    M_SaveSettings();
    Ini_Free(m_LoadedSettings);
    Ini_Free(m_Ini);
    Mem_Free(m_IniPath);
}

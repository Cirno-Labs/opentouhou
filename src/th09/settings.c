#include "th09/settings.h"

#define M_DIFFICULTY 1
#define M_BGM_VOLUME 100
#define M_SE_VOLUME 80
#define M_NETPLAY_PORT 10800

static const char *const m_MusicNames[] = { "off", "wave", "midi", nullptr };
static const char *const m_ColorNames[] = { "32", "16", nullptr };

static const char *const m_DeviceNames[] = {
    "pad1", "pad2", "keyboard", "keyboard_left", "keyboard_right", nullptr,
};

static const char *const m_ChargeNames[] = { "slow", "charge", nullptr };

static const char *const m_SyncNames[] = {
    "lan", "high", "low", "bad", nullptr,
};

static const char *const m_SideNames[] = { "1p", "2p", "auto", nullptr };

static const CONFIG_OPTION m_Options[] = {
    CONFIG_INT(SETTINGS, "game", "difficulty", difficulty, M_DIFFICULTY, 0, 4),
    CONFIG_ENUM(
        SETTINGS, "game", "music", music, SETTINGS_MUSIC_WAVE, m_MusicNames),
    CONFIG_ENUM(
        SETTINGS, "game", "color", color, SETTINGS_COLOR_32, m_ColorNames),
    CONFIG_BOOL(SETTINGS, "game", "sound", sound, true),
    CONFIG_BOOL(SETTINGS, "game", "show_fps", show_fps, true),
    CONFIG_INT(
        SETTINGS, "game", "bgm_volume", bgm_volume, M_BGM_VOLUME, 0, 100),
    CONFIG_INT(SETTINGS, "game", "se_volume", se_volume, M_SE_VOLUME, 0, 100),
    CONFIG_INT(SETTINGS, "game", "lives", lives, 0, 0, 2),
    CONFIG_ENUM(
        SETTINGS, "game", "p1_device", devices[0], SETTINGS_DEVICE_PAD1,
        m_DeviceNames),
    CONFIG_ENUM(
        SETTINGS, "game", "p2_device", devices[1], SETTINGS_DEVICE_PAD2,
        m_DeviceNames),
    CONFIG_ENUM(
        SETTINGS, "game", "p1_charge", charges[0], SETTINGS_CHARGE_SLOW,
        m_ChargeNames),
    CONFIG_ENUM(
        SETTINGS, "game", "p2_charge", charges[1], SETTINGS_CHARGE_SLOW,
        m_ChargeNames),
    CONFIG_STRING(SETTINGS, "netplay", "host", netplay.host, ""),
    CONFIG_INT(
        SETTINGS, "netplay", "port", netplay.port, M_NETPLAY_PORT, 1, 65535),
    CONFIG_ENUM(
        SETTINGS, "netplay", "sync", netplay.sync, SETTINGS_SYNC_LOW,
        m_SyncNames),
    CONFIG_ENUM(
        SETTINGS, "netplay", "side", netplay.side, SETTINGS_SIDE_AUTO,
        m_SideNames),
};

static const CONFIG_SCHEMA m_Schema = CONFIG_SCHEMA_OF(SETTINGS, m_Options);

static SETTINGS m_Settings = {
    .difficulty = M_DIFFICULTY,
    .music = SETTINGS_MUSIC_WAVE,
    .color = SETTINGS_COLOR_32,
    .sound = true,
    .show_fps = true,
    .bgm_volume = M_BGM_VOLUME,
    .se_volume = M_SE_VOLUME,
    .devices = { SETTINGS_DEVICE_PAD1, SETTINGS_DEVICE_PAD2 },
    .netplay = {
        .port = M_NETPLAY_PORT,
        .sync = SETTINGS_SYNC_LOW,
        .side = SETTINGS_SIDE_AUTO,
    },
};

const SETTINGS *const g_Settings = &m_Settings;

void Settings_Reset(void)
{
    Config_SetDefaults(&m_Schema, &m_Settings);
}

void Settings_Set(const SETTINGS *const settings)
{
    m_Settings = *settings;
}

void Settings_SetDifficulty(const int32_t difficulty)
{
    m_Settings.difficulty = difficulty;
}

void Settings_Load(const INI *const ini)
{
    Config_Load(&m_Schema, ini, &m_Settings);
}

void Settings_Save(INI *const ini)
{
    Config_Save(&m_Schema, ini, &m_Settings);
}

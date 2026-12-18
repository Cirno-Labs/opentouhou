#include "thcrap/game.h"
#include "thcrap/msg09.h"

#include "core/base/utils.h"

// Holds the strings of the retail executable that patches replace: the
// address of each, or the stringdefs.js key that stands for it.
static const THCRAP_STRING m_Strings[] = {
    { 0x490ae4, nullptr, "PRESS_SHOT_BUTTON" },
    { 0x48f56c, nullptr, "MENU_REPLAY" },
    { 0x48f558, nullptr, "MENU_REPLAY_USER" },
    { 0x48f57c, nullptr, "MENU_REPLAY_NO_NAME" },
    { 0x48f588, nullptr, "MENU_REPLAY_NO_DATE" },
    { 0x48f53c, nullptr, "MENU_REPLAY_MODE" },
    { 0x48f520, nullptr, "MENU_REPLAY_MATCH" },
    { 0x48f380, nullptr, "MENU_REPLAY_STORY_MODE" },
    { 0x48f374, nullptr, "MENU_REPLAY_EXTRA_MODE" },
    { 0x48f364, nullptr, "MENU_REPLAY_HUMAN_VS_HUMAN" },
    { 0x48f354, nullptr, "MENU_REPLAY_HUMAN_VS_COM" },
    { 0x48f344, nullptr, "MENU_REPLAY_COM_VS_HUMAN" },
    { 0x48f338, nullptr, "MENU_REPLAY_COM_VS_COM" },
    { 0x48f3a4, nullptr, "MENU_REPLAY_DIFFICULTY_EASY" },
    { 0x48f39c, nullptr, "MENU_REPLAY_DIFFICULTY_NORMAL" },
    { 0x48f394, nullptr, "MENU_REPLAY_DIFFICULTY_HARD" },
    { 0x48f0b0, nullptr, "MENU_REPLAY_DIFFICULTY_LUNATIC" },
    { 0x48f38c, nullptr, "MENU_REPLAY_DIFFICULTY_EXTRA" },
    { 0x48f464, nullptr, "CHARACTER_REIMU" },
    { 0x48f458, nullptr, "CHARACTER_MARISA" },
    { 0x48f44c, nullptr, "CHARACTER_SAKUYA" },
    { 0x48f440, nullptr, "CHARACTER_YOUMU" },
    { 0x48f434, nullptr, "CHARACTER_REISEN" },
    { 0x48f428, nullptr, "CHARACTER_CIRNO" },
    { 0x48f420, nullptr, "CHARACTER_LYRICA" },
    { 0x48f414, nullptr, "CHARACTER_MYSTIA" },
    { 0x48f408, nullptr, "CHARACTER_TEWI" },
    { 0x48f3fc, nullptr, "CHARACTER_YUKA" },
    { 0x48f3f0, nullptr, "CHARACTER_AYA" },
    { 0x48f3e4, nullptr, "CHARACTER_MEDICINE" },
    { 0x48f3d8, nullptr, "CHARACTER_KOMACHI" },
    { 0x48f3cc, nullptr, "CHARACTER_SHIKIEIKI" },
    { 0x48f3c0, nullptr, "CHARACTER_MERLIN" },
    { 0x48f3b4, nullptr, "CHARACTER_LUNASA" },
    { 0x48f3ac, nullptr, "CHARACTER_NONE" },
    { 0x48f628, nullptr, "RESULT_DIFFICULTY_EASY" },
    { 0x48f608, nullptr, "RESULT_DIFFICULTY_NORMAL" },
    { 0x48f5f8, nullptr, "RESULT_DIFFICULTY_HARD" },
    { 0x48f5e8, nullptr, "RESULT_DIFFICULTY_LUNATIC" },
    { 0x48f5d8, nullptr, "RESULT_DIFFICULTY_EXTRA" },
    { 0x48f5d4, nullptr, "RESULT_RANK_1ST" },
    { 0x48f5d0, nullptr, "RESULT_RANK_2ND" },
    { 0x48f5cc, nullptr, "RESULT_RANK_3RD" },
    { 0x48f5c8, nullptr, "RESULT_RANK_4TH" },
    { 0x48f5c4, nullptr, "RESULT_RANK_5TH" },
    { 0x48f618, nullptr, "RESULT_ENTRY" },
    { 0x48f5b0, nullptr, "REPLAY_SAVE_SLOT" },
    { 0x48f77c, nullptr, "MUSIC_ROOM_LOCKED" },
    { 0x48f764, nullptr, "MUSIC_ROOM_UNHEARD_HEADER" },
    { 0x48f72c, nullptr, "MUSIC_ROOM_UNHEARD_1" },
    { 0x48f6e8, nullptr, "MUSIC_ROOM_UNHEARD_2" },
    { 0x48ee88, nullptr, "GUI_STAGE_TIME" },
    { 0x48fb4c, nullptr, "HELP_MENU_START" },
    { 0x48fb2c, nullptr, "HELP_MENU_EXTRA_START" },
    { 0x48fb00, nullptr, "HELP_MENU_MATCH" },
    { 0x48fae8, nullptr, "HELP_MENU_REPLAY" },
    { 0x48fad8, nullptr, "HELP_MENU_RESULT" },
    { 0x48fac4, nullptr, "HELP_MENU_MUSIC_ROOM" },
    { 0x48fab0, nullptr, "HELP_MENU_OPTION" },
    { 0x48fa98, nullptr, "HELP_MENU_QUIT" },
    { 0x48f8e8, nullptr, "HELP_OPTION_PLAYER" },
    { 0x48f8a8, nullptr, "HELP_OPTION_GRAPHIC" },
    { 0x48f86c, nullptr, "HELP_OPTION_BGM" },
    { 0x48f850, nullptr, "HELP_OPTION_BGM_VOLUME" },
    { 0x48f834, nullptr, "HELP_OPTION_SE_VOLUME" },
    { 0x48f80c, nullptr, "HELP_OPTION_WINDOW_MODE" },
    { 0x48f7f4, nullptr, "HELP_OPTION_RESET" },
    { 0x48f7dc, nullptr, "HELP_OPTION_KEY_CONFIG" },
    { 0x48f7c4, nullptr, "HELP_OPTION_QUIT" },
    { 0x48fa50, nullptr, "HELP_KEY_SIDE" },
    { 0x48fa1c, nullptr, "HELP_KEY_DEVICE" },
    { 0x48f9e4, nullptr, "HELP_KEY_CHARGE_MODE" },
    { 0x48f9c8, nullptr, "HELP_KEY_SHOT" },
    { 0x48f9b0, nullptr, "HELP_KEY_BOMB" },
    { 0x48f988, nullptr, "HELP_KEY_SLOW" },
    { 0x48f960, nullptr, "HELP_KEY_SKIP" },
    { 0x48f944, nullptr, "HELP_KEY_PAUSE" },
    { 0x48f930, nullptr, "HELP_KEY_RESET" },
    { 0x48f91c, nullptr, "HELP_KEY_QUIT" },
};

// Names the ANM files that patches may replace.
static const char *const m_InterfaceAnms[] = {
    "front.anm", "text.anm", "title", "result", "music", "staff",
};

// Holds the engine config that nmlgc/base_tsa's executable patches imply.
static const char m_BaseTsaConfig[] = //
    "{"
    "  text_layout: {"
    "    byte_grid_advance: false,"
    "    measure_at_sprite_scale: false,"
    "  },"
    "}";

const THCRAP_GAME g_ThcrapGameTh09 = {
    .id = "th09",
    .patch_game = {
        .build = "v1.50a",
        .layout = PATCH_LAYOUT_PATHS,
    },
    .names_by_last_component = true,
    .embeds_images = true,
    .interface_anms = m_InterfaceAnms,
    .interface_anm_count = ARRAY_SIZE(m_InterfaceAnms),
    .strings = m_Strings,
    .string_count = ARRAY_SIZE(m_Strings),
    .base_tsa_config = m_BaseTsaConfig,
    .msg_suffix = ".msg",
    .write_dialogue = ThcrapMsg09_Write,
};

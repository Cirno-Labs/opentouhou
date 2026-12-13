#include "thcrap/game.h"

#include "core/base/utils.h"
#include "stg/msg.h"

// Holds the strings of the retail executable that patches replace: the
// address of each, or the stringdefs.js key that stands for it.
static const THCRAP_STRING m_Strings[] = {
    { 0x498518, nullptr, "STAGE_CLEAR_TITLE" },
    { 0x49850c, nullptr, "ALL_CLEAR_TITLE" },
    { 0x4984fc, nullptr, "CLEAR_STAGE" },
    { 0x4984ec, nullptr, "CLEAR_POINT" },
    { 0x4984dc, nullptr, "CLEAR_GRAZE" },
    { 0x4984cc, nullptr, "CLEAR_CHERRY" },
    { 0x4984c0, nullptr, "CLEAR_PLAYER" },
    { 0x4984b0, nullptr, "CLEAR_BOMB" },
    { 0x49849c, nullptr, "CLEAR_EASY" },
    { 0x498488, nullptr, "CLEAR_NORMAL" },
    { 0x498474, nullptr, "CLEAR_HARD" },
    { 0x498460, nullptr, "CLEAR_LUNATIC" },
    { 0x49844c, nullptr, "CLEAR_EXTRA" },
    { 0x498438, nullptr, "CLEAR_PHANTASM" },
    { 0x498424, nullptr, "CLEAR_PENALTY_HALF" },
    { 0x498410, nullptr, "CLEAR_PENALTY_FIFTH" },
    { 0x498400, nullptr, "CLEAR_TOTAL" },
    { 0x49838c, nullptr, "SPELL_BONUS_NOTICE" },
    { 0x4969b0, nullptr, "SHOT_NAME_REIMU_A" },
    { 0x49699c, nullptr, "SHOT_NAME_REIMU_B" },
    { 0x496988, nullptr, "SHOT_NAME_MARISA_A" },
    { 0x496974, nullptr, "SHOT_NAME_MARISA_B" },
    { 0x496960, nullptr, "SHOT_NAME_SAKUYA_A" },
    { 0x49694c, nullptr, "SHOT_NAME_SAKUYA_B" },
    { 0x496938, nullptr, "SHOT_NAME_TOTAL" },
    { 0x495628, nullptr, "RESULT_DIFFICULTY_EASY" },
    { 0x49561c, nullptr, "RESULT_DIFFICULTY_NORMAL" },
    { 0x495610, nullptr, "RESULT_DIFFICULTY_HARD" },
    { 0x495604, nullptr, "RESULT_DIFFICULTY_LUNATIC" },
    { 0x4955f8, nullptr, "RESULT_DIFFICULTY_EXTRA" },
    { 0x4955ec, nullptr, "RESULT_DIFFICULTY_PHANTASM" },
    { 0x498874, nullptr, "BOMB_REIMU_A_UNFOCUSED" },
    { 0x49885c, nullptr, "BOMB_REIMU_A_FOCUSED" },
    { 0x49884c, nullptr, "BOMB_REIMU_B_UNFOCUSED" },
    { 0x498838, nullptr, "BOMB_REIMU_B_FOCUSED" },
    { 0x498818, nullptr, "BOMB_MARISA_A_UNFOCUSED" },
    { 0x498800, nullptr, "BOMB_MARISA_A_FOCUSED" },
    { 0x4987d8, nullptr, "BOMB_MARISA_B_UNFOCUSED" },
    { 0x4987bc, nullptr, "BOMB_MARISA_B_FOCUSED" },
    { 0x49879c, nullptr, "BOMB_SAKUYA_A_UNFOCUSED" },
    { 0x498788, nullptr, "BOMB_SAKUYA_A_FOCUSED" },
    { 0x498768, nullptr, "BOMB_SAKUYA_B_UNFOCUSED" },
    { 0x498748, nullptr, "BOMB_SAKUYA_B_FOCUSED" },
    { 0x496460, nullptr, "RESULT_RANK" },
    { 0x49641c, nullptr, "REPLAY_SAVE_HEADER" },
    { 0x496400, nullptr, "REPLAY_SAVE_SLOT" },
    { 0x4963c8, nullptr, "REPLAY_SAVE_EMPTY" },
    { 0x49557c, nullptr, "MENU_REPLAY_HEADER" },
    { 0x495564, nullptr, "MENU_REPLAY" },
    { 0x495540, nullptr, "MENU_STAGE_HEADER" },
    { 0x4954e4, nullptr, "PRACTICE_STAGE_HEADER" },
    { 0x495420, nullptr, "PRACTICE_STAGE_1" },
    { 0x495418, nullptr, "PRACTICE_STAGE_2" },
    { 0x495410, nullptr, "PRACTICE_STAGE_3" },
    { 0x495408, nullptr, "PRACTICE_STAGE_4" },
    { 0x495400, nullptr, "PRACTICE_STAGE_5" },
    { 0x4954f8, nullptr, "PRACTICE_STAGE_6" },
    { 0x496440, nullptr, "MAX_BONUS" },
    { 0x4983e0, nullptr, "NOTICE_FULL_POWER" },
    { 0x4983c8, nullptr, "NOTICE_BORDER_START" },
    { 0x4983b4, nullptr, "NOTICE_CHERRY_MAX" },
    { 0x4983a0, nullptr, "NOTICE_BORDER_BONUS" },
    { 0x4964b4, nullptr, "RESULTS_HEADER" },
    { 0x4967ec, nullptr, "SPELL_RESULT_HEADER" },
    { 0x4967a0, nullptr, "STATS_TIME_SINCE_STARTUP" },
    { 0x496784, nullptr, "STATS_TOTAL_PLAYTIME" },
    { 0x496700, nullptr, "STATS_PLAY_COUNT_HEADER" },
    { 0x496740, nullptr, "STATS_PLAY_COUNT_HEADER_PHANTASM" },
    { 0x496668, nullptr, "STATS_CLEAR_COUNT_LABEL" },
    { 0x49660c, nullptr, "STATS_CONTINUE_LABEL" },
    { 0x4965b0, nullptr, "STATS_PRACTICE_LABEL" },
    { 0x496554, nullptr, "STATS_RETRIES_LABEL" },
    { 0x495aa4, nullptr, "HELP_MENU_START" },
    { 0x495a84, nullptr, "HELP_MENU_EXTRA_START" },
    { 0x495a60, nullptr, "HELP_MENU_PRACTICE_START" },
    { 0x495a48, nullptr, "HELP_MENU_REPLAY" },
    { 0x495a18, nullptr, "HELP_MENU_RESULT" },
    { 0x495a08, nullptr, "HELP_MENU_MUSIC_ROOM" },
    { 0x4959f4, nullptr, "HELP_MENU_OPTION" },
    { 0x4959dc, nullptr, "HELP_MENU_QUIT" },
    { 0x49596c, nullptr, "HELP_OPTION_PLAYER" },
    { 0x49592c, nullptr, "HELP_OPTION_GRAPHIC" },
    { 0x4958f8, nullptr, "HELP_OPTION_BGM" },
    { 0x4958d8, nullptr, "HELP_OPTION_SOUND" },
    { 0x4958b0, nullptr, "HELP_OPTION_WINDOW_MODE" },
    { 0x495870, nullptr, "HELP_OPTION_SLOW_MODE" },
    { 0x495858, nullptr, "HELP_OPTION_RESET" },
    { 0x495834, nullptr, "HELP_OPTION_KEY_CONFIG" },
    { 0x49581c, nullptr, "HELP_OPTION_QUIT" },
    { 0x4957e8, nullptr, "HELP_KEY_SHOT" },
    { 0x4957c4, nullptr, "HELP_KEY_BOMB" },
    { 0x4957a8, nullptr, "HELP_KEY_SLOW" },
    { 0x495780, nullptr, "HELP_KEY_SKIP" },
    { 0x495764, nullptr, "HELP_KEY_PAUSE" },
    { 0x495748, nullptr, "HELP_KEY_UP" },
    { 0x49572c, nullptr, "HELP_KEY_DOWN" },
    { 0x495710, nullptr, "HELP_KEY_LEFT" },
    { 0x4956f4, nullptr, "HELP_KEY_RIGHT" },
    { 0x4956c0, nullptr, "HELP_KEY_SHOTSLOW" },
    { 0x4956ac, nullptr, "HELP_KEY_RESET" },
    { 0x495698, nullptr, "HELP_KEY_QUIT" },
};

// Holds the engine config that nmlgc/base_tsa's executable patches imply.
static const char m_BaseTsaConfig[] = //
    "{"
    "  text_layout: {"
    "    byte_grid_advance: false,"
    "    measure_at_sprite_scale: false,"
    "  },"
    "  gui_layout: {"
    "    nameplates_reversed: true,"
    "    nameplate_align: 'left',"
    "    center_notices: true,"
    "  },"
    "  bonus_layout: {"
    "    center_title: true,"
    "  },"
    "  notes: {"
    "    enabled: true,"
    "    font_weight: 700,"
    "  },"
    "}";

// Names the ANM files that patches may replace.
static const char *const m_InterfaceAnms[] = {
    "front.anm", "text.anm", "title", "result", "music", "staff",
};

static const THCRAP_MSG_FORMAT m_MsgFormat = {
    .line = MSG_OP_LINE,
    .nameplate = MSG_OP_NAMEPLATE,
    .line_count = MSG_LINE_COUNT,
    .is_final = Msg_IsFinalOp,
};

const THCRAP_GAME g_ThcrapGameTh07 = {
    .id = "th07",
    .patch_game = {
        .build = "v1.00b",
        .layout = PATCH_LAYOUT_PATHS,
    },
    .names_by_last_component = true,
    .overlays_images = true,
    .interface_anms = m_InterfaceAnms,
    .interface_anm_count = ARRAY_SIZE(m_InterfaceAnms),
    .strings = m_Strings,
    .string_count = ARRAY_SIZE(m_Strings),
    .base_tsa_config = m_BaseTsaConfig,
    .base_tsa_comment_row = 1,
    .msg_format = &m_MsgFormat,
};

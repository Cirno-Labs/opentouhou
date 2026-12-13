#include "thcrap/game.h"

#include "core/base/utils.h"
#include "stg/msg.h"

// Holds the strings of the retail executable that patches replace: the
// address of each, or the stringdefs.js key that stands for it.
static const THCRAP_STRING m_Strings[] = {
    { 0x46a7f8, nullptr, "SPELL_BONUS_NOTICE" },
    { 0x46a828, nullptr, "ASCII_BONUS_FORMAT" },
    { 0x46bb98, nullptr, "SHOT_NAME_REIMU_A" },
    { 0x46bb88, nullptr, "SHOT_NAME_REIMU_B" },
    { 0x46bb74, nullptr, "SHOT_NAME_MARISA_A" },
    { 0x46bb60, nullptr, "SHOT_NAME_MARISA_B" },
    { 0x46bd04, nullptr, "SHOT_TYPE_REIMU_A" },
    { 0x46bcfc, nullptr, "SHOT_TYPE_REIMU_B" },
    { 0x46bcf4, nullptr, "SHOT_TYPE_MARISA_A" },
    { 0x46bcec, nullptr, "SHOT_TYPE_MARISA_B" },
    { 0x46bc70, nullptr, "RESULT_DIFFICULTY_EASY" },
    { 0x46bc64, nullptr, "RESULT_DIFFICULTY_NORMAL" },
    { 0x46bc58, nullptr, "RESULT_DIFFICULTY_HARD" },
    { 0x46bc4c, nullptr, "RESULT_DIFFICULTY_LUNATIC" },
    { 0x46bc40, nullptr, "RESULT_DIFFICULTY_EXTRA" },
    { 0x46bd94, nullptr, "RESULT_RANK" },
    { 0x46bdc0, nullptr, "RESULT_SCORE" },
    { 0x46bdb4, nullptr, "RESULT_SCORE_EXTRA" },
    { 0x46bda8, nullptr, "RESULT_SCORE_CLEAR" },
    { 0x46bd5c, nullptr, "REPLAY_SAVE_HEADER" },
    { 0x46bd44, nullptr, "REPLAY_SAVE_SLOT" },
    { 0x46bd0c, nullptr, "REPLAY_SAVE_EMPTY" },
    { 0x46c49c, nullptr, "MENU_REPLAY_HEADER" },
    { 0x46c484, nullptr, "MENU_REPLAY" },
    { 0x46c460, nullptr, "MENU_STAGE_HEADER" },
    { 0x46c458, nullptr, "MENU_STAGE" },
    { 0x46c448, nullptr, "MENU_STAGE_EMPTY" },
    { 0x46c418, nullptr, "MENU_STAGE_1" },
    { 0x46c410, nullptr, "MENU_STAGE_2" },
    { 0x46c408, nullptr, "MENU_STAGE_3" },
    { 0x46c400, nullptr, "MENU_STAGE_4" },
    { 0x46c3f8, nullptr, "MENU_STAGE_5" },
    { 0x46c3f0, nullptr, "MENU_STAGE_6" },
    { 0x46c3e8, nullptr, "MENU_STAGE_EXTRA" },
    { 0x46c440, nullptr, "MENU_DIFFICULTY_EASY" },
    { 0x46c438, nullptr, "MENU_DIFFICULTY_NORMAL" },
    { 0x46c430, nullptr, "MENU_DIFFICULTY_HARD" },
    { 0x46c428, nullptr, "MENU_DIFFICULTY_LUNATIC" },
    { 0x46c420, nullptr, "MENU_DIFFICULTY_EXTRA" },
    { 0x46c4c8, nullptr, "MENU_PRACTICE_SCORE" },
    { 0x46a98c, nullptr, "SONG_NAME_FORMAT" },
    { 0x46aca4, nullptr, "STAGE_LABEL" },
    { 0x46ac94, nullptr, "STAGE_LABEL_FINAL" },
    { 0x46ac88, nullptr, "STAGE_LABEL_EXTRA" },
    { 0x46ac7c, nullptr, "STAGE_LABEL_DEMO" },
    { 0x46a3f4, nullptr, "BOMB_NAME_REIMU_A" },
    { 0x46a410, nullptr, "BOMB_NAME_REIMU_B" },
    { 0x46a420, nullptr, "BOMB_NAME_MARISA_A" },
    { 0x46a450, nullptr, "BOMB_NAME_MARISA_B" },
    { 0, "th06_ascii_result_clear", "RESULT_CLEAR_LABEL" },
};

// Holds the engine config that nmlgc/base_tsa's executable patches imply.
static const char m_BaseTsaConfig[] = //
    "{"
    "  text_layout: {"
    "    byte_grid_advance: false,"
    "    surface_width: 1024,"
    "    source_trim: 0,"
    "    source_height: 32,"
    "    shade_surface_width: true,"
    "  },"
    "  draw_layout: {"
    "    scale_3d_quads_by_texture_size: false,"
    "  },"
    "  gui_layout: {"
    "    nameplates_reversed: true,"
    "    spell_name_align: 'left',"
    "    banner_crop: true,"
    "    banner_name_width_extra: 4,"
    "    center_stage_label: true,"
    "    right_align_bonus_popup: true,"
    "    center_spell_bonus_label: true,"
    "  },"
    "  scores_layout: {"
    "    shot_name_align: 'left',"
    "    entry_columns: true,"
    "    capture_x: 472,"
    "  },"
    "  music_room_layout: {"
    "    comment_overlap: true,"
    "  },"
    "  ending_layout: {"
    "    whole_lines: true,"
    "  },"
    "  notes: {"
    "    enabled: true,"
    "    font_weight: 700,"
    "  },"
    "}";

// Names the ANM files that patches may replace.
static const char *const m_InterfaceAnms[] = {
    "front.anm", "text.anm", "replay00.anm", "title", "select",
    "slpl",      "result",   "music",        "staff",
};

static const THCRAP_MSG_FORMAT m_MsgFormat = {
    .line = MSG_OP_LINE,
    .nameplate = MSG_OP_NAMEPLATE,
    .line_count = MSG_LINE_COUNT,
    .is_final = Msg_IsFinalOp,
};

const THCRAP_GAME g_ThcrapGameTh06 = {
    .id = "th06",
    .patch_game = {
        .build = "v1.02h",
        .layout = PATCH_LAYOUT_FLAT,
    },
    .interface_anms = m_InterfaceAnms,
    .interface_anm_count = ARRAY_SIZE(m_InterfaceAnms),
    .strings = m_Strings,
    .string_count = ARRAY_SIZE(m_Strings),
    .base_tsa_config = m_BaseTsaConfig,
    .msg_format = &m_MsgFormat,
};

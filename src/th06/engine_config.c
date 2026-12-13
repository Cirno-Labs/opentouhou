#include "th06/engine_config.h"

#include "core/config.h"
#include "core/engine_file.h"

static const char *const m_Aligns[] = { "right", "left", nullptr };
static const char *const m_ShotNameAligns[] = { "center", "left", nullptr };

static const CONFIG_OPTION m_Options[] = {
    CONFIG_BOOL(
        ENGINE_CONFIG, "text_layout", "byte_grid_advance",
        text_layout.byte_grid_advance, true),
    CONFIG_INT(
        ENGINE_CONFIG, "text_layout", "surface_width",
        text_layout.surface_width, 640, 640, 1024),
    CONFIG_INT(
        ENGINE_CONFIG, "text_layout", "source_trim", text_layout.source_trim, 2,
        0, 2),
    CONFIG_INT(
        ENGINE_CONFIG, "text_layout", "source_height",
        text_layout.source_height, 0, 0, 64),
    CONFIG_BOOL(
        ENGINE_CONFIG, "text_layout", "shade_surface_width",
        text_layout.shade_surface_width, false),
    CONFIG_BOOL(
        ENGINE_CONFIG, "draw_layout", "scale_3d_quads_by_texture_size",
        draw_layout.scale_3d_quads_by_texture_size, true),
    CONFIG_BOOL(
        ENGINE_CONFIG, "gui_layout", "nameplates_reversed",
        gui_layout.nameplates_reversed, false),
    CONFIG_ENUM(
        ENGINE_CONFIG, "gui_layout", "spell_name_align",
        gui_layout.spell_name_align, ENGINE_CONFIG_ALIGN_RIGHT, m_Aligns),
    CONFIG_BOOL(
        ENGINE_CONFIG, "gui_layout", "banner_crop", gui_layout.banner_crop,
        false),
    CONFIG_INT(
        ENGINE_CONFIG, "gui_layout", "banner_name_width_extra",
        gui_layout.banner_name_width_extra, 0, 0, 64),
    CONFIG_BOOL(
        ENGINE_CONFIG, "gui_layout", "center_stage_label",
        gui_layout.center_stage_label, false),
    CONFIG_BOOL(
        ENGINE_CONFIG, "gui_layout", "right_align_bonus_popup",
        gui_layout.right_align_bonus_popup, false),
    CONFIG_BOOL(
        ENGINE_CONFIG, "gui_layout", "center_spell_bonus_label",
        gui_layout.center_spell_bonus_label, false),
    CONFIG_ENUM(
        ENGINE_CONFIG, "scores_layout", "shot_name_align",
        scores_layout.shot_name_align, ENGINE_CONFIG_SHOT_NAME_CENTER,
        m_ShotNameAligns),
    CONFIG_BOOL(
        ENGINE_CONFIG, "scores_layout", "entry_columns",
        scores_layout.entry_columns, false),
    CONFIG_INT(
        ENGINE_CONFIG, "scores_layout", "capture_x", scores_layout.capture_x,
        368, 0, 640),
    CONFIG_BOOL(
        ENGINE_CONFIG, "music_room_layout", "comment_overlap",
        music_room_layout.comment_overlap, false),
    CONFIG_BOOL(
        ENGINE_CONFIG, "ending_layout", "whole_lines",
        ending_layout.whole_lines, false),
    NOTE_CONFIG_OPTIONS(ENGINE_CONFIG, notes),
};

static const CONFIG_SCHEMA m_Schema =
    CONFIG_SCHEMA_OF(ENGINE_CONFIG, m_Options);

static ENGINE_CONFIG m_Config;

static const ENGINE_FILE_TEXT m_Texts[] = {
    ENGINE_TEXT_FILE_TEXTS(
        ENGINE_CONFIG, text, g_StringNames, g_StringDefaults, g_Strings),
};

static const ENGINE_FILE_SCHEMA m_FileSchema = {
    .options = &m_Schema,
    .texts = m_Texts,
    .text_count = ARRAY_SIZE(m_Texts),
};

const ENGINE_CONFIG *const g_EngineConfig = &m_Config;

void EngineConfig_Load(VFS *const files)
{
    EngineFile_Load(&m_FileSchema, files, &m_Config);
}

void EngineConfig_Free(void)
{
    EngineFile_Free(&m_FileSchema, &m_Config);
}

const char *EngineConfig_GetSpellName(
    const int32_t card, const char *const original)
{
    return EngineText_Get(
        m_Config.text.spell_names, ENGINE_CONFIG_SPELL_COUNT, card, original);
}

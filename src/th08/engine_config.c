#include "th08/engine_config.h"

#include "core/config.h"
#include "core/engine_file.h"

static const CONFIG_OPTION m_Options[] = {
    CONFIG_BOOL(
        ENGINE_CONFIG, "text_layout", "byte_grid_advance",
        text_layout.byte_grid_advance, true),
    CONFIG_BOOL(
        ENGINE_CONFIG, "text_layout", "measure_at_sprite_scale",
        text_layout.measure_at_sprite_scale, true),
    CONFIG_BOOL(
        ENGINE_CONFIG, "gui_layout", "redraw_hud", gui_layout.redraw_hud,
        false),
    CONFIG_BOOL(
        ENGINE_CONFIG, "gui_layout", "center_notices",
        gui_layout.center_notices, false),
    CONFIG_BOOL(
        ENGINE_CONFIG, "gui_layout", "align_stage_clear",
        gui_layout.align_stage_clear, false),
    NOTE_CONFIG_OPTIONS(ENGINE_CONFIG, notes),
};

static const CONFIG_SCHEMA m_Schema =
    CONFIG_SCHEMA_OF(ENGINE_CONFIG, m_Options);

static ENGINE_CONFIG m_Config;

static const ENGINE_FILE_TEXT m_Texts[] = {
    ENGINE_TEXT_FILE_TEXTS(ENGINE_CONFIG, text),
    ENGINE_FILE_LIVE_FORMATS(
        ENGINE_CONFIG, "strings", strings, g_StringNames, g_StringDefaults,
        g_Strings),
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

const char *EngineConfig_GetSpellOwner(
    const int32_t card, const char *const original)
{
    return EngineText_Get(
        m_Config.text.spell_owners, ENGINE_CONFIG_SPELL_COUNT, card, original);
}

const char *EngineConfig_GetSpellComment(
    const int32_t card, const int32_t line, const char *const original)
{
    return EngineText_GetLine(
        &m_Config.text.spell_comments[0][0], ENGINE_CONFIG_SPELL_COUNT,
        ENGINE_TEXT_SPELL_COMMENT_LINES, card, line, original);
}

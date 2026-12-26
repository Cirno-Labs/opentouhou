#include "th10/engine_config.h"

#include "core/base/utils.h"
#include "core/config.h"
#include "core/engine_file.h"

static const CONFIG_OPTION m_Options[] = {
    CONFIG_BOOL(
        ENGINE_CONFIG, "gui_layout", "enemy_lines_left",
        gui_layout.enemy_lines_left, false),
    CONFIG_BOOL(
        ENGINE_CONFIG, "scores_layout", "spell_rows_left",
        scores_layout.spell_rows_left, false),
};

static const CONFIG_SCHEMA m_Schema =
    CONFIG_SCHEMA_OF(ENGINE_CONFIG, m_Options);

static const ENGINE_FILE_TEXT m_Texts[] = {
    ENGINE_TEXT_FILE_TEXTS(ENGINE_CONFIG, text),
};

static const ENGINE_FILE_SCHEMA m_FileSchema = {
    .options = &m_Schema,
    .texts = m_Texts,
    .text_count = ARRAY_SIZE(m_Texts),
};

static ENGINE_CONFIG m_Config;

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
    const int32_t card, const int32_t base, const char *const original)
{
    const char *const base_name = EngineText_Get(
        m_Config.text.spell_names, ENGINE_CONFIG_SPELL_COUNT, base, original);
    return EngineText_Get(
        m_Config.text.spell_names, ENGINE_CONFIG_SPELL_COUNT, card, base_name);
}

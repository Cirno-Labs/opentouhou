#include "th06/engine_config.h"

#include "core/base/memory.h"
#include "core/base/string.h"
#include "core/base/utils.h"
#include "core/config.h"
#include "core/engine_file.h"
#include "core/ini.h"

#include <stdio.h>
#include <string.h>

#define M_KEY_SIZE 16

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
        ENGINE_CONFIG, "ending_layout", "whole_lines",
        ending_layout.whole_lines, false),
    NOTE_CONFIG_OPTIONS(ENGINE_CONFIG, notes),
};

static const CONFIG_SCHEMA m_Schema =
    CONFIG_SCHEMA_OF(ENGINE_CONFIG, m_Options);

static const CONFIG_OPTION m_NoteOptions[] = {
    NOTE_CONFIG_OPTIONS(ENGINE_CONFIG, notes),
};

static const CONFIG_SCHEMA m_NoteSchema =
    CONFIG_SCHEMA_OF(ENGINE_CONFIG, m_NoteOptions);

static ENGINE_CONFIG m_Config;

static const ENGINE_FILE_TEXT m_Texts[] = {
    ENGINE_TEXT_FILE_TEXTS(ENGINE_CONFIG, text),
};

static const ENGINE_FILE_SCHEMA m_FileSchema = {
    .options = &m_Schema,
    .texts = m_Texts,
    .text_count = ARRAY_SIZE(m_Texts),
};

const ENGINE_CONFIG *const g_EngineConfig = &m_Config;

// Lays the text out for a script in Latin letters, as the fan
// translations' changes to the executable do.
static void M_LayLatin(ENGINE_CONFIG *const config)
{
    config->text_layout = (ENGINE_CONFIG_TEXT_LAYOUT) {
        .byte_grid_advance = false,
        .surface_width = 1024,
        .source_trim = 0,
        .source_height = 32,
        .shade_surface_width = true,
    };
    config->draw_layout.scale_3d_quads_by_texture_size = false;
    config->gui_layout = (ENGINE_CONFIG_GUI_LAYOUT) {
        .nameplates_reversed = true,
        .spell_name_align = ENGINE_CONFIG_ALIGN_LEFT,
        .banner_crop = true,
        .banner_name_width_extra = 4,
        .center_stage_label = true,
        .right_align_bonus_popup = true,
        .center_spell_bonus_label = true,
    };
    config->scores_layout = (ENGINE_CONFIG_SCORES_LAYOUT) {
        .shot_name_align = ENGINE_CONFIG_SHOT_NAME_LEFT,
        .entry_columns = true,
        .capture_x = 472,
    };
    config->ending_layout.whole_lines = true;
    config->notes.enabled = true;
    config->notes.font_weight = 700;
}

// Returns the text of key in the table file table, or nullptr when the
// translation does not give it.
static const char *M_FindText(
    const TRANSLATION *const translation, const char *const table,
    const char *const key)
{
    const TRANSLATION_FILE *const file =
        Translation_FindFile(translation, table);
    const TRANSLATION_EDIT *const edit = TranslationFile_FindEdit(file, key);
    if (edit == nullptr || edit->kind != TRANSLATION_EDIT_REPLACE) {
        return nullptr;
    }
    return edit->replace.text;
}

// Reads the keys of the table file notes into the notes, over what they hold.
static void M_ReadNotes(
    const TRANSLATION *const translation, ENGINE_CONFIG *const config)
{
    INI *ini = nullptr;
    if (!Result_Log(
            Ini_Parse("", 0, &g_HeapAllocator, &ini), LOG_LEVEL_WARNING)) {
        return;
    }
    Config_Save(&m_NoteSchema, ini, config);
    for (size_t i = 0; i < ARRAY_SIZE(m_NoteOptions); i++) {
        const char *const key = m_NoteOptions[i].key;
        const char *const text = M_FindText(translation, "notes", key);
        if (text != nullptr) {
            Ini_Set(ini, m_NoteOptions[i].section, key, text);
        }
    }
    Config_Load(&m_NoteSchema, ini, config);
    Ini_Free(ini);
}

// Sets *entry to the text of key in table, when the translation has it.
static void M_ReadText(
    const TRANSLATION *const translation, const char *const table,
    const char *const key, const char **const entry)
{
    const char *const text = M_FindText(translation, table, key);
    if (text != nullptr) {
        Mem_Free((char *)*entry);
        *entry = Str_Dup(text);
    }
}

// Reads the text from the table files that docs/TRANSLATIONS.md lists for the
// game.
static void M_ReadTexts(
    const TRANSLATION *const translation, ENGINE_CONFIG_TEXT *const text)
{
    M_ReadText(translation, "layout", "font", &text->font);
    char key[M_KEY_SIZE];
    for (int32_t card = 0; card < ENGINE_CONFIG_SPELL_COUNT; card++) {
        snprintf(key, sizeof(key), "%d", card);
        M_ReadText(translation, "spells", key, &text->spell_names[card]);
    }
    for (int32_t stage = 1; stage <= ENGINE_CONFIG_STAGE_COUNT; stage++) {
        snprintf(key, sizeof(key), "%d", stage);
        M_ReadText(translation, "stages", key, &text->stage_names[stage]);
    }
    for (int32_t tune = 0; tune < ENGINE_TEXT_TUNE_COUNT; tune++) {
        snprintf(key, sizeof(key), "%d.title", tune + 1);
        M_ReadText(translation, "music", key, &text->music_titles[tune]);
        for (int32_t row = 0; row < ENGINE_TEXT_COMMENT_ROWS; row++) {
            snprintf(key, sizeof(key), "%d.rows.%d", tune + 1, row + 1);
            M_ReadText(
                translation, "music", key, &text->music_comments[tune][row]);
        }
    }
}

void EngineConfig_Load(VFS *const files)
{
    EngineFile_Load(&m_FileSchema, files, &m_Config);
}

void EngineConfig_ApplyTranslation(const TRANSLATION *const translation)
{
    const char *const latin = M_FindText(translation, "layout", "latin");
    if (latin != nullptr && strcmp(latin, "true") == 0) {
        M_LayLatin(&m_Config);
    }
    M_ReadNotes(translation, &m_Config);
    M_ReadTexts(translation, &m_Config.text);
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

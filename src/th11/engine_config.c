#include "th11/engine_config.h"

#include "th11/saves.h"
#include "th11/stage.h"

#include "core/base/memory.h"
#include "core/base/string.h"
#include "core/base/utils.h"
#include "core/config.h"
#include "core/engine_file.h"

#include <stdio.h>
#include <string.h>

#define M_KEY_SIZE 16

static_assert(ENGINE_CONFIG_SPELL_COUNT == SPELL_CARD_COUNT);
static_assert(ENGINE_CONFIG_STAGE_COUNT == STAGE_COUNT - 1);

static const CONFIG_OPTION m_Options[] = {
    CONFIG_BOOL(
        ENGINE_CONFIG, "gui_layout", "enemy_lines_left",
        gui_layout.enemy_lines_left, false),
    CONFIG_BOOL(
        ENGINE_CONFIG, "scores_layout", "spell_rows_left",
        scores_layout.spell_rows_left, false),
    CONFIG_BOOL(
        ENGINE_CONFIG, "text_layout", "latin_small_fonts",
        text_layout.latin_small_fonts, false),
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

// Lays the text out for a script in Latin letters, as the fan
// translations' changes to the executable and their font rule do.
static void M_LayLatin(ENGINE_CONFIG *const config)
{
    config->gui_layout.enemy_lines_left = true;
    config->scores_layout.spell_rows_left = true;
    config->text_layout.latin_small_fonts = true;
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
    M_ReadTexts(translation, &m_Config.text);
}

void EngineConfig_Free(void)
{
    EngineFile_Free(&m_FileSchema, &m_Config);
}

const char *EngineConfig_GetSpellName(
    const int32_t card, const int32_t base, const char *const original)
{
    // A card the config leaves out takes the name of the nearest card
    // below it, down to base, as the original does with lang_en.
    for (int32_t below = card; below >= base; below--) {
        const char *const name = EngineText_Get(
            m_Config.text.spell_names, ENGINE_CONFIG_SPELL_COUNT, below,
            nullptr);
        if (name != nullptr) {
            return name;
        }
    }
    return original;
}

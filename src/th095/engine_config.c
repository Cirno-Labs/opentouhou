#include "th095/engine_config.h"

#include "core/base/memory.h"
#include "core/base/string.h"
#include "core/base/utils.h"
#include "core/config.h"
#include "core/engine_file.h"

#include <stdio.h>
#include <string.h>

#define M_KEY_SIZE 16

static const CONFIG_OPTION m_Options[] = {
    CONFIG_BOOL(
        ENGINE_CONFIG, "text_layout", "align_by_width",
        text_layout.align_by_width, false),
    CONFIG_BOOL(
        ENGINE_CONFIG, "pause_layout", "labels_centered",
        pause_layout.labels_centered, false),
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
// translations' changes to the executable do.
static void M_LayLatin(ENGINE_CONFIG *const config)
{
    config->text_layout.align_by_width = true;
    config->pause_layout.labels_centered = true;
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
// Returns whether it did.
static bool M_ReadText(
    const TRANSLATION *const translation, const char *const table,
    const char *const key, const char **const entry)
{
    const char *const text = M_FindText(translation, table, key);
    if (text == nullptr) {
        return false;
    }
    Mem_Free((char *)*entry);
    *entry = Str_Dup(text);
    return true;
}

// Reads the lines of the mission keyed "<level>.<scene>.<line>" in
// missions.toml into mission.
static void M_ReadMission(
    const TRANSLATION *const translation, const int32_t level,
    const int32_t scene, ENGINE_CONFIG_MISSION mission)
{
    char key[M_KEY_SIZE];
    for (int32_t line = 0; line < ENGINE_CONFIG_MISSION_LINES; line++) {
        snprintf(key, sizeof(key), "%d.%d.%d", level, scene, line);
        M_ReadText(translation, "missions", key, &mission[line]);
    }
}

static void M_ReadMissions(
    const TRANSLATION *const translation, ENGINE_CONFIG *const config)
{
    const int32_t scenes = ENGINE_CONFIG_MISSION_SCENES;
    for (int32_t i = 0; i < ENGINE_CONFIG_MISSION_LEVELS * scenes; i++) {
        const int32_t level = i / scenes;
        const int32_t scene = i % scenes;
        M_ReadMission(
            translation, level, scene, config->missions[level][scene]);
    }
    for (int32_t i = 0; i < ENGINE_CONFIG_MISSION_MESSAGES; i++) {
        M_ReadMission(
            translation, ENGINE_CONFIG_MISSION_MESSAGE_LEVEL, i,
            config->mission_messages[i]);
    }
}

// Reads the lines of each failed menu label from help.toml, keyed
// "<label>.<line>". The patch writes each line as a printf format, so
// each "%%" becomes "%".
static void M_ReadFailedLabels(
    const TRANSLATION *const translation, ENGINE_CONFIG *const config)
{
    char key[M_KEY_SIZE];
    const int32_t lines = ENGINE_CONFIG_FAILED_LABEL_LINES;
    for (int32_t i = 0; i < ENGINE_CONFIG_FAILED_LABELS * lines; i++) {
        const int32_t label = i / lines;
        const int32_t line = i % lines;
        snprintf(key, sizeof(key), "%d.%d", label, line);
        const char **const entry = &config->failed_labels[label][line];
        if (M_ReadText(translation, "help", key, entry)) {
            Str_UnescapePercents((char *)*entry);
        }
    }
}

// Reads the text from the table files that docs/TRANSLATIONS.md lists for the
// game.
static void M_ReadTexts(
    const TRANSLATION *const translation, ENGINE_CONFIG *const config)
{
    ENGINE_CONFIG_TEXT *const text = &config->text;
    M_ReadText(translation, "layout", "font", &text->font);
    char key[M_KEY_SIZE];
    for (int32_t card = 0; card < ENGINE_CONFIG_SPELL_COUNT; card++) {
        snprintf(key, sizeof(key), "%d", card);
        M_ReadText(translation, "spells", key, &text->spell_names[card]);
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
    M_ReadMissions(translation, config);
    M_ReadFailedLabels(translation, config);
}

// Releases count texts from entries and sets them to nullptr.
static void M_FreeTexts(const char **const entries, const size_t count)
{
    for (size_t i = 0; i < count; i++) {
        Mem_Free((char *)entries[i]);
        entries[i] = nullptr;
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
    M_ReadTexts(translation, &m_Config);
}

void EngineConfig_Free(void)
{
    EngineFile_Free(&m_FileSchema, &m_Config);
    const size_t entry = sizeof(const char *);
    M_FreeTexts(&m_Config.missions[0][0][0], sizeof(m_Config.missions) / entry);
    M_FreeTexts(
        &m_Config.mission_messages[0][0],
        sizeof(m_Config.mission_messages) / entry);
    M_FreeTexts(
        &m_Config.failed_labels[0][0], sizeof(m_Config.failed_labels) / entry);
}

const char *EngineConfig_GetSpellName(
    const int32_t card, const int32_t base, const char *const original)
{
    const char *const base_name = EngineText_Get(
        m_Config.text.spell_names, ENGINE_CONFIG_SPELL_COUNT, base, original);
    return EngineText_Get(
        m_Config.text.spell_names, ENGINE_CONFIG_SPELL_COUNT, card, base_name);
}

const char *EngineConfig_GetMissionLine(
    const int32_t level, const int32_t scene, const int32_t line,
    const char *const original)
{
    if (level == ENGINE_CONFIG_MISSION_MESSAGE_LEVEL) {
        return EngineText_GetLine(
            &m_Config.mission_messages[0][0], ENGINE_CONFIG_MISSION_MESSAGES,
            ENGINE_CONFIG_MISSION_LINES, scene, line, original);
    }
    if (level < 0 || level >= ENGINE_CONFIG_MISSION_LEVELS) {
        return original;
    }
    return EngineText_GetLine(
        &m_Config.missions[level][0][0], ENGINE_CONFIG_MISSION_SCENES,
        ENGINE_CONFIG_MISSION_LINES, scene, line, original);
}

const char *EngineConfig_GetFailedLabel(
    const int32_t label, const int32_t line, const char *const original)
{
    return EngineText_GetLine(
        &m_Config.failed_labels[0][0], ENGINE_CONFIG_FAILED_LABELS,
        ENGINE_CONFIG_FAILED_LABEL_LINES, label, line, original);
}

#pragma once

#include "core/text/translation.h"
#include "core/vfs/types.h"
#include "stg/engine_text.h"

// Holds the engine config, which the engine config file among the game's
// files sets (core/engine_file.h): layout options, and the text that
// replaces the original's.

// Holds "text_layout": how anm text lays out.
typedef struct {
    // Right aligned and centered text is placed by the width it draws at,
    // not by its CP932 byte count.
    bool align_by_width;
} ENGINE_CONFIG_TEXT_LAYOUT;

// Holds "pause_layout": how the failed menu draws.
typedef struct {
    // The two lines of the label are centered, not left aligned.
    bool labels_centered;
} ENGINE_CONFIG_PAUSE_LAYOUT;

// Holds the number of spell cards and stages whose text the engine config
// can replace. A card is numbered level × 10 + scene; th095 has no stage
// titles.
#define ENGINE_CONFIG_SPELL_COUNT 110
#define ENGINE_CONFIG_STAGE_COUNT 0

typedef ENGINE_TEXT(ENGINE_CONFIG_SPELL_COUNT, ENGINE_CONFIG_STAGE_COUNT)
    ENGINE_CONFIG_TEXT;

// Holds the number of levels and scenes whose mission text the config can
// replace, and the lines of each mission.
#define ENGINE_CONFIG_MISSION_LEVELS 11
#define ENGINE_CONFIG_MISSION_SCENES 10
#define ENGINE_CONFIG_MISSION_LINES 3

typedef const char *ENGINE_CONFIG_MISSION[ENGINE_CONFIG_MISSION_LINES];

// Holds the level that keys the scene select's own messages in
// missions.toml, and the number of those messages.
#define ENGINE_CONFIG_MISSION_MESSAGE_LEVEL 98
#define ENGINE_CONFIG_MISSION_MESSAGES 4

// Holds the number of failed menu labels whose text the config can
// replace, and the lines of each label.
#define ENGINE_CONFIG_FAILED_LABELS 10
#define ENGINE_CONFIG_FAILED_LABEL_LINES 2

typedef const char
    *ENGINE_CONFIG_FAILED_LABEL[ENGINE_CONFIG_FAILED_LABEL_LINES];

// Holds the engine config, one part per member of the JSON object.
typedef struct {
    ENGINE_CONFIG_TEXT_LAYOUT text_layout;
    ENGINE_CONFIG_PAUSE_LAYOUT pause_layout;
    ENGINE_CONFIG_TEXT text;
    // The lines of each scene's mission, from missions.toml only. An entry
    // is nullptr where the original's text stays.
    ENGINE_CONFIG_MISSION
    missions[ENGINE_CONFIG_MISSION_LEVELS][ENGINE_CONFIG_MISSION_SCENES];
    // The lines of the scene select's own messages, from missions.toml
    // only.
    ENGINE_CONFIG_MISSION mission_messages[ENGINE_CONFIG_MISSION_MESSAGES];
    // The lines of each failed menu label, from help.toml only, with each
    // "%%" read as "%".
    ENGINE_CONFIG_FAILED_LABEL failed_labels[ENGINE_CONFIG_FAILED_LABELS];
} ENGINE_CONFIG;

extern const ENGINE_CONFIG *const g_EngineConfig;

// Loads the engine config from the engine config file of files, as
// EngineFile_Load does. Call first in init.
void EngineConfig_Load(VFS *files);

// Reads the table files of translation over the engine config, as
// docs/TRANSLATIONS.md describes for the game. translation may be nullptr.
void EngineConfig_ApplyTranslation(const TRANSLATION *translation);

// Releases the engine config. Call last in shutdown.
void EngineConfig_Free(void);

// Returns the name of spell card card, or else that of base. Returns
// original when the config names neither.
const char *EngineConfig_GetSpellName(
    int32_t card, int32_t base, const char *original);

// Returns line line of the mission of scene of level, all from 0, or of
// message scene when level is ENGINE_CONFIG_MISSION_MESSAGE_LEVEL.
// Returns original when the config does not give that line.
const char *EngineConfig_GetMissionLine(
    int32_t level, int32_t scene, int32_t line, const char *original);

// Returns line line of failed menu label label, both from 0. Returns
// original when the config does not give that line.
const char *EngineConfig_GetFailedLabel(
    int32_t label, int32_t line, const char *original);

#pragma once

// Pattern banks loaded from BFNT and raw sprite sheets, by descriptor set:
// gameplay, each stage, each boss, bombs, and the opening and ending titles.

#include "th02/assets/pictures.h"
#include "th02/assets/scripts.h"
#include "th02/assets/stages.h"
#include "th02/assets/tiles.h"
#include "th02/display/patterns.h"
#include "th02/display/text.h"
#include "th02/screens/pause.h"

#include "core/vfs.h"
#include "pc98/zun/bfnt.h"
#include "pc98/zun/pi.h"

typedef struct {
    PATTERN_BANK summon;
    PATTERN_BANK combat;
    GFX_COLOR summon_palette[16];
    GFX_COLOR combat_palette[16];
    bool has_summon_palette;
    bool has_combat_palette;
} MARISA_ASSETS;

typedef enum {
    MIMA_BANK_SUMMON,
    MIMA_BANK_FIRST,
    MIMA_BANK_SECOND,
    MIMA_BANK_COUNT,
} MIMA_BANK;

typedef struct {
    PATTERN_BANK patterns[MIMA_BANK_COUNT];
    GFX_COLOR palettes[MIMA_BANK_COUNT][16];
    bool has_palette[MIMA_BANK_COUNT];
} MIMA_ASSETS;

typedef struct {
    PATTERN_BANK patterns;
    GFX_COLOR palette[16];
    bool has_palette;
} SIGMA_ASSETS;

// Each landed boss adds its own bank by value here (as e.g. MARISA_ASSETS
// marisa;), once its asset type exists.
typedef struct {
    DIALOGUE_ASSETS stages[6];
    DIALOGUE_SCRIPTS scripts;
    MARISA_ASSETS marisa;
    MIMA_ASSETS mima;
    SIGMA_ASSETS sigma;
} BOSS_ASSETS;

typedef struct {
    ALLOCATOR allocator;
    BACKGROUND_ASSETS background;
    STAGE_DATA data;
    GFX_COLOR sprite_palette[16];
    uint16_t pattern_first;
    uint16_t pattern_count;
    uint8_t stage;
    bool has_sprite_palette;
} STAGE_ASSETS;

typedef struct {
    uint16_t rows[8][8][8];
} SPARK_IMAGES;

typedef struct {
    uint8_t rows[13][8];
} POINT_NUMBER_FONT;

typedef struct {
    uint16_t rows[8][8];
} BULLET_IMAGES;

typedef struct {
    PATTERN_BANK patterns;
    GAIJI gaiji;
    POINT_NUMBER_FONT numbers;
    SPARK_IMAGES sparks;
    GFX_COLOR sprite_palette[16];
    bool has_sprite_palette;
    BULLET_IMAGES bullets;
    STAGE_BACKDROP backdrop;
    STAGE_BONUS_ASSETS bonus;
    STAGE_TITLE_ASSETS titles;
    BOSS_ASSETS bosses;
    PAUSE_MENU_ASSETS pause;
} GAMEPLAY_ASSETS;

typedef struct {
    PI_IMAGE illustration;
    uint8_t particles[5][8];
    uint8_t transition[15][24][3];
    uint8_t text[18][288];
    const ALLOCATOR *allocator;
    uint8_t shot_type;
} BOMB_ASSETS;

#define BOMB_TAIL_SIZE 72
#define BOMB_TAIL_SLACK 8

// Loads Marisa's banks; the allocator must free individually.
RESULT Sprites_LoadMarisa(
    VFS *files, const ALLOCATOR *allocator, MARISA_ASSETS *out);

// Frees the banks once no pattern slot points at them; accepts zeroed storage.
void Sprites_FreeMarisa(MARISA_ASSETS *assets);

// Loads Mima's three banks; the allocator must free individually.
RESULT Sprites_LoadMima(
    VFS *files, const ALLOCATOR *allocator, MIMA_ASSETS *out);

// Frees the banks once no pattern slot points at them; accepts zeroed storage.
void Sprites_FreeMima(MIMA_ASSETS *assets);

// Loads Sigma's banks; the allocator must free individually.
RESULT Sprites_LoadSigma(
    VFS *files, const ALLOCATOR *allocator, SIGMA_ASSETS *out);

// Frees the banks once no pattern slot points at them; accepts zeroed storage.
void Sprites_FreeSigma(SIGMA_ASSETS *assets);

// Loads the stage's tiles, map and sprites after startup slots 0..127; the
// allocator must free individually. Failure leaves patterns unchanged.
RESULT Sprites_LoadStage(
    VFS *files, uint8_t stage, const ALLOCATOR *allocator,
    PATTERN_BANK *patterns, STAGE_ASSETS *out);

// Frees the assets once nothing borrows them.
void Sprites_FreeStage(STAGE_ASSETS *assets);

// Loads the eight pre-shifted pellet masks.
RESULT Sprites_LoadBullets(VFS *files, BULLET_IMAGES *out);

// Loads the eight pre-shifted spark mask banks.
RESULT Sprites_LoadSparks(VFS *files, SPARK_IMAGES *out);

// Loads the point-number digits.
RESULT Sprites_LoadPointNumbers(VFS *files, POINT_NUMBER_FONT *out);

// Loads the gameplay sprites; the allocator must free individually.
RESULT Sprites_LoadGameplay(
    VFS *files, const ALLOCATOR *allocator, GAMEPLAY_ASSETS *out);

// Frees the sprites once nothing borrows them; accepts zeroed storage.
void Sprites_FreeGameplay(GAMEPLAY_ASSETS *assets);

// Loads the bomb sprites; the allocator must free individually.
RESULT Sprites_LoadBomb(
    VFS *files, uint8_t shot_type, const ALLOCATOR *allocator,
    BOMB_ASSETS *out);

// Frees the cache once nothing borrows it; accepts a zeroed cache.
void Sprites_FreeBomb(BOMB_ASSETS *assets);

// Fills out with the original's 16th bomb mask, read past bombs.bft's 15:
// block slack, the next block's header (its segment as in the harness's
// DOSBox-X, 876 paragraphs lower in a demo) and two gaiji backup glyphs.
// The slack holds what the previous program left in that memory.
void Sprites_BuildBombTail(
    const TRAM_FONT *font, bool demo, const uint8_t slack[BOMB_TAIL_SLACK],
    uint8_t out[BOMB_TAIL_SIZE]);

// Fills slack with what a demo leaves where a game's slack lies: the end of
// miko16.bft's 48th pattern, since a demo's blocks sit 876 paragraphs lower.
void Sprites_DemoBombSlack(
    const PATTERN_BANK *patterns, uint8_t slack[BOMB_TAIL_SLACK]);

// Loads the score header's two sprites and the gaiji font, both shared by
// the opening's title and gameplay.
RESULT Sprites_LoadLogo(VFS *files, const ALLOCATOR *allocator, BFNT *out);

// Registers the CP932 gaiji font shared by the opening, ending and gameplay.
RESULT Sprites_LoadGaiji(VFS *files, VFS_MODE mode, GAIJI *out);

// Loads the score view's two-sprite header bank.
RESULT Sprites_LoadScoreHeader(
    VFS *files, const ALLOCATOR *allocator, PATTERN_BANK *out);

// Loads the ending's title bank and palette.
RESULT Sprites_LoadEndingTitles(
    VFS *files, const ALLOCATOR *allocator, PATTERN_BANK *out,
    GFX_COLOR palette[16]);

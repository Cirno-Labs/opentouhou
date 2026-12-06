#include "th02/assets/loaders/sprites.h"

#include "th02/session.h"

#include "core/base/assert.h"
#include "pc98/zun/sprite_sheet.h"

#include <string.h>

static const char *const m_StageExtensions[] = { "bft", "bmt", "bbt" };

static const struct {
    const char *path;
    int32_t width;
    int32_t height;
    int32_t count;
} m_PlayerSheets[] = {
    { "miko.bft", 32, 48, 10 },
    { "miko32.bft", 32, 32, 38 },
    { "miko16.bft", 16, 16, 80 },
};

static const char *const m_BombPaths[] = { "bomb1.pi", "bomb2.pi", "bomb3.pi" };
static const int32_t m_BombWidths[] = { 224, 384, 384 };
static const int32_t m_BombHeights[] = { 216, 232, 368 };

static RESULT M_Bfnt(
    VFS *const files, const char *const path, const VFS_MODE mode,
    const ALLOCATOR *const allocator, BFNT *const out)
{
    READER reader;
    MUST(Vfs_Open(files, path, mode, &reader), "%s", path);
    const RESULT result = Bfnt_Load(&reader, allocator, out);
    Reader_Close(&reader);
    return result;
}

// Appends a BFNT's images to a bank; when the bank fills, those already
// added stay.
static RESULT M_AppendPatterns(
    PATTERN_BANK *const bank, const BFNT *const sprites)
{
    FAIL_IF(
        sprites->bits_per_pixel != 4 || sprites->count <= 0
            || sprites->count > PATTERN_LIMIT || sprites->pixels == nullptr,
        "Invalid color BFNT patterns");
    const size_t image_size = (size_t)sprites->width * sprites->height;
    for (int32_t image = 0; image < sprites->count; image++) {
        MUST(Patterns_Put(
            bank, bank->next, sprites->width, sprites->height,
            sprites->pixels + image_size * image, 0));
        bank->entries[bank->next - 1].sheet_start = image == 0;
    }
    return OK;
}

// Loads a BFNT and appends it to a bank, keeping its palette when it has one.
static RESULT M_AppendBfnt(
    VFS *const files, const char *const path, PATTERN_BANK *const bank,
    GFX_COLOR palette[16], bool *const has_palette)
{
    BFNT sprites;
    MUST(
        M_Bfnt(files, path, VFS_IN_MEMORY, &g_HeapAllocator, &sprites), "%s",
        path);
    const RESULT registered = M_AppendPatterns(bank, &sprites);
    if (sprites.has_palette) {
        memcpy(palette, sprites.palette, sizeof(sprites.palette));
        *has_palette = true;
    }
    Mem_Free((void *)sprites.pixels);
    return registered;
}

static void M_FreeMarisa(MARISA_ASSETS *const assets)
{
    Patterns_Reset(&assets->summon);
    Patterns_Reset(&assets->combat);
    memset(assets, 0, sizeof(*assets));
}

RESULT Sprites_LoadMarisa(
    VFS *const files, const ALLOCATOR *const allocator,
    MARISA_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    Patterns_Init(&out->summon, allocator);
    Patterns_Init(&out->combat, allocator);
    out->summon.next = out->combat.next = 128;
    RESULT result = M_AppendBfnt(
        files, "mima.bft", &out->summon, out->summon_palette,
        &out->has_summon_palette);
    if (IS_OK(result)) {
        result = M_AppendBfnt(
            files, "stage3_b.bft", &out->combat, out->combat_palette,
            &out->has_combat_palette);
    }
    if (IS_OK(result)) {
        result = M_AppendBfnt(
            files, "stage3_b.btt", &out->combat, out->combat_palette,
            &out->has_combat_palette);
    }
    if (!IS_OK(result)) {
        M_FreeMarisa(out);
    }
    return result;
}

typedef struct {
    MIMA_BANK bank;
    const char *path;
} M_MIMA_FILE;

static const M_MIMA_FILE m_MimaFiles[] = {
    { MIMA_BANK_SUMMON, "mima.bft" },
    { MIMA_BANK_FIRST, "mima1.bft" },
    { MIMA_BANK_FIRST, "stage3_b.btt" },
    { MIMA_BANK_SECOND, "mima2.bft" },
};

static void M_FreeMima(MIMA_ASSETS *const assets)
{
    for (int i = 0; i < MIMA_BANK_COUNT; i++) {
        Patterns_Reset(&assets->patterns[i]);
    }
    memset(assets, 0, sizeof(*assets));
}

RESULT Sprites_LoadMima(
    VFS *const files, const ALLOCATOR *const allocator, MIMA_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    for (int i = 0; i < MIMA_BANK_COUNT; i++) {
        Patterns_Init(&out->patterns[i], allocator);
        out->patterns[i].next = 128;
    }
    RESULT result = OK;
    for (size_t i = 0; i < ARRAY_SIZE(m_MimaFiles) && IS_OK(result); i++) {
        const M_MIMA_FILE *const file = &m_MimaFiles[i];
        result = M_AppendBfnt(
            files, file->path, &out->patterns[file->bank],
            out->palettes[file->bank], &out->has_palette[file->bank]);
    }
    if (!IS_OK(result)) {
        M_FreeMima(out);
    }
    return result;
}

static void M_FreeSigma(SIGMA_ASSETS *const assets)
{
    Patterns_Reset(&assets->patterns);
    memset(assets, 0, sizeof(*assets));
}

RESULT Sprites_LoadSigma(
    VFS *const files, const ALLOCATOR *const allocator, SIGMA_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    Patterns_Init(&out->patterns, allocator);
    out->patterns.next = 128;
    RESULT result = M_AppendBfnt(
        files, "stage5b1.bft", &out->patterns, out->palette, &out->has_palette);
    if (IS_OK(result)) {
        result = M_AppendBfnt(
            files, "stage5b2.bft", &out->patterns, out->palette,
            &out->has_palette);
    }
    if (!IS_OK(result)) {
        M_FreeSigma(out);
    }
    return result;
}

static RESULT M_StageLoad(
    VFS *const files, PATTERN_BANK *const patterns, STAGE_ASSETS *const out)
{
    char path[] = "stage0.bft";
    path[5] += out->stage;
    for (size_t i = 0; i < ARRAY_SIZE(m_StageExtensions); i++) {
        memcpy(path + 7, m_StageExtensions[i], 3);
        const RESULT registered = M_AppendBfnt(
            files, path, patterns, out->sprite_palette,
            &out->has_sprite_palette);
        MUST(registered, "%s", path);
    }
    const RESULT background =
        Tiles_Load(files, out->stage, &out->allocator, &out->background);
    MUST(background, "%s", path);
    READER reader;
    memcpy(path + 7, "dt1", 3);
    MUST(Vfs_Open(files, path, VFS_IN_MEMORY, &reader), "%s", path);
    const RESULT data = Stages_Load(&reader, &out->allocator, &out->data);
    Reader_Close(&reader);
    return data;
}

static RESULT M_StageRegister(
    PATTERN_BANK *const patterns, PATTERN_BANK *const loaded,
    STAGE_ASSETS *const out)
{
    FAIL_IF(patterns->next < 128, "Missing startup patterns");
    for (uint16_t slot = 0; slot < 128; slot++) {
        FAIL_IF(patterns->entries[slot].size == 0, "Missing startup pattern");
    }
    const uint16_t next = patterns->next <= 193 ? 128 : patterns->next;
    FAIL_IF(
        loaded->next > PATTERN_LIMIT - next,
        "Stage patterns exceed bank capacity");
    for (uint16_t slot = 193; slot-- > 128;) {
        if (patterns->entries[slot].size != 0) {
            Result_Ignore(Patterns_Cancel(patterns, slot));
        }
    }
    out->pattern_first = patterns->next;
    out->pattern_count = loaded->next;
    for (uint16_t slot = 0; slot < loaded->next; slot++) {
        PATTERN *const target = &patterns->entries[patterns->next++];
        if (target->data != nullptr) {
            Allocator_Free(
                &patterns->allocator, target->data, target->storage_size);
        }
        *target = loaded->entries[slot];
        memset(&loaded->entries[slot], 0, sizeof(loaded->entries[slot]));
    }
    loaded->next = 0;
    return OK;
}

static void M_FreeStage(STAGE_ASSETS *const assets)
{
    Tiles_Free(&assets->background);
    Allocator_Free(
        &assets->allocator, (void *)assets->data.map, assets->data.map_count);
    Allocator_Free(
        &assets->allocator, (void *)assets->data.formations,
        assets->data.formation_count * sizeof(STAGE_FORMATION));
    Allocator_Free(
        &assets->allocator, (void *)assets->data.scripts,
        assets->data.script_count * sizeof(STAGE_SCRIPT));
    Allocator_Free(
        &assets->allocator, (void *)assets->data.lines,
        assets->data.line_count * sizeof(STAGE_LINE));
    memset(assets, 0, sizeof(*assets));
}

RESULT Sprites_LoadStage(
    VFS *const files, const uint8_t stage, const ALLOCATOR *const allocator,
    PATTERN_BANK *const patterns, STAGE_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    FAIL_IF(stage >= STAGE_COUNT, "Invalid stage asset number");
    out->allocator = *allocator;
    out->stage = stage;
    PATTERN_BANK *const loaded = Mem_Alloc(sizeof(*loaded));
    Patterns_Init(loaded, &patterns->allocator);
    RESULT result = M_StageLoad(files, loaded, out);
    if (IS_OK(result)) {
        result = M_StageRegister(patterns, loaded, out);
    }
    Patterns_Reset(loaded);
    Mem_Free(loaded);
    if (!IS_OK(result)) {
        M_FreeStage(out);
    }
    return result;
}

static RESULT M_LoadBullets(VFS *const files, BULLET_IMAGES *const out)
{
    memset(out, 0, sizeof(*out));
    uint8_t *pellet;
    size_t pellet_size;
    MUST(SpriteSheet_Load(
        files, "pellet.bmp", 8, 8, &g_HeapAllocator, &pellet, &pellet_size));
    RESULT result = OK;
    if (pellet_size != 8) {
        result = FAIL("Invalid pellet.bmp size");
    } else {
        for (size_t shift = 0; shift < 8; shift++) {
            for (size_t row = 0; row < 8; row++) {
                out->rows[shift][row] =
                    (uint16_t)((pellet[row] >> shift)
                               | ((unsigned)pellet[row] << (16 - shift)));
            }
        }
    }
    Mem_Free(pellet);
    return result;
}

static RESULT M_LoadSparks(VFS *const files, SPARK_IMAGES *const out)
{
    memset(out, 0, sizeof(*out));
    uint8_t *sparks;
    size_t sparks_size;
    MUST(SpriteSheet_Load(
        files, "sparks.bmp", 8, 8, &g_HeapAllocator, &sparks, &sparks_size));
    RESULT result = OK;
    if (sparks_size != 8 * 8) {
        result = FAIL("Invalid sparks.bmp size");
    } else {
        for (size_t shift = 0; shift < 8; shift++) {
            for (size_t image = 0; image < 8; image++) {
                for (size_t row = 0; row < 8; row++) {
                    out->rows[shift][image][row] =
                        (uint16_t)((sparks[image * 8 + row] >> shift)
                                   | ((unsigned)sparks[image * 8 + row]
                                      << (16 - shift)));
                }
            }
        }
    }
    Mem_Free(sparks);
    return result;
}

static RESULT M_LoadPointNumbers(VFS *const files, POINT_NUMBER_FONT *const out)
{
    memset(out, 0, sizeof(*out));
    uint8_t *glyphs;
    size_t glyphs_size;
    MUST(SpriteSheet_Load(
        files, "pointnum.bmp", 8, 8, &g_HeapAllocator, &glyphs, &glyphs_size));
    RESULT result = OK;
    if (glyphs_size != sizeof(out->rows)) {
        result = FAIL("Invalid pointnum.bmp size");
    } else {
        memcpy(out->rows, glyphs, sizeof(out->rows));
    }
    Mem_Free(glyphs);
    return result;
}

static RESULT M_RegisterSheet(
    GAMEPLAY_ASSETS *const assets, const BFNT *const sprites,
    const int32_t width, const int32_t height, const int32_t count)
{
    FAIL_IF(
        sprites->width != width || sprites->height != height
            || sprites->count != count || sprites->bits_per_pixel != 4,
        "Invalid gameplay sprite sheet dimensions");
    MUST(M_AppendPatterns(&assets->patterns, sprites));
    if (sprites->has_palette) {
        memcpy(
            assets->sprite_palette, sprites->palette,
            sizeof(assets->sprite_palette));
        assets->has_sprite_palette = true;
    }
    return OK;
}

static RESULT M_GameplayLoad(
    VFS *const files, const TEXT_FONT *const font,
    GAMEPLAY_ASSETS *const assets)
{
    const ALLOCATOR *const allocator = &assets->patterns.allocator;
    MUST(M_LoadPointNumbers(files, &assets->numbers));
    MUST(M_LoadSparks(files, &assets->sparks));
    MUST(M_LoadBullets(files, &assets->bullets));
    MUST(Scripts_LoadBonusLabels(font, allocator, &assets->bonus));
    MUST(Scripts_LoadDialogueScripts(font, &assets->bosses.scripts));
    MUST(Scripts_LoadPauseLabels(font, allocator, &assets->pause));
    MUST(Scripts_LoadStageTitles(font, allocator, &assets->titles));
    MUST(Pictures_LoadBackdrop(
        files, &assets->patterns.allocator, &assets->backdrop));
    for (size_t i = 0; i < ARRAY_SIZE(m_PlayerSheets); i++) {
        BFNT sprites;
        MUST(
            M_Bfnt(
                files, m_PlayerSheets[i].path, VFS_IN_MEMORY, &g_HeapAllocator,
                &sprites),
            "%s", m_PlayerSheets[i].path);
        const RESULT result = M_RegisterSheet(
            assets, &sprites, m_PlayerSheets[i].width, m_PlayerSheets[i].height,
            m_PlayerSheets[i].count);
        Mem_Free((void *)sprites.pixels);
        MUST(result, "%s", m_PlayerSheets[i].path);
    }
    for (uint16_t slot = 48; slot < 128; slot++) {
        MUST(Patterns_ConvertTiny(&assets->patterns, slot));
    }
    return Sprites_LoadGaiji(files, VFS_IN_MEMORY, &assets->gaiji);
}

static void M_FreeGameplay(GAMEPLAY_ASSETS *const assets)
{
    for (size_t i = 0; i < ARRAY_SIZE(assets->bosses.stages); i++) {
        Scripts_FreeDialogue(&assets->bosses.stages[i]);
    }
    M_FreeMarisa(&assets->bosses.marisa);
    M_FreeMima(&assets->bosses.mima);
    M_FreeSigma(&assets->bosses.sigma);
    Scripts_FreePauseLabels(&assets->pause);
    Scripts_FreeStageTitles(&assets->titles);
    Scripts_FreeBonusLabels(&assets->bonus);
    Pictures_FreeBackdrop(&assets->backdrop);
    Patterns_Reset(&assets->patterns);
    memset(assets, 0, sizeof(*assets));
}

RESULT Sprites_LoadGameplay(
    VFS *const files, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, GAMEPLAY_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    Patterns_Init(&out->patterns, allocator);
    const RESULT result = M_GameplayLoad(files, font, out);
    if (!IS_OK(result)) {
        M_FreeGameplay(out);
    }
    return result;
}

static RESULT M_Bytes(
    VFS *const files, const char *const path, const size_t offset,
    uint8_t *const out, const size_t size)
{
    READER reader;
    MUST(Vfs_Open(files, path, VFS_STREAM, &reader));
    Reader_Seek(&reader, offset);
    Reader_ReadBytes(&reader, out, size);
    const RESULT result = Reader_Result(&reader);
    Reader_Close(&reader);
    return result;
}

static RESULT M_BombLoad(
    VFS *const files, const uint8_t shot_type, BOMB_ASSETS *const out)
{
    FAIL_IF(shot_type >= SHOT_TYPE_COUNT, "Invalid bomb shot type");
    uint8_t *particles;
    size_t particles_size;
    MUST(SpriteSheet_Load(
        files, "bombpart.bmp", 8, 8, &g_HeapAllocator, &particles,
        &particles_size));
    RESULT result = OK;
    if (particles_size != sizeof(out->particles)) {
        result = FAIL("Invalid bombpart.bmp size");
    } else {
        memcpy(out->particles, particles, sizeof(out->particles));
    }
    Mem_Free(particles);
    MUST(result);
    MUST(M_Bytes(
        files, "bombs.bft", 32, (uint8_t *)out->transition,
        sizeof(out->transition)));
    if (shot_type == SHOT_TYPE_DEFENSE) {
        MUST(M_Bytes(
            files, "bomb1.bft", 80, (uint8_t *)out->text, sizeof(out->text)));
    }
    MUST(Pictures_Load(
        files, m_BombPaths[shot_type], out->allocator, &out->illustration));
    FAIL_IF(
        out->illustration.width != m_BombWidths[shot_type]
            || out->illustration.height != m_BombHeights[shot_type],
        "Invalid bomb illustration dimensions: %s", m_BombPaths[shot_type]);
    out->shot_type = shot_type;
    return OK;
}

static void M_FreeBomb(BOMB_ASSETS *const assets)
{
    if (assets->illustration.pixels != nullptr) {
        Allocator_Free(
            assets->allocator, assets->illustration.pixels,
            (size_t)assets->illustration.width * assets->illustration.height);
    }
    memset(assets, 0, sizeof(*assets));
}

RESULT Sprites_LoadBomb(
    VFS *const files, const uint8_t shot_type, const ALLOCATOR *const allocator,
    BOMB_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    out->allocator = allocator;
    const RESULT result = M_BombLoad(files, shot_type, out);
    if (!IS_OK(result)) {
        M_FreeBomb(out);
    }
    return result;
}

#define M_NEXT_BLOCK 0x72f3
#define M_DEMO_RECORD_PARAGRAPHS 876

void Sprites_BuildBombTail(
    const TEXT_GLYPH *const glyph, const bool demo,
    const uint8_t slack[BOMB_TAIL_SLACK], uint8_t out[BOMB_TAIL_SIZE])
{
    memset(out, 0, BOMB_TAIL_SIZE);
    memcpy(out, slack, BOMB_TAIL_SLACK);
    const uint16_t next =
        demo ? M_NEXT_BLOCK - M_DEMO_RECORD_PARAGRAPHS : M_NEXT_BLOCK;
    out[8] = 1;
    out[10] = (uint8_t)next;
    out[11] = (uint8_t)(next >> 8);
    for (uint8_t y = 0; y < 16; y++) {
        const uint8_t row = (uint8_t)(glyph->rows[y] >> 8);
        out[24 + y * 2] = out[25 + y * 2] = row;
    }
}

void Sprites_FillDemoBombSlack(
    const PATTERN_BANK *const patterns, uint8_t slack[BOMB_TAIL_SLACK])
{
    const PATTERN *const pattern = &patterns->entries[95];
    ASSERT(
        pattern->data != nullptr && pattern->storage_size >= BOMB_TAIL_SLACK);
    memcpy(
        slack, pattern->data + pattern->storage_size - BOMB_TAIL_SLACK,
        BOMB_TAIL_SLACK);
}

RESULT Sprites_LoadLogo(
    VFS *const files, const ALLOCATOR *const allocator, BFNT *const out)
{
    MUST(M_Bfnt(files, "TOUHOU.DAT", VFS_STREAM, allocator, out));
    FAIL_IF(
        out->width != 64 || out->height != 16 || out->count != 16
            || !out->has_palette || out->bits_per_pixel != 4,
        "TOUHOU.DAT must contain sixteen 64 by 16 logo sprites");
    return OK;
}

RESULT Sprites_LoadGaiji(
    VFS *const files, const VFS_MODE mode, GAIJI *const out)
{
    BFNT font;
    MUST(M_Bfnt(files, "mikoft.bft", mode, &g_HeapAllocator, &font));
    const RESULT result = Text_RegisterGaiji(out, &font);
    Mem_Free((void *)font.pixels);
    return result;
}

RESULT Sprites_LoadScoreHeader(
    VFS *const files, const ALLOCATOR *const allocator, PATTERN_BANK *const out)
{
    BFNT sprites;
    MUST(M_Bfnt(files, "op_h.bft", VFS_STREAM, &g_HeapAllocator, &sprites));
    RESULT result = OK;
    if (sprites.width != 64 || sprites.height != 32 || sprites.count != 2
        || sprites.bits_per_pixel != 4) {
        result = FAIL("op_h.bft must contain two 64 by 32 sprites");
    } else {
        Patterns_Init(out, allocator);
        result = M_AppendPatterns(out, &sprites);
    }
    Mem_Free((void *)sprites.pixels);
    return result;
}

RESULT Sprites_LoadEndingTitles(
    VFS *const files, const ALLOCATOR *const allocator, PATTERN_BANK *const out,
    GFX_COLOR palette[16])
{
    BFNT title;
    MUST(M_Bfnt(files, "endft.bft", VFS_STREAM, &g_HeapAllocator, &title));
    RESULT result = OK;
    if (title.width != 16 || title.height != 32 || title.count != 60
        || title.bits_per_pixel != 4) {
        result = FAIL("endft.bft must contain sixty 16 by 32 sprites");
    } else {
        Patterns_Init(out, allocator);
        result = M_AppendPatterns(out, &title);
        memcpy(palette, title.palette, sizeof(title.palette));
    }
    Mem_Free((void *)title.pixels);
    return result;
}

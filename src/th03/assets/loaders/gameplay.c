#include "th03/assets/loaders/gameplay.h"

#include "th03/assets/loaders/pictures.h"
#include "th03/strings.h"

#include "pc98/translator/bfnt.h"

#include <stdio.h>
#include <string.h>

static const STRING m_ResultLabels[9] = {
    STRING_BONUS_MAX_COMBO,    STRING_BONUS_GAUGE_ATTACKS,
    STRING_BONUS_BOSS_ATTACKS, STRING_BONUS_BOSS_REVERSALS,
    STRING_BONUS_BOSS_PANICS,  STRING_BONUS_TOTAL,
    STRING_BONUS_WINNER,       STRING_BONUS_ALL_CLEAR,
    STRING_BONUS_LIVES_LEFT,
};

static RESULT M_Parse(READER *const reader, FORMATIONS *const out)
{
    while (Reader_Remaining(reader) >= 2) {
        const uint16_t count = Reader_ReadU16(reader);
        if (count == 0) {
            return OK;
        }
        FAIL_IF(
            count > 16 || out->count >= 24,
            "ENEDAT formation capacity exceeded");
        FORMATION *const formation = &out->items[out->count++];
        formation->count = (uint8_t)count;
        for (size_t i = 0; i < count; i++) {
            ENEMY_SCRIPT *const script = &formation->scripts[i];
            script->size = Reader_ReadU8(reader);
            script->data = Reader_Borrow(reader, script->size);
            MUST(Reader_Result(reader));
        }
    }
    return FAIL("ENEDAT terminator missing");
}

static RESULT M_Formations(
    READER *const reader, const ALLOCATOR *const allocator,
    FORMATIONS *const out)
{
    memset(out, 0, sizeof(*out));
    const uint16_t length = Reader_ReadU16(reader);
    const uint16_t reserved = Reader_ReadU16(reader);
    MUST(Reader_Result(reader));
    FAIL_IF(
        reserved != 0 || length > Reader_Remaining(reader),
        "Invalid ENEDAT header");
    uint8_t *const storage = Reader_ReadAlloc(reader, length, allocator);
    MUST(Reader_Result(reader));
    FORMATIONS formations = { .storage = storage, .storage_size = length };
    READER payload;
    Reader_OpenBuffer(&payload, storage, length, nullptr);
    const RESULT result = M_Parse(&payload, &formations);
    Reader_Close(&payload);
    if (!IS_OK(result)) {
        Allocator_Free(allocator, storage, length);
        return result;
    }
    *out = formations;
    return OK;
}

static RESULT M_Bank(
    VFS *const files, const char *const path, const ALLOCATOR *const allocator,
    const int32_t width, const int32_t height, const int32_t count,
    const uint8_t bits, BFNT *const out)
{
    READER reader;
    MUST(Vfs_Open(files, path, VFS_STREAM, &reader));
    const RESULT result = Bfnt_Load(&reader, allocator, out);
    Reader_Close(&reader);
    MUST(result);
    FAIL_IF(
        out->width != width || out->height != height || out->count != count
            || out->bits_per_pixel != bits,
        "Invalid battle pattern geometry: %s", path);
    return OK;
}

static RESULT M_Portrait(
    VFS *const files, const char *const path, const ALLOCATOR *const allocator,
    SPRITE_BANK *const out)
{
    READER reader;
    MUST(Vfs_Open(files, path, VFS_STREAM, &reader));
    const RESULT result = SpriteAssets_LoadMrs(&reader, allocator, out);
    Reader_Close(&reader);
    return result;
}

static RESULT M_Picture(
    VFS *const files, const char *const path, const ALLOCATOR *const allocator,
    const int32_t width, const int32_t height, PI_IMAGE *const out)
{
    MUST(Pictures_Load(files, path, allocator, out));
    FAIL_IF(
        out->width != width || out->height != height,
        "Invalid battle picture geometry: %s", path);
    return OK;
}

RESULT GameplayAssets_Load(
    VFS *const files, const TEXT_FONT *const font,
    const ALLOCATOR *const allocator, GAMEPLAY_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    MUST(M_Picture(files, "EN2.PI", allocator, 640, 48, &out->frame));
    for (size_t i = 0; i < 18; i++) {
        char path[16];
        snprintf(path, sizeof(path), "%02u16.PI", (unsigned)i);
        MUST(M_Picture(files, path, allocator, 320, 16, &out->shots[i][0]));
        snprintf(path, sizeof(path), "%02uEX.PI", (unsigned)i);
        const int32_t height = i < 2 || (i >= 10 && i <= 13) ? 144 : 128;
        MUST(M_Picture(files, path, allocator, 320, height, &out->shots[i][1]));
    }
    for (uint8_t i = 0; i < 18; i++) {
        char path[16];
        snprintf(path, sizeof(path), "%02uCH.BF2", i);
        MUST(M_Bank(files, path, allocator, 32, 32, 9, 4, &out->players[i]));
        snprintf(path, sizeof(path), "%02uBM.MRS", i);
        MUST(M_Portrait(files, path, allocator, &out->bombs[i]));
        snprintf(path, sizeof(path), "%02uEX.MRS", i);
        MUST(M_Portrait(files, path, allocator, &out->portraits[i]));
    }
    MUST(M_Bank(files, "LOSE.BF2", allocator, 64, 32, 4, 4, &out->loss));
    MUST(M_Bank(files, "ROUND.BF2", allocator, 32, 16, 22, 4, &out->round));
    MUST(M_Bank(files, "ZIKICW.BF2", allocator, 32, 16, 16, 4, &out->rings));
    BFNT gaiji;
    MUST(M_Bank(files, "GAMEFT.BFT", allocator, 16, 16, 256, 1, &gaiji));
    TranslatorBfnt_Edits("GAMEFT.BFT", &gaiji, nullptr);
    MUST(FontAssets_LoadGaiji(&gaiji, out->gaiji));
    for (uint8_t i = 0; i < 9; i++) {
        const char *const label = g_Strings[m_ResultLabels[i]];
        MUST(FontAssets_LoadText(font, label, allocator, &out->results[i]));
    }
    READER reader;
    MUST(Vfs_Open(files, "ENEDAT.DAT", VFS_STREAM, &reader));
    const RESULT result = M_Formations(&reader, allocator, &out->formations);
    Reader_Close(&reader);
    return result;
}

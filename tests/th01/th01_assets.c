#include "tests/th01/th01_assets.h"

#include "tests/test_dir.h"
#include "tests/th01/th01_boss.h"
#include "th01/assets/loaders/font_assets.h"
#include "th01/boss.h"
#include "th01/display/draw.h"

#include "core/base/assert.h"
#include "core/base/memory.h"
#include "core/vfs.h"

#include <string.h>

typedef struct {
    GAMEPLAY_ASSETS assets;
    STAGE_DATA_STAGE layouts[5];
    PELLET_ASSETS pellets;
    SHOOTOUT_LASERS_ASSETS lasers;
    MDRV_TRACK track;
    MDRV_EFFECT effects[17];
    uint8_t music_bytes[3];
    uint8_t effect_bytes[118];
} M_ASSETS;

static void M_BossAssets(M_ASSETS *const f, const ALLOCATOR *const a)
{
    char *const directory = TestDir_Prepare("bosses");
    Th01TestBoss_WriteFiles(directory);
    VFS *const vfs = Th01TestBoss_Mount(directory);
    for (BOSS boss = BOSS_SINGYOKU; boss < BOSS_COUNT; boss++) {
        f->assets.bosses[boss] =
            Th01TestBoss_Load(Boss_GetOpponent(boss), vfs, a);
    }
    Vfs_Destroy(vfs);
    Mem_Free(directory);
}

GAMEPLAY_ASSETS *Th01TestAssets_Create(const ALLOCATOR *const a)
{
    M_ASSETS *const f = Allocator_AllocZ(a, sizeof(*f));
    f->assets.stage =
        (PTN) { .count = 34, .pixels = Allocator_Alloc(a, 34 * 1024) };
    memset(f->assets.stage.pixels, PTN_TRANSPARENT, 34 * 1024);
    f->assets.boss_stage = f->assets.stage;
    f->assets.miko = f->assets.stage;
    f->assets.hud.coverage = Allocator_AllocZ(a, 640 * 66);
    f->assets.pellets = &f->pellets;
    f->assets.lasers = &f->lasers;
    DRAW_TEXT_GLYPH glyphs[347] = {};
    for (uint32_t i = 0; i < 95; i++) {
        glyphs[i] = (DRAW_TEXT_GLYPH) { .code_point = i + 32, .width = 8 };
    }
    for (uint32_t i = 0; i < 240; i++) {
        glyphs[95 + i] = (DRAW_TEXT_GLYPH) {
            .code_point = 0xff00 + i,
            .width = i >= 0x61 && i <= 0x9f ? 8 : 16,
        };
    }
    const uint32_t title[] = { 0x6771, 0x65b9, 0x2605, 0x9748, 0x7570, 0x4f1d };
    for (int32_t i = 0; i < 6; i++) {
        glyphs[335 + i] =
            (DRAW_TEXT_GLYPH) { .code_point = title[i], .width = 16 };
    }
    glyphs[341] = (DRAW_TEXT_GLYPH) { .code_point = 0x3000, .width = 16 };
    const uint32_t route[] = { 0x9b54, 0x754c, 0x3078, 0x5730, 0x7344 };
    for (int32_t i = 0; i < 5; i++) {
        glyphs[342 + i] =
            (DRAW_TEXT_GLYPH) { .code_point = route[i], .width = 16 };
    }
    ASSERT(Result_Ignore(
        FontAssets_LoadGlyphs(glyphs, 347, a, &f->assets.hud_font)));
    f->assets.menu_font = f->assets.hud_font;
    f->assets.item_font = f->assets.hud_font;
    f->assets.bonus_font = f->assets.hud_font;
    f->assets.route_font = f->assets.hud_font;
    for (int32_t i = 0; i < 7; i++) {
        f->assets.groups[i].id = i;
        f->assets.groups[i].layouts.stages = f->layouts;
        f->assets.backgrounds[i].pixels = Allocator_AllocZ(a, VIDEO_PAGE_SIZE);
    }
    for (int32_t i = 0; i < 5; i++) {
        f->layouts[i].cells[0][0].card = true;
    }
    const uint8_t effect[] = { 0xeb, 0x80, 0xec, 15, 0x48, 8, 0xff };
    memcpy(f->effect_bytes + 88, effect, sizeof(effect));
    const uint8_t envelope[] = { 128, 64, 16, 96, 3, 7 };
    memcpy(f->effect_bytes + 112, envelope, sizeof(envelope));
    for (int32_t i = 0; i < 17; i++) {
        f->effects[i] = (MDRV_EFFECT) {
            .channel_count = 1,
            .base_channel = 0x40,
            .stream_offsets = { 88 },
        };
    }
    f->assets.effects = (MDRV_EFFECTS) {
        .bytes = f->effect_bytes,
        .size = 118,
        .ssg_offset = 112,
        .ssg_count = 1,
        .effects = f->effects,
        .effect_count = 17,
    };
    memcpy(f->music_bytes, (const uint8_t[]) { 0x90, 255, 0xff }, 3);
    f->track = (MDRV_TRACK) { .channel = 0x80 };
    for (int32_t i = 0; i < MUSIC_SONG_COUNT; i++) {
        f->assets.music.songs[i] = (MDRV_MUSIC) {
            .bytes = f->music_bytes,
            .size = 3,
            .fm_offset = 3,
            .tracks = &f->track,
            .track_count = 1,
        };
    }
    M_BossAssets(f, a);
    return &f->assets;
}

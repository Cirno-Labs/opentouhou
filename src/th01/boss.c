#include "th01/boss.h"

#include "th01/audio.h"
#include "th01/bomb.h"
#include "th01/display/colors.h"
#include "th01/display/sprite.h"
#include "th01/hud.h"
#include "th01/player.h"
#include "th01/score.h"
#include "th01/session.h"
#include "th01/shot_pool.h"
#include "th01/wait.h"

#include "core/base/assert.h"
#include "core/base/hook.h"
#include "core/vfs/mount.h"
#include "pc98/zun/math16.h"

#include <string.h>

static BOSS_STATE *m_Selected;
static const BOSS_STATE *m_Boss;

const BOSS_STATE *const *const g_Boss = &m_Boss;

void Boss_Init(void)
{
    Boss_Deselect();
}

int16_t Boss_PickByDifficulty(
    const int16_t easy, const int16_t normal, const int16_t hard,
    const int16_t lunatic)
{
    switch (g_Session->settings.difficulty) {
    case DIFFICULTY_EASY:
        return easy;
    case DIFFICULTY_HARD:
        return hard;
    case DIFFICULTY_LUNATIC:
        return lunatic;
    default:
        return normal;
    }
}

RESULT Boss_LoadBos(
    VFS *const files, const char *const name, const ALLOCATOR *const allocator,
    BOS *const out)
{
    READER reader;
    MUST(Vfs_Open(files, name, VFS_IN_MEMORY, &reader));
    const RESULT result = SpriteAssets_LoadBos(&reader, allocator, out);
    Reader_Close(&reader);
    return result;
}

RESULT Boss_LoadBackground(
    VFS *const files, const char *const name, const ALLOCATOR *const allocator,
    PI_IMAGE *const out)
{
    READER reader;
    MUST(Vfs_Open(files, name, VFS_IN_MEMORY, &reader));
    const RESULT result = Pi_Load(&reader, allocator, out);
    Reader_Close(&reader);
    return result;
}

void Boss_Select(BOSS_STATE *const state)
{
    m_Selected = state;
    m_Boss = state;
}

void Boss_Deselect(void)
{
    m_Selected = nullptr;
    m_Boss = nullptr;
}

void Boss_AnnounceSetup(void)
{
    Hook_Call(BOSS_EVENT_SETUP, &m_Selected->hp);
}

const BOSS_OPPONENT *Boss_GetOpponent(const BOSS boss)
{
    static const BOSS_OPPONENT *const opponents[] = {
        [BOSS_SINGYOKU] = &g_BossSingyoku,
        [BOSS_YUUGENMAGAN] = &g_BossYuugenMagan,
        [BOSS_MIMA] = &g_BossMima,
        [BOSS_KIKURI] = &g_BossKikuri,
        [BOSS_ELIS] = &g_BossElis,
        [BOSS_SARIEL] = &g_BossSariel,
        [BOSS_KONNGARA] = &g_BossKonngara,
    };
    ASSERT(boss > BOSS_NONE && boss < BOSS_COUNT);
    return opponents[boss];
}

typedef struct {
    const BOS *entities[BOSS_ENTITY_SLOTS];
    const BOS *animations[BOSS_ANIMATION_SLOTS];
} BOSS_SPRITES;

typedef enum {
    BOSS_PUT,
    BOSS_ERASE,
    BOSS_RESTORE_PUT,
    BOSS_ANIMATION_PUT,
} BOSS_PUT_KIND;

static BOSS_SPRITES m_Sprites;

static RESULT M_Validate(const BOS *const sprites)
{
    FAIL_IF(sprites == nullptr, "Missing boss sprites");
    FAIL_IF(
        sprites->pixels == nullptr || sprites->coverage == nullptr,
        "Missing boss sprite storage");
    FAIL_IF(
        sprites->width < 16 || sprites->width > 2032 || sprites->width % 16 != 0
            || sprites->height < 1 || sprites->height > 255,
        "Invalid boss sprite dimensions");
    FAIL_IF(
        sprites->count < 1 || sprites->count > 8,
        "Invalid boss sprite image count");
    return OK;
}

static BOSS_METADATA M_Metadata(const BOS *const sprites, const uint8_t slot)
{
    return (BOSS_METADATA) {
        .width_bytes = (int16_t)(sprites->width / 8),
        .height = (int16_t)sprites->height,
        .count = (int16_t)sprites->count,
        .slot = slot,
    };
}

static bool M_Location(
    const int32_t plane, const uint32_t offset, uint32_t *const byte,
    int32_t *const target)
{
    static const uint32_t bases[4] = { 0xa8000, 0xb0000, 0xb8000, 0xe0000 };
    const uint32_t address = bases[plane] + offset;
    for (int32_t i = 0; i < 4; i++) {
        if (address >= bases[i] && address - bases[i] < 32000) {
            *byte = address - bases[i];
            *target = i;
            return true;
        }
    }
    return false;
}

static uint8_t M_ReadByte(
    const int32_t page, const int32_t plane, const uint32_t offset)
{
    uint32_t byte;
    int32_t target;
    if (!M_Location(plane, offset, &byte, &target)) {
        return 0;
    }
    uint8_t value = 0;
    for (int32_t bit = 0; bit < 8; bit++) {
        if ((g_Video->pages[page][byte * 8 + bit] & (1u << target)) != 0) {
            value |= 0x80u >> bit;
        }
    }
    return value;
}

static void M_WriteByte(
    const int32_t page, const int32_t plane, const uint32_t offset,
    const uint8_t value)
{
    uint32_t byte;
    int32_t target;
    if (!M_Location(plane, offset, &byte, &target)) {
        return;
    }
    const uint8_t mask = (uint8_t)(1u << target);
    for (int32_t bit = 0; bit < 8; bit++) {
        uint8_t *const pixel = &g_Video->pages[page][byte * 8 + bit];
        const int32_t set = (value & (0x80u >> bit)) != 0 ? mask : 0;
        *pixel = (uint8_t)((*pixel & ~mask) | set);
    }
}

static uint16_t M_ReadWord(
    const int32_t page, const int32_t plane, const uint16_t offset)
{
    const uint8_t low = M_ReadByte(page, plane, offset);
    const uint8_t high = M_ReadByte(page, plane, (uint32_t)offset + 1);
    return (uint16_t)(low | high << 8);
}

static void M_WriteWord(
    const int32_t page, const int32_t plane, const uint16_t offset,
    const uint16_t value)
{
    M_WriteByte(page, plane, offset, (uint8_t)value);
    M_WriteByte(page, plane, (uint32_t)offset + 1, (uint8_t)(value >> 8));
}

static void M_EraseByte(
    const int32_t page, const uint32_t offset, const uint8_t mask)
{
    const uint32_t byte = offset & 0x7fffu;
    if (byte < 32000) {
        for (int32_t bit = 0; bit < 8; bit++) {
            if ((mask & (0x80u >> bit)) != 0) {
                g_Video->pages[page][byte * 8 + bit] = 0;
            }
        }
    }
}

static void M_EraseWord(
    const int32_t page, const uint16_t offset, const uint16_t mask)
{
    M_EraseByte(page, offset, (uint8_t)mask);
    M_EraseByte(page, (uint32_t)offset + 1, (uint8_t)(mask >> 8));
}

static const BOS *M_Get(
    const BOSS_METADATA *const metadata, const BOS *const sprites,
    const int16_t image)
{
    if (sprites == nullptr || image < 0 || image >= metadata->count
        || image >= sprites->count || metadata->width_bytes <= 0
        || metadata->width_bytes % 2 != 0 || metadata->height <= 0
        || (int32_t)metadata->width_bytes * 8 * metadata->height
            > sprites->width * sprites->height) {
        return nullptr;
    }
    return sprites;
}

static uint16_t M_SourceWord(
    const BOS *const sprites, const int16_t image, const int32_t word,
    const int32_t plane)
{
    const size_t start =
        (size_t)image * sprites->width * sprites->height + word * 16;
    uint16_t value = 0;
    for (int32_t bit = 0; bit < 16; bit++) {
        const bool set = plane < 0
            ? sprites->coverage[start + bit] != 0
            : (sprites->pixels[start + bit] & (1u << plane)) != 0;
        if (set) {
            value |= (uint16_t)(0x80u >> (bit % 8)) << (bit / 8 * 8);
        }
    }
    return value;
}

// Restores the 16 pixels at offset on page 0 from page 1 and puts the
// sprite's word over them, as M_Full's planar reads and writes do when
// both bytes lie in the first 32000 of each plane.
static void M_RestoreWord(
    const BOS *const sprites, const int16_t image, const int32_t word,
    const uint16_t offset)
{
    const size_t start =
        (size_t)image * sprites->width * sprites->height + word * 16;
    const uint8_t *const back = g_Video->pages[1] + (size_t)offset * 8;
    uint8_t *const pixels = g_Video->pages[0] + (size_t)offset * 8;
    for (size_t bit = 0; bit < 16; bit++) {
        const uint8_t under =
            sprites->coverage[start + bit] != 0 ? 0 : back[bit] & 15;
        const uint8_t sprite = sprites->pixels[start + bit] & 15;
        pixels[bit] = (uint8_t)((pixels[bit] & ~15) | under | sprite);
    }
}

static void M_Full(
    const BOSS_METADATA *const metadata, const BOS *const sprites,
    const int16_t left, const int16_t top, const int16_t image,
    const BOSS_PUT_KIND kind)
{
    if (M_Get(metadata, sprites, image) == nullptr) {
        return;
    }
    int16_t row_offset = Math16_Wrap(left / 8 + top * 80);
    int32_t source = 0;
    for (int32_t y = 0; y < metadata->height; y++) {
        int16_t offset = row_offset;
        const int32_t intended = row_offset / 80 + (left < 0 ? 1 : 0);
        for (int32_t word = 0; word < metadata->width_bytes / 2; word++) {
            const bool plain = kind == BOSS_PUT || kind == BOSS_ANIMATION_PUT;
            if (offset / 80 == intended
                && (plain
                    || (offset >= 0
                        && Math16_Wrap(offset + 1) / 80 == intended))) {
                const uint16_t coverage =
                    M_SourceWord(sprites, image, source, -1);
                const uint16_t address = (uint16_t)offset;
                if (kind == BOSS_RESTORE_PUT && address < 31999) {
                    Video_AccessPage(0);
                    M_RestoreWord(sprites, image, source, address);
                } else if (kind == BOSS_RESTORE_PUT) {
                    uint16_t background[4];
                    for (int32_t plane = 0; plane < 4; plane++) {
                        background[plane] =
                            M_ReadWord(1, plane, address) & ~coverage;
                    }
                    Video_AccessPage(0);
                    for (int32_t plane = 0; plane < 4; plane++) {
                        const uint16_t sprite =
                            M_SourceWord(sprites, image, source, plane);
                        M_WriteWord(
                            0, plane, address,
                            (uint16_t)(background[plane] | sprite));
                    }
                } else if (kind == BOSS_ERASE) {
                    Video_AccessPage(0);
                    M_EraseWord(0, address, coverage);
                    for (int32_t plane = 0; plane < 4; plane++) {
                        const int32_t back =
                            M_ReadWord(1, plane, address) & coverage;
                        M_WriteWord(
                            0, plane, address,
                            (uint16_t)(M_ReadWord(0, plane, address) | back));
                    }
                } else if (coverage != 0 || kind == BOSS_ANIMATION_PUT) {
                    M_EraseWord(g_Video->drawing_page, address, coverage);
                    for (int32_t plane = 0; plane < 4; plane++) {
                        const uint16_t under =
                            M_ReadWord(g_Video->drawing_page, plane, address);
                        const uint16_t sprite =
                            M_SourceWord(sprites, image, source, plane);
                        M_WriteWord(
                            g_Video->drawing_page, plane, address,
                            (uint16_t)(under | sprite));
                    }
                }
            }
            offset = Math16_Wrap(offset + 2);
            source++;
        }
        row_offset = Math16_Wrap(row_offset + 80);
        if (row_offset >= 32000) {
            break;
        }
    }
    if (kind == BOSS_ERASE) {
        Video_AccessPage(0);
    }
}

static uint16_t M_ShiftSigned(const uint16_t word, const int32_t shift)
{
    const int32_t value = Math16_Wrap(word);
    const int32_t divisor = 1 << shift;
    const int32_t right = value / divisor - (value % divisor < 0);
    return (uint16_t)((uint32_t)right + ((uint32_t)word << (16 - shift)));
}

static void M_Line(
    const BOSS_ENTITY *const entity, const int16_t left, const int16_t top,
    const int16_t image, const int16_t row, const bool restore)
{
    ASSERT(row >= 0 && row < entity->sprites.height);
    ASSERT(entity->sprites.slot < BOSS_ENTITY_SLOTS);
    const BOS *const sprites = m_Sprites.entities[entity->sprites.slot];
    if (M_Get(&entity->sprites, sprites, image) == nullptr) {
        return;
    }
    const int32_t shift = (uint16_t)left & 7;
    const int16_t row_offset =
        Math16_Wrap(left / 8 - (left % 8 < 0) + top * 80);
    const int32_t intended = row_offset / 80 + (left < 0 ? 1 : 0);
    int16_t offset = row_offset;
    for (int32_t word = 0; word < entity->sprites.width_bytes / 2; word++) {
        const int32_t source = entity->sprites.width_bytes / 2 * row + word;
        if (offset / 80 == intended) {
            const uint16_t coverage = M_SourceWord(sprites, image, source, -1);
            const uint16_t address = (uint16_t)offset;
            if (restore) {
                const uint16_t alpha = (uint16_t)~coverage;
                const uint32_t wide = alpha;
                const uint16_t rotated = shift == 0
                    ? alpha
                    : (uint16_t)((wide >> shift) | (wide << (16 - shift)));
                uint16_t background[4];
                for (int32_t plane = 0; plane < 4; plane++) {
                    background[plane] = M_ReadWord(1, plane, address) & rotated;
                }
                Video_AccessPage(0);
                for (int32_t plane = 0; plane < 4; plane++) {
                    const uint16_t foreground =
                        M_SourceWord(sprites, image, source, plane);
                    const uint16_t ink = shift == 0
                        ? foreground
                        : M_ShiftSigned(foreground, shift);
                    M_WriteWord(
                        0, plane, address, (uint16_t)(background[plane] | ink));
                }
            } else {
                for (int32_t byte = 0; byte < 2; byte++) {
                    const uint8_t mask = (uint8_t)(coverage >> (byte * 8));
                    M_EraseByte(
                        g_Video->drawing_page, (uint32_t)address + byte,
                        (uint8_t)(mask >> shift));
                    if (shift != 0) {
                        M_EraseByte(
                            g_Video->drawing_page, (uint32_t)address + byte + 1,
                            (uint8_t)((uint32_t)mask << (8 - shift)));
                    }
                    for (int32_t part = 0; part < (shift == 0 ? 1 : 2);
                         part++) {
                        for (int32_t plane = 0; plane < 4; plane++) {
                            const uint16_t sprite_word =
                                M_SourceWord(sprites, image, source, plane);
                            const uint8_t value =
                                (uint8_t)(sprite_word >> (byte * 8));
                            const uint32_t at = (uint32_t)address + byte + part;
                            const uint8_t dots = part == 0
                                ? value >> shift
                                : (uint8_t)((uint32_t)value << (8 - shift));
                            M_WriteByte(
                                g_Video->drawing_page, plane, at,
                                M_ReadByte(g_Video->drawing_page, plane, at)
                                    | dots);
                        }
                    }
                }
            }
        }
        offset = Math16_Wrap(offset + 2);
    }
}

void BossEntity_InitAll(void)
{
    memset(&m_Sprites, 0, sizeof(m_Sprites));
}

RESULT BossEntity_Bind(
    BOSS_ENTITY *const entity, const uint8_t slot, const BOS *const sprites)
{
    FAIL_IF(slot >= BOSS_ENTITY_SLOTS, "Invalid boss entity slot");
    MUST(M_Validate(sprites));
    m_Sprites.entities[slot] = sprites;
    entity->sprites = M_Metadata(sprites, slot);
    return OK;
}

RESULT BossAnimation_Bind(
    BOSS_ANIMATION *const animation, const uint8_t slot,
    const BOS *const sprites)
{
    FAIL_IF(slot >= BOSS_ANIMATION_SLOTS, "Invalid boss animation slot");
    MUST(M_Validate(sprites));
    m_Sprites.animations[slot] = sprites;
    animation->sprites = M_Metadata(sprites, slot);
    return OK;
}

void BossEntity_CopyMetadata(
    BOSS_ENTITY *const entity, const BOSS_ENTITY *const source)
{
    entity->sprites = source->sprites;
}

void BossEntity_SetPosition(
    BOSS_ENTITY *const entity, const int16_t left, const int16_t top,
    const BOSS_BOUNDS clamp)
{
    entity->left = left;
    entity->top = top;
    entity->move_clamp = clamp;
}

void BossEntity_SetOrbHitbox(
    BOSS_ENTITY *const entity, const BOSS_BOUNDS bounds)
{
    entity->orb_hitbox = (BOSS_BOUNDS) {
        .left = Math16_Wrap(bounds.left + ORB_HITBOX_MAX_X - ORB_HITBOX_MIN_X),
        .right =
            Math16_Wrap(bounds.right - ORB_HITBOX_MAX_X + ORB_HITBOX_MIN_X),
        .top = Math16_Wrap(bounds.top + ORB_HITBOX_MAX_Y - ORB_HITBOX_MIN_Y),
        .bottom =
            Math16_Wrap(bounds.bottom - ORB_HITBOX_MAX_Y + ORB_HITBOX_MIN_Y),
    };
}

bool BossEntity_HitTestOrb(const BOSS_ENTITY *const entity)
{
    return !entity->orb_inactive
        && Math16_Wrap(
               entity->orb_hitbox.left + entity->left - ORB_HITBOX_MAX_X)
        <= g_Orb->previous_left
        && Math16_Wrap(
               entity->orb_hitbox.right + entity->left - ORB_HITBOX_MIN_X)
        >= g_Orb->previous_left
        && Math16_Wrap(entity->top + entity->orb_hitbox.top - ORB_HITBOX_MAX_Y)
        <= g_Orb->previous_top
        && Math16_Wrap(
               entity->top + entity->orb_hitbox.bottom - ORB_HITBOX_MIN_Y)
        >= g_Orb->previous_top;
}

void BossEntity_Move(
    BOSS_ENTITY *const entity, const int16_t delta_x, const int16_t delta_y)
{
    entity->previous_left = entity->left;
    entity->previous_top = entity->top;
    entity->left = Math16_Wrap(entity->left + delta_x);
    if (entity->move_clamp.left > entity->left) {
        entity->left = entity->move_clamp.left;
    }
    if (entity->move_clamp.right < entity->left) {
        entity->left = entity->move_clamp.right;
    }
    entity->top = Math16_Wrap(entity->top + delta_y);
    if (entity->top < entity->move_clamp.top) {
        entity->top = entity->move_clamp.top;
    }
    if (entity->top > entity->move_clamp.bottom) {
        entity->top = entity->move_clamp.bottom;
    }
}

void BossEntity_Put(
    const BOSS_ENTITY *const e, const int16_t x, const int16_t y,
    const int16_t image)
{
    ASSERT(e->sprites.slot < BOSS_ENTITY_SLOTS);
    M_Full(
        &e->sprites, m_Sprites.entities[e->sprites.slot], x, y, image,
        BOSS_PUT);
}

void BossEntity_Erase(
    const BOSS_ENTITY *const e, const int16_t x, const int16_t y,
    const int16_t image)
{
    ASSERT(e->sprites.slot < BOSS_ENTITY_SLOTS);
    M_Full(
        &e->sprites, m_Sprites.entities[e->sprites.slot], x, y, image,
        BOSS_ERASE);
}

void BossEntity_RestorePut(
    const BOSS_ENTITY *const e, const int16_t x, const int16_t y,
    const int16_t image)
{
    ASSERT(e->sprites.slot < BOSS_ENTITY_SLOTS);
    M_Full(
        &e->sprites, m_Sprites.entities[e->sprites.slot], x, y, image,
        BOSS_RESTORE_PUT);
}

void BossEntity_PutLine(
    const BOSS_ENTITY *const e, const int16_t x, const int16_t y,
    const int16_t image, const int16_t row)
{
    M_Line(e, x, y, image, row, false);
}

void BossEntity_RestorePutLine(
    const BOSS_ENTITY *const e, const int16_t x, const int16_t y,
    const int16_t image, const int16_t row)
{
    M_Line(e, x, y, image, row, true);
}

void BossEntity_WavePut(
    const BOSS_ENTITY *const e, const int16_t x, const int16_t y,
    const int16_t image, const int16_t wavelength, const int16_t amplitude,
    const int16_t phase)
{
    ASSERT(wavelength != 0);
    int16_t angle = phase;
    for (int32_t row = 0; row < e->sprites.height; row++) {
        const int16_t left = Math16_Wrap(x + Math16_Wave(amplitude, angle));
        angle = Math16_Wrap(angle + 256 / wavelength);
        BossEntity_PutLine(e, left, Math16_Wrap(y + row), image, (int16_t)row);
    }
}

void BossAnimation_Put(const BOSS_ANIMATION *const a)
{
    ASSERT(a->sprites.slot < BOSS_ANIMATION_SLOTS);
    M_Full(
        &a->sprites, m_Sprites.animations[a->sprites.slot], a->left, a->top,
        a->image, BOSS_ANIMATION_PUT);
}

void BossEntity_EraseRect(const BOSS_ENTITY *const e)
{
    Sprite_Restore16(
        e->left, e->top, (int16_t)(e->sprites.width_bytes * 8),
        e->sprites.height);
}

void BossEntity_LockedMovePut(
    BOSS_ENTITY *const e, const int16_t dx, const int16_t dy,
    const int16_t frames, const bool restore)
{
    if (e->lock_frame == 0) {
        BossEntity_Move(e, dx, dy);
        if (restore) {
            const int16_t left = dx > 0
                ? (int16_t)(e->previous_left / 8 * 8)
                : Math16_Wrap(e->left / 8 * 8 + e->sprites.width_bytes * 8);
            Sprite_Restore16(left, e->previous_top, 8, e->sprites.height);
            const int16_t top = e->top > e->previous_top
                ? e->previous_top
                : Math16_Wrap(e->top + e->sprites.height);
            const int16_t difference = Math16_Wrap(e->top - e->previous_top);
            Sprite_Restore16(
                e->previous_left, top, (int16_t)(e->sprites.width_bytes * 8),
                Math16_Wrap(difference < 0 ? -difference : difference));
            BossEntity_RestorePut(e, e->left, e->top, e->image);
        } else {
            BossEntity_Put(e, e->left, e->top, e->image);
        }
        e->lock_frame = 1;
    } else if (e->lock_frame >= frames) {
        e->lock_frame = 0;
    } else {
        e->lock_frame = Math16_Wrap(e->lock_frame + 1);
    }
}

static void M_Whiteout(void)
{
    COLORS saved = g_Colors->saved;
    for (int32_t color = 0; color < 16; color++) {
        for (int32_t component = 0; component < 3; component++) {
            int8_t *const value = &saved.colors[color][component];
            if (*value < 15) {
                (*value)++;
            }
        }
    }
    Colors_Set(&saved);
}

static bool M_Whitein(const COLORS *const post_defeat)
{
    int32_t done = 0;
    COLORS saved = g_Colors->saved;
    for (int32_t color = 0; color < 16; color++) {
        for (int32_t component = 0; component < 3; component++) {
            int8_t *const value = &saved.colors[color][component];
            const int8_t target = post_defeat->colors[color][component];
            ASSERT(target >= 0 && target <= 15);
            if (*value > target) {
                (*value)--;
            } else {
                done++;
            }
        }
    }
    Colors_Set(&saved);
    return done == 48;
}

static void M_Restore(BOSS_DEFEAT *const defeat, const PTN *const miko)
{
    defeat->frame = 0;
    Colors_SetGray(15);
    Video_AccessPage(1);
    Video_CopyRect(1, 0, 0, VIDEO_WIDTH, VIDEO_HEIGHT, 0, 0, 0);
    Video_AccessPage(0);
    Sprite_PtnPut(miko, 0, -1, g_Player->left, PLAYER_TOP);
    defeat->phase = BOSS_DEFEAT_WHITEIN;
}

RESULT BossDefeat_CheckSprites(const PTN *const miko)
{
    FAIL_IF(
        miko->count < 1 || miko->pixels == nullptr,
        "Missing default player sprite");
    return OK;
}

void BossDefeat_Begin(BOSS_DEFEAT *const defeat, const BOSS_DEFEAT_KIND kind)
{
    ASSERT(defeat->phase == BOSS_DEFEAT_DONE);
    ASSERT(kind == BOSS_DEFEAT_REGULAR || kind == BOSS_DEFEAT_SINGYOKU);
    *defeat = (BOSS_DEFEAT) { .phase = BOSS_DEFEAT_SCROLL_WAIT, .kind = kind };
    Wait_BeginEdge(&defeat->wait);
}

bool BossDefeat_Resume(
    BOSS_DEFEAT *const defeat, const COLORS *const post_defeat,
    const PTN *const miko, const int16_t *const origin_top)
{
    while (true) {
        switch (defeat->phase) {
        case BOSS_DEFEAT_DONE:
            return true;
        case BOSS_DEFEAT_SCROLL_WAIT:
            if (!Wait_EdgeReady(&defeat->wait)) {
                return false;
            }
            Video_SetScroll(0);
            defeat->top = Math16_Wrap(
                *origin_top + (defeat->kind == BOSS_DEFEAT_SINGYOKU ? 48 : 16));
            ASSERT(defeat->top >= 0 && defeat->top < VIDEO_HEIGHT);
            defeat->bottom = defeat->top;
            defeat->phase = BOSS_DEFEAT_WHITEOUT;
            break;
        case BOSS_DEFEAT_WHITEOUT: {
            if (defeat->top >= 0) {
                Video_HorizontalLine(0, VIDEO_WIDTH - 1, defeat->top, 7);
            }
            if (defeat->bottom < VIDEO_HEIGHT) {
                Video_HorizontalLine(0, VIDEO_WIDTH - 1, defeat->bottom, 7);
            }
            const int16_t distance =
                defeat->kind == BOSS_DEFEAT_SINGYOKU ? 1 : 2;
            defeat->top -= distance;
            defeat->bottom += distance;
            defeat->frame++;
            if (defeat->top < 0 && defeat->bottom >= VIDEO_HEIGHT) {
                M_Restore(defeat, miko);
                break;
            }
            if (defeat->frame % (defeat->kind == BOSS_DEFEAT_SINGYOKU ? 15 : 7)
                == 0) {
                M_Whiteout();
            }
            defeat->phase = BOSS_DEFEAT_WHITEOUT_DELAY;
            break;
        }
        case BOSS_DEFEAT_WHITEOUT_DELAY:
            if (!Wait_DelayReady(1)) {
                return false;
            }
            defeat->phase = BOSS_DEFEAT_WHITEOUT;
            break;
        case BOSS_DEFEAT_WHITEIN:
            defeat->frame++;
            if (defeat->frame % (defeat->kind == BOSS_DEFEAT_SINGYOKU ? 15 : 5)
                    == 0
                && M_Whitein(post_defeat)) {
                defeat->phase = BOSS_DEFEAT_DONE;
                return true;
            }
            defeat->phase = BOSS_DEFEAT_WHITEIN_DELAY;
            break;
        case BOSS_DEFEAT_WHITEIN_DELAY:
            if (!Wait_DelayReady(1)) {
                return false;
            }
            defeat->phase = BOSS_DEFEAT_WHITEIN;
            break;
        }
    }
}

static void M_Flash(const uint8_t *const colors, const uint8_t count)
{
    for (uint32_t i = 0; i < count; i++) {
        ASSERT(colors[i] < 16);
        Colors_SetColor(colors[i], 15, 15, 15);
    }
}

void BossHit_Update(
    BOSS_HIT *const hit, int16_t *const hp, const COLORS *const boss_palette,
    const uint8_t *const flash_colors, const uint8_t flash_count,
    const int16_t hit_score, const bool orb_hit, const BOSS_SHOT_HITBOX box)
{
    ShotPool_HitTestBoss(
        box.left, box.top, box.width_minus_shot, box.height_minus_shot);
    if ((orb_hit && !hit->invincible)
        || Bomb_DealsDamage(g_Session->lives, g_Session->frame_rand)) {
        hit->frame = 0;
        M_Flash(flash_colors, flash_count);
        *hp = Math16_Wrap(*hp - 1);
        hit->invincible = true;
        const ORB *const orb = g_Orb;
        if (orb->velocity_x == ORB_X_LEFT_4
            || orb->velocity_x == ORB_X_LEFT_8) {
            Orb_SetVelocityX(ORB_X_RIGHT_4);
        } else if (
            orb->velocity_x == ORB_X_RIGHT_4
            || orb->velocity_x == ORB_X_RIGHT_8) {
            Orb_SetVelocityX(ORB_X_LEFT_4);
        } else if (orb->velocity_x == ORB_X_STILL) {
            Orb_SetVelocityX(orb->left < 304 ? ORB_X_RIGHT_4 : ORB_X_LEFT_4);
        }
        Score_AddPoints((uint32_t)(int32_t)hit_score);
        Score_Put();
        Audio_PlayEffect(AUDIO_EFFECT_BOSS_HIT);
        Hud_DecrementHp(*hp);
    }
    if (hit->invincible && hit->frame < 40) {
        if (hit->frame % 4 == 2) {
            M_Flash(flash_colors, flash_count);
        } else if (hit->frame % 4 == 0) {
            Colors_Set(boss_palette);
        }
    } else if (hit->frame > 40) {
        Colors_Set(boss_palette);
        hit->frame = 0;
        hit->invincible = false;
    }
}

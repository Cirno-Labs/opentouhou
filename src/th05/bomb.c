#include "th05/bomb.h"

#include "th05/audio.h"
#include "th05/background.h"
#include "th05/bullet_pool.h"
#include "th05/display/video.h"
#include "th05/item_pool.h"

#include "core/base/assert.h"
#include "pc98/zun/palette.h"

#include <string.h>

// The stage whose scroll the bomb never stops or resumes.
#define FIXED_STAGE 5

static struct {
    BOMB view;
    const BOMB_ASSETS *assets;
    const BOMB_STRATEGY *strategy;
    MATH16_VECTOR stray;
    uint8_t stage;
    bool begun;
} m_Bomb;

const BOMB *const g_Bomb = &m_Bomb.view;

static const BOMB_STRATEGY *const m_Strategies[CHARACTER_COUNT] = {
    [CHARACTER_REIMU] = &g_BombReimu,
    [CHARACTER_MARISA] = &g_BombMarisa,
    [CHARACTER_MIMA] = &g_BombMima,
    [CHARACTER_YUUKA] = &g_BombYuuka,
};

static RESULT M_Load(
    VFS *const files, const BOMB_STRATEGY *const strategy,
    const ALLOCATOR *const allocator, BOMB_ASSETS *const out)
{
    READER reader;
    MUST(Vfs_Open(files, strategy->mask_path, VFS_STREAM, &reader));
    RESULT result = SpriteAssets_LoadMasks(&reader, &out->masks);
    Reader_Close(&reader);
    MUST(result);
    MUST(Vfs_Open(files, strategy->picture_path, VFS_STREAM, &reader));
    result = SpriteAssets_LoadCdg(&reader, allocator, &out->picture);
    Reader_Close(&reader);
    MUST(result);
    FAIL_IF(
        out->picture.count < 1 || out->picture.layout != CDG_COLORS,
        "Invalid bomb picture layout");
    return OK;
}

// Lowers the dream gauge by one, down to 1, on every second frame while
// the boss fills its HP or without a boss, and on every fourth otherwise;
// redraws it either way.
static void M_DecayDream(const uint8_t boss_phase)
{
    const uint8_t frame = m_Bomb.view.frame;
    if (frame % 2 != 0 || (boss_phase != 0 && frame % 4 == 0)) {
        return;
    }
    const uint8_t dream = g_ItemPool->dream;
    ItemPool_SetDream(dream > 1 ? (uint8_t)(dream - 1) : dream);
}

RESULT Bomb_Load(
    VFS *const files, const CHARACTER character,
    const BFNT_PATTERN_BANK *const patterns, const uint16_t first,
    const ALLOCATOR *const allocator, BOMB_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    FAIL_IF(
        character < 0 || character >= CHARACTER_COUNT,
        "Invalid bomb character");
    ASSERT(patterns != nullptr && patterns->bytes != nullptr);
    ASSERT(
        first <= BOMB_SHAPE_PATTERN
        && BOMB_SHAPE_PATTERN - first < patterns->count);
    MUST(M_Load(files, m_Strategies[character], allocator, out));
    out->patterns = patterns;
    out->first = first;
    return OK;
}

void Bomb_Begin(const BOMB_ASSETS *const assets, const CHARACTER character)
{
    ASSERT(!m_Bomb.begun && character >= 0 && character < CHARACTER_COUNT);
    ASSERT(assets->picture.count >= 1 && assets->picture.pixels != nullptr);
    ASSERT(assets->picture.layout == CDG_COLORS);
    ASSERT(assets->patterns != nullptr && assets->first <= BOMB_SHAPE_PATTERN);
    ASSERT(BOMB_SHAPE_PATTERN - assets->first < assets->patterns->count);
    memset(&m_Bomb, 0, sizeof(m_Bomb));
    m_Bomb.assets = assets;
    m_Bomb.strategy = m_Strategies[character];
    m_Bomb.strategy->reset();
    m_Bomb.begun = true;
    Bomb_ResetStage(0);
}

void Bomb_End(void)
{
    memset(&m_Bomb, 0, sizeof(m_Bomb));
}

void Bomb_ResetStage(const uint8_t stage)
{
    ASSERT(m_Bomb.begun && stage <= 6);
    m_Bomb.view.active = false;
    m_Bomb.view.background = BOMB_BACKGROUND_NONE;
    m_Bomb.stage = stage;
}

void Bomb_SetStrayNode(const MATH16_VECTOR value)
{
    ASSERT(m_Bomb.begun);
    m_Bomb.stray = value;
}

uint8_t Bomb_Start(void)
{
    ASSERT(m_Bomb.begun && !m_Bomb.view.active);
    m_Bomb.view.active = true;
    m_Bomb.view.frame = 0;
    BulletPool_SetClearTime(m_Bomb.strategy->clear_time);
    m_Bomb.view.background = BOMB_BACKGROUND_CAPTURED;
    Audio_PlayEffect(AUDIO_EFFECT_BOMB);
    ItemPool_SetPull(true);
    return m_Bomb.strategy->invincibility;
}

BOMB_FRAME_RESULT Bomb_UpdateAndDraw(
    const uint16_t stage_frame, const uint16_t scroll_line,
    const MATH16_VECTOR player, const uint8_t boss_phase)
{
    ASSERT(m_Bomb.begun);
    BOMB_FRAME_RESULT result = {};
    if (!m_Bomb.view.active) {
        return result;
    }
    const BOMB_STRATEGY *const strategy = m_Bomb.strategy;
    const uint8_t frame = m_Bomb.view.frame;
    const bool scrolls = m_Bomb.stage != FIXED_STAGE;
    if (frame < strategy->mask_frames) {
        Background_SetMaskColor(15);
        Background_DrawMask(&m_Bomb.assets->masks, frame / 2);
    } else if (frame < strategy->fade_frame) {
        if (frame == strategy->stop_frame) {
            result.scroll = BOMB_SCROLL_STOP;
            Video_ScrollUp(0);
            m_Bomb.view.background = BOMB_BACKGROUND_NONE;
        }
        const BOMB_DRAW draw = {
            .assets = m_Bomb.assets,
            .frame = frame,
            .stage_frame = stage_frame,
            .player = player,
            .stray = m_Bomb.stray,
        };
        result.palette_changed = strategy->draw(&draw);
        M_DecayDream(boss_phase);
    } else if (frame < strategy->end_frame) {
        if (frame == strategy->fade_frame) {
            Audio_PlayEffect(AUDIO_EFFECT_VOLLEY);
            if (scrolls) {
                result.scroll = BOMB_SCROLL_RESUME;
            }
            ItemPool_SetPull(false);
        }
        m_Bomb.view.background = BOMB_BACKGROUND_CURRENT;
        const int16_t faded =
            (frame - strategy->fade_frame) * strategy->fade_step;
        Palette_SetToneQuiet(192 - faded);
        result.palette_changed = true;
        if (frame == strategy->scroll_frame && scrolls) {
            Video_ScrollUp(scroll_line);
        }
    } else {
        m_Bomb.view.active = false;
        Palette_SetToneQuiet(100);
        result.palette_changed = true;
    }
    m_Bomb.view.frame++;
    return result;
}

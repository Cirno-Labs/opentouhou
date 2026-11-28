#include "th02/bosses/boss.h"

#include "th02/audio.h"
#include "th02/background.h"
#include "th02/bosses/boss_private.h"
#include "th02/bosses/marisa.h"
#include "th02/bosses/meira.h"
#include "th02/bosses/mima.h"
#include "th02/bosses/rika.h"
#include "th02/bosses/sigma.h"
#include "th02/bosses/stones.h"
#include "th02/dialogue.h"
#include "th02/display/draw.h"
#include "th02/display/palette.h"
#include "th02/display/video.h"
#include "th02/gameplay/memory.h"
#include "th02/player.h"
#include "th02/program.h"
#include "th02/score.h"
#include "th02/shots.h"
#include "th02/stage.h"
#include "th02/stage_private.h"

#include "core/base/assert.h"
#include "pc98/zun/math16.h"

#include <string.h>

// Replay hooks live on the program side (th02/program.h); the global that
// backs them is defined here, the only th02_lib consumer, so boss/midboss
// tests that link th02_lib alone need not also link th02_main_lib.
TH02_HOOKS g_Th02Hooks;

void Boss_Init(BOSS_STATE *const boss)
{
    memset(boss, 0, sizeof(*boss));
    boss->angle = 0x20;
}

void Boss_BeginStage(BOSS_STATE *const boss)
{
    boss->phase_frame = 0;
    boss->damage = 0;
    boss->defeated = 0;
    boss->hit_flash = 0;
}

void Boss_ResetDamage(int16_t *const damage, const int16_t threshold)
{
    *damage = 0;
    if (g_Th02Hooks.on_boss != nullptr) {
        g_Th02Hooks.on_boss(g_Th02Hooks.arg, damage, threshold);
    }
}

int16_t Boss_Hit(
    int16_t *const total, const int16_t left, const int16_t top,
    const int16_t width, const int16_t height, const int16_t multiplier,
    const uint8_t bomb_frame_mask)
{
    const SHOT_HIT_INPUT input = {
        .frame = g_Stage->world.frame,
        .back = g_Stage->scroll.back,
        .bomb_frame_mask = bomb_frame_mask,
    };
    const int16_t damage = Shots_Hit(input, left, top, width, height);
    Score_AddDamage(damage);
    *total = Math16_Wrap((int32_t)*total + (int32_t)damage * multiplier);
    return damage;
}

void Boss_SelectPatterns(
    PATTERN_BANK *const target, const PATTERN_BANK *const bank,
    const GFX_COLOR *const palette)
{
    GameplayMemory_SelectPatterns(bank);
    memcpy(
        &target->entries[128], &bank->entries[128],
        (PATTERN_LIMIT - 128) * sizeof(PATTERN));
    target->next = bank->next;
    if (palette != nullptr) {
        Palette_Import(palette);
    }
}

static const PATTERN *M_ScenePattern(
    const PATTERN_BANK *const patterns, const int16_t id)
{
    ASSERT(id >= 0 && id < PATTERN_LIMIT);
    const PATTERN *const pattern = &patterns->entries[id];
    ASSERT(pattern->data != nullptr);
    return pattern;
}

static int16_t M_SceneRoll(const int16_t top)
{
    const int16_t result = Math16_Wrap((int32_t)top + g_Stage->scroll.line);
    return result >= 400 ? result - 400 : result;
}

void Boss_DrawPlayer(const PATTERN_BANK *const patterns)
{
    Draw_SpriteRoll(
        M_ScenePattern(patterns, 0), g_Player->current.x,
        M_SceneRoll(g_Player->current.y));
    const ENTITY_POINT option = g_Player->option[g_Stage->scroll.back];
    Draw_SpriteRollTiny(
        M_ScenePattern(patterns, 72), option.x, M_SceneRoll(option.y));
    Draw_SpriteRollTiny(
        M_ScenePattern(patterns, 72), Math16_Wrap((int32_t)option.x + 48),
        M_SceneRoll(option.y));
}

void Boss_DrawBorder(const PATTERN_BANK *const patterns)
{
    const int16_t first = M_SceneRoll(320);
    const int16_t second = first + 32 >= 400 ? first + 32 - 400 : first + 32;
    for (int i = 0; i < 12; i++) {
        const int16_t sprite = i < 3 ? 34 + i : i == 11 ? 38 : 37;
        Draw_SpriteRoll(M_ScenePattern(patterns, sprite), 32 + i * 32, first);
        Draw_SpriteRoll(
            M_ScenePattern(patterns, sprite + 8), 32 + i * 32, second);
    }
}

void Boss_DrawSummon(const PATTERN_BANK *const patterns)
{
    for (int i = 0; i < 64; i++) {
        Draw_Sprite(
            M_ScenePattern(patterns, 128 + i), 96 + (i % 8) * 32, (i / 8) * 32);
    }
    Boss_DrawPlayer(patterns);
    Boss_DrawBorder(patterns);
}

void Boss_DrawFlash(
    const PATTERN_BANK *const patterns, const int16_t sprite,
    const ENTITY_POINT position, const uint8_t parts, const uint8_t height)
{
    const unsigned shift = (uint16_t)position.x & 7;
    const uint16_t start = (uint16_t)(position.x / 8 - (position.x % 8 < 0)
                                      + (int32_t)position.y * 80);
    Draw_ChargerSetColor(4);
    for (int part = 0; part < parts; part++) {
        const PATTERN *const pattern = M_ScenePattern(patterns, sprite + part);
        ASSERT(
            pattern->size == (0x0600 | height)
            && pattern->storage_size >= (size_t)height * 30);
        uint16_t offset = (uint16_t)(start + part * 6);
        for (int row = 0; row < height; row++, offset += 80) {
            const int16_t y = Math16_Wrap((int32_t)position.y + row);
            if (y >= 384) {
                break;
            }
            for (int col = 0; col < 6; col++) {
                const int16_t x =
                    Math16_Wrap((int32_t)position.x + part * 48 + col * 8);
                if (x <= 0 || x >= 416 || y < 16) {
                    continue;
                }
                const uint16_t bits = pattern->data[row * 6 + col];
                const uint16_t dots =
                    (uint16_t)((bits >> shift) + (bits << (16 - shift)));
                for (unsigned byte = 0; byte < 2; byte++) {
                    const uint16_t address = (uint16_t)(offset + col + byte);
                    const uint8_t mask = (uint8_t)(dots >> (byte * 8));
                    for (uint8_t plane = 0; plane < 4; plane++) {
                        const uint8_t old = Video_ReadPlaneByte(
                            g_Video.drawing_page, plane, address);
                        Video_WritePlaneByte(
                            plane, address,
                            (old & ~mask) | (plane == 2 ? mask : 0));
                    }
                }
            }
        }
    }
    Draw_ChargerOff();
}

static void M_ExplosionSides(void)
{
    CLIP clip = *g_Clip;
    clip.left = 0;
    clip.right = VIDEO_WIDTH - 1;
    Draw_ChargerSetColor(0);
    const uint8_t pages[] = { g_Stage->scroll.front, g_Stage->scroll.back };
    for (size_t i = 0; i < ARRAY_SIZE(pages); i++) {
        Video_AccessPage(pages[i]);
        Draw_BoxFill(&clip, 16, 0, 31, 399);
        Draw_BoxFill(&clip, 416, 0, 431, 399);
    }
    Draw_ChargerOff();
}

static void M_ExplosionCircle(
    const int16_t center_x, const int16_t center_y, const int16_t radius,
    const bool cleanup)
{
    const uint8_t size = (uint8_t)((radius >> 6) + 1);
    for (unsigned angle = 0; angle < 256; angle += 2) {
        const int16_t left = Math16_PolarX(center_x, radius, angle);
        const int16_t top = Math16_PolarY(center_y, radius, angle);
        if (left <= 24 || left >= 416 || top <= 8 || top >= 384) {
            continue;
        }
        if (cleanup) {
            Background_Mark(g_Stage->scroll.line, left, top, size, size);
        } else {
            int16_t rolled = Math16_Wrap((int32_t)top + g_Stage->scroll.line);
            if (rolled >= 400) {
                rolled -= 400;
            }
            Draw_Dot(left, rolled, size);
        }
    }
}

static void M_ExplosionBurst(
    const PATTERN_BANK *const patterns, const uint8_t skew,
    const int16_t center_x, const int16_t center_y, const int16_t frame,
    const bool cleanup)
{
    const int16_t radius = frame * 16;
    const uint16_t image = frame / 6 + 88;
    for (unsigned i = 0; i < 256; i += 4) {
        const uint8_t angle = (uint8_t)(i + frame);
        const int16_t left = Math16_PolarX(center_x, radius, angle);
        const int16_t top = Math16_PolarY(center_y, radius, angle + skew);
        if (left < 16 || left >= 416 || top <= 0 || top >= 384) {
            continue;
        }
        if (cleanup) {
            Background_Mark(g_Stage->scroll.line, left, top, 16, 16);
        } else if (left > 16) {
            int16_t rolled = Math16_Wrap((int32_t)top + g_Stage->scroll.line);
            if (rolled >= 400) {
                rolled -= 400;
            }
            const PATTERN *const pattern = &patterns->entries[image];
            ASSERT(pattern->data != nullptr);
            Draw_SpriteRollTiny(pattern, left, rolled);
        }
    }
}

void Boss_DrawExplosion(
    const PATTERN_BANK *const patterns, const uint8_t angle, int16_t center_x,
    const int16_t center_y, int16_t frame)
{
    if (frame < 0 || frame >= 58) {
        return;
    }
    ASSERT(g_Stage->scroll.front < 2 && g_Stage->scroll.back < 2);
    ASSERT(g_Stage->scroll.line >= 0 && g_Stage->scroll.line <= 400);
    if (frame == 0) {
        M_ExplosionSides();
    }
    if (frame < 32) {
        if (frame == 1) {
            Audio_PlayEffect(SOUND_EFFECT_EXPLOSION);
        }
        center_x = Math16_Wrap((int32_t)center_x + 7);
        if (frame >= 2) {
            M_ExplosionCircle(
                center_x, center_y, (int16_t)(240 - (frame - 2) * 8), true);
        }
        if (frame < 30) {
            Draw_ChargerSetColor((uint8_t)((frame & 1) * 11 + 4));
            M_ExplosionCircle(
                center_x, center_y, (int16_t)(240 - frame * 8), false);
            Draw_ChargerOff();
        }
        return;
    }
    frame -= 32;
    if (frame == 0) {
        Audio_PlayEffect(SOUND_EFFECT_BLAST);
    }
    if (frame >= 2) {
        M_ExplosionBurst(patterns, angle, center_x, center_y, frame - 2, true);
        Background_RepaintDirty();
    }
    Stage_SetSlowdown(1);
    if (frame >= 24) {
        return;
    }
    M_ExplosionBurst(patterns, angle, center_x, center_y, frame, false);
    Stage_SetSlowdown(2);
    if (frame <= 8) {
        Palette_SetTone((int16_t)((frame & 1) * 70 + 100));
    }
    if (frame <= 20) {
        const uint16_t offset = frame & 1;
        Video_SetSplit(
            400 - g_Stage->scroll.line,
            (uint16_t)(g_Stage->scroll.line * 40 + offset), offset);
        Stage_SetSlowdown(3);
    }
}

// The common talk flow's own phases; a boss with begin/update overrides
// never visits these.
typedef enum {
    BOSS_TALK_EXTRA_ENTER,
    BOSS_TALK_INTRO,
    BOSS_TALK_WHITE_OUT,
    BOSS_TALK_WHITE_IN,
    BOSS_TALK_GENERIC,
    BOSS_TALK_DONE,
} BOSS_TALK_PHASE;

typedef struct {
    DIALOGUE_SEQUENCE sequence;
    DIALOGUE_RUNTIME runtime;
    WAIT wait;
    BOSS_TALK_PHASE phase;
    bool started;
    bool post;
    bool music_started;
    bool prepare_started;
    bool prepared;
} BOSS_TALK;

static BOSS_TALK m_Talk;

static bool M_TalkDialogueStep(const TH02_INPUT *const input)
{
    const bool ready = Dialogue_Update(&m_Talk.sequence, input);
    Stage_SetKeys(m_Talk.runtime.keys);
    return ready;
}

static void M_TalkFade(
    const PALETTE_FADE_KIND kind, const BOSS_TALK_PHASE phase)
{
    Wait_Fade(&m_Talk.wait, kind, 1);
    m_Talk.phase = phase;
}

static bool M_TalkFadeReady(void)
{
    return Wait_Ready(&m_Talk.wait, nullptr, 0);
}

static void M_TalkBeginGeneric(
    BOSS_STATE *const boss, PATTERN_BANK *const patterns,
    const BOSS_ASSETS *const assets, const BOSS_MUSIC *const music,
    const TH02_SESSION *const session, const bool post)
{
    (void)boss;
    (void)music;
    Dialogue_Begin(
        &m_Talk.sequence, patterns, &assets->stages[session->stage],
        &assets->scripts, &m_Talk.runtime, session->stage, post);
    m_Talk.phase = BOSS_TALK_GENERIC;
}

static void M_TalkBegin(
    BOSS_STATE *const boss, PATTERN_BANK *const patterns,
    const BOSS_ASSETS *const assets, const BOSS_MUSIC *const music,
    const TH02_SESSION *const session, const bool post,
    const BOSS_TALK_HOOKS *const talk)
{
    if (post) {
        M_TalkBeginGeneric(boss, patterns, assets, music, session, post);
        return;
    }
    if (talk->extra_background) {
        Background_SetMode(TILE_DISABLED);
        Dialogue_BeginPart(
            &m_Talk.sequence, patterns, &assets->stages[session->stage],
            &m_Talk.runtime, nullptr, 0);
        m_Talk.phase = BOSS_TALK_EXTRA_ENTER;
        return;
    }
    if (talk->place != nullptr) {
        Dialogue_BeginIntro(
            &m_Talk.sequence, patterns, &assets->stages[session->stage],
            &m_Talk.runtime, session->stage);
        m_Talk.phase = BOSS_TALK_INTRO;
        return;
    }
    M_TalkBeginGeneric(boss, patterns, assets, music, session, post);
}

static bool M_TalkUpdateCommon(
    BOSS_STATE *const boss, PATTERN_BANK *const patterns,
    const BOSS_ASSETS *const assets, const BOSS_MUSIC *const music,
    const TH02_SESSION *const session, const bool post,
    const TH02_INPUT *const input, const BOSS_TALK_HOOKS *const talk)
{
    const uint8_t stage = session->stage;
    DIALOGUE_SEQUENCE *const sequence = &m_Talk.sequence;
    if (m_Talk.phase == BOSS_TALK_EXTRA_ENTER) {
        if (!M_TalkDialogueStep(input)) {
            return false;
        }
        if (talk->select_patterns != nullptr) {
            talk->select_patterns(patterns, assets, 0);
        }
        Draw_ClipSetPlayfield();
        sequence->intro_faces[0] = 255;
        sequence->intro_faces[1] = 0;
        sequence->intro_faces[2] = 255;
        Dialogue_NextPart(sequence, sequence->intro_faces, 3);
        m_Talk.phase = BOSS_TALK_INTRO;
    }
    if (m_Talk.phase == BOSS_TALK_INTRO) {
        if (!Dialogue_Update(sequence, input)) {
            Stage_SetKeys(m_Talk.runtime.keys);
            return false;
        }
        ASSERT(talk->place != nullptr);
        talk->place(boss);
        M_TalkFade(PALETTE_WHITE_OUT, BOSS_TALK_WHITE_OUT);
    }
    if (m_Talk.phase == BOSS_TALK_WHITE_OUT) {
        if (!M_TalkFadeReady()) {
            return false;
        }
        ASSERT(talk->draw_scene != nullptr);
        talk->draw_scene(boss, patterns);
        if (music->boss != nullptr) {
            music->boss(music->context);
            m_Talk.music_started = true;
        }
        M_TalkFade(PALETTE_WHITE_IN, BOSS_TALK_WHITE_IN);
    }
    if (m_Talk.phase == BOSS_TALK_WHITE_IN) {
        if (!M_TalkFadeReady()) {
            return false;
        }
        Dialogue_Continue(sequence, &assets->scripts, stage);
        m_Talk.phase = BOSS_TALK_GENERIC;
    }
    const bool ready = Dialogue_Update(sequence, input);
    Stage_SetKeys(m_Talk.runtime.keys);
    if (ready && !post && talk->music_after && !m_Talk.music_started
        && music->boss != nullptr) {
        music->boss(music->context);
        m_Talk.music_started = true;
    }
    return ready;
}

void Boss_BeginTalkStage(void)
{
    memset(&m_Talk, 0, sizeof(m_Talk));
}

bool Boss_PrepareTalk(const PATTERN_BANK *const patterns)
{
    if (m_Talk.prepared) {
        return true;
    }
    STAGE_SCROLL *const scroll = &p_Stage->scroll;
    ASSERT(scroll->front < 2 && scroll->back < 2);
    if (!m_Talk.prepare_started) {
        Player_SyncPositionY(scroll->front);
        Stage_ResetScrollPosition();
        Video_AccessPage(0);
        Video_Clear();
        Video_AccessPage(1);
        Video_Clear();
        Wait_Delay(&m_Talk.wait, 1);
        m_Talk.prepare_started = true;
        return false;
    }
    if (!Wait_Ready(&m_Talk.wait, nullptr, 0)) {
        return false;
    }
    Video_ScrollUp(0);
    Video_AccessPage(scroll->front);
    Draw_SpriteRoll(
        &patterns->entries[0], g_Player->current.x, g_Player->current.y);
    Player_PlaceOption(scroll->back);
    Player_SyncOptions(scroll->back, scroll->front);
    const ENTITY_POINT option = g_Player->option[scroll->back];
    const PATTERN *const pattern = &patterns->entries[72];
    Draw_SpriteRollTiny(pattern, option.x, option.y);
    Draw_SpriteRollTiny(pattern, Math16_Wrap((int32_t)option.x + 48), option.y);
    m_Talk.prepared = true;
    return true;
}

bool Boss_UpdateTalk(
    BOSS_STATE *const boss, PATTERN_BANK *const patterns,
    const BOSS_ASSETS *const assets, const BOSS_MUSIC *const music,
    const TH02_SESSION *const session, const bool post,
    const TH02_INPUT *const input)
{
    const uint8_t stage = session->stage;
    const BOSS_STRATEGY *const strategy = Boss_GetStrategy(stage);
    if (strategy == nullptr) {
        return true;
    }
    const BOSS_TALK_HOOKS *const talk = &strategy->talk;
    if (!post && !m_Talk.started && talk->prepare != nullptr) {
        talk->prepare(boss);
    }
    if (assets->stages[stage].boxes == nullptr) {
        return true;
    }
    if (!m_Talk.started || m_Talk.post != post) {
        if (!post && stage >= 3 && !Boss_PrepareTalk(patterns)) {
            return false;
        }
        m_Talk.started = true;
        m_Talk.post = post;
        if (!post && talk->music_before && music->boss != nullptr) {
            music->boss(music->context);
            m_Talk.music_started = true;
        }
        if (talk->begin != nullptr) {
            talk->begin(boss, patterns, assets, music, session, post);
        } else {
            M_TalkBegin(boss, patterns, assets, music, session, post, talk);
        }
    }
    if (talk->update != nullptr) {
        return talk->update(
            boss, patterns, assets, music, session, post, input);
    }
    return M_TalkUpdateCommon(
        boss, patterns, assets, music, session, post, input, talk);
}

static BOSS_STATE m_BossState;
BOSS_STATE *const p_BossState = &m_BossState;

const BOSS_STATE *Boss_State(void)
{
    return &m_BossState;
}

void Boss_InitFight(void)
{
    Boss_Init(&m_BossState);
    Boss_InitAllStrategies();
}

void Boss_BeginFightStage(void)
{
    Boss_BeginStage(&m_BossState);
}

bool Boss_BeginFight(
    PATTERN_BANK *const patterns, const BOSS_ASSETS *const assets,
    const BOSS_MUSIC *const music, const TH02_SESSION *const session,
    const TH02_INPUT *const input)
{
    if (!Boss_UpdateTalk(
            &m_BossState, patterns, assets, music, session, false, input)) {
        return false;
    }
    const BOSS_STRATEGY *const strategy = Boss_GetStrategy(session->stage);
    if (strategy != nullptr) {
        strategy->begin(patterns, assets, session);
    }
    return true;
}

void Boss_InvalidateFight(const uint8_t stage, const bool reduce_effects)
{
    const BOSS_STRATEGY *const strategy = Boss_GetStrategy(stage);
    if (strategy != nullptr) {
        strategy->invalidate(reduce_effects);
    }
}

BOSS_RESULT Boss_Update(
    PATTERN_BANK *const patterns, const BOSS_ASSETS *const assets,
    const BOSS_MUSIC *const music, TH02_SESSION *const session,
    const TH02_INPUT *const input)
{
    const BOSS_STRATEGY *const strategy = Boss_GetStrategy(session->stage);
    if (strategy == nullptr) {
        return BOSS_FINISHED;
    }
    return strategy->update(patterns, assets, music, session, input);
}

bool Boss_EndFight(
    PATTERN_BANK *const patterns, const BOSS_ASSETS *const assets,
    const BOSS_MUSIC *const music, const TH02_SESSION *const session,
    const TH02_INPUT *const input)
{
    const BOSS_STRATEGY *const strategy = Boss_GetStrategy(session->stage);
    return strategy == nullptr || !strategy->post_dialogue
        || Boss_UpdateTalk(
               &m_BossState, patterns, assets, music, session, true, input);
}

bool Boss_HasMidboss(const uint8_t stage)
{
    const BOSS_STRATEGY *const strategy = Boss_GetStrategy(stage);
    return strategy != nullptr && strategy->midboss_update != nullptr;
}

bool Boss_InvalidateMidboss(const uint8_t stage)
{
    const BOSS_STRATEGY *const strategy = Boss_GetStrategy(stage);
    return strategy != nullptr && strategy->midboss_invalidate != nullptr
        && strategy->midboss_invalidate();
}

void Boss_UpdateMidboss(
    const PATTERN_BANK *const patterns, const uint8_t stage, const uint8_t rank)
{
    const BOSS_STRATEGY *const strategy = Boss_GetStrategy(stage);
    if (strategy != nullptr && strategy->midboss_update != nullptr) {
        strategy->midboss_update(patterns, rank);
    }
}

// Each boss commit extends this table with its own entry, in stage order
// (Rika, Meira, the stones, Marisa, Mima, Sigma); a stage whose boss hasn't
// landed yet keeps its nullptr.
static const BOSS_STRATEGY *const m_Strategies[6] = {
    &g_BossRika,   &g_BossMeira, &g_BossStones,
    &g_BossMarisa, &g_BossMima,  &g_BossSigma,
};

const BOSS_STRATEGY *Boss_GetStrategy(const uint8_t stage)
{
    ASSERT(stage < ARRAY_SIZE(m_Strategies));
    return m_Strategies[stage];
}

void Boss_InitAllStrategies(void)
{
    for (size_t i = 0; i < ARRAY_SIZE(m_Strategies); i++) {
        if (m_Strategies[i] != nullptr) {
            m_Strategies[i]->init();
        }
    }
}

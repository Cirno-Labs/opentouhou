#include "th08/bomb.h"

#include "th08/anm.h"
#include "th08/enemy/pool.h"
#include "th08/game_time.h"
#include "th08/item_pool.h"
#include "th08/playfield.h"
#include "th08/screen_effect.h"
#include "th08/session.h"
#include "th08/sound.h"
#include "th08/spell_card.h"
#include "th08/stage.h"

#include "core/base/assert.h"
#include "core/base/color.h"
#include "core/base/utils.h"
#include "stg/timer.h"

#include <string.h>

#define M_START_DURATION 999 // until the bomb sets its own
#define M_TINT_FRAMES 60
#define M_GAUGE_SHIFT 26000 // over the duration
#define M_FADING_RING_FIRST_SLOT 4
#define M_FADING_RING_FRAMES 30
#define M_DISSOLVE_FLASH_FRAMES 30

static BOMB m_Bomb;
const BOMB *const g_Bomb = &m_Bomb;

// Holds the strategies of each shot type: the human's, then the youkai's.
static const BOMB_STRATEGY *const m_Strategies[SHOT_TYPE_COUNT][2] = {
    [SHOT_TYPE_BARRIER_TEAM] = { &g_BombReimu, &g_BombYukari },
    [SHOT_TYPE_MAGIC_TEAM] = { &g_BombMarisa, &g_BombAlice },
    [SHOT_TYPE_SCARLET_TEAM] = { &g_BombSakuya, &g_BombRemilia },
    [SHOT_TYPE_GHOST_TEAM] = { &g_BombYoumu, &g_BombYuyuko },
    [SHOT_TYPE_REIMU] = { &g_BombReimu, &g_BombReimu },
    [SHOT_TYPE_YUKARI] = { &g_BombYukari, &g_BombYukari },
    [SHOT_TYPE_MARISA] = { &g_BombMarisa, &g_BombMarisa },
    [SHOT_TYPE_ALICE] = { &g_BombAlice, &g_BombAlice },
    [SHOT_TYPE_SAKUYA] = { &g_BombSakuya, &g_BombSakuya },
    [SHOT_TYPE_REMILIA] = { &g_BombRemilia, &g_BombRemilia },
    [SHOT_TYPE_YOUMU] = { &g_BombYoumu, &g_BombYoumu },
    [SHOT_TYPE_YUYUKO] = { &g_BombYuyuko, &g_BombYuyuko },
};

// Returns the strategy of the running bomb, or nullptr for the dissolve
// bomb.
static const BOMB_STRATEGY *M_Strategy(void)
{
    if (m_Bomb.dissolve) {
        return nullptr;
    }
    const uint8_t character = g_Session->run.character;
    ASSERT(character < ARRAY_SIZE(m_Strategies));
    return m_Strategies[character][m_Bomb.youkai ? 1 : 0];
}

// Returns the hooks of the running bomb.
static const BOMB_HOOKS *M_Hooks(void)
{
    const BOMB_STRATEGY *const strategy = M_Strategy();
    if (strategy == nullptr) {
        return &g_BombDissolve;
    }
    return m_Bomb.last_word ? &strategy->last_word : &strategy->bomb;
}

static void M_RunFrame(void)
{
    M_Hooks()->update(&m_Bomb);
    Timer_TickAt(&m_Bomb.timer, GameTime_GetSpeed());
}

static BOMB_RESULT M_Result(void)
{
    return (BOMB_RESULT) {
        .invulnerable_frames = m_Bomb.invulnerable_frames,
        .speed_scale = m_Bomb.speed_scale,
        .moves_player = m_Bomb.moves_player,
        .player_pos = m_Bomb.player_pos,
        .restarts_sprite = m_Bomb.restarts_sprite,
    };
}

void Bomb_Reset(void)
{
    memset(&m_Bomb, 0, sizeof(m_Bomb));
    m_Bomb.speed_scale = 1.0f;
}

static BOMB_RESULT M_Start(const VEC3 player_pos, const VEC3 target)
{
    m_Bomb.invulnerable_frames = 0;
    m_Bomb.speed_scale = 1.0f;
    m_Bomb.moves_player = false;
    m_Bomb.restarts_sprite = false;
    m_Bomb.player_pos = player_pos;
    m_Bomb.target = target;
    m_Bomb.running = true;
    Timer_Set(&m_Bomb.timer, 0);
    m_Bomb.duration = M_START_DURATION;
    M_RunFrame();
    return M_Result();
}

// Ends the Last Spell, kills every boss, which also lets its followers go
// and the bomb no longer halts it, and flashes the play area white.
static void M_EndDissolve(void)
{
    Session_SetLastSpell(SESSION_LAST_SPELL_NONE);
    for (int32_t i = 0; i < ENEMY_BOSS_COUNT; i++) {
        ENEMY *const boss = g_EnemyPool->bosses[i];
        if (boss != nullptr) {
            Enemy_ReleaseFollowers(boss, false);
            boss->life = 0;
            boss->flags.halted_by_bomb = false;
        }
    }
    ScreenEffect_Flash(M_DISSOLVE_FLASH_FRAMES, 1, COLOR_WHITE);
}

BOMB_RESULT Bomb_Start(
    const bool youkai, const bool last_word, const VEC3 player_pos,
    const VEC3 target)
{
    m_Bomb.youkai = youkai;
    m_Bomb.last_word = last_word;
    m_Bomb.dissolve = false;
    return M_Start(player_pos, target);
}

BOMB_RESULT Bomb_StartDissolve(const VEC3 player_pos, const VEC3 target)
{
    m_Bomb.youkai = false;
    m_Bomb.last_word = false;
    m_Bomb.dissolve = true;
    return M_Start(player_pos, target);
}

BOMB_RESULT Bomb_Update(const VEC3 player_pos, const VEC3 target)
{
    m_Bomb.moves_player = false;
    m_Bomb.restarts_sprite = false;
    m_Bomb.player_pos = player_pos;
    m_Bomb.target = target;
    if (m_Bomb.timer.current >= m_Bomb.duration) {
        m_Bomb.running = false;
        m_Bomb.speed_scale = 1.0f;
        if (m_Bomb.dissolve) {
            M_EndDissolve();
        }
    } else {
        M_RunFrame();
    }
    if (m_Bomb.dissolve) {
        return M_Result();
    }
    const int32_t shift = M_GAUGE_SHIFT / m_Bomb.duration;
    Session_AddGauge(m_Bomb.youkai ? shift : -shift, true);
    return M_Result();
}

void Bomb_Draw(const VEC3 player_pos, const ANM_DRAW *const draw)
{
    m_Bomb.player_pos = player_pos;
    M_Hooks()->draw(&m_Bomb, draw);
}

void Bomb_SetUp(
    BOMB *const bomb, const int32_t duration, const int32_t invulnerable_frames)
{
    const BOMB_STRATEGY *const strategy = M_Strategy();
    const int32_t face = strategy != nullptr ? strategy->face : -1;
    const BOMB_HOOKS *const hooks = M_Hooks();
    SpellCard_ShowBombName(face, g_Strings[hooks->name], hooks->banner_sprite);
    bomb->duration = duration;
    bomb->invulnerable_frames = invulnerable_frames;
    for (int32_t i = 0; i < BOMB_PART_COUNT; i++) {
        bomb->parts[i].state = BOMB_PART_FREE;
    }
    ItemPool_CollectAll();
    bomb->start_pos = bomb->player_pos;
}

bool Bomb_HasTickedTo(const BOMB *const bomb, const int32_t frame)
{
    return Timer_HasTicked(&bomb->timer) && bomb->timer.current == frame;
}

bool Bomb_HasTickedEvery(const BOMB *const bomb, const int32_t frames)
{
    return Timer_HasTicked(&bomb->timer) && bomb->timer.current % frames == 0;
}

bool Bomb_IsStarting(const BOMB *const bomb)
{
    return Bomb_HasTickedTo(bomb, 0);
}

// Starts the interpolation of kind over the 30 frames of a fading ring.
static void M_StartInterp(
    ANM_VM *const vm, const ANM_INTERP kind, const ANM_EASE ease)
{
    Timer_Set(&vm->interp_time[kind], 0);
    vm->interp_length[kind] = M_FADING_RING_FRAMES;
    vm->interp_ease[kind] = (uint8_t)ease;
}

// Returns the channel at shift of tint, faded in from 0x80 over 60 frames
// to frames.
static uint32_t M_FadeChannel(
    const uint32_t tint, const int32_t shift, const int32_t frames)
{
    const int32_t target = (int32_t)(tint >> shift & 0xffu);
    const int32_t value = 0x80 - (0x80 - target) * frames / M_TINT_FRAMES;
    return ((uint32_t)value & 0xffu) << shift;
}

void Bomb_Tint(const BOMB *const bomb, const uint32_t tint)
{
    const int32_t frame = bomb->timer.current;
    int32_t frames = M_TINT_FRAMES;
    if (frame < M_TINT_FRAMES) {
        frames = frame;
    } else if (frame >= bomb->duration - M_TINT_FRAMES) {
        frames = bomb->duration - frame;
    }
    const uint32_t color = M_FadeChannel(tint, 16, frames)
        | M_FadeChannel(tint, 8, frames) | M_FadeChannel(tint, 0, frames);
    Anm_ResetColorModulation();
    Stage_KeepTint(0x80u << 24 | color);
}

void Bomb_StartFadingRing(
    BOMB *const bomb, const int32_t script, const float waves, const VEC3 to,
    const float width, const float width_to)
{
    const int32_t slot = M_FADING_RING_FIRST_SLOT + bomb->spawn_count % 4;
    EFFECT *const effect = EffectPool_SpawnReserved(
        EFFECT_RING_FADE, bomb->player_pos, slot, 0xffffffffu);
    if (script != 0) {
        Anm_StartScript(&effect->vm, script);
    }
    effect->ring.segments = 0x20;
    effect->ring.waves = waves;
    ANM_VM *const vm = &effect->vm;
    M_StartInterp(vm, ANM_INTERP_POS, ANM_EASE_OUT2);
    vm->move_from = (VEC3) { 0.0f, 0.0f, 0.0f };
    vm->move_to = to;
    M_StartInterp(vm, ANM_INTERP_SCALE, ANM_EASE_IN2);
    vm->scale_from = (VEC2) { width, 0.0f };
    vm->scale_to = (VEC2) { width_to, 0.0f };
    M_StartInterp(vm, ANM_INTERP_ALPHA, ANM_EASE_IN4);
    vm->color_from = (vm->color_from & 0xffffffu) | 0xff000000u;
    vm->color_to &= 0xffffffu;
    M_StartInterp(vm, ANM_INTERP_COLOR, ANM_EASE_LINEAR);
    vm->color_from = (vm->color_from & 0xff000000u) | 0xffffffu;
    vm->color_to = (vm->color_to & 0xff000000u) | 0xff0000u;
    Anm_Step(vm);
    bomb->spawn_count++;
    Sound_PlayEffectAt(SOUND_EFFECT_LASER_1, bomb->player_pos.x);
}

void Bomb_Place(ANM_VM *const vm, const VEC3 pos)
{
    vm->pos.x = pos.x + vm->pos_offset.x;
    vm->pos.y = pos.y + vm->pos_offset.y;
    vm->pos.x += g_Playfield->area.x;
    vm->pos.y += g_Playfield->area.y;
    vm->pos.z = 0.0f;
}

void Bomb_Turn(ANM_VM *const vm, const float angle)
{
    vm->rotation.z = angle;
    vm->rotation_changed = true;
}

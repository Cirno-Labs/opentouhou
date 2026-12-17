#include "th06/bomb.h"

#include "th06/anm.h"
#include "th06/gui.h"
#include "th06/playfield.h"
#include "th06/session.h"
#include "th06/strings.h"

#include "core/base/assert.h"
#include "core/base/utils.h"
#include "core/math/x87.h"
#include "stg/timer.h"

#include <string.h>

static BOMB m_Bomb;
const BOMB *const g_Bomb = &m_Bomb;

// Holds the bombs of each character, by shot type.
static const BOMB_STRATEGY *const m_Bombs[CHARACTER_COUNT] = {
    g_BombReimu,
    g_BombMarisa,
};

// Returns the bomb of the run's character and shot type.
static const BOMB_STRATEGY *M_Strategy(void)
{
    const int32_t character = g_Session->run.character;
    const int32_t shot_type = g_Session->run.shot_type;
    ASSERT(character >= 0 && character < (int32_t)ARRAY_SIZE(m_Bombs));
    ASSERT(shot_type >= 0 && shot_type < SHOT_TYPE_COUNT);
    return &m_Bombs[character][shot_type];
}

void Bomb_ShowName(void)
{
    const BOMB_STRATEGY *const strategy = M_Strategy();
    Gui_ShowBombName(strategy->portrait, g_Strings[strategy->name]);
}

bool Bomb_EndIfOver(BOMB *const bomb)
{
    if (bomb->timer.current < bomb->duration) {
        return false;
    }
    Gui_EndBombName();
    bomb->running = false;
    return true;
}

bool Bomb_IsStarting(const BOMB *const bomb)
{
    return Timer_HasTicked(&bomb->timer) && bomb->timer.current == 0;
}

bool Bomb_IsBoxFrame(const BOMB *const bomb, const int32_t every)
{
    return Timer_HasTicked(&bomb->timer) && bomb->timer.current % every != 0;
}

void Bomb_FinishFrame(BOMB *const bomb)
{
    Timer_Tick(&bomb->timer);
}

static void M_Dim(void)
{
    int32_t alpha;
    if (m_Bomb.timer.current < 60) {
        const float t = (float)m_Bomb.timer.current * 176.0f / 60.0f;
        alpha = t >= 176.0f ? 176 : X87_Ftol(t);
    } else if (m_Bomb.timer.current >= m_Bomb.duration - 60) {
        const float t = ((float)m_Bomb.duration - (float)m_Bomb.timer.current)
            * 176.0f / 60.0f;
        alpha = t < 0.0f ? 0 : X87_Ftol(t);
    } else {
        alpha = 176;
    }
    const GFX_VIEW view =
        Anm_GetScreenView(g_Playfield->viewport, ANM_VIEW_PLAY_AREA);
    Anm_DrawRectIn(
        &view, (GFX_RECT) { 32, 16, 384, 448 }, (uint32_t)alpha << 24);
}

void Bomb_Place(ANM_VM *const vm, const VEC3 pos, const bool offset)
{
    vm->pos = offset ? Vec3_Add(pos, vm->pos_offset) : pos;
    vm->pos.x += g_Playfield->area.x;
    vm->pos.y += g_Playfield->area.y;
    vm->pos.z = 0.0f;
}

static void M_ResetResult(void)
{
    m_Bomb.invulnerable_frames = 0;
    m_Bomb.speed_scale = 1.0f;
}

static BOMB_RESULT M_Result(void)
{
    return (BOMB_RESULT) {
        .invulnerable = m_Bomb.running,
        .invulnerable_frames = m_Bomb.invulnerable_frames,
        .speed_scale = m_Bomb.speed_scale,
    };
}

void Bomb_Reset(void)
{
    memset(&m_Bomb, 0, sizeof(m_Bomb));
    M_ResetResult();
}

BOMB_RESULT Bomb_Start(const VEC3 player_pos, const VEC3 target)
{
    M_ResetResult();
    m_Bomb.player_pos = player_pos;
    m_Bomb.target = target;
    m_Bomb.running = true;
    Timer_Set(&m_Bomb.timer, 0);
    m_Bomb.duration = 999;
    M_Strategy()->update(&m_Bomb);
    return M_Result();
}

BOMB_RESULT Bomb_Update(const VEC3 player_pos, const VEC3 target)
{
    m_Bomb.player_pos = player_pos;
    m_Bomb.target = target;
    M_Strategy()->update(&m_Bomb);
    return M_Result();
}

void Bomb_ClearAreas(void)
{
    for (int32_t i = 0; i < BOMB_DAMAGE_BOX_COUNT; i++) {
        m_Bomb.damage_boxes[i].size.x = 0.0f;
    }
    for (int32_t i = 0; i < BOMB_CLEAR_AREA_COUNT; i++) {
        m_Bomb.clear_areas[i].width = 0.0f;
    }
}

int32_t Bomb_DamageEnemy(const VEC3 min, const VEC3 max, int32_t *const hits)
{
    int32_t damage = 0;
    *hits = 0;
    for (int32_t i = 0; i < BOMB_DAMAGE_BOX_COUNT; i++) {
        BOMB_DAMAGE_BOX *const box = &m_Bomb.damage_boxes[i];
        if (box->size.x <= 0.0f) {
            continue;
        }
        const VEC3 box_min = {
            box->pos.x - box->size.x / 2.0f,
            box->pos.y - box->size.y / 2.0f,
            0.0f,
        };
        const VEC3 box_max = {
            box->size.x / 2.0f + box->pos.x,
            box->size.y / 2.0f + box->pos.y,
            0.0f,
        };
        if (box_min.x > max.x || box_max.x < min.x || box_min.y > max.y
            || box_max.y < min.y) {
            continue;
        }
        damage += box->damage;
        box->damage_dealt += box->damage;
        (*hits)++;
    }
    return damage;
}

void Bomb_Draw(const VEC3 player_pos)
{
    m_Bomb.player_pos = player_pos;
    if (!m_Bomb.running) {
        return;
    }
    M_Dim();
    ANM_DRAW draw = Playfield_GetScreenDraw();
    draw.interpolate = true;
    M_Strategy()->draw(&m_Bomb, &draw);
}

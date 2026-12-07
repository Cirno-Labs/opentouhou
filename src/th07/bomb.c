#include "th07/bomb.h"

#include "th07/anm.h"
#include "th07/game_time.h"
#include "th07/gui.h"
#include "th07/item_pool.h"
#include "th07/playfield.h"
#include "th07/session.h"
#include "th07/stage.h"
#include "th07/strings.h"

#include "core/base/assert.h"
#include "core/base/utils.h"
#include "core/math/x87.h"
#include "stg/timer.h"

#include <string.h>

#define M_START_DURATION 999 // until the bomb sets its own
#define M_TINT_FRAMES 60

static BOMB m_Bomb;
const BOMB *const g_Bomb = &m_Bomb;

// Holds the bombs of each character, by shot_type * 2 + focused.
static const BOMB_STRATEGY *const m_Bombs[CHARACTER_COUNT] = {
    g_BombReimu,
    g_BombMarisa,
    g_BombSakuya,
};

// Returns the bomb of the run's shot type and the bomb's focus.
static const BOMB_STRATEGY *M_Strategy(void)
{
    const int32_t character = g_Session->run.shot_index / SHOT_TYPE_COUNT;
    const int32_t shot_type = g_Session->run.shot_index % SHOT_TYPE_COUNT;
    ASSERT(character < (int32_t)ARRAY_SIZE(m_Bombs));
    return &m_Bombs[character][shot_type * 2 + (m_Bomb.focused ? 1 : 0)];
}

static bool M_TimerHasTickedTo(const TIMER *const timer, const int32_t frame)
{
    return Timer_HasTicked(timer) && timer->current == frame;
}

bool Bomb_HasTickedTo(const BOMB *const bomb, const int32_t frame)
{
    return M_TimerHasTickedTo(&bomb->timer, frame);
}

bool Bomb_IsStarting(const BOMB *const bomb)
{
    return Bomb_HasTickedTo(bomb, 0);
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

void Bomb_ShowName(void)
{
    const BOMB_STRATEGY *const strategy = M_Strategy();
    Gui_ShowBombName(strategy->portrait, g_Strings[strategy->name]);
}

void Bomb_FinishFrame(BOMB *const bomb)
{
    Timer_TickAt(&bomb->timer, GameTime_GetSpeed());
}

void Bomb_SetDrain(BOMB *const bomb, int32_t minimum, const float share)
{
    int32_t drain = X87_Ftol(
        (float)(g_Session->cherry.value - g_Session->cherry.offset) * share);
    switch (g_Session->run.difficulty) {
    case DIFFICULTY_HARD:
        drain /= 2;
        break;
    case DIFFICULTY_LUNATIC:
        drain /= 4;
        break;
    case DIFFICULTY_EXTRA:
    case DIFFICULTY_PHANTASM:
        drain /= 3;
        break;
    default:
        break;
    }
    drain /= bomb->duration;
    drain -= drain % 10;
    minimum /= bomb->duration;
    minimum -= minimum % 10;
    bomb->drain = drain < minimum ? minimum : drain;
}

// Returns the first free clear area, else the last.
static BOMB_CLEAR_AREA *M_FreeClearArea(BOMB *const bomb)
{
    BOMB_CLEAR_AREA *area = bomb->clear_areas;
    for (int32_t i = 0; i < BOMB_CLEAR_AREA_COUNT - 1; i++, area++) {
        if (area->width == 0.0f && area->radius == 0.0f) {
            break;
        }
    }
    return area;
}

BOMB_CLEAR_AREA *Bomb_AddClearArea(
    BOMB *const bomb, const VEC3 pos, const float width, const float height,
    const ITEM_TYPE item)
{
    BOMB_CLEAR_AREA *const area = M_FreeClearArea(bomb);
    area->x = pos.x;
    area->y = pos.y;
    area->width = width;
    area->height = height;
    area->frames_left = 0;
    area->item = item;
    return area;
}

static void M_Tint(void)
{
    const int32_t frame = m_Bomb.timer.current;
    int32_t shade;
    if (frame < M_TINT_FRAMES) {
        shade = 0x80 - frame * 80 / 60;
    } else if (frame >= m_Bomb.duration - M_TINT_FRAMES) {
        shade = 0x80 - (m_Bomb.duration - frame) * 80 / 60;
    } else {
        shade = 0x30;
    }
    Anm_ResetColorModulation();
    Stage_KeepTint(0x80u << 24 | (uint32_t)shade * 0x010101u);
}

void Bomb_Place(ANM_VM *const vm, const VEC3 pos)
{
    vm->pos = pos;
    vm->pos.x = g_Playfield->area.x + vm->pos.x;
    vm->pos.y = g_Playfield->area.y + vm->pos.y;
    vm->pos.z = 0.0f;
}

void Bomb_Turn(ANM_VM *const vm, const float angle)
{
    vm->rotation.z = angle;
    vm->rotation_changed = true;
}

static void M_ResetResult(void)
{
    m_Bomb.invulnerable_frames = 0;
    m_Bomb.speed_scale = 1.0f;
    m_Bomb.flat_star_score = true;
}

static BOMB_RESULT M_Result(void)
{
    return (BOMB_RESULT) {
        .invulnerable = m_Bomb.running,
        .invulnerable_frames = m_Bomb.invulnerable_frames,
        .speed_scale = m_Bomb.speed_scale,
        .flat_star_score = m_Bomb.flat_star_score,
    };
}

void Bomb_Reset(void)
{
    memset(&m_Bomb, 0, sizeof(m_Bomb));
    M_ResetResult();
}

BOMB_RESULT Bomb_Start(
    const bool focused, const VEC3 player_pos, const VEC3 target)
{
    M_ResetResult();
    m_Bomb.player_pos = player_pos;
    m_Bomb.target = target;
    m_Bomb.focused = focused;
    m_Bomb.running = true;
    Timer_Set(&m_Bomb.timer, 0);
    m_Bomb.duration = M_START_DURATION;
    M_Strategy()->update(&m_Bomb);
    return M_Result();
}

BOMB_RESULT Bomb_Update(const VEC3 player_pos, const VEC3 target)
{
    m_Bomb.player_pos = player_pos;
    m_Bomb.target = target;
    if (Timer_HasTicked(&m_Bomb.timer)) {
        Session_SubCherry(m_Bomb.drain);
    }
    M_Strategy()->update(&m_Bomb);
    return M_Result();
}

void Bomb_ClearAreas(void)
{
    for (int32_t i = 0; i < BOMB_DAMAGE_BOX_COUNT; i++) {
        m_Bomb.damage_boxes[i].size.x = 0.0f;
    }
    for (int32_t i = 0; i < BOMB_CLEAR_AREA_COUNT; i++) {
        BOMB_CLEAR_AREA *const area = &m_Bomb.clear_areas[i];
        if (area->frames_left <= 0) {
            area->radius = 0.0f;
            area->width = 0.0f;
        } else {
            area->frames_left--;
            area->radius += area->radius_growth;
        }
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
        const float min_x = box->pos.x - box->size.x * 0.5f;
        const float min_y = box->pos.y - box->size.y * 0.5f;
        const float max_x = box->size.x * 0.5f + box->pos.x;
        const float max_y = box->size.y * 0.5f + box->pos.y;
        if (min_x > max.x || max_x < min.x || min_y > max.y || max_y < min.y) {
            continue;
        }
        damage += box->damage;
        box->damage_dealt += box->damage;
        (*hits)++;
    }
    return damage;
}

void Bomb_AddClearCircle(
    const VEC3 pos, const float radius, const float growth,
    const int32_t frames, const ITEM_TYPE item)
{
    BOMB_CLEAR_AREA *const area = M_FreeClearArea(&m_Bomb);
    area->x = pos.x;
    area->y = pos.y;
    area->radius = radius;
    area->radius_growth = growth;
    area->frames_left = frames;
    area->item = item;
}

void Bomb_Draw(const VEC3 player_pos, const ANM_DRAW *const draw)
{
    m_Bomb.player_pos = player_pos;
    M_Tint();
    M_Strategy()->draw(&m_Bomb, draw);
}

#include "th09/enemy/pool.h"
#include "th09/player/character.h"
#include "th09/playfield.h"
#include "th09/session.h"

#include "core/math/common.h"
#include "stg/random.h"

// Marisa's part of the player (pl01): a focus area that opens upwards,
// and an extra attack that lands an enemy at the bottom.

// Returns whether pos is above the player, within a parabola about it that
// the focus effect's spread widens, and at least 14 across.
static bool M_IsNear(const SIDE_ID side, const VEC3 pos)
{
    const PLAYER *const player = &g_Players[side];
    float top = player->pos.y + 32.0f;
    if (top <= pos.y) {
        return false;
    }
    top = pos.y - (top - 448.0f);
    const float dx = pos.x - player->pos.x;
    const float spread = player->effects.focus_character->spread;
    float width = (200704.0f - top * top) * spread * spread;
    if (width < 196.0f) {
        width = 196.0f;
    }
    return dx * dx <= width;
}

typedef struct {
    int32_t state;
    VEC3 velocity;
    EX_ATTACK_FLIGHT flight;
} M_DROP;

// Type 2: lands at random on the bottom of the other side.
static bool M_InitDrop(EX_ATTACK *const attack)
{
    M_DROP *const drop = ExAttack_Alloc(attack, 1, sizeof(*drop));
    Anm_StartScriptAtOrigin(&attack->vms[0], EX_ATTACK_FLIGHT_SCRIPT);
    ExAttack_DrawVelocity(&drop->velocity, 2.0f);
    attack->layer = SIDE_SHARED;
    ExAttack_DrawTangents(&drop->flight);
    const float half_width = g_Playfield->area.width * 0.5f - 8.0f;
    drop->flight.landing.x = Random_F32SignedInRange(half_width);
    drop->flight.landing.y = 448.0f;
    ExAttack_AimFlight(attack, &drop->flight);
    return true;
}

// Flies in for 90 frames, then spawns subroutine 8 of the character's
// enemies there, its first float -pi / 2.
static bool M_UpdateDrop(EX_ATTACK *const attack)
{
    M_DROP *const drop = attack->data;
    if (drop->state != 0 || !ExAttack_Fly(attack, &drop->flight, 90.0f)) {
        return true;
    }
    ECL_VARS vars = {};
    vars.floats[0] = -MATH_HALF_PI;
    EnemyPool_SpawnWithVars(
        attack->target_side, ECL_FILE_CHARACTER, 8, drop->flight.landing, 20,
        -2, 1000, &vars);
    return false;
}

static const EX_ATTACK_TYPE m_Drop = { M_InitDrop, M_UpdateDrop, nullptr };

static void M_SendCombo(
    const SIDE_ID side, const VEC3 pos, PLAYER_COMBO *const combo)
{
    const int32_t rank = g_Session->rank.value;
    while (combo->extra_points >= (40 - rank) * 3) {
        ExAttack_Send(2, side, pos);
        combo->extra_points -= (30 - rank) * 4;
    }
}

const PLAYER_CHARACTER g_PlayerCharacterMarisa = {
    .sht_path = "pl01.sht",
    .ecl_path = "pl01.ecl",
    .hud_script = 10,
    .boss_script = 29,
    .anm_paths = { "pl01.anm", "pl01b.anm" },
    .focus_effect = 16,
    .effect_types = { 10, 29, 15, 42, 23 },
    .combo = M_SendCombo,
    .ex_attacks = { &m_Drop },
    .is_near = M_IsNear,
    .hold_rise = 1.0f,
};

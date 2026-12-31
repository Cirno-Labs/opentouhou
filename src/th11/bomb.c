#include "th11/bomb.h"

#include "th11/bullet_pool.h"
#include "th11/chain.h"
#include "th11/game_time.h"
#include "th11/gui.h"
#include "th11/laser_pool.h"
#include "th11/playfield.h"
#include "th11/session.h"
#include "th11/sound.h"

#include <string.h>

static BOMB m_Bomb;
static CHAIN_ELEM m_CalcElem;

const BOMB *const g_Bomb = &m_Bomb;

static const int32_t m_RequiredScripts[][6] = {
    { 0, 26, 35, 36 },          { 33 }, { 37 }, { 43 },
    { 47, 48, 50, 52, 54, 56 }, { 58 },
};

static const int32_t m_RequiredCounts[] = { 4, 1, 1, 1, 6, 1 };

static const BOMB_STRATEGY *const m_Strategies[] = {
    &g_BombYukari, &g_BombSuika,     &g_BombAya,
    &g_BombAlice,  &g_BombPatchouli, &g_BombNitori,
};

static const BOMB_STRATEGY *M_GetStrategy(void)
{
    return m_Strategies
        [g_Session->run.character * PARTNER_COUNT + g_Session->run.partner];
}

static void M_Deleted(void *const arg)
{
    BOMB *const bomb = arg;
    if (bomb->running && M_GetStrategy() == &g_BombNitori) {
        Anm_Remove(&bomb->vm);
        const bool capped =
            g_Session->player.power < g_Session->player.power_max
            && (int32_t)((uint32_t)g_Session->player.power + 10u)
                > g_Session->player.power_max;
        Session_AddPower(10);
        if (capped) {
            Gui_ShowFullPowerBanner();
        }
    }
    Anm_Remove(&bomb->vm);
    Anm_Remove(&bomb->auxiliary_vm);
    Mesh_Destroy(&bomb->mesh);
    memset(bomb, 0, sizeof(*bomb));
}

static CHAIN_STATUS M_Update(void *const arg)
{
    BOMB *const bomb = arg;
    if (!bomb->running) {
        return CHAIN_CONTINUE;
    }
    bomb->strategy = M_GetStrategy();
    if (bomb->strategy->update(bomb, bomb->input)) {
        bomb->running = false;
        return CHAIN_CONTINUE;
    }
    FrameTimer_Tick(&bomb->timer, GameTime_GetSpeed());
    return CHAIN_CONTINUE;
}

RESULT Bomb_Register(const BOMB_INPUT *const input)
{
    Bomb_Remove();
    FAIL_IF(
        input == nullptr || input->movement == nullptr
            || input->shots == nullptr || input->player_flags == nullptr
            || input->spell_flags == nullptr || input->player_mode == nullptr
            || input->spell_age == nullptr || input->spell_id == nullptr
            || input->set_player_flags == nullptr
            || input->set_player_mode == nullptr
            || input->set_invulnerable_frames == nullptr
            || input->lose_capture == nullptr || input->count_bomb == nullptr
            || input->clear_enemies_in_radius == nullptr
            || input->clear_enemies_with_retaliation == nullptr
            || input->clear_enemies_in_band == nullptr,
        "Bomb requires live player, spell and actor owners");
    FAIL_IF(
        input->movement->shot_type == nullptr
            || input->movement->primary == nullptr
            || input->shots->movement != input->movement,
        "Bomb requires initialized movement and shots");
    FAIL_IF(
        g_Session->run.character < 0
            || g_Session->run.character >= CHARACTER_COUNT
            || g_Session->run.partner < 0
            || g_Session->run.partner >= PARTNER_COUNT,
        "Bomb requires a valid partner");
    const int32_t selection =
        g_Session->run.character * PARTNER_COUNT + g_Session->run.partner;
    const ANM_FILE *const player = Anm_GetFile(PLAYER_ANM_SLOT);
    const ANM_FILE *const text = Anm_GetFile(0);
    FAIL_IF(
        player == nullptr || text == nullptr || text->script_count <= 82
            || text->scripts[81].count == 0 || text->scripts[82].count == 0,
        "Bomb requires player and text animation scripts");
    for (int32_t i = 0; i < m_RequiredCounts[selection]; i++) {
        const int32_t script = m_RequiredScripts[selection][i];
        FAIL_IF(
            player->script_count <= script
                || player->scripts[script].count == 0,
            "Bomb player script %d is missing", script);
    }
    m_Bomb.input = input;
    Chain_InitElem(&m_CalcElem, M_Update, &m_Bomb);
    m_CalcElem.deleted = M_Deleted;
    return Chain_AddCalc(&m_CalcElem, 17);
}

void Bomb_Remove(void)
{
    Chain_Remove(&m_CalcElem);
}

BOMB_START Bomb_Start(void)
{
    if (m_Bomb.running) {
        return BOMB_BUSY;
    }
    BOMB *const bomb = &m_Bomb;
    const BOMB_INPUT *const input = bomb->input;
    bomb->running = true;
    FrameTimer_Reset(&bomb->timer);
    bomb->late_in_card = (*input->spell_flags & BULLET_SPELL_RUNNING) != 0
        && *input->spell_age >= 60;
    Sound_PlayEffectAt(SOUND_EFFECT_SLASH, input->movement->pos.x);
    bomb->strategy = M_GetStrategy();
    bomb->radius = 32.0f;
    bomb->radius_step = 10.0f;
    bomb->strategy->start(bomb, input);
    return BOMB_STARTED;
}

int32_t Bomb_CalcDamage(const VEC3 pos, const VEC3 full_size)
{
    if (!m_Bomb.running) {
        return 0;
    }
    m_Bomb.strategy = M_GetStrategy();
    if (m_Bomb.strategy->calc_damage == nullptr) {
        return 0;
    }
    return m_Bomb.strategy->calc_damage(&m_Bomb, pos, full_size);
}

ANM_ID Bomb_Spawn(const int32_t script, const VEC3 pos)
{
    return Anm_SpawnAt(
        ANM_SPAWN_PRIMARY_BACK, PLAYER_ANM_SLOT, script, PLAYER_SHOT_LAYER,
        Playfield_ToScreen(pos));
}

void Bomb_ClearCircle(
    const BOMB_INPUT *const input, const VEC3 pos, const float radius)
{
    const bool items = (*input->spell_flags & BULLET_SPELL_RUNNING) == 0;
    const bool restricted = !items
        && *input->spell_id >= BULLET_RESTRICTED_SPELL_FIRST
        && *input->spell_id <= BULLET_RESTRICTED_SPELL_LAST;
    const float adjusted = restricted ? (float)(radius / 3.0) : radius;
    BulletPool_ClearCircleButCountdown(pos, radius, items);
    input->clear_enemies_in_radius(pos, adjusted, items);
}

void Bomb_ApplyEffects(BOMB *const bomb, const BOMB_INPUT *const input)
{
    Bomb_ClearCircle(input, bomb->pos, bomb->radius);
    LaserPool_ClearCircle(
        bomb->pos, bomb->radius, (~*input->spell_flags) & BULLET_SPELL_RUNNING,
        true);
}

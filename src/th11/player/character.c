#include "th11/player/character.h"

#include "th11/bomb.h"
#include "th11/bullet_pool.h"
#include "th11/buttons.h"
#include "th11/chain.h"
#include "th11/enemy/pool.h"
#include "th11/game_time.h"
#include "th11/gui/state.h"
#include "th11/hint.h"
#include "th11/item_pool.h"
#include "th11/laser_pool.h"
#include "th11/playfield.h"
#include "th11/render.h"
#include "th11/session.h"
#include "th11/sound.h"
#include "th11/spell_card.h"

#include "core/base/color.h"
#include "core/base/hook.h"
#include "core/base/log.h"
#include "core/math/vec.h"

#include <stdio.h>
#include <string.h>

#define M_CALC_PRIORITY 16
#define M_DRAW_PRIORITY 22

// The entry glide runs from y = 480 to y = 400 in units of 1/128 pixel.
#define M_ENTRY_START_Y 0xf000
#define M_ENTRY_DISTANCE 0x2800
#define M_ENTRY_FRAMES 60
// The glide clears the bullets in a growing circle around the death for
// its first 30 frames, then all of them; so do the first alive frames.
#define M_CLEAR_FRAMES 30
#define M_CLEAR_RADIUS 64.0
#define M_CLEAR_GROWTH (512.0 / 30.0)

#define M_HIT_SCRIPT 0x4c // of bullet.anm
#define M_HIT_SPARK_SCRIPT 0x4d // of bullet.anm
#define M_HIT_SPARK_COUNT 32
#define M_HIT_INVULNERABLE 6
#define M_HIT_FRAMES 8
// Names the alive frame that a deathbomb starts the player at. It is past
// M_CLEAR_FRAMES, so the clear of the first alive frames does not run.
#define M_DEATHBOMB_FRAME 60
#define M_DEATH_INVULNERABLE 180
#define M_DEATH_DROP_FRAME 3
#define M_DYING_FRAMES 30
#define M_RESPAWN_INVULNERABLE 280
#define M_START_INVULNERABLE 120
// Each glide frame adds a damage circle around the player.
#define M_RESPAWN_DAMAGE_RADIUS 32.0f
#define M_RESPAWN_DAMAGE_GROWTH 16.0f
#define M_RESPAWN_DAMAGE_FRAMES 30
#define M_RESPAWN_DAMAGE 150
// The bombing mode clears every bullet on its 15th frame.
#define M_BOMB_CLEAR_FRAME 15
#define M_FLASH_COLOR COLOR_ARGB(0xff, 0x00, 0x00, 0xff)
#define M_GRAZE_REACH 24.0
#define M_GRAZE_MIN_REACH 40.0f

static PLAYER m_Player;
static CHAIN_ELEM m_CalcElem;
static CHAIN_ELEM m_DrawElem;

const PLAYER *const g_Player = &m_Player;

// The player neither fires nor focuses without enemies, as between stages.
static bool M_HasEnemies(void)
{
    return g_EnemyPool->count != 0;
}

static const PLAYER_SIZES m_Sizes[CHARACTER_COUNT] = {
    [CHARACTER_REIMU] = { 2.0f, 5.0f, 60.0f, 100.0f },
    [CHARACTER_MARISA] = { 3.5f, 7.0f, 70.0f, 118.0f },
};

static const char *const m_AnmPaths[CHARACTER_COUNT] = {
    [CHARACTER_REIMU] = "pl00.anm",
    [CHARACTER_MARISA] = "pl01.anm",
};

static void M_Glide(PLAYER *const player)
{
    const int32_t frame = player->state_timer.current;
    const PLAYER_POINT pos = {
        .x = player->movement.fixed_pos.x,
        .y = M_ENTRY_START_Y - frame * M_ENTRY_DISTANCE / M_ENTRY_FRAMES,
    };
    Player_SetMovementPosition(&player->movement, pos);
    Player_RefreshOptions(&player->movement);
}

static void M_Move(PLAYER *const player)
{
    const PLAYER_MOVEMENT_INPUT input = {
        .word = (uint16_t)g_PlayButtons->word,
        .pressed = (uint16_t)g_PlayButtons->pressed,
        .age = player->age_timer.current,
        .enabled = M_HasEnemies(),
        .blocked = Gui_IsMsgRunning(),
        .alternate_animation = (player->flags & PLAYER_FLAG_SPARED) != 0,
        .collapse_options = (player->flags & PLAYER_FLAG_CLEARED) != 0,
    };
    if (Player_UpdateMovement(&player->movement, &input)) {
        ItemPool_Attract();
    }
}

// Moves the hitbox and the item boxes with the player.
static void M_UpdateBounds(PLAYER *const player)
{
    const VEC3 pos = player->movement.pos;
    const float collect = player->sizes.item_width * 0.25f;
    const float attract = player->sizes.item_width * 0.5f;
    const float focused = player->sizes.focused_width * 0.5f;
    const VEC3 collect_size = { collect, collect, 5.0f };
    const VEC3 attract_size = { attract, attract, 5.0f };
    const VEC3 focused_size = { focused, focused, 5.0f };
    player->hit_min = Vec3_Sub(pos, player->half_size);
    player->hit_max = Vec3_Add(pos, player->half_size);
    player->collect_min = Vec3_Sub(pos, collect_size);
    player->collect_max = Vec3_Add(pos, collect_size);
    player->attract_min = Vec3_Sub(pos, attract_size);
    player->attract_max = Vec3_Add(pos, attract_size);
    player->focused_min = Vec3_Sub(pos, focused_size);
    player->focused_max = Vec3_Add(pos, focused_size);
}

static void M_ClearAll(void)
{
    BulletPool_ClearAllButCountdown();
    LaserPool_ClearAll(false, true);
}

static void M_Respawn(PLAYER *const player)
{
    M_Glide(player);
    const int32_t frame = player->state_timer.current;
    if (frame >= M_CLEAR_FRAMES) {
        M_ClearAll();
        return;
    }
    const float radius = (float)(frame * M_CLEAR_GROWTH + M_CLEAR_RADIUS);
    const float inner = (float)(radius * 0.25);
    // Enemies in the circle lose their life but drop no item.
    BulletPool_ClearCircleButCountdown(player->death_pos, radius, false);
    EnemyPool_ClearCircle(
        player->death_pos, BulletPool_ClearRadius(radius), false);
    BulletPool_ClearCircle(player->death_pos, inner);
    EnemyPool_ClearCircle(
        player->death_pos, BulletPool_ClearRadius(inner), false);
    LaserPool_ClearCircle(player->death_pos, radius, 0, true);
    LaserPool_ClearCircle(player->death_pos, inner, 0, false);
}

static void M_SpawnHitEffect(const int32_t script, const VEC3 screen)
{
    // Anm_Spawn starts the effect at the origin, drawing from the effect
    // generator; it then moves to the player.
    const ANM_ID id =
        Anm_Spawn(ANM_SPAWN_PRIMARY_BACK, BULLET_ANM_SLOT, script, 0);
    ANM_VM *const vm = Anm_Find(id);
    if (vm != nullptr) {
        Anm_PlaceAt(vm, screen);
    }
}

static void M_Die(PLAYER *const player)
{
    Session_LoseLife();
    // The last death leaves lives at -1, which the panel has no star for.
    if (g_Session->player.lives >= 0) {
        Gui_RefreshLives();
    }
    player->mode = PLAYER_MODE_DYING;
    FrameTimer_Reset(&player->state_timer);
    FrameTimer_Set(&player->invulnerable_timer, M_DEATH_INVULNERABLE);
    Anm_StartScript(&player->primary, PLAYER_ANM_SLOT, 0);
    PLAYER_MOVEMENT *const movement = &player->movement;
    for (int32_t i = 0; i < PLAYER_OPTION_COUNT; i++) {
        PLAYER_OPTION *const option = &movement->options[i];
        option->active = false;
        Anm_Interrupt(option->vm, 1);
        Anm_Interrupt(option->full_power_vm, 1);
    }
    movement->option_count = 0;
    if (!g_Session->run.in_replay) {
        Hint_AddCaution(movement->pos);
    }
    SpellCard_LoseCapture();
    EnemyPool_CountDeath();
}

static void M_UpdateDying(PLAYER *const player)
{
    const int32_t frame = player->state_timer.current;
    if (frame == M_DEATH_DROP_FRAME) {
        const int32_t power = g_Session->player.power;
        const int32_t left = power - g_Session->player.power_max;
        Session_SetPower(left < 0 ? 0 : left);
        ItemPool_DropDeathItems(player->movement.pos, power);
        Player_RefreshOptions(&player->movement);
    }
    if (frame < M_DYING_FRAMES) {
        return;
    }
    if (g_Session->player.lives < 0) {
        Hook_Call(PLAYER_EVENT_OUT_OF_LIVES, nullptr);
        return;
    }
    player->mode = PLAYER_MODE_RESPAWNING;
    GameTime_Resume();
    const VEC3 pos = player->movement.pos;
    Player_AddDamageCircle(
        &player->shots, pos, M_RESPAWN_DAMAGE_RADIUS, M_RESPAWN_DAMAGE_GROWTH,
        M_RESPAWN_DAMAGE_FRAMES, M_RESPAWN_DAMAGE);
    player->death_pos = pos;
    Player_SetMovementPosition(
        &player->movement, (PLAYER_POINT) { 0, M_ENTRY_START_Y });
    FrameTimer_Set(&player->invulnerable_timer, M_RESPAWN_INVULNERABLE);
    FrameTimer_Set(&player->state_timer, 0);
}

// Starts the partner's special when bomb is held, none runs and the power
// holds a level, at the cost of that level. Returns whether it started;
// a caller with nothing to do on a start may ignore it.
static bool M_TryBomb(PLAYER *const player)
{
    const int32_t power = g_Session->player.power;
    const int32_t unit = g_Session->player.power_unit;
    if (g_Bomb->input == nullptr || g_Bomb->running || power / unit == 0
        || (g_PlayButtons->word & BUTTONS_MASK_bomb) == 0) {
        return false;
    }
    Bomb_Start();
    Session_SetPower((int32_t)((uint32_t)power - (uint32_t)unit));
    Player_RefreshOptions(&player->movement);
    return true;
}

// Saves a hit player with a bomb, back to alive past the first frames'
// clear. Returns whether the bomb started.
static bool M_Deathbomb(PLAYER *const player)
{
    if (!M_TryBomb(player)) {
        return false;
    }
    FrameTimer_Set(&player->state_timer, M_DEATHBOMB_FRAME);
    player->mode = PLAYER_MODE_ALIVE;
    return true;
}

static void M_UpdateMode(PLAYER *const player)
{
    // The gauge stays empty from a hit until the player is alive again.
    switch (player->mode) {
    case PLAYER_MODE_RESPAWNING:
        Session_EmptyGauge();
        M_Respawn(player);
        if (player->state_timer.current < M_ENTRY_FRAMES) {
            break;
        }
        // The glide's last frame already moves the player.
        player->mode = PLAYER_MODE_ALIVE;
        FrameTimer_Set(&player->state_timer, 0);
        [[fallthrough]];
    case PLAYER_MODE_ALIVE:
        // A running dialogue holds the bomb back, but not the deathbomb.
        if (!Gui_IsMsgRunning()) {
            M_TryBomb(player);
        }
        if (player->state_timer.current < M_CLEAR_FRAMES) {
            M_ClearAll();
        }
        M_Move(player);
        break;
    case PLAYER_MODE_HIT:
        Session_EmptyGauge();
        if (player->state_timer.current < M_HIT_FRAMES) {
            M_Deathbomb(player);
            break;
        }
        M_Die(player);
        [[fallthrough]];
    case PLAYER_MODE_DYING:
        Session_EmptyGauge();
        M_UpdateDying(player);
        break;
    case PLAYER_MODE_CLEARING:
        if (player->state_timer.current == M_BOMB_CLEAR_FRAME) {
            BulletPool_ClearAll();
            LaserPool_CancelAllToItems();
        }
        break;
    }
}

static void M_UpdateInvulnerable(PLAYER *const player)
{
    FRAME_TIMER *const timer = &player->invulnerable_timer;
    player->primary.use_color2 = false;
    if (timer->current <= 0) {
        return;
    }
    FrameTimer_Advance(timer, -1.0f, GameTime_GetSpeed());
    const FRAME_TIMER *const state = &player->state_timer;
    if (state->current != state->previous && state->current % 3 == 0) {
        player->primary.color2 = M_FLASH_COLOR;
        player->primary.use_color2 = true;
    }
}

void Player_Update(void)
{
    PLAYER *const player = &m_Player;
    M_UpdateMode(player);
    Player_UpdateDamageSources(&player->shots);
    M_UpdateInvulnerable(player);
    Anm_Step(&player->primary);
    M_UpdateBounds(player);
    const float speed = GameTime_GetSpeed();
    FrameTimer_Tick(&player->state_timer, speed);
    FrameTimer_Tick(&player->age_timer, speed);
    const bool dialogue = Gui_IsMsgRunning();
    const bool ending = Gui_IsEnding();
    Player_UpdateFiring(
        &player->shots, player->mode == PLAYER_MODE_ALIVE,
        !dialogue && !ending && M_HasEnemies(), (uint16_t)g_PlayButtons->word);
    const PLAYER_SHOT_INPUT shot_input = {
        .targets = EnemyPool_GetTargets(),
        .special_gravity = g_Bomb->running,
        .blocked = dialogue,
        .host_present = true,
    };
    Player_UpdateShots(&player->shots, &shot_input);
}

void Player_StepSprite(void)
{
    Anm_Step(&m_Player.primary);
}

static CHAIN_STATUS M_Calc(void *const arg)
{
    Player_Update();
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_Draw(void *const arg)
{
    PLAYER *const player = &m_Player;
    if (player->mode == PLAYER_MODE_DYING) {
        return CHAIN_CONTINUE;
    }
    player->primary.pos = Playfield_ToScreen(player->movement.pos);
    Anm_DrawSprite(&player->primary, Render_GetDraw());
    return CHAIN_CONTINUE;
}

static RESULT M_Load(PLAYER *const player)
{
    const int32_t character = g_Session->run.character;
    const int32_t partner = g_Session->run.partner;
    FAIL_IF(
        character < 0 || character >= CHARACTER_COUNT || partner < 0
            || partner >= PARTNER_COUNT,
        "invalid player %d/%d", character, partner);
    MUST(Anm_LoadCached(PLAYER_ANM_SLOT, m_AnmPaths[character]));
    char path[16];
    snprintf(path, sizeof(path), "pl%02d%c.sht", (int)character, 'a' + partner);
    MUST(Player_LoadShotType(path, &player->shot_type));
    player->sizes = m_Sizes[character];
    Anm_StartScript(&player->primary, PLAYER_ANM_SLOT, 0);
    MUST(Player_CreateMovement(
        &player->movement, &player->shot_type, &player->primary));
    return Player_CreateShots(&player->shots, &player->movement);
}

void Player_Reset(void)
{
    memset(&m_Player, 0, sizeof(m_Player));
}

RESULT Player_Register(void)
{
    PLAYER *const player = &m_Player;
    Player_Reset();
    const RESULT loaded = M_Load(player);
    if (!IS_OK(loaded)) {
        Player_Remove();
        return Result_Prefix(loaded, "player data missing");
    }
    player->mode = PLAYER_MODE_RESPAWNING;
    FrameTimer_Reset(&player->state_timer);
    FrameTimer_Reset(&player->age_timer);
    FrameTimer_Set(&player->invulnerable_timer, M_START_INVULNERABLE);
    const float half = player->sizes.hit_width * 0.5f;
    player->half_size = (VEC3) { half, half, 5.0f };
    Player_RefreshOptions(&player->movement);
    M_UpdateBounds(player);
    Chain_InitElem(&m_CalcElem, M_Calc, nullptr);
    MUST(Chain_AddCalc(&m_CalcElem, M_CALC_PRIORITY));
    Chain_InitElem(&m_DrawElem, M_Draw, nullptr);
    return Chain_AddDraw(&m_DrawElem, M_DRAW_PRIORITY);
}

void Player_Remove(void)
{
    PLAYER *const player = &m_Player;
    Chain_Remove(&m_CalcElem);
    Chain_Remove(&m_DrawElem);
    Player_DestroyShots(&player->shots);
    Player_DestroyMovement(&player->movement);
    Player_FreeShotType(&player->shot_type);
    Anm_Free(PLAYER_ANM_SLOT);
    Player_Reset();
}

void Player_StartStage(void)
{
    // A stage starts with the player alive where it stands, without the
    // glide in.
    PLAYER *const player = &m_Player;
    player->mode = PLAYER_MODE_ALIVE;
    // At -1, the shots wait for the shoot button again.
    FrameTimer_Set(&player->shots.fire_timer, -1);
    FrameTimer_Reset(&player->state_timer);
    FrameTimer_Reset(&player->age_timer);
    const uint32_t dropped =
        PLAYER_FLAG_SPARED | PLAYER_FLAG_ARMED | PLAYER_FLAG_CLEARED;
    player->flags &= ~dropped;
    Player_ResetOptions(&player->movement);
    // The stage clear took the options away; the power brings them back.
    Player_RefreshOptions(&player->movement);
}

void Player_ClearStage(void)
{
    m_Player.flags |= PLAYER_FLAG_CLEARED;
    Player_CollapseOptions(&m_Player.movement);
}

PLAYER_MOVEMENT *Player_GetMovement(void)
{
    return &m_Player.movement;
}

PLAYER_SHOTS *Player_GetShots(void)
{
    return &m_Player.shots;
}

void Player_SetFlags(const uint32_t clear, const uint32_t set)
{
    m_Player.flags = (m_Player.flags & ~clear) | set;
}

void Player_SetMode(const PLAYER_MODE mode)
{
    m_Player.mode = mode;
}

void Player_SetInvulnerableFrames(const int32_t frames)
{
    FrameTimer_Set(&m_Player.invulnerable_timer, frames);
}

void Player_BeginCollision(void)
{
    PLAYER *const player = &m_Player;
    player->mode = PLAYER_MODE_HIT;
    const VEC3 screen = Playfield_ToScreen(player->movement.pos);
    M_SpawnHitEffect(M_HIT_SCRIPT, screen);
    for (int32_t i = 0; i < M_HIT_SPARK_COUNT; i++) {
        M_SpawnHitEffect(M_HIT_SPARK_SCRIPT, screen);
    }
    FrameTimer_Reset(&player->state_timer);
    Sound_PlayEffect(SOUND_EFFECT_PLAYER_DEATH);
    FrameTimer_Set(&player->invulnerable_timer, M_HIT_INVULNERABLE);
    Anm_StartScript(&player->primary, PLAYER_ANM_SLOT, 0);
    SpellCard_LoseCapture();
}

static bool M_CanBeHit(const PLAYER *const player)
{
    return !Gui_IsMsgRunning() && player->mode != PLAYER_MODE_DYING
        && player->mode != PLAYER_MODE_HIT
        && player->mode != PLAYER_MODE_CLEARING
        && (player->flags & PLAYER_FLAG_SPARED) == 0;
}

static bool M_Overlaps(
    const PLAYER *const player, const VEC2 minimum, const VEC2 maximum)
{
    return !(
        player->hit_min.x > maximum.x || player->hit_min.y > maximum.y
        || player->hit_max.x < minimum.x || player->hit_max.y < minimum.y);
}

static int32_t M_Hit(PLAYER *const player)
{
    if (player->invulnerable_timer.current <= 0) {
        Player_BeginCollision();
    }
    return PLAYER_CONTACT_HIT;
}

int32_t Player_TakeHit(void)
{
    PLAYER *const player = &m_Player;
    return M_CanBeHit(player) ? M_Hit(player) : PLAYER_CONTACT_NONE;
}

int32_t Player_CheckRectangle(const VEC3 pos, const VEC2 size)
{
    PLAYER *const player = &m_Player;
    const double half_width = size.x * 0.5;
    const double half_height = size.y * 0.5;
    const VEC2 minimum = {
        (float)(pos.x - half_width),
        (float)(pos.y - half_height),
    };
    const VEC2 maximum = {
        (float)(pos.x + half_width),
        (float)(pos.y + half_height),
    };
    if (M_Overlaps(player, minimum, maximum)) {
        // A box on a player who cannot be hit does not graze either.
        return Player_TakeHit();
    }
    const VEC2 near_min = {
        (float)(pos.x - M_GRAZE_REACH),
        (float)(pos.y - M_GRAZE_REACH),
    };
    const VEC2 near_max = {
        (float)(pos.x + M_GRAZE_REACH),
        (float)(pos.y + M_GRAZE_REACH),
    };
    if (M_Overlaps(player, near_min, near_max)) {
        return PLAYER_CONTACT_GRAZE;
    }
    return PLAYER_CONTACT_NONE;
}

int32_t Player_CheckCircle(const VEC3 pos, const float radius)
{
    PLAYER *const player = &m_Player;
    const VEC3 center = player->movement.pos;
    const float dx = center.x - pos.x;
    const float dy = center.y - pos.y;
    const float distance = dx * dx + dy * dy;
    const float reach = player->sizes.hit_width;
    if (distance < reach * reach + radius * radius) {
        return Player_TakeHit();
    }
    float extra = (float)(radius / 2.5);
    if (extra < M_GRAZE_MIN_REACH) {
        extra = M_GRAZE_MIN_REACH;
    }
    const float graze = reach + extra;
    if (distance < graze * graze + radius * radius) {
        return PLAYER_CONTACT_GRAZE;
    }
    return PLAYER_CONTACT_NONE;
}

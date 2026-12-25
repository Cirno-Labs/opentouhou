#include "th10/player/character.h"

#include "th10/anm.h"
#include "th10/bomb.h"
#include "th10/bullet_pool.h"
#include "th10/buttons.h"
#include "th10/effect_pool.h"
#include "th10/enemy/pool.h"
#include "th10/frame_timer.h"
#include "th10/game_time.h"
#include "th10/gui.h"
#include "th10/hint.h"
#include "th10/item_pool.h"
#include "th10/laser_pool.h"
#include "th10/player/shot_type.h"
#include "th10/player/shots.h"
#include "th10/playfield.h"
#include "th10/render.h"
#include "th10/replay.h"
#include "th10/session.h"
#include "th10/sound.h"
#include "th10/spell_card.h"

#include "core/base/color.h"
#include "core/base/log.h"
#include "core/math/common.h"
#include "core/math/x87.h"
#include "stg/chain.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#define M_CALC_PRIORITY 16
#define M_DRAW_PRIORITY 22
#define M_BOX_DEPTH 5.0f
#define M_GRAZE_REACH 24.0f
// Places the faith gauge's shadow from the player's screen position.
#define M_FAITH_GAUGE_OFFSET_X (-15.0f)
#define M_FAITH_GAUGE_OFFSET_Y (-23.0f)
// The play area that the player's position stays in, in hundredths.
#define M_MIN_X (-18400)
#define M_MAX_X 18400
#define M_MIN_Y 3200
#define M_MAX_Y 43200
#define M_START_Y 40000
#define M_RESPAWN_Y 48000
#define M_RESPAWN_RISE 8000 // over the 60 frames of the respawn
#define M_RESPAWN_FRAMES 60
// The respawn clears a circle growing from 64 by a 60th of 1024 a frame
// for 30 frames, a quarter of it even of countdown bullets, then all.
#define M_RESPAWN_CLEAR_FRAMES 30
#define M_RESPAWN_CLEAR_RADIUS 64.0
#define M_RESPAWN_CLEAR_GROWTH 17.066668f
// The first 30 frames alive, after a respawn or a stage start, clear
// every bullet but those whose countdown runs.
#define M_ALIVE_CLEAR_FRAMES 30
#define M_HIT_FRAMES 8
#define M_DYING_FRAMES 30
#define M_DEATH_POWER_FRAME 3
#define M_DEATH_POWER 64
#define M_POWER_PER_BOMB 20
#define M_BOMB_INVULNERABLE 270
#define M_DEATH_BOMB_INVULNERABLE 200
#define M_DEATH_BOMB_STATE_FRAME 60
#define M_BOMB_FAITH 3000
#define M_FOCUS_FRAMES 4
#define M_OPTION_EASE 30
// Numbers Marisa C among the shot types of both characters, as the
// original tests the run's character and shot type by number.
#define M_MARISA_C (CHARACTER_MARISA * SHOT_TYPE_COUNT + 2)
#define M_RANK_FRAMES 60
#define M_DEATH_RANK (-1024)
#define M_START_INVULNERABLE 120
#define M_HIT_INVULNERABLE 6
#define M_DEATH_INVULNERABLE 180
#define M_RESPAWN_INVULNERABLE 280
#define M_FLASH_COLOR COLOR_ARGB(0xff, 0x00, 0x00, 0xff)
#define M_HIT_SOUND 4
#define M_MARKER_SCRIPT 0x160
#define M_MARKER_LAYER 9
#define M_HIT_SCRIPT 0x162
#define M_HIT_SPARK_SCRIPT 0x163
#define M_HIT_SPARK_COUNT 32

// Hold the sizes and the item speed of each character, which replace the
// shot type file's.
typedef struct {
    float hitbox_size;
    float collect_size;
    float attract_size;
    float item_speed;
} M_CHARACTER;

static const M_CHARACTER m_Characters[CHARACTER_COUNT] = {
    [CHARACTER_REIMU] = { 2.0f, 40.0f, 100.0f, 5.0f },
    [CHARACTER_MARISA] = { 3.5f, 48.0f, 118.0f, 7.0f },
};

static const char *const m_AnmPaths[CHARACTER_COUNT] = {
    [CHARACTER_REIMU] = "pl00.anm",
    [CHARACTER_MARISA] = "pl01.anm",
};

static PLAYER m_Player;
static CHAIN_ELEM m_CalcElem;
static CHAIN_ELEM m_DrawElem;

const PLAYER *const g_Player = &m_Player;

// Returns whether any enemy lives, which the stage's script keeps doing
// while it runs: the player focuses only then.
static bool M_HasEnemies(void)
{
    return g_EnemyPool->count != 0;
}

// Returns whether the player may fire and raise the rank: enemies live
// and no dialogue runs.
static bool M_IsPlaying(void)
{
    return !Gui_IsMsgRunning() && M_HasEnemies();
}

// Returns whether the run plays Marisa C, whose options stop while
// focused and for 30 frames after.
static bool M_IsMarisaC(void)
{
    const int32_t character = g_Session->run.character;
    return character * SHOT_TYPE_COUNT + g_Session->run.shot_type == M_MARISA_C;
}

static PLAYER_BOX M_Box(const VEC3 pos, const VEC3 size)
{
    return (PLAYER_BOX) {
        .min = { pos.x - size.x, pos.y - size.y, pos.z - size.z },
        .max = { pos.x + size.x, pos.y + size.y, pos.z + size.z },
    };
}

static void M_UpdateBoxes(PLAYER *const player)
{
    const VEC3 collect = player->box.collect_size;
    const VEC3 half_collect = {
        collect.x * 0.5f,
        collect.y * 0.5f,
        collect.z * 0.5f,
    };
    player->box.hitbox = M_Box(player->pos, player->box.hitbox_size);
    player->box.collect = M_Box(player->pos, half_collect);
    player->box.attract_focused = M_Box(player->pos, player->box.attract_size);
    player->box.attract = M_Box(player->pos, collect);
}

static VEC3 M_HalfSize(const float size)
{
    return (VEC3) { size * 0.5f, size * 0.5f, M_BOX_DEPTH };
}

// Shifts the position history back by one, keeping the entries past the
// options' reach equal to the last one in it.
static void M_ShiftHistory(PLAYER *const player)
{
    const int32_t reach = player->option_count * 8;
    int32_t entry = PLAYER_HISTORY_COUNT - 1;
    for (; entry > reach; entry--) {
        player->history[entry] = player->history[reach];
    }
    for (; entry > 0; entry--) {
        player->history[entry] = player->history[entry - 1];
    }
}

static void M_SpawnHitEffect(const int32_t script, const VEC3 screen)
{
    const ANM_ID id =
        Anm_Spawn(ANM_SPAWN_PRIMARY_BACK, EFFECT_POOL_SLOT, script, 0);
    ANM_VM *const vm = Anm_Find(id);
    if (vm != nullptr) {
        Anm_PlaceAt(vm, screen);
    }
}

// Returns whether a touch of the hitbox can hit the player: outside a
// dialogue, while respawning or alive.
static bool M_CanBeHit(const PLAYER *const player)
{
    return !Gui_IsMsgRunning()
        && (player->state == PLAYER_RESPAWNING
            || player->state == PLAYER_ALIVE);
}

// Starts the window to bomb after a hit, with its effects and sound, and
// loses the spell card's capture.
static void M_Hit(PLAYER *const player)
{
    player->state = PLAYER_HIT;
    const VEC3 screen = Playfield_ToScreen(player->pos);
    M_SpawnHitEffect(M_HIT_SCRIPT, screen);
    for (int32_t i = 0; i < M_HIT_SPARK_COUNT; i++) {
        M_SpawnHitEffect(M_HIT_SPARK_SCRIPT, screen);
    }
    FrameTimer_Set(&player->state_timer, 0);
    Sound_PlayEffect(M_HIT_SOUND);
    FrameTimer_Set(&player->invulnerable_timer, M_HIT_INVULNERABLE);
    Anm_StartScript(&player->vm, PLAYER_ANM_SLOT, 0);
    SpellCard_LoseCapture();
}

// Takes a life, ends the options, loses the spell card's capture, starts
// dying and, outside replays, adds a caution tip where the player died.
static void M_Die(PLAYER *const player)
{
    Session_LoseLife();
    player->state = PLAYER_DYING;
    FrameTimer_Set(&player->state_timer, 0);
    FrameTimer_Set(&player->invulnerable_timer, M_DEATH_INVULNERABLE);
    Anm_StartScript(&player->vm, PLAYER_ANM_SLOT, 0);
    for (int32_t i = 0; i < PLAYER_OPTION_COUNT; i++) {
        PLAYER_OPTION *const option = &player->options[i];
        option->active = false;
        Anm_Interrupt(option->vm, 1);
        Anm_Interrupt(option->full_power_vm, 1);
    }
    player->option_count = 0;
    SpellCard_LoseCapture();
    if (!g_Session->run.in_replay) {
        Hint_AddCaution(player->pos);
    }
    Session_AddRank(M_DEATH_RANK);
}

// Starts a bomb with 1.00 of power or more and the bomb button held, unless
// one runs, and pays 1.00 of power for it. Returns whether it started.
static bool M_TryBomb(PLAYER *const player)
{
    if (g_Bomb->running || g_Session->player.power / M_POWER_PER_BOMB == 0
        || (g_PlayButtons->word & BUTTONS_MASK_bomb) == 0) {
        return false;
    }
    Bomb_Start(player->pos);
    Session_SetPower(g_Session->player.power - M_POWER_PER_BOMB);
    Player_RefreshOptions(player);
    return true;
}

static int32_t M_ReadDirection(const uint16_t word)
{
    const uint16_t up = BUTTONS_MASK_up;
    const uint16_t down = BUTTONS_MASK_down;
    const uint16_t left = BUTTONS_MASK_left;
    const uint16_t right = BUTTONS_MASK_right;
    if ((word & (up | left)) == (up | left)) {
        return 5;
    }
    if ((word & (down | left)) == (down | left)) {
        return 7;
    }
    if ((word & (up | right)) == (up | right)) {
        return 6;
    }
    if ((word & (down | right)) == (down | right)) {
        return 8;
    }
    if ((word & down) != 0) {
        return 2;
    }
    if ((word & up) != 0) {
        return 1;
    }
    if ((word & left) != 0) {
        return 3;
    }
    return (word & right) != 0 ? 4 : 0;
}

static PLAYER_POINT M_Step(const PLAYER *const player)
{
    const int32_t speed =
        player->focused ? player->speed.focused : player->speed.unfocused;
    const int32_t diagonal = player->focused //
        ? player->speed.diagonal_focused
        : player->speed.diagonal;
    switch (player->direction) {
    case 1:
        return (PLAYER_POINT) { 0, -speed };
    case 2:
        return (PLAYER_POINT) { 0, speed };
    case 3:
        return (PLAYER_POINT) { -speed, 0 };
    case 4:
        return (PLAYER_POINT) { speed, 0 };
    case 5:
        return (PLAYER_POINT) { -diagonal, -diagonal };
    case 6:
        return (PLAYER_POINT) { diagonal, -diagonal };
    case 7:
        return (PLAYER_POINT) { -diagonal, diagonal };
    case 8:
        return (PLAYER_POINT) { diagonal, diagonal };
    default:
        return (PLAYER_POINT) {};
    }
}

// Starts the sprite's lean scripts: 1 and 2 into and out of a left turn,
// 3 and 4 for the right.
static void M_Lean(PLAYER *const player, const int32_t step_x)
{
    const int32_t last_x = player->last_step.x;
    if (step_x < 0 && last_x >= 0) {
        Anm_StartScript(&player->vm, PLAYER_ANM_SLOT, 1);
    } else if (step_x == 0 && last_x < 0) {
        Anm_StartScript(&player->vm, PLAYER_ANM_SLOT, 2);
    }
    if (step_x > 0 && last_x <= 0) {
        Anm_StartScript(&player->vm, PLAYER_ANM_SLOT, 3);
    } else if (step_x == 0 && last_x > 0) {
        Anm_StartScript(&player->vm, PLAYER_ANM_SLOT, 4);
    }
}

static void M_UpdateFocus(PLAYER *const player)
{
    if (M_HasEnemies() && player->focus_timer.current >= M_FOCUS_FRAMES) {
        player->focused = (g_PlayButtons->word & BUTTONS_MASK_focus) != 0;
        if (M_IsMarisaC() && player->focused) {
            player->option_ease = 0;
        } else if (M_IsMarisaC() && player->option_ease < M_OPTION_EASE) {
            player->option_ease++;
        }
    } else {
        player->focused = false;
        player->option_ease = M_OPTION_EASE;
    }
    if (!player->focused) {
        Anm_Interrupt(player->focus_vm, 1);
        player->focus_vm = 0;
    } else if (player->focus_vm == 0) {
        player->focus_vm = Anm_Spawn(
            ANM_SPAWN_PRIMARY_BACK, EFFECT_POOL_SLOT, M_MARKER_SCRIPT,
            M_MARKER_LAYER);
    }
}

static int32_t M_Clamp(
    const int32_t value, const int32_t min, const int32_t max)
{
    if (value < min) {
        return min;
    }
    return value > max ? max : value;
}

static void M_Move(PLAYER *const player)
{
    player->direction = M_ReadDirection(g_PlayButtons->word);
    M_UpdateFocus(player);
    const PLAYER_POINT step = M_Step(player);
    M_Lean(player, step.x);
    player->last_step = step;
    const float speed = GameTime_GetSpeed();
    player->velocity.x = (int32_t)((float)step.x * speed);
    player->velocity.y = (int32_t)((float)step.y * speed);
    player->fixed_pos.x =
        M_Clamp(player->fixed_pos.x + player->velocity.x, M_MIN_X, M_MAX_X);
    player->fixed_pos.y =
        M_Clamp(player->fixed_pos.y + player->velocity.y, M_MIN_Y, M_MAX_Y);
    player->pos.x = (float)player->fixed_pos.x * 0.01f;
    player->pos.y = (float)player->fixed_pos.y * 0.01f;
    ANM_VM *const marker = Anm_Find(player->focus_vm);
    if (marker == nullptr) {
        player->focus_vm = 0;
    } else {
        Anm_PlaceAt(marker, Playfield_ToScreen(player->pos));
    }
    if (!player->focused && (step.x != 0 || step.y != 0)) {
        M_ShiftHistory(player);
    }
    player->history[0] = player->fixed_pos;
    Player_MoveOptions(player);
}

static void M_UpdateRespawning(PLAYER *const player)
{
    const int32_t frame = player->state_timer.current;
    player->fixed_pos.y =
        M_RESPAWN_Y - frame * M_RESPAWN_RISE / M_RESPAWN_FRAMES;
    player->pos.y = (float)player->fixed_pos.y * 0.01f;
    for (int32_t i = 0; i < PLAYER_OPTION_COUNT; i++) {
        player->options[i].jump = true;
    }
    M_ShiftHistory(player);
    player->history[0] = player->fixed_pos;
    if (frame >= M_RESPAWN_CLEAR_FRAMES) {
        BulletPool_ClearAllButCountdown();
        LaserPool_CancelAll();
        return;
    }
    const double growth = (double)frame * M_RESPAWN_CLEAR_GROWTH;
    const float radius = (float)(growth + M_RESPAWN_CLEAR_RADIUS);
    BulletPool_ClearCircleButCountdown(player->death_pos, radius, false);
    BulletPool_ClearCircle(player->death_pos, radius * 0.25f);
    LaserPool_CutCircle(player->death_pos, radius);
}

static void M_UpdateDying(PLAYER *const player)
{
    const int32_t frame = player->state_timer.current;
    if (frame == M_DEATH_POWER_FRAME) {
        const int32_t power = g_Session->player.power - M_DEATH_POWER;
        Session_SetPower(power < 0 ? 0 : power);
        ItemPool_DropDeathItems(player->pos);
        Player_RefreshOptions(player);
    }
    if (frame < M_DYING_FRAMES) {
        return;
    }
    if (g_Session->player.lives < 0) {
        player->out_of_lives = true;
        return;
    }
    player->state = PLAYER_RESPAWNING;
    GameTime_Resume();
    Player_AddDamageSource(player, player->pos, 32.0f, 16.0f, 30, 150);
    player->death_pos = player->pos;
    player->fixed_pos = (PLAYER_POINT) { 0, M_RESPAWN_Y };
    player->pos.x = 0.0f;
    player->pos.y = (float)M_RESPAWN_Y * 0.01f;
    FrameTimer_Set(&player->invulnerable_timer, M_RESPAWN_INVULNERABLE);
    FrameTimer_Set(&player->state_timer, 0);
}

static void M_UpdateState(PLAYER *const player)
{
    switch (player->state) {
    case PLAYER_RESPAWNING:
        M_UpdateRespawning(player);
        if (player->state_timer.current < M_RESPAWN_FRAMES) {
            break;
        }
        player->state = PLAYER_ALIVE;
        FrameTimer_Set(&player->state_timer, 0);
        [[fallthrough]];
    case PLAYER_ALIVE:
        if (!Gui_IsMsgRunning() && M_TryBomb(player)) {
            FrameTimer_Set(&player->invulnerable_timer, M_BOMB_INVULNERABLE);
            Session_LoseFaith(M_BOMB_FAITH);
        }
        if (player->state_timer.current < M_ALIVE_CLEAR_FRAMES) {
            BulletPool_ClearAllButCountdown();
            LaserPool_CancelAll();
        }
        M_Move(player);
        break;
    case PLAYER_HIT:
        if (player->state_timer.current >= M_HIT_FRAMES) {
            M_Die(player);
        } else if (M_TryBomb(player)) {
            FrameTimer_Set(&player->state_timer, M_DEATH_BOMB_STATE_FRAME);
            FrameTimer_Set(
                &player->invulnerable_timer, M_DEATH_BOMB_INVULNERABLE);
            player->state = PLAYER_ALIVE;
        }
        break;
    case PLAYER_DYING:
        M_UpdateDying(player);
        break;
    }
}

static void M_UpdateDamageSources(PLAYER *const player)
{
    const float speed = GameTime_GetSpeed();
    for (int32_t i = 0; i < PLAYER_DAMAGE_SOURCE_COUNT; i++) {
        PLAYER_DAMAGE_SOURCE *const source = &player->damage_sources[i];
        if (!source->active) {
            continue;
        }
        source->pos.x = (float)floor(source->pos.x * 100.0f) * 0.01f;
        source->pos.y = (float)floor(source->pos.y * 100.0f) * 0.01f;
        source->radius += source->radius_growth;
        FrameTimer_Advance(&source->lifetime, -1.0f, speed);
        if (source->lifetime.current <= 0) {
            source->active = false;
        }
    }
}

// Counts down the invulnerable frames, flashing the sprite blue on every
// third frame.
static void M_UpdateInvulnerable(PLAYER *const player)
{
    FRAME_TIMER *const timer = &player->invulnerable_timer;
    player->vm.use_color2 = false;
    if (timer->current <= 0) {
        return;
    }
    FrameTimer_Advance(timer, -1.0f, GameTime_GetSpeed());
    const FRAME_TIMER *const state = &player->state_timer;
    if (state->current != state->previous && state->current % 3 == 0) {
        player->vm.color2 = M_FLASH_COLOR;
        player->vm.use_color2 = true;
    }
}

void Player_Update(void)
{
    PLAYER *const player = &m_Player;
    M_UpdateState(player);
    M_UpdateDamageSources(player);
    M_UpdateInvulnerable(player);
    Anm_Step(&player->vm);
    M_UpdateBoxes(player);
    const float speed = GameTime_GetSpeed();
    FrameTimer_Tick(&player->state_timer, speed);
    FrameTimer_Tick(&player->focus_timer, speed);
    if (M_IsPlaying() && player->state_timer.current % M_RANK_FRAMES == 0) {
        Session_AddRank(1);
    }
    if (M_IsPlaying()) {
        Player_UpdateFiring(player);
    } else {
        FrameTimer_Set(&player->fire_timer, -1);
        player->homing_target = nullptr;
    }
    Player_UpdateShots(player);
}

static CHAIN_STATUS M_Calc(void *const arg)
{
    Player_Update();
    return CHAIN_CONTINUE;
}

// Draws the faith gauge over the player as the one under the play area,
// a white bar over its half black shadow, while the GUI shows it
// (0x00426360). Only a replay recorded with the configuration flag draws
// it.
static void M_DrawFaithGauge(const PLAYER *const player)
{
    if (!Replay_ShowsPlayerFaithGauge() || !Gui_ShowsPlayerGauge()) {
        return;
    }
    const VEC2 at = {
        floorf(player->vm.pos.x + M_FAITH_GAUGE_OFFSET_X),
        floorf(player->vm.pos.y + M_FAITH_GAUGE_OFFSET_Y),
    };
    Gui_DrawFaithGauge(at, COLOR_ARGB(0x80, 0, 0, 0), COLOR_WHITE);
}

static CHAIN_STATUS M_Draw(void *const arg)
{
    PLAYER *const player = &m_Player;
    if (player->state != PLAYER_DYING) {
        player->vm.pos = Playfield_ToScreen(player->pos);
        Anm_DrawSprite(&player->vm, Render_GetDraw());
        M_DrawFaithGauge(player);
    }
    return CHAIN_CONTINUE;
}

static RESULT M_Load(PLAYER *const player)
{
    const int32_t character = g_Session->run.character;
    MUST(Anm_LoadCached(PLAYER_ANM_SLOT, m_AnmPaths[character]));
    char path[16];
    snprintf(
        path, sizeof(path), "pl%02d%c.sht", (int)character,
        'a' + g_Session->run.shot_type);
    return Player_LoadShotType(path, &player->shot_type);
}

static void M_Start(PLAYER *const player)
{
    const M_CHARACTER *const character =
        &m_Characters[g_Session->run.character];
    const SHOT_TYPE *const shot_type = &player->shot_type;
    Anm_StartScript(&player->vm, PLAYER_ANM_SLOT, 0);
    player->pos = (VEC3) { 0.0f, (float)M_START_Y * 0.01f, 0.0f };
    player->fixed_pos = (PLAYER_POINT) { 0, M_START_Y };
    player->speed.unfocused = (int32_t)(shot_type->speed * 100.0f);
    player->speed.focused = (int32_t)(shot_type->speed_focused * 100.0f);
    player->speed.diagonal = (int32_t)(shot_type->speed_diagonal * 100.0f);
    player->speed.diagonal_focused =
        (int32_t)(shot_type->speed_diagonal_focused * 100.0f);
    for (int32_t i = 0; i < PLAYER_HISTORY_COUNT; i++) {
        player->history[i] = player->fixed_pos;
    }
    FrameTimer_Set(&player->fire_timer, -1);
    player->box.hitbox_size = M_HalfSize(character->hitbox_size);
    player->box.collect_size = M_HalfSize(character->collect_size);
    player->box.attract_size = M_HalfSize(character->attract_size);
    player->item_speed = character->item_speed;
    M_UpdateBoxes(player);
    FrameTimer_Reset(&player->state_timer);
    FrameTimer_Set(&player->invulnerable_timer, M_START_INVULNERABLE);
    player->option_ease = M_OPTION_EASE;
    Player_RefreshOptions(player);
}

void Player_Reset(void)
{
    memset(&m_Player, 0, sizeof(m_Player));
}

RESULT Player_Register(void)
{
    Player_Reset();
    PLAYER *const player = &m_Player;
    const RESULT loaded = M_Load(player);
    if (!IS_OK(loaded)) {
        Player_Remove();
        return Result_Prefix(loaded, "player data missing");
    }
    Chain_InitElem(&m_CalcElem, M_Calc, nullptr);
    MUST(Chain_AddCalc(&m_CalcElem, M_CALC_PRIORITY));
    Chain_InitElem(&m_DrawElem, M_Draw, nullptr);
    MUST(Chain_AddDraw(&m_DrawElem, M_DRAW_PRIORITY));
    M_Start(player);
    return OK;
}

void Player_StartStage(void)
{
    PLAYER *const player = &m_Player;
    player->state = PLAYER_ALIVE;
    FrameTimer_Set(&player->fire_timer, -1);
    FrameTimer_Reset(&player->state_timer);
    FrameTimer_Reset(&player->focus_timer);
    Anm_Remove(&player->focus_vm);
}

void Player_TakeSnapshot(PLAYER_SNAPSHOT *const snapshot)
{
    const PLAYER *const player = &m_Player;
    snapshot->pos = player->fixed_pos;
    memcpy(snapshot->history, player->history, sizeof(snapshot->history));
    for (int32_t i = 0; i < PLAYER_OPTION_COUNT; i++) {
        const PLAYER_OPTION *const option = &player->options[i];
        snapshot->options[PLAYER_OPTION_TARGET][i] = option->target;
        snapshot->options[PLAYER_OPTION_POS][i] = option->pos;
        snapshot->options[PLAYER_OPTION_OFFSET][i] = option->offset;
        snapshot->options[PLAYER_OPTION_OFFSET_FOCUSED][i] =
            option->offset_focused;
    }
    snapshot->focused = player->focused;
}

void Player_RestoreSnapshot(const PLAYER_SNAPSHOT *const snapshot)
{
    PLAYER *const player = &m_Player;
    player->fixed_pos = snapshot->pos;
    player->pos.x = (float)player->fixed_pos.x * 0.01f;
    player->pos.y = (float)player->fixed_pos.y * 0.01f;
    for (int32_t i = 0; i < PLAYER_OPTION_COUNT; i++) {
        player->options[i].jump = true;
    }
    memcpy(player->history, snapshot->history, sizeof(player->history));
    player->focused = snapshot->focused;
    Player_RefreshOptions(player);
    const bool marisa_c = M_IsMarisaC();
    for (int32_t i = 0; i < PLAYER_OPTION_COUNT; i++) {
        PLAYER_OPTION *const option = &player->options[i];
        option->target = snapshot->options[PLAYER_OPTION_TARGET][i];
        option->pos = snapshot->options[PLAYER_OPTION_POS][i];
        option->offset = snapshot->options[PLAYER_OPTION_OFFSET][i];
        // Marisa C's focused place is its target, as the original restores.
        const PLAYER_OPTION_POINT focused =
            marisa_c ? PLAYER_OPTION_TARGET : PLAYER_OPTION_OFFSET_FOCUSED;
        option->offset_focused = snapshot->options[focused][i];
        option->jump = false;
    }
    Player_StartStage();
}

void Player_Remove(void)
{
    PLAYER *const player = &m_Player;
    Chain_Remove(&m_CalcElem);
    Chain_Remove(&m_DrawElem);
    Anm_Remove(&player->focus_vm);
    Player_FreeShotType(&player->shot_type);
    Anm_Free(PLAYER_ANM_SLOT);
}

PLAYER_CONTACT Player_CheckHit(const VEC3 pos, const VEC3 size)
{
    PLAYER *const player = &m_Player;
    const PLAYER_BOX *const hitbox = &player->box.hitbox;
    const float min_x = pos.x - size.x * 0.5f;
    const float min_y = pos.y - size.y * 0.5f;
    const float max_x = pos.x + size.x * 0.5f;
    const float max_y = pos.y + size.y * 0.5f;
    if (hitbox->min.x > max_x || max_y < hitbox->min.y || hitbox->max.x < min_x
        || hitbox->max.y < min_y) {
        const bool far = pos.x + M_GRAZE_REACH < hitbox->min.x
            || hitbox->min.y > pos.y + M_GRAZE_REACH
            || hitbox->max.x < pos.x - M_GRAZE_REACH
            || hitbox->max.y < pos.y - M_GRAZE_REACH;
        return far ? PLAYER_CONTACT_NONE : PLAYER_CONTACT_GRAZE;
    }
    if (!M_CanBeHit(player)) {
        return PLAYER_CONTACT_NONE;
    }
    if (player->invulnerable_timer.current <= 0) {
        M_Hit(player);
    }
    return PLAYER_CONTACT_HIT;
}

PLAYER_CONTACT Player_CheckLaserHit(
    const VEC3 origin, const float angle, const float width, const float length)
{
    PLAYER *const player = &m_Player;
    const VEC3 offset = Vec3_Sub(player->pos, origin);
    float cos_x = 0.0f;
    float sin_x = 0.0f;
    float cos_y = 0.0f;
    float sin_y = 0.0f;
    // Rounds each product once, as fsin and fcos feed the fmuls at full
    // precision in the original (0x004267F0).
    X87_SinCosScale(-angle, offset.x, &cos_x, &sin_x);
    X87_SinCosScale(-angle, offset.y, &cos_y, &sin_y);
    const VEC3 turned = { cos_x - sin_y, sin_x + cos_y, offset.z };
    const VEC3 low = Vec3_Sub(turned, player->box.hitbox_size);
    const VEC3 high = Vec3_Add(turned, player->box.hitbox_size);
    const bool along = !(low.x > length) && !(high.x < 0.0f);
    if (along && !(width * 0.5f < low.y) && !(width * -0.5f > high.y)) {
        if (!M_CanBeHit(player) || player->invulnerable_timer.current > 0) {
            return PLAYER_CONTACT_NONE;
        }
        M_Hit(player);
        return PLAYER_CONTACT_HIT;
    }
    if (along && !(width * 1.5f < low.y) && !(width * -1.5f > low.y)) {
        return PLAYER_CONTACT_GRAZE;
    }
    return PLAYER_CONTACT_NONE;
}

int32_t Player_CalcDamage(const VEC3 pos, const VEC3 size)
{
    return Player_CalcShotDamage(&m_Player, pos, size);
}

float Player_GetAngleFrom(const VEC3 pos)
{
    const float dx = m_Player.pos.x - pos.x;
    const float dy = m_Player.pos.y - pos.y;
    if (dy == 0.0f && dx == 0.0f) {
        return MATH_HALF_PI;
    }
    return X87_Atan2(dy, dx);
}

void Player_RefreshPower(void)
{
    Player_RefreshOptions(&m_Player);
}

void Player_SetHomingTarget(const PLAYER_TARGET *const target)
{
    m_Player.homing_target = target;
}

void Player_DropTarget(const PLAYER_TARGET *const target)
{
    if (m_Player.homing_target == target) {
        m_Player.homing_target = nullptr;
    }
    for (int32_t i = 0; i < PLAYER_BULLET_COUNT; i++) {
        if (m_Player.bullets[i].target == target) {
            m_Player.bullets[i].target = nullptr;
        }
    }
}

PLAYER_DAMAGE_SOURCE *Player_AddDamageSource(
    PLAYER *const player, const VEC3 pos, const float radius,
    const float growth, const int32_t frames, const int32_t damage)
{
    for (int32_t i = 0; i < PLAYER_DAMAGE_SOURCE_COUNT; i++) {
        PLAYER_DAMAGE_SOURCE *const source = &player->damage_sources[i];
        if (source->active) {
            continue;
        }
        memset(source, 0, sizeof(*source));
        source->active = true;
        source->pos = pos;
        source->radius = radius;
        source->radius_growth = growth;
        FrameTimer_Set(&source->lifetime, frames);
        source->damage = damage;
        source->damage_limit = 999999;
        source->interval = 4;
        return source;
    }
    return nullptr;
}

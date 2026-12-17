#include "th08/player/character.h"

#include "th08/anm.h"
#include "th08/ascii.h"
#include "th08/bomb.h"
#include "th08/buttons.h"
#include "th08/effect_pool.h"
#include "th08/game_time.h"
#include "th08/gui.h"
#include "th08/item_pool.h"
#include "th08/player/shots.h"
#include "th08/playfield.h"
#include "th08/session.h"
#include "th08/sound.h"
#include "th08/spell_card.h"

#include "core/base/assert.h"
#include "core/base/color.h"
#include "core/base/utils.h"
#include "core/math/common.h"
#include "core/math/x87.h"
#include "stg/angle.h"
#include "stg/chain.h"
#include "stg/timer.h"

#include <stdlib.h>
#include <string.h>

#define M_CALC_PRIORITY 9
#define M_DRAW_PRIORITY 9
#define M_DRAW2_PRIORITY 10
#define M_ANM_SLOT 5
#define M_SCRIPT_STILL (PLAYER_FIRST_SCRIPT + 0)
#define M_SCRIPT_TURN_LEFT (PLAYER_FIRST_SCRIPT + 1)
#define M_SCRIPT_FROM_LEFT (PLAYER_FIRST_SCRIPT + 2)
#define M_SCRIPT_TURN_RIGHT (PLAYER_FIRST_SCRIPT + 3)
#define M_SCRIPT_FROM_RIGHT (PLAYER_FIRST_SCRIPT + 4)
// The youkai's scripts, or the human's focused ones, follow the same way.
#define M_SCRIPT_YOUKAI (PLAYER_FIRST_SCRIPT + 5)
#define M_DEATH_FRAMES 30
#define M_DEATH_POWER_ITEMS 5 // the power items of a death, or full power ones
#define M_RESPAWN_FRAMES 30
#define M_START_FRAMES 120
#define M_START_FRAMES_PRACTICE 10
#define M_INVULNERABLE_FRAMES 240
#define M_RESPAWN_CLEAR_FRAMES 60
#define M_SWITCH_FRAMES 7 // of holding focus, to switch the character in front
#define M_SPARK_FRAMES 4 // of holding focus before, for a switch to spark
#define M_DRIFT_FRAMES 30 // of holding focus, for the gauge to drift
#define M_GRAZE_MARGIN 20.0f
#define M_LASER_GRAZE_MARGIN 48.0f
#define M_BOSS_MARKERS 3
#define M_NO_ITEM 6 // the item of a hit test that touches no hit area
#define M_LAST_SPARE_AREA (PLAYER_AREA_COUNT - 1)
#define M_BOMB_WINDOW_GAIN 6 // of each bomb, up to the shot type's window
#define M_AURA_SCALE 0.0625f
#define M_AURA_COLOR 0xff4040u
#define M_SLOT_BOMB_AURA 0
#define M_SLOT_FOCUS 2
#define M_SLOT_SHOCKWAVE 3
#define M_SLOT_GAUGE_FULL 8
#define M_SLOT_LAST_WORD 0xb
#define M_EFFECT_BOMB_AURA ((EFFECT_TYPE)23)
#define M_EFFECT_DEATH ((EFFECT_TYPE)(EFFECT_PARTICLE + 2))
#define M_EFFECT_GRAZE ((EFFECT_TYPE)(EFFECT_PARTICLE + 4))
#define M_EFFECT_UNFOCUS ((EFFECT_TYPE)28)
#define M_EFFECT_FOCUS ((EFFECT_TYPE)29)
#define M_EFFECT_LAST_WORD ((EFFECT_TYPE)(EFFECT_RING + 24))
#define M_COLOR_FOCUS COLOR_ARGB(0x80, 0xff, 0x80, 0x80)
#define M_COLOR_UNFOCUS COLOR_ARGB(0x80, 0x80, 0x80, 0xff)
#define M_COLOR_SHOCKWAVE COLOR_ARGB(0xff, 0x40, 0x40, 0xff)
#define M_COLOR_LAST_WORD COLOR_ARGB(0xff, 0xf0, 0x40, 0x4f)
#define M_COLOR_BLINK COLOR_ARGB(0xff, 0xf0, 0x20, 0x20)

static PLAYER m_Player;
const PLAYER *const g_Player = &m_Player;

// Holds the update element and the two draw elements of the player.
typedef struct {
    CHAIN_ELEM calc;
    CHAIN_ELEM draw;
    CHAIN_ELEM draw2;
} PLAYER_ELEMS;

static PLAYER_ELEMS m_Elems;

static const char *const m_ShotPaths[SHOT_TYPE_COUNT] = {
    "ply00a.sht", "ply01a.sht",  "ply02a.sht", "ply03a.sht",
    "ply00a.sht", "ply00as.sht", "ply01a.sht", "ply01as.sht",
    "ply02a.sht", "ply02as.sht", "ply03a.sht", "ply03as.sht",
};

static const char *const m_FocusedShotPaths[SHOT_TYPE_COUNT] = {
    "ply00as.sht", "ply01as.sht", "ply02as.sht", "ply03as.sht",
    "ply00a.sht",  "ply00as.sht", "ply01a.sht",  "ply01as.sht",
    "ply02a.sht",  "ply02as.sht", "ply03a.sht",  "ply03as.sht",
};

static const char *const m_SpritePaths[SHOT_TYPE_COUNT] = {
    "player00.anm", "player01.anm", "player02.anm", "player03.anm",
    "player00.anm", "player00.anm", "player01.anm", "player01.anm",
    "player02.anm", "player02.anm", "player03.anm", "player03.anm",
};

static bool M_KeepsSprites(void)
{
    return g_Session->run.stage_cleared;
}

static bool M_IsTeam(void)
{
    return g_Session->run.character < SHOT_TYPE_REIMU;
}

// A youkai alone plays as the youkai of its team.
static bool M_IsSoloYoukai(void)
{
    return !M_IsTeam() && (g_Session->run.character & 1) != 0;
}

static bool M_IsDyingOrRespawning(void)
{
    return m_Player.state.value == PLAYER_DYING
        || m_Player.state.value == PLAYER_RESPAWNING;
}

static int32_t M_Bombs(void)
{
    return X87_Ftol(g_Session->player.bombs);
}

static int32_t M_Lives(void)
{
    return X87_Ftol(g_Session->player.lives);
}

static void M_Box(
    const VEC3 pos, const VEC3 size, VEC3 *const min, VEC3 *const max)
{
    min->x = pos.x - size.x / 2.0f;
    min->y = pos.y - size.y / 2.0f;
    max->x = size.x / 2.0f + pos.x;
    max->y = size.y / 2.0f + pos.y;
}

static bool M_Overlap(
    const VEC3 a_min, const VEC3 a_max, const VEC3 b_min, const VEC3 b_max)
{
    return !(
        a_min.x > b_max.x || a_max.x < b_min.x || a_min.y > b_max.y
        || a_max.y < b_min.y);
}

static void M_EndEffect(EFFECT **const effect)
{
    if (*effect != nullptr) {
        (*effect)->active = false;
        *effect = nullptr;
    }
}

static void M_ResetArea(PLAYER_AREA *const area)
{
    memset(area, 0, sizeof(*area));
    area->damage_interval = 1;
}

// Takes the first free area of the first 0xbf, or the last, and starts it
// at pos.
static PLAYER_AREA *M_AddArea(
    PLAYER_AREA *const areas, const VEC3 pos, const int32_t frames_left)
{
    int32_t i = 0;
    while (i < M_LAST_SPARE_AREA && areas[i].active) {
        i++;
    }
    PLAYER_AREA *const area = &areas[i];
    M_ResetArea(area);
    area->active = true;
    area->x = pos.x;
    area->y = pos.y;
    area->frames_left = frames_left;
    return area;
}

static bool M_TouchesArea(const PLAYER_AREA *const area, const VEC3 pos)
{
    if (area->radius != 0.0f) {
        const float x = pos.x - area->x;
        const float y = pos.y - area->y;
        return x * x + y * y < area->radius * area->radius;
    }
    const float half_x = area->width / 2.0f;
    const float half_y = area->height / 2.0f;
    if (area->angle != 0.0f) {
        const VEC3 offset = { pos.x - area->x, pos.y - area->y, 0.0f };
        VEC3 turned = {};
        Angle_Rotate2D(&turned, &offset, area->angle);
        return -half_x <= turned.x && turned.x <= half_x && -half_y <= turned.y
            && turned.y <= half_y;
    }
    const float min_x = area->x - half_x;
    const float min_y = area->y - half_y;
    const float max_x = half_x + area->x;
    const float max_y = half_y + area->y;
    return !(min_x > pos.x || max_x < pos.x || min_y > pos.y || max_y < pos.y);
}

// Sets clear_item and returns true when pos touches a hit area, which
// counts the hit.
static bool M_TouchesHitArea(const VEC3 pos)
{
    for (int32_t i = 0; i < PLAYER_AREA_COUNT; i++) {
        PLAYER_AREA *const area = &m_Player.hit_areas[i];
        if (area->active && M_TouchesArea(area, pos)) {
            m_Player.clear_item = area->item;
            area->hits++;
            return true;
        }
    }
    return false;
}

// Grazes at pos. Against a boss at SESSION_GAUGE_HIGH1, a team or Youmu
// drops a time orb there, and in a spell card two more for a bullet, or
// one for a youkai alone.
static void M_Graze(const VEC3 pos, const bool laser)
{
    if (!g_Session->fight.bomb) {
        int32_t count = 1;
        if (Session_IsGaugeAt(SESSION_GAUGE_LOW1)) {
            count = 3;
        } else if (Session_IsGaugeAt(SESSION_GAUGE_LOW2)) {
            count = 2;
        }
        Session_AddGraze(count);
    }
    const VEC3 mid = Vec3_Scale(Vec3_Add(m_Player.pos, pos), 1.0f / 2.0f);
    EffectPool_Spawn(M_EFFECT_GRAZE, mid, 1, COLOR_WHITE);
    Session_AddRank(6);
    Gui_RedrawGraze(2);
    Sound_PlayEffectAt(SOUND_EFFECT_GRAZE, pos.x);
    Session_AddScore(Session_IsGaugeAt(SESSION_GAUGE_HIGH2) ? 4000 : 2000);
    if (m_Player.youkai) {
        Session_AddGauge(100, false);
    }
    const bool drops =
        !Session_IsSoloHuman() || g_Session->run.character == SHOT_TYPE_YOUMU;
    if (!drops || !g_Session->fight.boss
        || !Session_IsGaugeAt(SESSION_GAUGE_HIGH1)) {
        return;
    }
    ItemPool_Spawn(pos, ITEM_GRAZE_TIME_ORB, ITEM_HOMING);
    if (!laser && g_SpellCard->active) {
        ItemPool_Spawn(pos, ITEM_GRAZE_TIME_ORB, ITEM_HOMING);
        if (!Session_IsSoloYoukai()) {
            ItemPool_Spawn(pos, ITEM_GRAZE_TIME_ORB, ITEM_HOMING);
        }
    }
}

// Starts the ring of the bomb window, which shrinks from 128 to 8 over the
// window and runs through the deathbomb freeze.
static void M_StartLastWordRing(void)
{
    PLAYER *const player = &m_Player;
    EFFECT *const effect = EffectPool_SpawnReserved(
        M_EFFECT_LAST_WORD, player->pos, M_SLOT_LAST_WORD, M_COLOR_LAST_WORD);
    ANM_VM *const vm = &effect->vm;
    Timer_Set(&vm->interp_time[ANM_INTERP_POS], 0);
    vm->interp_length[ANM_INTERP_POS] = player->state.bomb_window;
    vm->interp_ease[ANM_INTERP_POS] = ANM_EASE_OUT2;
    vm->move_from = (VEC3) { 128.0f, 32.0f, vm->move_from.z };
    vm->move_to = (VEC3) { 8.0f, 0.0f, vm->move_to.z };
    vm->pos.x = 128.0f;
    vm->pos.y = 32.0f;
    effect->ring.segments = 0x40;
    effect->angle = 0.0f;
    effect->radius = 128.0f;
    effect->ring.width = 15.0f;
    effect->ring.waves = 6.0f;
    effect->always_updates = true;
    player->effects.last_word = effect;
}

// Opens the bomb window of a hit: 6 frames a bomb, 7 more once the time
// orbs reach the quota, at most 15, doubled up to 30 in a spell card and
// times 9 / 5 for the Barrier Team, Reimu and Yukari. Without bombs, 2.
static int32_t M_BombWindow(void)
{
    int32_t frames = M_Bombs() * 6;
    if (g_Session->night.time_orbs >= g_Session->night.time_orbs_needed) {
        frames += 7;
    }
    if (frames > 15) {
        frames = 15;
    }
    if (g_SpellCard->active) {
        frames += frames;
        if (frames > 30) {
            frames = 30;
        }
    }
    const uint8_t character = g_Session->run.character;
    if (character == SHOT_TYPE_BARRIER_TEAM || character == SHOT_TYPE_REIMU
        || character == SHOT_TYPE_YUKARI) {
        frames = frames * 9 / 5;
    }
    return frames;
}

// Starts the death and its bomb window. In a Last Spell, the window lasts
// 2 frames and ends in the dissolve bomb. Else the gauge empties, and with
// bombs left, the player shows white and the ring of the window runs; in
// a spell card, play freezes through it.
static void M_Die(void)
{
    PLAYER *const player = &m_Player;
    Session_DrawChecksumKeys();
    EffectPool_Spawn(M_EFFECT_DEATH, player->pos, 16, COLOR_WHITE);
    player->state.value = PLAYER_DYING;
    Timer_Set(&player->state.timer, 0);
    Sound_PlayEffectAt(SOUND_EFFECT_PLAYER_DEATH, player->pos.x);
    if (g_Session->fight.last_spell != SESSION_LAST_SPELL_NONE) {
        player->state.bomb_window = 2;
        player->state.dissolve_pending = true;
        return;
    }
    Session_SetGauge(0);
    if (M_Bombs() < 1) {
        player->state.bomb_window = 2;
        return;
    }
    player->state.bomb_window = M_BombWindow();
    player->vm.color2 = (player->vm.color & 0xff000000u) | 0xffffffu;
    player->vm.use_color2 = true;
    M_StartLastWordRing();
    if (g_SpellCard->active) {
        Session_SetDeathbombFreeze(true);
    }
}

// Kills a live player, which lets the items that fly to it fall again.
static void M_Hit(void)
{
    if (m_Player.state.value != PLAYER_ALIVE) {
        return;
    }
    Session_DrawLifeChecksumKeys();
    M_Die();
    ItemPool_RecycleCollected();
}

static void M_StartFocusAura(void)
{
    if (m_Player.effects.focus == nullptr) {
        m_Player.effects.focus = EffectPool_SpawnReserved(
            EFFECT_PLAYER_AURA, m_Player.pos, M_SLOT_FOCUS, COLOR_WHITE);
    }
}

static void M_EndFocusAura(void)
{
    if (m_Player.effects.focus != nullptr) {
        m_Player.effects.focus->vm.pending_interrupt = 1;
    }
    m_Player.effects.focus = nullptr;
}

// Switches focus: a team turns its sprite to the youkai's scripts or back,
// sparking when focus held 4 frames before, and the focus aura follows.
static void M_Focus(const bool focused)
{
    PLAYER *const player = &m_Player;
    Player_SwitchOptions(player, focused);
    if (M_IsTeam()) {
        Anm_StartScript(
            &player->vm, focused ? M_SCRIPT_YOUKAI : M_SCRIPT_STILL);
        player->move.last_x = 0.0f;
        if (player->move.focus_frames >= M_SPARK_FRAMES) {
            EffectPool_Spawn(
                focused ? M_EFFECT_FOCUS : M_EFFECT_UNFOCUS, player->pos, 1,
                focused ? M_COLOR_FOCUS : M_COLOR_UNFOCUS);
        }
    }
    if (focused) {
        M_StartFocusAura();
    } else {
        M_EndFocusAura();
    }
    player->move.focus_frames = 0;
    Timer_Set(&player->gauge.shift, 0);
}

// Counts the frames that focus holds and switches the character in front
// after 7; a character alone stays in front.
static void M_UpdateFocus(const bool focused)
{
    PLAYER *const player = &m_Player;
    if (player->move.focused != (focused ? 1 : 0)) {
        M_Focus(focused);
    } else {
        player->move.focus_frames++;
    }
    if (player->move.focus_frames >= M_SWITCH_FRAMES) {
        player->youkai = focused;
    }
    player->move.focused = focused;
    if (!M_IsTeam()) {
        player->youkai = M_IsSoloYoukai();
    }
}

// Picks the direction as the original does: the diagonals first, then
// down over up and left over right.
static int32_t M_Direction(const BUTTONS_SAMPLE *const held)
{
    if (held->up && held->left) {
        return 5;
    }
    if (held->down && held->left) {
        return 7;
    }
    if (held->up && held->right) {
        return 6;
    }
    if (held->down && held->right) {
        return 8;
    }
    if (held->down) {
        return 2;
    }
    if (held->up) {
        return 1;
    }
    if (held->left) {
        return 3;
    }
    if (held->right) {
        return 4;
    }
    return 0;
}

static VEC3 M_Step(const int32_t direction, const bool focused)
{
    const SHOT_TYPE *const focused_type = &m_Player.shot_type_focused;
    float straight = m_Player.shot_type.speed;
    float diagonal = m_Player.shot_type.speed_diagonal;
    if (focused) {
        straight = focused_type->speed_focused;
        diagonal = focused_type->speed_diagonal_focused;
    }
    switch (direction) {
    case 1:
        return (VEC3) { 0.0f, -straight, 0.0f };
    case 2:
        return (VEC3) { 0.0f, straight, 0.0f };
    case 3:
        return (VEC3) { -straight, 0.0f, 0.0f };
    case 4:
        return (VEC3) { straight, 0.0f, 0.0f };
    case 5:
        return (VEC3) { -diagonal, -diagonal, 0.0f };
    case 6:
        return (VEC3) { diagonal, -diagonal, 0.0f };
    case 7:
        return (VEC3) { -diagonal, diagonal, 0.0f };
    case 8:
        return (VEC3) { diagonal, diagonal, 0.0f };
    default:
        return (VEC3) {};
    }
}

// Starts the turning scripts from first, those of the human or the youkai.
static void M_Turn(const float dx, const int32_t first)
{
    const float last_x = m_Player.move.last_x;
    if (dx < 0.0f && last_x >= 0.0f) {
        Anm_StartScript(&m_Player.vm, first + 1);
    } else if (dx == 0.0f && last_x < 0.0f) {
        Anm_StartScript(&m_Player.vm, first + 2);
    }
    if (dx > 0.0f && last_x <= 0.0f) {
        Anm_StartScript(&m_Player.vm, first + 3);
    } else if (dx == 0.0f && last_x > 0.0f) {
        Anm_StartScript(&m_Player.vm, first + 4);
    }
}

static void M_Move(const VEC3 step)
{
    PLAYER *const player = &m_Player;
    const float dx = step.x * player->move.speed_scale_x;
    const float dy = step.y * player->move.speed_scale_y;
    const bool youkai_sprite =
        M_IsTeam() ? player->move.focused != 0 : M_IsSoloYoukai();
    M_Turn(dx, youkai_sprite ? M_SCRIPT_YOUKAI : M_SCRIPT_STILL);
    player->move.last_x = dx;
    player->move.last_y = dy;
    player->move.delta.x = dx * GameTime_GetSpeed();
    player->move.delta.y = dy * GameTime_GetSpeed();
    player->pos.x += player->move.delta.x;
    player->pos.y += player->move.delta.y;

    const PLAY_RECT *const area = &g_Playfield->player_area;
    if (player->pos.x < area->x) {
        player->pos.x = area->x;
    } else if (player->pos.x > area->x + area->width) {
        player->pos.x = area->x + area->width;
    }
    if (player->pos.y < area->y) {
        player->pos.y = area->y;
    } else if (player->pos.y > area->y + area->height) {
        player->pos.y = area->y + area->height;
    }
    player->box.hitbox_min = Vec3_Sub(player->pos, player->box.hitbox_size);
    player->box.hitbox_max = Vec3_Add(player->pos, player->box.hitbox_size);
    player->box.graze_min = Vec3_Sub(player->pos, player->box.graze_size);
    player->box.graze_max = Vec3_Add(player->pos, player->box.graze_size);
    player->box.collect_min = Vec3_Sub(player->pos, player->box.collect_size);
    player->box.collect_max = Vec3_Add(player->pos, player->box.collect_size);
}

// Returns the step back to the middle by the zone of the gauge.
static int32_t M_DriftStep(void)
{
    if (Session_IsGaugeAt(SESSION_GAUGE_HIGH1)) {
        return -5;
    }
    if (Session_IsGaugeAt(SESSION_GAUGE_HIGH2)) {
        return -3;
    }
    if (g_Session->gauge.value > 0) {
        return -2;
    }
    if (!Session_IsGaugeAt(SESSION_GAUGE_LOW2)) {
        return 2;
    }
    if (!Session_IsGaugeAt(SESSION_GAUGE_LOW1)) {
        return 3;
    }
    return 5;
}

// While firing, after a pause of as many frames as it idled, moves the
// gauge towards the side in front by a fifteenth of the frames it shifted,
// at most 21. Without firing, ends the shift after 4 idle frames and drifts
// back to the middle after 30, snapping to 0 within 9.
static void M_DriftGauge(void)
{
    PLAYER *const player = &m_Player;
    const float speed = GameTime_GetSpeed();
    if (player->shots.fire_timer.current >= 0) {
        if (player->gauge.idle.current > 0) {
            Timer_SubAt(&player->gauge.idle, 1, speed);
            return;
        }
        const float shifted = Timer_GetFloat(&player->gauge.shift);
        int32_t amount = X87_Ftol(shifted > 300.0f ? 21.0f : shifted / 15.0f);
        if (!player->move.focused) {
            amount = -amount;
        }
        Session_AddGauge(X87_Ftol((float)amount * speed), false);
        Timer_TickAt(&player->gauge.shift, speed);
        return;
    }
    if (player->gauge.idle.current >= 4) {
        Timer_Set(&player->gauge.shift, 0);
    }
    if (player->gauge.idle.current < M_DRIFT_FRAMES) {
        Timer_TickAt(&player->gauge.idle, speed);
        return;
    }
    if (abs(g_Session->gauge.value) <= 9) {
        Session_SetGauge(0);
        return;
    }
    Session_AddGauge(X87_Ftol((float)M_DriftStep() * speed), false);
}

static bool M_IsGaugeFull(void)
{
    return Session_IsGaugeAt(SESSION_GAUGE_LOW1)
        || Session_IsGaugeAt(SESSION_GAUGE_HIGH1);
}

// Keeps the spell circle on the player while the gauge is in a far zone.
static void M_ShowGaugeFull(void)
{
    PLAYER *const player = &m_Player;
    if (M_IsGaugeFull() && player->effects.gauge_full == nullptr) {
        player->effects.gauge_full = EffectPool_SpawnReserved(
            EFFECT_SPELL_CIRCLE, player->pos, M_SLOT_GAUGE_FULL, COLOR_WHITE);
    }
    if (player->effects.gauge_full != nullptr) {
        player->effects.gauge_full->pos = player->pos;
        if (!M_IsGaugeFull()) {
            M_EndEffect(&player->effects.gauge_full);
        }
    }
}

// Moves the player by the direction held at the game speed, switches
// focus and runs the options, then fires while the shot button is held
// outside a dialogue and drifts the gauge.
static void M_HandleInput(void)
{
    PLAYER *const player = &m_Player;
    const BUTTONS_SAMPLE held = Buttons_DecodeWord(g_Buttons->play_word);
    player->move.direction = M_Direction(&held);
    M_UpdateFocus(g_Bomb->running ? g_Bomb->youkai : held.focus);
    M_Move(M_Step(player->move.direction, player->move.focused != 0));
    Player_UpdateOptions(player);
    if (held.shoot && !Gui_IsMsgRunning()) {
        Player_StartFiring(player);
    }
    if (!Gui_IsMsgRunning() && player->move.focus_frames >= M_DRIFT_FRAMES
        && !g_Session->fight.bomb) {
        M_DriftGauge();
    }
    M_ShowGaugeFull();
    if (player->move.last_x != 0.0f || player->move.last_y != 0.0f) {
        memmove(
            &player->history[1], &player->history[0],
            sizeof(player->history) - sizeof(player->history[0]));
        player->history[0] = player->pos;
    }
}

// Runs the areas down and grows them, ending those whose frames run out.
static void M_UpdateAreas(PLAYER_AREA *const areas)
{
    for (int32_t i = 0; i < PLAYER_AREA_COUNT; i++) {
        PLAYER_AREA *const area = &areas[i];
        if (area->frames_left < 0) {
            continue;
        }
        area->frames_left--;
        area->radius += area->radius_growth;
        area->width += area->width_growth;
        area->height += area->height_growth;
        if (area->frames_left <= 0) {
            area->active = false;
        }
    }
}

// Ends the bomb window: the life goes, with a tenth of the time orbs, at
// most 500, and the items of a death drop where the player is. With a life
// left, a sixteenth of the power goes, or all of it at 16 or less, a big
// power item, five power items and for Marisa's team, Sakuya or Remilia a
// bomb item with a bomb left drop, and the collected items fall again. With
// none left, all the power goes and five full power items drop.
static void M_EndBombWindow(void)
{
    PLAYER *const player = &m_Player;
    M_EndEffect(&player->effects.last_word);
    EffectPool_SpawnReserved(
        EFFECT_SHOCKWAVE, player->pos, M_SLOT_SHOCKWAVE, M_COLOR_SHOCKWAVE);
    EffectPool_Spawn(M_EFFECT_DEATH, player->pos, 16, COLOR_WHITE);
    Sound_PlayEffectAt(SOUND_EFFECT_SHOT_0_ALT, player->pos.x);
    Session_SetDeathbombFreeze(false);
    Anm_ResetColorModulation();
    player->vm.use_color2 = false;
    Session_SetPowerItemCombo(0);
    player->state.last_word_ready = false;
    SpellCard_LoseCapture();
    Session_AddDeaths(1);
    Gui_RedrawTimeOrbs(2);
    const int32_t orbs = g_Session->night.time_orbs;
    Session_AddTimeOrbs(orbs > 5000 ? -500 : -orbs / 10);
    const VEC3 pos = player->pos;
    if (M_Lives() > 0) {
        if (X87_Ftol(g_Session->player.power) <= 16) {
            Session_SetPower(0.0f);
            Session_DrawChecksumKeys();
        } else {
            Session_AddPower(-16);
        }
        ItemPool_Spawn(pos, ITEM_BIG_POWER, ITEM_THROWN);
        for (int32_t i = 0; i < M_DEATH_POWER_ITEMS; i++) {
            ItemPool_Spawn(pos, ITEM_POWER, ITEM_THROWN);
        }
        const uint8_t character = g_Session->run.character;
        const bool bomb = character == SHOT_TYPE_SCARLET_TEAM
            || character == SHOT_TYPE_SAKUYA || character == SHOT_TYPE_REMILIA;
        if (M_Bombs() > 0 && bomb) {
            ItemPool_Spawn(pos, ITEM_BOMB, ITEM_THROWN);
        }
        Gui_RedrawPower(2);
        ItemPool_RecycleCollected();
    } else {
        Session_SetPower(0.0f);
        Session_DrawChecksumKeys();
        for (int32_t i = 0; i < M_DEATH_POWER_ITEMS; i++) {
            ItemPool_Spawn(pos, ITEM_FULL_POWER, ITEM_THROWN);
        }
        Gui_RedrawPower(2);
    }
    Session_SubRank(1600);
}

static void M_UpdateRespawning(void)
{
    PLAYER *const player = &m_Player;
    const int32_t frames = player->state.timer.current;
    player->state.respawn_clear_frames = M_RESPAWN_CLEAR_FRAMES;
    const float progress =
        1.0f - Timer_GetFloat(&player->state.timer) / (float)M_RESPAWN_FRAMES;
    player->vm.scale_y = 2.0f * progress + 1.0f;
    player->vm.scale_x = 1.0f - 1.0f * progress;
    player->vm.blend_mode = ANM_BLEND_ADD;
    player->move.speed_scale_y = 1.0f;
    player->move.speed_scale_x = 1.0f;
    player->vm.color =
        (uint32_t)(frames * 255 / M_RESPAWN_FRAMES) << 24 | 0xffffffu;
    player->state.bomb_window = 0;
    if (frames >= M_RESPAWN_FRAMES) {
        player->state.value = PLAYER_INVULNERABLE;
        player->vm.scale_x = 1.0f;
        player->vm.scale_y = 1.0f;
        player->vm.color = COLOR_WHITE;
        player->vm.blend_mode = ANM_BLEND_ALPHA;
        if (!g_Session->run.in_spell_card_practice) {
            Timer_Set(&player->state.timer, M_INVULNERABLE_FRAMES);
        }
        player->state.bomb_window = player->shot_type.bomb_window;
    }
}

// Runs the bomb window, which costs 15 time orbs a frame, and takes the
// life when it closes, then shrinks the player away. Returns whether the
// respawn starts in the same frame: false when no life is left, which opens
// the continue menu.
static bool M_UpdateDying(PLAYER_RESULT *const result)
{
    PLAYER *const player = &m_Player;
    if (player->state.bomb_window != 0) {
        Session_AddTimeOrbs(-15);
        player->state.bomb_window--;
        player->state.last_word_ready = true;
        if (player->state.bomb_window == 0) {
            M_EndBombWindow();
        }
        return false;
    }
    const float frames = Timer_GetFloat(&player->state.timer);
    const float progress = frames / (float)M_DEATH_FRAMES;
    player->vm.scale_y = 3.0f * progress + 1.0f;
    player->vm.scale_x = 1.0f - 1.0f * progress;
    player->vm.color =
        (uint32_t)X87_Ftol(255.0f - frames * 255.0f / (float)M_DEATH_FRAMES)
            << 24
        | 0xffffffu;
    player->vm.blend_mode = ANM_BLEND_ADD;
    player->move.last_x = 0.0f;
    player->move.last_y = 0.0f;
    if (player->state.timer.current < M_DEATH_FRAMES) {
        return false;
    }
    player->state.value = PLAYER_RESPAWNING;
    player->pos.x = g_Playfield->area.width / 2.0f;
    player->pos.y = g_Playfield->area.height - 64.0f;
    player->pos.z = 0.2f;
    Timer_Set(&player->state.timer, 0);
    player->vm.scale_x = 3.0f;
    player->vm.scale_y = 3.0f;
    const bool still = (M_IsTeam() && !player->move.focused)
        || (g_Session->run.character & 1) == 0;
    Anm_StartScript(&player->vm, still ? M_SCRIPT_STILL : M_SCRIPT_YOUKAI);
    if (M_Lives() <= 0) {
        result->out_of_lives = true;
        return false;
    }
    Session_AddLives(-1);
    Gui_RedrawLives(2);
    Session_SetBombs((float)X87_Ftol(player->shot_type.bombs));
    Gui_RedrawBombs(2);
    return true;
}

// Clears every bullet for 60 frames after a respawn, through a hit area
// over the whole play area, and blinks the player red while invulnerable.
static void M_UpdateInvulnerable(void)
{
    PLAYER *const player = &m_Player;
    if (player->state.respawn_clear_frames != 0) {
        player->state.respawn_clear_frames--;
        Player_AddHitArea(player->pos, 768.0f, 896.0f, -1, 0);
    }
    if (player->state.value != PLAYER_INVULNERABLE) {
        Timer_TickAt(&player->state.timer, GameTime_GetSpeed());
        return;
    }
    player->state.last_word_ready = false;
    if (player->effects.bomb_aura != nullptr) {
        player->effects.bomb_aura->pos = player->pos;
    }
    Timer_SubAt(&player->state.timer, 1, GameTime_GetSpeed());
    if (player->state.timer.current <= 0) {
        M_EndEffect(&player->effects.bomb_aura);
        player->state.value = PLAYER_ALIVE;
        Timer_Set(&player->state.timer, 0);
        player->vm.color = COLOR_WHITE;
    } else if (player->state.timer.current % 8 < 2) {
        player->vm.color = M_COLOR_BLINK;
    } else {
        player->vm.color = COLOR_WHITE;
    }
}

// Replaces the bomb aura with a spell circle that shrinks over the
// invulnerable frames, turning the other way. The old aura stops but keeps
// its slot.
static void M_StartBombAura(void)
{
    PLAYER *const player = &m_Player;
    if (player->effects.bomb_aura != nullptr) {
        player->effects.bomb_aura->active = false;
    }
    EFFECT *const effect = EffectPool_SpawnReserved(
        M_EFFECT_BOMB_AURA, player->pos, M_SLOT_BOMB_AURA, COLOR_WHITE);
    ANM_VM *const vm = &effect->vm;
    Timer_Set(&vm->interp_time[ANM_INTERP_SCALE], 0);
    vm->interp_length[ANM_INTERP_SCALE] = player->state.timer.current;
    vm->interp_ease[ANM_INTERP_SCALE] = ANM_EASE_LINEAR;
    vm->scale_from = (VEC2) { vm->scale_x, vm->scale_y };
    vm->scale_to = (VEC2) { M_AURA_SCALE, M_AURA_SCALE };
    vm->int_vars[0] = player->state.timer.current;
    vm->rotation_speed.z *= -1.0f;
    vm->color = (vm->color & 0xff000000u) | M_AURA_COLOR;
    player->effects.bomb_aura = effect;
}

// Applies what the bomb asks of the player in the current frame.
static void M_ApplyBomb(const BOMB_RESULT result)
{
    PLAYER *const player = &m_Player;
    player->move.speed_scale_y = result.speed_scale;
    player->move.speed_scale_x = result.speed_scale;
    if (result.restarts_sprite) {
        Anm_StartScript(&player->vm, M_SCRIPT_STILL);
    }
    if (result.moves_player) {
        player->pos = result.player_pos;
    }
}

// Takes the bombs of a bomb: one, or up to two for a Last Word, or all of
// them for a forced one.
static void M_TakeBombs(const bool last_word, const bool forced)
{
    if (!last_word) {
        Session_AddBombs(-1);
    } else if (forced || M_Bombs() < 2) {
        Session_SetBombs(0.0f);
    } else {
        Session_AddBombs(-2);
    }
    Session_AddBombsUsed(1);
}

// Starts the bomb of the character in front, or, while the bomb window of
// a death runs, the Last Word of the character behind, which ends the
// window's ring and freeze. Forced, the Last Word takes all the bombs.
static BOMB_RESULT M_StartCharacterBomb(const bool forced)
{
    PLAYER *const player = &m_Player;
    player->vm.use_color2 = false;
    M_EndEffect(&player->effects.last_word);
    Session_SetDeathbombFreeze(false);
    Anm_ResetColorModulation();
    const bool last_word = player->state.last_word_ready;
    const bool youkai = (player->move.focused == 1) != last_word;
    M_TakeBombs(last_word, forced);
    return Bomb_Start(youkai, last_word, player->pos, player->homing_target);
}

// Starts a bomb: in a Last Spell the dissolve bomb, which takes no bomb,
// else the character's. Forced as the window of a hit in a Last Spell
// closes.
static void M_StartBomb(const bool forced)
{
    PLAYER *const player = &m_Player;
    player->state.dissolve_pending = false;
    const BOMB_RESULT result =
        g_Session->fight.last_spell != SESSION_LAST_SPELL_NONE
        ? Bomb_StartDissolve(player->pos, player->homing_target)
        : M_StartCharacterBomb(forced);
    player->state.last_word_ready = false;
    Gui_RedrawBombs(2);
    player->state.bomb_started = true;
    Session_SetBomb(true);
    Timer_Set(&player->state.timer, result.invulnerable_frames);
    player->state.value = PLAYER_INVULNERABLE;
    M_StartBombAura();
    M_ApplyBomb(result);
    Session_SubRank(200);
    SpellCard_LoseCaptureToBomb();
    player->state.bomb_window += M_BOMB_WINDOW_GAIN;
    if (player->state.bomb_window > player->shot_type.bomb_window) {
        player->state.bomb_window = player->shot_type.bomb_window;
    }
}

// Runs the bomb, or starts one on the bomb button with a bomb left, the
// bomb window open and the cooldown over, outside a dialogue. Spell card
// practice and a Last Spell allow no bomb, and buzz as the button goes
// down. A hit in a Last Spell starts one as its window reaches 1.
static void M_UpdateBomb(void)
{
    PLAYER *const player = &m_Player;
    if (player->state.dissolve_pending && player->state.bomb_window == 1) {
        M_StartBomb(true);
        return;
    }
    if (player->state.bomb_cooldown != 0) {
        player->state.bomb_cooldown--;
    }
    if (g_Bomb->running) {
        if (Timer_HasTicked(&g_Bomb->timer)) {
            Gui_RedrawPoints(2);
        }
        M_ApplyBomb(Bomb_Update(player->pos, player->homing_target));
        if (!g_Bomb->running) {
            SpellCard_EndBombName();
            Session_SetBomb(false);
        }
        return;
    }
    const BUTTONS_SAMPLE held = Buttons_DecodeWord(g_Buttons->play_word);
    if (!held.bomb || Gui_IsMsgRunning() || player->state.bomb_window == 0
        || M_Bombs() <= 0 || player->state.bomb_cooldown != 0) {
        player->state.bomb_started = false;
        return;
    }
    if (g_Session->run.in_spell_card_practice
        || g_Session->fight.last_spell != SESSION_LAST_SPELL_NONE) {
        const BUTTONS_SAMPLE before =
            Buttons_DecodeWord(g_Buttons->previous_play_word);
        if (!before.bomb) {
            Sound_PlayEffect(SOUND_EFFECT_INVALID);
        }
        return;
    }
    M_StartBomb(false);
}

// Clears the targets for the enemy update, and hides the summary while the
// player is under it, in the bottom left corner.
static void M_ResetTargets(void)
{
    PLAYER *const player = &m_Player;
    player->homing_target = (VEC3) { -999.0f, -999.0f, 0.0f };
    player->aim_target = (VEC3) { -999.0f, -999.0f, 0.0f };
    player->target_found = false;
    const int16_t interrupt = g_AsciiText->summary_interrupt;
    if (player->pos.y >= 400.0f) {
        if (interrupt != 2 && player->pos.x < 160.0f) {
            Ascii_SetSummaryInterrupt(2);
        } else if (interrupt == 2 && player->pos.x > 160.0f) {
            Ascii_SetSummaryInterrupt(3);
        }
    } else if (interrupt == 2) {
        Ascii_SetSummaryInterrupt(3);
    }
}

PLAYER_RESULT Player_UpdateState(void)
{
    PLAYER *const player = &m_Player;
    PLAYER_RESULT result = {};
    M_UpdateAreas(player->bomb_hitboxes);
    M_UpdateAreas(player->hit_areas);
    M_UpdateBomb();
    if (player->state.value == PLAYER_DYING) {
        if (M_UpdateDying(&result)) {
            M_UpdateRespawning();
        }
    } else if (player->state.value == PLAYER_RESPAWNING) {
        M_UpdateRespawning();
    }
    M_UpdateInvulnerable();
    return result;
}

void Player_UpdateMove(void)
{
    PLAYER *const player = &m_Player;
    if (!M_IsDyingOrRespawning()) {
        M_HandleInput();
    }
    Anm_Step(&player->vm);
    Player_UpdateShots(player);
    Player_UpdateFiring(player);
    M_ResetTargets();
    if (!Gui_IsMsgRunning()) {
        Session_CountGaugeFrame();
        if (M_IsGaugeFull()) {
            Session_AddScore(100);
        }
    }
}

static CHAIN_STATUS M_Draw(void *const arg)
{
    PLAYER *const player = &m_Player;
    const ANM_DRAW draw = Playfield_GetDraw();
    Player_DrawShots(player, PLAYER_BULLET_FLYING, &draw);
    if (g_Bomb->running) {
        Bomb_Draw(player->pos, &draw);
    }
    if (!g_Session->run.out_of_lives) {
        player->vm.pos = (VEC3) {
            g_Playfield->area.x + player->pos.x,
            g_Playfield->area.y + player->pos.y,
            0.1f,
        };
        Anm_DrawUnrotated(&player->vm, &draw);
    }
    Player_DrawOptions(player, &draw);
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_Draw2(void *const arg)
{
    const ANM_DRAW draw = Playfield_GetDraw();
    Player_DrawShots(&m_Player, PLAYER_BULLET_HIT, &draw);
    return CHAIN_CONTINUE;
}

static RESULT M_Added(void *const arg)
{
    PLAYER *const player = &m_Player;
    const uint8_t character = g_Session->run.character;
    if (character >= SHOT_TYPE_COUNT) {
        return FAIL("no shot type %d", character);
    }
    MUST(Player_LoadShotType(m_ShotPaths[character], &player->shot_type));
    MUST(Player_LoadShotType(
        m_FocusedShotPaths[character], &player->shot_type_focused));
    if (!M_KeepsSprites()) {
        MUST(Anm_Load(
            M_ANM_SLOT, m_SpritePaths[character], PLAYER_FIRST_SCRIPT));
    }
    Anm_StartScript(
        &player->vm, M_IsSoloYoukai() ? M_SCRIPT_YOUKAI : M_SCRIPT_STILL);
    player->pos.x = g_Playfield->area.width / 2.0f;
    player->pos.y = g_Playfield->area.height - 64.0f;
    player->pos.z = 0.49f;
    for (int32_t i = 0; i < PLAYER_AREA_COUNT; i++) {
        M_ResetArea(&player->bomb_hitboxes[i]);
        M_ResetArea(&player->hit_areas[i]);
    }
    const float hitbox = player->shot_type.hitbox_size / 2.0f;
    player->box.hitbox_size = (VEC3) { hitbox, hitbox, 5.0f };
    const float graze = player->shot_type.graze_size / 2.0f;
    player->box.graze_size = (VEC3) { graze, graze, 5.0f };
    const float collect = player->shot_type.item_collect_size / 2.0f;
    player->box.collect_size = (VEC3) { collect, collect, 5.0f };
    player->move.direction = 0;
    player->state.value = PLAYER_RESPAWNING;
    const bool practice = g_Session->run.in_spell_card_practice;
    const int32_t start = practice ? M_START_FRAMES_PRACTICE : M_START_FRAMES;
    Timer_Set(&player->state.timer, start);
    Player_ResetShots(player);
    Timer_Set(&player->gauge.idle, 0);
    Timer_Set(&player->gauge.shift, 0);
    player->move.speed_scale_y = 1.0f;
    player->move.speed_scale_x = 1.0f;
    player->state.bomb_window = player->shot_type.bomb_window;
    if (!M_KeepsSprites()) {
        Ascii_SetSummaryInterrupt(1);
    }
    for (int32_t i = 0; i < M_BOSS_MARKERS; i++) {
        Ascii_InterruptBossMarker(i, 2);
    }
    Session_SetUpGauge();
    for (int32_t i = 0; i < PLAYER_HISTORY_COUNT; i++) {
        player->history[i] = player->pos;
    }
    player->move.focused = 2;
    player->damage_per_time_orb = Session_IsSoloHuman() ? 27 : 40;
    return OK;
}

static void M_Deleted(void *const arg)
{
    if (!M_KeepsSprites()) {
        Anm_Free(M_ANM_SLOT);
        Ascii_SetSummaryInterrupt(99);
        for (int32_t i = 0; i < M_BOSS_MARKERS; i++) {
            Ascii_InterruptBossMarker(i, 99);
        }
    }
    Player_FreeShotType(&m_Player.shot_type);
    Player_FreeShotType(&m_Player.shot_type_focused);
}

void Player_Reset(void)
{
    memset(&m_Player, 0, sizeof(m_Player));
    Bomb_Reset();
}

RESULT Player_Register(CHAIN_STATUS (*const calc)(void *arg))
{
    Player_Reset();
    Chain_InitElem(&m_Elems.calc, calc, nullptr);
    m_Elems.calc.added = M_Added;
    m_Elems.calc.deleted = M_Deleted;
    MUST(Chain_AddCalc(&m_Elems.calc, M_CALC_PRIORITY));
    Chain_InitElem(&m_Elems.draw, M_Draw, nullptr);
    MUST(Chain_AddDraw(&m_Elems.draw, M_DRAW_PRIORITY));
    Chain_InitElem(&m_Elems.draw2, M_Draw2, nullptr);
    return Chain_AddDraw(&m_Elems.draw2, M_DRAW2_PRIORITY);
}

void Player_Remove(void)
{
    Chain_Remove(&m_Elems.calc);
    Chain_Remove(&m_Elems.draw);
    Chain_Remove(&m_Elems.draw2);
}

float Player_GetAngleFrom(const VEC3 pos)
{
    const float x = m_Player.pos.x - pos.x;
    const float y = m_Player.pos.y - pos.y;
    if (y == 0.0f && x == 0.0f) {
        return MATH_HALF_PI;
    }
    return X87_Atan2(y, x);
}

PLAYER_CONTACT Player_CheckHitIgnoringAreas(const VEC3 pos, const VEC3 size)
{
    m_Player.clear_item = M_NO_ITEM;
    VEC3 min;
    VEC3 max;
    M_Box(pos, size, &min, &max);
    if (!M_Overlap(
            m_Player.box.hitbox_min, m_Player.box.hitbox_max, min, max)) {
        return PLAYER_CONTACT_NONE;
    }
    M_Hit();
    return PLAYER_CONTACT_BOX;
}

PLAYER_CONTACT Player_CheckHitAreas(const VEC3 pos, const VEC3 size)
{
    return M_TouchesHitArea(pos) ? PLAYER_CONTACT_CLEARED : PLAYER_CONTACT_NONE;
}

PLAYER_CONTACT Player_CheckHit(const VEC3 pos, const VEC3 size)
{
    m_Player.clear_item = M_NO_ITEM;
    if (M_TouchesHitArea(pos)) {
        return PLAYER_CONTACT_CLEARED;
    }
    return Player_CheckHitIgnoringAreas(pos, size);
}

PLAYER_CONTACT Player_CheckGraze(const VEC3 pos, const VEC3 size)
{
    m_Player.clear_item = M_NO_ITEM;
    if (M_TouchesHitArea(pos)) {
        return PLAYER_CONTACT_CLEARED;
    }
    const VEC3 min = {
        pos.x - size.x / 2.0f - M_GRAZE_MARGIN,
        pos.y - size.y / 2.0f - M_GRAZE_MARGIN,
        0.0f,
    };
    const VEC3 max = {
        size.x / 2.0f + pos.x + M_GRAZE_MARGIN,
        size.y / 2.0f + pos.y + M_GRAZE_MARGIN,
        0.0f,
    };
    if (M_IsDyingOrRespawning()
        || !M_Overlap(
            m_Player.box.graze_min, m_Player.box.graze_max, min, max)) {
        return PLAYER_CONTACT_NONE;
    }
    M_Graze(pos, false);
    return PLAYER_CONTACT_BOX;
}

void Player_CheckLaserHit(
    const VEC3 pos, const VEC3 size, const VEC3 origin, const float angle,
    const bool can_graze)
{
    const VEC3 offset = Vec3_Sub(m_Player.pos, origin);
    VEC3 turned = {};
    Angle_Rotate2D(&turned, &offset, angle);
    turned.z = 0.0f;
    const VEC3 center = Vec3_Add(turned, origin);
    const VEC3 hit_min = Vec3_Sub(center, m_Player.box.hitbox_size);
    const VEC3 hit_max = Vec3_Add(center, m_Player.box.hitbox_size);
    VEC3 min;
    VEC3 max;
    M_Box(pos, size, &min, &max);
    if (M_Overlap(hit_min, hit_max, min, max)) {
        M_Hit();
        return;
    }
    if (!can_graze) {
        return;
    }
    min.x -= M_LASER_GRAZE_MARGIN;
    min.y -= M_LASER_GRAZE_MARGIN;
    max.x += M_LASER_GRAZE_MARGIN;
    max.y += M_LASER_GRAZE_MARGIN;
    if (!M_Overlap(hit_min, hit_max, min, max) || M_IsDyingOrRespawning()) {
        return;
    }
    M_Graze(m_Player.pos, true);
}

bool Player_TouchesCollectBox(const VEC3 pos, const VEC3 size)
{
    const PLAYER_STATE state = m_Player.state.value;
    if (state != PLAYER_ALIVE && state != PLAYER_INVULNERABLE) {
        return false;
    }
    VEC3 min;
    VEC3 max;
    M_Box(pos, size, &min, &max);
    return M_Overlap(
        m_Player.box.collect_min, m_Player.box.collect_max, min, max);
}

PLAYER_AREA *Player_AddHitArea(
    const VEC3 pos, const float width, const float height, const int32_t item,
    const int32_t frames_left)
{
    PLAYER_AREA *const area = M_AddArea(m_Player.hit_areas, pos, frames_left);
    area->width = width;
    area->height = height;
    area->item = item;
    return area;
}

PLAYER_AREA *Player_AddHitAreaCircle(
    const VEC3 pos, const float radius, const float growth,
    const int32_t frames_left, const int32_t item)
{
    PLAYER_AREA *const area = M_AddArea(m_Player.hit_areas, pos, frames_left);
    area->radius = radius;
    area->radius_growth = growth;
    area->item = item;
    return area;
}

PLAYER_AREA *Player_AddBombHitbox(
    const VEC3 pos, const float width, const float height, const int32_t damage,
    const int32_t frames_left)
{
    PLAYER_AREA *const area =
        M_AddArea(m_Player.bomb_hitboxes, pos, frames_left);
    area->width = width;
    area->height = height;
    area->damage = damage;
    return area;
}

PLAYER_AREA *Player_AddBombHitboxCircle(
    const VEC3 pos, const float radius, const float growth,
    const int32_t damage, const int32_t frames_left)
{
    PLAYER_AREA *const area =
        M_AddArea(m_Player.bomb_hitboxes, pos, frames_left);
    area->radius = radius;
    area->radius_growth = growth;
    area->damage = damage;
    return area;
}

bool Player_IsYoukai(void)
{
    return m_Player.youkai;
}

PLAYER_OPTION *Player_GetBombOption(const int32_t index)
{
    ASSERT(index >= 0 && index < PLAYER_OPTION_COUNT);
    return &m_Player.options[index];
}

void Player_SetHomingTarget(const VEC3 pos)
{
    m_Player.homing_target = pos;
}

void Player_SetAimTarget(const VEC3 pos)
{
    m_Player.aim_target = pos;
}

void Player_MarkTargetFound(void)
{
    m_Player.target_found = true;
}

void Player_SetHomingEnemy(const struct ENEMY *const enemy)
{
    m_Player.homing_enemy = enemy;
}

int32_t Player_CalcDamage(
    const VEC3 pos, const VEC3 size, int32_t *const damage_taken,
    bool *const hit_by_bomb)
{
    return Player_CalcShotDamage(
        &m_Player, pos, size, damage_taken, hit_by_bomb);
}

void Player_MakeInvulnerable(const int32_t frames)
{
    if (m_Player.state.value != PLAYER_ALIVE) {
        return;
    }
    m_Player.state.value = PLAYER_INVULNERABLE;
    Timer_Set(&m_Player.state.timer, frames);
}

void Player_SetBombCooldown(const int32_t frames)
{
    m_Player.state.bomb_cooldown = frames;
}

void Player_HoldGaugeDrift(void)
{
    Timer_Set(&m_Player.gauge.shift, 0);
    Timer_Set(&m_Player.gauge.idle, 30);
}

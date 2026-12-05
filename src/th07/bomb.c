#include "th07/bomb.h"

#include "th07/anm.h"
#include "th07/bullet.h"
#include "th07/effect.h"
#include "th07/game_time.h"
#include "th07/gui.h"
#include "th07/item.h"
#include "th07/player.h"
#include "th07/playfield.h"
#include "th07/screen_effect.h"
#include "th07/session.h"
#include "th07/sound.h"
#include "th07/stage.h"
#include "th07/strings.h"

#include "core/base/assert.h"
#include "core/base/color.h"
#include "core/base/utils.h"
#include "core/math/common.h"
#include "core/math/x87.h"
#include "stg/angle.h"
#include "stg/random.h"
#include "stg/timer.h"

#include <string.h>

#define M_NO_TARGET -100.0f
#define M_START_DURATION 999 // until the bomb sets its own
#define M_PART_FREE 0
#define M_PART_FLYING 1
#define M_PART_BURST 2
#define M_ORB_COUNT 8
#define M_ORB_SPRITES 4
#define M_ORB_FIRST_SCRIPT 0x485
#define M_ORB_CLEARED_PARTS 0x20
#define M_ORB_BURST_FRAMES 30
#define M_ORB_BURST_DAMAGE 400
#define M_ORB_MAX_SPEED 10.0f
#define M_BARRIER_COUNT 4
#define M_BARRIER_FIRST_SCRIPT 0x489
#define M_BOUNDARY_SPRITES 3
#define M_BOUNDARY_FIRST_SCRIPT 0x48d
#define M_STAR_COUNT 8
#define M_STAR_FIRST_SCRIPT 0x405
#define M_MILKY_WAY_STARS 24
#define M_MILKY_WAY_TRAIL 8
#define M_LASER_COUNT 3
#define M_LASER_BOXES 6
#define M_LASER_FIRST_SCRIPT 0x40c
#define M_SPARK_SPRITES 4
#define M_SPARK_FIRST_SCRIPT 0x408
#define M_KNIFE_COUNT 0x60
#define M_KNIFE_FIRST_SCRIPT 0x405
#define M_DOLL_FIRST_SCRIPT 0x407
#define M_KNIFE_HIT_SCRIPT 0x460
#define M_KNIFE_SPENT 999 // damage_dealt once a knife has hit
#define M_KNIVES_PER_CALL 5
#define M_SQUARE_COUNT 4
#define M_SQUARE_FIRST_SCRIPT 0x409
#define M_PRIVATE_SQUARE_COUNT 2
#define M_PRIVATE_SQUARE_FIRST_SCRIPT 0x40d
#define M_SHAKE_FRAME 60
#define M_EFFECT_SPARKS ((EFFECT_TYPE)(EFFECT_PARTICLE + 2))
#define M_COLOR_SHOCKWAVE COLOR_ARGB(0xff, 0x40, 0x40, 0xff)
#define M_COLOR_KNIFE_HIT COLOR_ARGB(0xff, 0xff, 0x80, 0xff)
#define M_TINT_FRAMES 60

typedef struct {
    int32_t portrait; // the sprite beside the name
    STRING name;
    void (*update)(void);
    void (*draw)(const ANM_DRAW *draw);
} BOMB_STRATEGY;

// Places one drawing pass of the focused Marisa A stars.
typedef struct {
    int32_t trail; // -1 for the star itself
    float z;
    float scale;
} M_STAR_PASS;

// Holds the widths and heights of the barriers of Reimu B.
static const VEC2 m_BarrierSizes[M_BARRIER_COUNT] = {
    { 62.0f, 448.0f },
    { 384.0f, 62.0f },
    { 62.0f, 448.0f },
    { 384.0f, 62.0f },
};

static const M_STAR_PASS m_StarPasses[] = {
    { -1, 0.3f, 3.2f },
    { 3, 0.32f, 2.2f },
    { 7, 0.34f, 1.3f },
};

static BOMB m_Bomb;
const BOMB *const g_Bomb = &m_Bomb;

static void M_ReimuA(void);
static void M_ReimuAFocused(void);
static void M_ReimuB(void);
static void M_ReimuBFocused(void);
static void M_MarisaA(void);
static void M_MarisaAFocused(void);
static void M_MarisaB(void);
static void M_MarisaBFocused(void);
static void M_SakuyaA(void);
static void M_SakuyaAFocused(void);
static void M_SakuyaB(void);
static void M_SakuyaBFocused(void);
static void M_DrawReimuA(const ANM_DRAW *draw);
static void M_DrawReimuAFocused(const ANM_DRAW *draw);
static void M_DrawReimuB(const ANM_DRAW *draw);
static void M_DrawReimuBFocused(const ANM_DRAW *draw);
static void M_DrawMarisaA(const ANM_DRAW *draw);
static void M_DrawMarisaAFocused(const ANM_DRAW *draw);
static void M_DrawMarisaB(const ANM_DRAW *draw);
static void M_DrawMarisaBFocused(const ANM_DRAW *draw);
static void M_DrawSakuyaA(const ANM_DRAW *draw);
static void M_DrawSakuyaAFocused(const ANM_DRAW *draw);
static void M_DrawSakuyaB(const ANM_DRAW *draw);
static void M_DrawSakuyaBFocused(const ANM_DRAW *draw);

// Holds the bombs by shot_index * 2 + focused.
static const BOMB_STRATEGY m_Bombs[] = {
    {
        .portrait = 0x4a1,
        .name = STRING_BOMB_REIMU_A_UNFOCUSED,
        .update = M_ReimuA,
        .draw = M_DrawReimuA,
    },
    {
        .portrait = 0x4a1,
        .name = STRING_BOMB_REIMU_A_FOCUSED,
        .update = M_ReimuAFocused,
        .draw = M_DrawReimuAFocused,
    },
    {
        .portrait = 0x4a1,
        .name = STRING_BOMB_REIMU_B_UNFOCUSED,
        .update = M_ReimuB,
        .draw = M_DrawReimuB,
    },
    {
        .portrait = 0x4a1,
        .name = STRING_BOMB_REIMU_B_FOCUSED,
        .update = M_ReimuBFocused,
        .draw = M_DrawReimuBFocused,
    },
    {
        .portrait = 0x4a3,
        .name = STRING_BOMB_MARISA_A_UNFOCUSED,
        .update = M_MarisaA,
        .draw = M_DrawMarisaA,
    },
    {
        .portrait = 0x4a2,
        .name = STRING_BOMB_MARISA_A_FOCUSED,
        .update = M_MarisaAFocused,
        .draw = M_DrawMarisaAFocused,
    },
    {
        .portrait = 0x4a1,
        .name = STRING_BOMB_MARISA_B_UNFOCUSED,
        .update = M_MarisaB,
        .draw = M_DrawMarisaB,
    },
    {
        .portrait = 0x4a2,
        .name = STRING_BOMB_MARISA_B_FOCUSED,
        .update = M_MarisaBFocused,
        .draw = M_DrawMarisaBFocused,
    },
    {
        .portrait = 0x4a1,
        .name = STRING_BOMB_SAKUYA_A_UNFOCUSED,
        .update = M_SakuyaA,
        .draw = M_DrawSakuyaA,
    },
    {
        .portrait = 0x4a1,
        .name = STRING_BOMB_SAKUYA_A_FOCUSED,
        .update = M_SakuyaAFocused,
        .draw = M_DrawSakuyaAFocused,
    },
    {
        .portrait = 0x4a3,
        .name = STRING_BOMB_SAKUYA_B_UNFOCUSED,
        .update = M_SakuyaB,
        .draw = M_DrawSakuyaB,
    },
    {
        .portrait = 0x4a3,
        .name = STRING_BOMB_SAKUYA_B_FOCUSED,
        .update = M_SakuyaBFocused,
        .draw = M_DrawSakuyaBFocused,
    },
};

static TIMER *M_Timer(void)
{
    return &m_Bomb.timer;
}

// Returns the bomb of the run's shot type and the bomb's focus.
static const BOMB_STRATEGY *M_Strategy(void)
{
    const int32_t index =
        g_Session->run.shot_index * 2 + (m_Bomb.focused ? 1 : 0);
    ASSERT(index >= 0 && index < (int32_t)ARRAY_SIZE(m_Bombs));
    return &m_Bombs[index];
}

static bool M_TimerHasTickedTo(const TIMER *const timer, const int32_t frame)
{
    return Timer_HasTicked(timer) && timer->current == frame;
}

static bool M_HasTickedTo(const int32_t frame)
{
    return M_TimerHasTickedTo(M_Timer(), frame);
}

static bool M_Starts(void)
{
    return M_HasTickedTo(0);
}

// Ends the bomb once its duration is over, and returns whether it did.
static bool M_Ends(void)
{
    if (M_Timer()->current < m_Bomb.duration) {
        return false;
    }
    Gui_EndBombName();
    m_Bomb.running = false;
    return true;
}

static void M_ShowName(void)
{
    const BOMB_STRATEGY *const bomb = M_Strategy();
    Gui_ShowBombName(bomb->portrait, g_Strings[bomb->name]);
}

static void M_Finish(void)
{
    Player_BecomeInvulnerable();
    Timer_TickAt(M_Timer(), GameTime_GetSpeed());
}

// Sets the cherry drain of each frame to share of the cherry, less on the
// harder difficulties, over the duration, in tens and at least minimum over
// the duration.
static void M_SetDrain(int32_t minimum, const float share)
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
    drain /= m_Bomb.duration;
    drain -= drain % 10;
    minimum /= m_Bomb.duration;
    minimum -= minimum % 10;
    m_Bomb.drain = drain < minimum ? minimum : drain;
}

// Returns the first free clear area, else the last.
static BOMB_CLEAR_AREA *M_FreeClearArea(void)
{
    BOMB_CLEAR_AREA *area = m_Bomb.clear_areas;
    for (int32_t i = 0; i < BOMB_CLEAR_AREA_COUNT - 1; i++, area++) {
        if (area->width == 0.0f && area->radius == 0.0f) {
            break;
        }
    }
    return area;
}

static BOMB_CLEAR_AREA *M_AddClearArea(
    const VEC3 pos, const float width, const float height, const ITEM_TYPE item)
{
    BOMB_CLEAR_AREA *const area = M_FreeClearArea();
    area->x = pos.x;
    area->y = pos.y;
    area->width = width;
    area->height = height;
    area->frames_left = 0;
    area->item = item;
    return area;
}

static void M_AddClearCircle(const VEC3 pos, const float radius)
{
    Bomb_AddClearCircle(pos, radius, 0.0f, 0, ITEM_STAR);
}

static void M_StepOrb(BOMB_PART *const orb)
{
    orb->pos.x += GameTime_GetSpeed() * orb->velocity.x;
    orb->pos.y += GameTime_GetSpeed() * orb->velocity.y;
    for (int32_t k = 0; k < M_ORB_SPRITES; k++) {
        Anm_Step(&orb->vms[k]);
    }
}

// Bursts orb i into a 256 box and a growing clear circle.
static void M_BurstOrb(
    const int32_t i, const float radius, const float growth,
    const int32_t frames)
{
    BOMB_PART *const orb = &m_Bomb.parts[i];
    BOMB_DAMAGE_BOX *const box = &m_Bomb.damage_boxes[i];
    Effect_Spawn(M_EFFECT_SPARKS, orb->pos, 8, COLOR_WHITE);
    Effect_Spawn(EFFECT_SHOCKWAVE, orb->pos, 1, M_COLOR_SHOCKWAVE);
    orb->state = M_PART_BURST;
    for (int32_t k = 0; k < M_ORB_SPRITES; k++) {
        orb->vms[k].pending_interrupt = 1;
    }
    box->pos = orb->pos;
    box->size.x = 256.0f;
    box->size.y = 256.0f;
    box->damage = M_ORB_BURST_DAMAGE;
    Bomb_AddClearCircle(orb->pos, radius, growth, frames, ITEM_STAR);
    Sound_Queue(SOUND_SHOT_0_ALT);
    ScreenEffect_Shake(16, 8, 0);
}

static void M_SetOrbBox(const int32_t i)
{
    BOMB_DAMAGE_BOX *const box = &m_Bomb.damage_boxes[i];
    box->size.x = 48.0f;
    box->size.y = 48.0f;
    box->pos = m_Bomb.parts[i].pos;
    box->damage = 8;
    M_AddClearCircle(m_Bomb.parts[i].pos, 128.0f);
}

static void M_StartOrbScripts(BOMB_PART *const orb)
{
    for (int32_t k = 0; k < M_ORB_SPRITES; k++) {
        Anm_StartScriptAtOrigin(&orb->vms[k], k + M_ORB_FIRST_SCRIPT);
    }
}

// Fans an orb out every 6 frames from frame 12, turning away from the side
// that the bomb started on. Each orb slows down, flies back and bursts once
// its speed falls below -10.
static void M_ReimuA(void)
{
    const PLAYER *const player = &g_Player;
    TIMER *const timer = M_Timer();
    if (M_Ends()) {
        return;
    }
    if (M_Starts()) {
        M_ShowName();
        m_Bomb.duration = 140;
        Player_SetInvulnerableFrames(200);
        Player_StartBombAura();
        for (int32_t i = 0; i < M_ORB_CLEARED_PARTS; i++) {
            m_Bomb.parts[i].state = M_PART_FREE;
        }
        Item_CollectAll();
        Effect_Spawn(EFFECT_SHOCKWAVE, player->pos, 1, M_COLOR_SHOCKWAVE);
        Bomb_AddClearCircle(player->pos, 32.0f, 8.0f, 16, ITEM_STAR);
        m_Bomb.start_pos = player->pos;
        M_SetDrain(4000, 0.2f);
    }
    // Launches 12 orbs, though only the first 8 move: parts 8 to 11 start
    // their scripts, reset their boxes and queue a sound.
    if (Timer_HasTicked(timer) && timer->current >= 8 && timer->current < 80
        && timer->current % 6 == 0) {
        const int32_t i = (timer->current - 8) / 6;
        BOMB_PART *const orb = &m_Bomb.parts[i];
        orb->state = M_PART_FLYING;
        orb->speed = 15.0f;
        orb->pos = player->pos;
        const float angle = m_Bomb.start_pos.x < 192.0f
            ? (float)i * MATH_TWO_PI / 8.0f - MATH_HALF_PI
            : (float)-i * MATH_TWO_PI / 8.0f - MATH_HALF_PI;
        orb->angle = Angle_AddNormalize(angle, 0.0f);
        orb->burst_timer = 0;
        m_Bomb.damage_boxes[i].damage_dealt = 0;
        M_StartOrbScripts(orb);
        Sound_Queue(SOUND_GUN);
    }
    Player_BecomeInvulnerable();
    for (int32_t i = 0; i < M_ORB_COUNT; i++) {
        BOMB_PART *const orb = &m_Bomb.parts[i];
        BOMB_DAMAGE_BOX *const box = &m_Bomb.damage_boxes[i];
        if (orb->state == M_PART_FREE) {
            continue;
        }
        if (orb->state == M_PART_FLYING) {
            orb->speed -= 0.4f * GameTime_GetSpeed();
            X87_SinCosScale(
                orb->angle, orb->speed, &orb->velocity.x, &orb->velocity.y);
            if (orb->speed < -10.0f) {
                M_BurstOrb(i, 64.0f, 4.2666669f, 30);
                orb->velocity = (VEC3) {};
            }
            // Replaces the burst box of this frame.
            if (Timer_HasTicked(timer)) {
                M_SetOrbBox(i);
            }
        } else if (Timer_HasTicked(timer)) {
            box->pos = orb->pos;
            box->size.x = 256.0f;
            box->size.y = 256.0f;
            box->damage = 2;
            orb->burst_timer++;
            if (orb->burst_timer >= M_ORB_BURST_FRAMES) {
                orb->state = M_PART_FREE;
            }
        }
        M_StepOrb(orb);
    }
    Timer_TickAt(timer, GameTime_GetSpeed());
}

static void M_LaunchHomingOrb(const int32_t i)
{
    BOMB_PART *const orb = &m_Bomb.parts[i];
    orb->state = M_PART_FLYING;
    orb->burst_timer = 0;
    orb->homing_speed = 8.0f;
    orb->pos = g_Player.pos;
    const float angle = Random_F32() * MATH_TWO_PI - MATH_PI;
    X87_SinCosScale(
        angle, orb->homing_speed, &orb->velocity.x, &orb->velocity.y);
    m_Bomb.damage_boxes[i].damage_dealt = 0;
    M_StartOrbScripts(orb);
    Sound_Queue(SOUND_GUN);
}

// Steers a flying orb to the homing target, or to the player when there
// is none, and bursts it after 100 damage or in the last 30 frames. A burst
// orb keeps its velocity.
static void M_SteerOrb(const int32_t i)
{
    BOMB_PART *const orb = &m_Bomb.parts[i];
    const VEC3 aim = g_Player.homing_target.x > M_NO_TARGET
        ? g_Player.homing_target
        : g_Player.pos;
    float x = aim.x - orb->pos.x;
    float y = aim.y - orb->pos.y;
    float len = X87_Sqrt(x * x + y * y) / (orb->homing_speed / 8.0f);
    if (len < 1.0f) {
        len = 1.0f;
    }
    x = x / len + orb->velocity.x;
    y = y / len + orb->velocity.y;
    len = X87_Sqrt(x * x + y * y);
    orb->homing_speed = len > M_ORB_MAX_SPEED ? M_ORB_MAX_SPEED : len;
    if (orb->homing_speed < 1.0f) {
        orb->homing_speed = 1.0f;
    }
    orb->velocity.x = x * orb->homing_speed / len;
    orb->velocity.y = y * orb->homing_speed / len;
    M_SetOrbBox(i);
    if (m_Bomb.damage_boxes[i].damage_dealt >= 100
        || M_Timer()->current >= m_Bomb.duration - M_ORB_BURST_FRAMES) {
        M_BurstOrb(i, 32.0f, 6.6666665f, 15);
    }
}

// Launches a homing orb every 16 frames from frame 80 to frame 176, into
// parts 1 to 7, and slows the player. Frame 64 would launch into part 0,
// which stays unused.
static void M_ReimuAFocused(void)
{
    const PLAYER *const player = &g_Player;
    TIMER *const timer = M_Timer();
    if (M_Ends()) {
        Player_SetSpeedScale(1.0f);
        return;
    }
    if (M_Starts()) {
        M_ShowName();
        m_Bomb.duration = 300;
        Player_SetInvulnerableFrames(360);
        Player_StartBombAura();
        for (int32_t i = 0; i < M_ORB_COUNT; i++) {
            m_Bomb.parts[i].state = M_PART_FREE;
        }
        Item_CollectAll();
        Effect_Spawn(EFFECT_SHOCKWAVE, player->pos, 1, M_COLOR_SHOCKWAVE);
        Bomb_AddClearCircle(player->pos, 32.0f, 8.0f, 16, ITEM_STAR);
        M_SetDrain(5000, 0.22f);
        Player_SetSpeedScale(0.6f);
    }
    // Has no tick test: below full speed, an orb launches again, with a new
    // angle, on every call of its frame.
    if (timer->current >= 60 && timer->current < 180
        && timer->current % 16 == 0) {
        const int32_t i = (timer->current - 60) / 16;
        if (i != 0) {
            M_LaunchHomingOrb(i);
        }
    }
    Player_BecomeInvulnerable();
    for (int32_t i = 0; i < M_ORB_COUNT; i++) {
        BOMB_PART *const orb = &m_Bomb.parts[i];
        if (orb->state == M_PART_FREE) {
            continue;
        }
        if (orb->state == M_PART_FLYING) {
            if (Timer_HasTicked(timer)) {
                M_SteerOrb(i);
            }
        } else if (Timer_HasTicked(timer)) {
            orb->burst_timer++;
            if (orb->burst_timer >= M_ORB_BURST_FRAMES) {
                orb->state = M_PART_FREE;
            }
        }
        M_StepOrb(orb);
    }
    Timer_TickAt(timer, GameTime_GetSpeed());
}

// Keeps two vertical and two horizontal barriers through where the player
// started the bomb. On the odd frames the clear areas and boxes follow the
// sprites; on the even frames the clear areas stay on the player.
static void M_ReimuB(void)
{
    const PLAYER *const player = &g_Player;
    if (M_Ends()) {
        return;
    }
    if (M_Starts()) {
        Item_CollectAll();
        M_ShowName();
        m_Bomb.duration = 140;
        Player_SetInvulnerableFrames(200);
        Player_StartBombAura();
        for (int32_t i = 0; i < M_BARRIER_COUNT; i++) {
            Anm_StartScriptAtOrigin(
                &m_Bomb.parts[i].vms[0], i + M_BARRIER_FIRST_SCRIPT);
        }
        Sound_Queue(SOUND_POWER_1);
        BOMB_PART *const parts = m_Bomb.parts;
        parts[0].pos = (VEC3) { player->pos.x, 224.0f, 0.42f };
        parts[1].pos = (VEC3) { 192.0f, player->pos.y, 0.415f };
        parts[2].pos = (VEC3) { player->pos.x, 224.0f, 0.41f };
        parts[3].pos = (VEC3) { 192.0f, player->pos.y, 0.405f };
        ScreenEffect_Shake(60, 2, 6);
        M_SetDrain(3000, 0.17f);
    } else {
        if (M_Timer()->current == M_SHAKE_FRAME) {
            ScreenEffect_Shake(80, 20, 0);
        }
        BOMB_CLEAR_AREA *areas[M_BARRIER_COUNT];
        for (int32_t i = 0; i < M_BARRIER_COUNT; i++) {
            areas[i] = M_AddClearArea(
                player->pos, m_BarrierSizes[i].x, m_BarrierSizes[i].y,
                ITEM_STAR);
        }
        for (int32_t i = 0; i < M_BARRIER_COUNT; i++) {
            const BOMB_PART *const barrier = &m_Bomb.parts[i];
            const ANM_VM *const vm = &barrier->vms[0];
            BOMB_DAMAGE_BOX *const box = &m_Bomb.damage_boxes[i];
            Anm_Step(&m_Bomb.parts[i].vms[0]);
            if (!Timer_HasTicked(M_Timer()) || M_Timer()->current % 2 == 0) {
                continue;
            }
            areas[i]->x = barrier->pos.x + vm->pos_offset.x;
            areas[i]->y = barrier->pos.y + vm->pos_offset.y;
            box->size.x = areas[i]->width;
            box->size.y = areas[i]->height;
            box->pos = Vec3_Add(barrier->pos, vm->pos_offset);
            box->damage = 16;
        }
    }
    M_Finish();
}

// Keeps a double boundary around where the player started the bomb, and
// slows the player. Its box acts on every call.
static void M_ReimuBFocused(void)
{
    const PLAYER *const player = &g_Player;
    BOMB_PART *const part = &m_Bomb.parts[0];
    if (M_Ends()) {
        Player_SetSpeedScale(1.0f);
        return;
    }
    if (M_Starts()) {
        Item_CollectAll();
        M_ShowName();
        m_Bomb.duration = 190;
        Player_SetInvulnerableFrames(250);
        Player_StartBombAura();
        for (int32_t i = 0; i < M_BOUNDARY_SPRITES; i++) {
            Anm_StartScriptAtOrigin(&part->vms[i], i + M_BOUNDARY_FIRST_SCRIPT);
        }
        Sound_Queue(SOUND_POWER_1);
        ScreenEffect_Shake(60, 2, 6);
        m_Bomb.start_pos = player->pos;
        M_SetDrain(3000, 0.17f);
        Player_SetSpeedScale(0.4f);
        Bomb_AddClearCircle(player->pos, 192.0f, 0.384f, 210, ITEM_STAR);
    } else {
        if (M_Timer()->current == M_SHAKE_FRAME) {
            ScreenEffect_Shake(80, 20, 0);
        }
        for (int32_t i = 0; i < M_BOUNDARY_SPRITES; i++) {
            Anm_Step(&part->vms[i]);
        }
        BOMB_DAMAGE_BOX *const box = &m_Bomb.damage_boxes[0];
        box->size.x = 256.0f;
        box->size.y = 256.0f;
        box->pos = Vec3_Add(m_Bomb.start_pos, part->vms[0].pos_offset);
        box->damage = 18;
    }
    M_Finish();
}

// Sends eight stars out from the player. Their boxes act two frames in
// three.
static void M_MarisaA(void)
{
    const PLAYER *const player = &g_Player;
    if (M_Ends()) {
        return;
    }
    if (M_Starts()) {
        Item_CollectAll();
        M_ShowName();
        m_Bomb.duration = 200;
        Player_SetInvulnerableFrames(250);
        Player_StartBombAura();
        for (int32_t i = 0; i < M_STAR_COUNT; i++) {
            BOMB_PART *const star = &m_Bomb.parts[i];
            Anm_StartScriptAtOrigin(&star->vms[0], i % 3 + M_STAR_FIRST_SCRIPT);
            star->pos = player->pos;
            const float angle = (float)i * MATH_TWO_PI / 8.0f;
            X87_SinCosScale(angle, 2.0f, &star->velocity.x, &star->velocity.y);
            star->velocity.z = 0.0f;
        }
        Sound_Queue(SOUND_POWER_1);
        ScreenEffect_Shake(120, 4, 1);
        M_SetDrain(8000, 0.3f);
    } else {
        for (int32_t i = 0; i < M_STAR_COUNT; i++) {
            BOMB_PART *const star = &m_Bomb.parts[i];
            star->pos = Vec3_Add(
                star->pos, Vec3_Scale(star->velocity, GameTime_GetSpeed()));
            if (Timer_HasTicked(M_Timer()) && M_Timer()->current % 3 != 0) {
                BOMB_DAMAGE_BOX *const box = &m_Bomb.damage_boxes[i];
                M_AddClearCircle(star->pos, 96.0f);
                box->size.x = 128.0f;
                box->size.y = 128.0f;
                box->pos = star->pos;
                box->damage = 8;
            }
            Anm_Step(&star->vms[0]);
        }
    }
    M_Finish();
}

static float M_MilkyWayAngle(void)
{
    return Random_F32() * 0.3926991f - 0.19634955f - MATH_HALF_PI;
}

static void M_LaunchMilkyWayStar(const int32_t i)
{
    const PLAYER *const player = &g_Player;
    BOMB_PART *const star = &m_Bomb.parts[i];
    Anm_StartScriptAtOrigin(&star->vms[0], i % 3 + M_STAR_FIRST_SCRIPT);
    star->pos = player->pos;
    for (int32_t k = 0; k < M_MILKY_WAY_TRAIL; k++) {
        star->trail[k] = player->pos;
    }
    star->state = M_PART_FLYING;
    float angle = M_MilkyWayAngle();
    X87_SinCosScale(angle, -5.0f, &star->velocity.x, &star->velocity.y);
    star->velocity.z = 0.0f;
    angle = M_MilkyWayAngle();
    X87_SinCosScale(angle, 0.24f, &star->acceleration.x, &star->acceleration.y);
    star->acceleration.z = 0.0f;
    Sound_Queue(SOUND_SHOT_0);
    ScreenEffect_Shake(120, 4, 1);
    m_Bomb.damage_boxes[i].damage_dealt = 0;
}

// Launches a star every 6 frames, 24 in all, that falls back and then
// rises off the top, and slows the player. A star's box stops after 80
// damage; its clear circle stays.
static void M_MarisaAFocused(void)
{
    TIMER *const timer = M_Timer();
    if (M_Ends()) {
        Player_SetSpeedScale(1.0f);
        return;
    }
    if (M_Starts()) {
        Item_CollectAll();
        M_ShowName();
        m_Bomb.duration = 260;
        Player_SetInvulnerableFrames(310);
        Player_StartBombAura();
        for (int32_t i = 0; i < M_MILKY_WAY_STARS; i++) {
            m_Bomb.parts[i].state = M_PART_FREE;
        }
        M_SetDrain(9000, 0.33f);
        Player_SetSpeedScale(0.4f);
    }
    if (Timer_HasTicked(timer) && timer->current % 6 == 0) {
        const int32_t i = timer->current / 6;
        if (i < M_MILKY_WAY_STARS) {
            M_LaunchMilkyWayStar(i);
        }
    }
    for (int32_t i = 0; i < M_MILKY_WAY_STARS; i++) {
        BOMB_PART *const star = &m_Bomb.parts[i];
        BOMB_DAMAGE_BOX *const box = &m_Bomb.damage_boxes[i];
        if (star->state == M_PART_FREE) {
            continue;
        }
        for (int32_t k = M_MILKY_WAY_TRAIL - 1; k > 0; k--) {
            star->trail[k] = star->trail[k - 1];
        }
        star->trail[0] = star->pos;
        star->pos = Vec3_Add(
            star->pos, Vec3_Scale(star->velocity, GameTime_GetSpeed()));
        star->velocity = Vec3_Add(
            star->velocity,
            Vec3_Scale(star->acceleration, GameTime_GetSpeed()));
        if (star->pos.y < -256.0f) {
            star->state = M_PART_FREE;
        }
        M_AddClearCircle(star->pos, 96.0f);
        if (box->damage_dealt < 80) {
            box->size.x = 128.0f;
            box->size.y = 128.0f;
            box->pos = star->pos;
            box->damage = 12;
        }
        Anm_Step(&star->vms[0]);
    }
    M_Finish();
}

// Turns three lasers around the player, one way when the bomb started left
// of the center and the other way otherwise, faster as the bomb runs, and
// slows the player. Each laser carries six boxes along its sprite.
static void M_MarisaB(void)
{
    const PLAYER *const player = &g_Player;
    if (M_Ends()) {
        Player_SetSpeedScale(1.0f);
        return;
    }
    if (M_Starts()) {
        Item_CollectAll();
        m_Bomb.start_pos = player->pos;
        M_ShowName();
        m_Bomb.duration = 300;
        Player_SetInvulnerableFrames(300);
        Player_StartBombAura();
        for (int32_t i = 0; i < M_LASER_COUNT; i++) {
            BOMB_PART *const laser = &m_Bomb.parts[i];
            Anm_StartScriptAtOrigin(&laser->vms[0], i + M_LASER_FIRST_SCRIPT);
            laser->pos = player->pos;
            laser->laser_angle = (float)i * MATH_TWO_PI / 3.0f - MATH_HALF_PI;
        }
        Sound_Queue(SOUND_SPARK);
        Player_SetSpeedScale(0.4f);
        M_SetDrain(8000, 0.35f);
    } else {
        const TIMER *const timer = M_Timer();
        const float duration = (float)m_Bomb.duration;
        BOMB_DAMAGE_BOX *box = m_Bomb.damage_boxes;
        for (int32_t i = 0; i < M_LASER_COUNT; i++) {
            BOMB_PART *const laser = &m_Bomb.parts[i];
            ANM_VM *const vm = &laser->vms[0];
            const float turn = m_Bomb.start_pos.x < 192.0f
                ? Timer_AsFloat(timer) * MATH_PI / 30.0f / duration
                : Timer_AsFloat(timer) * -MATH_PI / 30.0f / duration;
            laser->laser_angle = Angle_AddNormalize(laser->laser_angle, turn);
            const float angle = laser->laser_angle;
            vm->pos = player->pos;
            vm->pos.x +=
                X87_Cos(angle) * vm->sprite_data->height * vm->scale_y / 2.0f;
            vm->pos.y +=
                X87_Sin(angle) * vm->sprite_data->height * vm->scale_y / 2.0f;
            float len = 32.0f;
            for (int32_t k = 0; k < M_LASER_BOXES; k++, box++) {
                box->pos = player->pos;
                box->pos.x += X87_Cos(angle) * len;
                box->pos.y += X87_Sin(angle) * len;
                box->size.x = 128.0f;
                box->size.y = 128.0f;
                box->damage = 10;
                M_AddClearCircle(box->pos, 64.0f);
                len += vm->sprite_data->height * vm->scale_y / 5.0f;
            }
            Anm_Step(vm);
        }
        if (timer->current == 20) {
            ScreenEffect_Shake(60, 1, 7);
        } else if (timer->current == 80) {
            ScreenEffect_Shake(100, 24, 0);
        }
    }
    M_Finish();
}

// Fires a beam from the player to the top of the play area, and slows the
// player. Its box acts three frames in four.
static void M_MarisaBFocused(void)
{
    const PLAYER *const player = &g_Player;
    BOMB_PART *const part = &m_Bomb.parts[0];
    if (M_Ends()) {
        Player_SetSpeedScale(1.0f);
        return;
    }
    if (M_Starts()) {
        Item_CollectAll();
        M_ShowName();
        m_Bomb.duration = 340;
        Player_SetInvulnerableFrames(390);
        Player_StartBombAura();
        for (int32_t i = 0; i < M_SPARK_SPRITES; i++) {
            Anm_StartScriptAtOrigin(&part->vms[i], i + M_SPARK_FIRST_SCRIPT);
            m_Bomb.parts[i].pos = player->pos;
        }
        Sound_Queue(SOUND_SPARK);
        Player_SetSpeedScale(0.2f);
        M_SetDrain(10000, 0.41f);
    } else {
        if (M_Timer()->current == M_SHAKE_FRAME) {
            ScreenEffect_Shake(60, 1, 7);
        } else if (M_Timer()->current == 120) {
            ScreenEffect_Shake(200, 24, 0);
        }
        if (Timer_HasTicked(M_Timer()) && M_Timer()->current % 4 != 0) {
            BOMB_DAMAGE_BOX *const box = &m_Bomb.damage_boxes[0];
            box->size.x = 384.0f;
            box->size.y = player->pos.y;
            box->pos.x = 192.0f;
            box->pos.y = player->pos.y / 2.0f;
            box->damage = 23;
            M_AddClearArea(box->pos, 384.0f, player->pos.y, ITEM_STAR);
        }
        for (int32_t i = 0; i < M_SPARK_SPRITES; i++) {
            Anm_Step(&part->vms[i]);
        }
    }
    M_Finish();
}

static void M_SpawnKnifeEffect(void)
{
    m_Bomb.parts[0].effect =
        Effect_Spawn(EFFECT_KNIFE_BOMB, g_Player.pos, 1, COLOR_WHITE);
    Sound_Queue(SOUND_POWER_0);
}

// Throws knife i from 24 out of where the bomb started, at a random angle,
// speed, speed step and turn.
static void M_ThrowKnife(const int32_t i)
{
    BOMB_PART *const knife = &m_Bomb.parts[i];
    knife->state = M_PART_FLYING;
    Anm_StartScriptAtOrigin(&knife->vms[0], (i & 1) + M_KNIFE_FIRST_SCRIPT);
    knife->angle = Random_F32() * MATH_TWO_PI - MATH_PI;
    knife->speed = Random_F32() * 6.0f + 5.5f;
    knife->speed_step = Random_F32() * 0.1f + 0.1f;
    // acceleration.x holds the turn of each call.
    knife->acceleration.x = Random_F32() * 0.06283186f - 0.031415927f;
    X87_SinCosScale(
        knife->angle, 24.0f, &knife->velocity.x, &knife->velocity.y);
    knife->pos = Vec3_Add(m_Bomb.start_pos, knife->velocity);
    knife->velocity.z = 0.0f;
    m_Bomb.damage_boxes[i].damage_dealt = 0;
}

// Turns and speeds knife i up, and moves its box and clear circle with it
// until it has dealt 30 damage. Frees it outside the play area.
static void M_MoveKnife(const int32_t i)
{
    BOMB_PART *const knife = &m_Bomb.parts[i];
    BOMB_DAMAGE_BOX *const box = &m_Bomb.damage_boxes[i];
    knife->angle = Angle_AddNormalize(knife->angle, knife->acceleration.x);
    knife->speed += knife->speed_step;
    X87_SinCosScale(
        knife->angle, knife->speed, &knife->velocity.x, &knife->velocity.y);
    if (box->damage_dealt < 30) {
        knife->pos = Vec3_Add(
            knife->pos, Vec3_Scale(knife->velocity, GameTime_GetSpeed()));
        M_AddClearCircle(knife->pos, 32.0f);
        box->size.x = 24.0f;
        box->size.y = 24.0f;
        box->pos = knife->pos;
        box->damage = 10;
    } else if (box->damage_dealt < M_KNIFE_SPENT) {
        Anm_StartScriptAtOrigin(&knife->vms[0], M_KNIFE_HIT_SCRIPT);
        box->damage_dealt = M_KNIFE_SPENT;
    }
    if (!Playfield_IsInArea(knife->pos.x, knife->pos.y, 64.0f, 64.0f)) {
        knife->state = M_PART_FREE;
    }
    Anm_Step(&knife->vms[0]);
}

// Throws knives in all directions from where the bomb started, from frame
// 60 to frame 120.
static void M_SakuyaA(void)
{
    const PLAYER *const player = &g_Player;
    if (M_Ends()) {
        return;
    }
    if (M_Starts()) {
        Item_CollectAll();
        M_ShowName();
        m_Bomb.duration = 160;
        Player_SetInvulnerableFrames(210);
        Player_StartBombAura();
        m_Bomb.start_pos = player->pos;
        for (int32_t i = 0; i < M_KNIFE_COUNT; i++) {
            m_Bomb.parts[i].state = M_PART_FREE;
        }
        M_SetDrain(6000, 0.28f);
        M_SpawnKnifeEffect();
    }
    // Throws, moves and turns the knives on each call, not each frame.
    if (M_Timer()->current >= 60) {
        int32_t remaining = M_KNIVES_PER_CALL;
        for (int32_t i = 0; i < M_KNIFE_COUNT; i++) {
            if (m_Bomb.parts[i].state != M_PART_FREE) {
                M_MoveKnife(i);
            } else if (M_Timer()->current <= 120 && remaining != 0) {
                M_ThrowKnife(i);
                remaining--;
            }
        }
    }
    M_Finish();
}

// Throws knife i from 24 out of the player, one of a ring of 96.
static void M_ThrowDollKnife(const int32_t i)
{
    const PLAYER *const player = &g_Player;
    BOMB_PART *const knife = &m_Bomb.parts[i];
    knife->state = M_PART_FLYING;
    Anm_StartScriptAtOrigin(&knife->vms[0], (i & 1) + M_DOLL_FIRST_SCRIPT);
    knife->angle = (float)i * MATH_TWO_PI / 96.0f - MATH_PI;
    knife->speed = Random_F32() * 1.0f + 0.5f;
    knife->speed_step = Random_F32() * 0.1f + 0.03f;
    // Draws below 1, so every knife spins the negative way.
    knife->acceleration.x =
        Random_U16InRange(1) != 0 ? 0.15707964f : -0.15707964f;
    X87_SinCosScale(
        knife->angle, 24.0f, &knife->velocity.x, &knife->velocity.y);
    knife->pos = Vec3_Add(player->pos, knife->velocity);
    Timer_Set(&knife->timer, 0);
    knife->velocity.z = 0.0f;
    m_Bomb.damage_boxes[i].damage_dealt = 0;
}

// Flies knife i out, spins it in place from its frame 30 to 70, then sends
// it at the homing target at speed 14. Its box acts until its first hit,
// which bursts it.
static void M_MoveDollKnife(const int32_t i)
{
    BOMB_PART *const knife = &m_Bomb.parts[i];
    BOMB_DAMAGE_BOX *const box = &m_Bomb.damage_boxes[i];
    if (knife->timer.current < 30 || knife->timer.current >= 70) {
        if (M_TimerHasTickedTo(&knife->timer, 70)) {
            const VEC3 target = g_Player.homing_target;
            if (target.x > M_NO_TARGET) {
                knife->angle = Angle_AddNormalize(
                    X87_Atan2(target.y - knife->pos.y, target.x - knife->pos.x),
                    0.0f);
            }
            knife->speed = 14.0f;
        }
        knife->speed += knife->speed_step;
        X87_SinCosScale(
            knife->angle, knife->speed, &knife->velocity.x, &knife->velocity.y);
    } else {
        knife->angle = Angle_AddNormalize(knife->angle, knife->acceleration.x);
        knife->velocity.x = 0.0f;
        knife->velocity.y = 0.0f;
    }
    if (box->damage_dealt == 0) {
        knife->pos = Vec3_Add(
            knife->pos, Vec3_Scale(knife->velocity, GameTime_GetSpeed()));
        M_AddClearCircle(knife->pos, 32.0f);
        box->size.x = 24.0f;
        box->size.y = 24.0f;
        box->pos = knife->pos;
        box->damage = 22;
    } else if (box->damage_dealt < M_KNIFE_SPENT) {
        Anm_StartScriptAtOrigin(&knife->vms[0], M_KNIFE_HIT_SCRIPT);
        box->damage_dealt = M_KNIFE_SPENT;
        Effect_Spawn(EFFECT_EXPLOSION, knife->pos, 1, M_COLOR_KNIFE_HIT);
    }
    Anm_Step(&knife->vms[0]);
    Timer_TickAt(&knife->timer, GameTime_GetSpeed());
}

// Throws a ring of 96 knives from the player, two every 2 frames from frame
// 20, and slows the player.
static void M_SakuyaAFocused(void)
{
    const PLAYER *const player = &g_Player;
    const TIMER *const timer = M_Timer();
    if (M_Ends()) {
        Player_SetSpeedScale(1.0f);
        return;
    }
    if (M_Starts()) {
        Item_CollectAll();
        M_ShowName();
        m_Bomb.duration = 250;
        Player_SetInvulnerableFrames(290);
        Player_StartBombAura();
        for (int32_t i = 0; i < M_KNIFE_COUNT; i++) {
            m_Bomb.parts[i].state = M_PART_FREE;
        }
        M_SetDrain(6500, 0.29f);
        Player_SetSpeedScale(0.3f);
        M_SpawnKnifeEffect();
    }
    if (timer->current >= 0 && timer->current <= 60) {
        m_Bomb.parts[0].effect->pos = player->pos;
    }
    if (timer->current >= 20 && timer->current < 116) {
        for (int32_t i = 0; i < M_KNIFE_COUNT; i++) {
            if (M_HasTickedTo(i % 48 * 2 + 20)) {
                M_ThrowDollKnife(i);
            }
        }
        // Restarts on each call, not each frame.
        Sound_Queue(SOUND_POWER_1);
        ScreenEffect_Shake(120, 4, 1);
    }
    for (int32_t i = 0; i < M_KNIFE_COUNT; i++) {
        if (m_Bomb.parts[i].state != M_PART_FREE) {
            M_MoveDollKnife(i);
        }
    }
    M_Finish();
}

// Stops every enemy bullet at frames 0, 60 and 120, puts four sprites in
// the corners around the center, hits the whole play area every 4 frames,
// and speeds the player up. Clears the play area as it ends.
static void M_SakuyaB(void)
{
    const PLAYER *const player = &g_Player;
    const TIMER *const timer = M_Timer();
    if (M_Ends()) {
        Player_SetSpeedScale(1.0f);
        M_AddClearCircle(player->pos, 800.0f);
        return;
    }
    if (M_Starts()) {
        Item_CollectAll();
        M_ShowName();
        m_Bomb.duration = 160;
        Player_SetInvulnerableFrames(260);
        Player_StartBombAura();
        for (int32_t i = 0; i < M_SQUARE_COUNT; i++) {
            m_Bomb.parts[i].state = M_PART_FREE;
        }
        Sound_Queue(SOUND_SPARK);
        M_SetDrain(5500, 0.26f);
        Player_SetSpeedScale(2.0f);
        Bullet_StopAll();
    }
    if (M_HasTickedTo(60)) {
        Bullet_StopAll();
    }
    if (M_HasTickedTo(120)) {
        Bullet_StopAll();
    }
    if (M_HasTickedTo(30)) {
        for (int32_t i = 0; i < M_SQUARE_COUNT; i++) {
            BOMB_PART *const part = &m_Bomb.parts[i];
            ANM_VM *const vm = &part->vms[0];
            part->state = M_PART_FLYING;
            Anm_StartScriptAtOrigin(vm, i + M_SQUARE_FIRST_SCRIPT);
            vm->pos.x = 192.0f + ((i & 1) != 0 ? 128.0f : -128.0f);
            vm->pos.y = 224.0f + (i / 2 != 0 ? 128.0f : -128.0f);
            vm->pos.z = 0.49f;
            part->velocity.z = 0.0f;
        }
    }
    // Acts on the frames that are multiples of 4, unlike the other bombs.
    if (timer->current >= 30 && Timer_HasTicked(timer)
        && timer->current % 4 == 0) {
        BOMB_DAMAGE_BOX *const box = &m_Bomb.damage_boxes[0];
        box->pos.x = 192.0f;
        box->pos.y = 224.0f;
        box->size.x = 352.0f;
        box->size.y = 416.0f;
        box->damage = 3;
    }
    if (M_HasTickedTo(40)) {
        ScreenEffect_Shake(60, 1, 7);
    }
    if (M_HasTickedTo(100)) {
        ScreenEffect_Shake(70, 24, 0);
    }
    for (int32_t i = 0; i < M_SQUARE_COUNT; i++) {
        if (m_Bomb.parts[i].state != M_PART_FREE) {
            Anm_Step(&m_Bomb.parts[i].vms[0]);
        }
    }
    M_Finish();
}

// Sends two sprites out from the player that are pulled back to it, each
// trailing its last 32 positions. Stops every enemy bullet at frames 40 and
// 100, speeds the player up, and clears the play area as it ends.
static void M_SakuyaBFocused(void)
{
    const PLAYER *const player = &g_Player;
    BOMB_PART *const first = &m_Bomb.parts[0];
    if (M_Ends()) {
        Player_SetSpeedScale(1.0f);
        M_AddClearCircle(player->pos, 800.0f);
        // Overwrites the first clear area, whichever bomb set it.
        BOMB_CLEAR_AREA *const area = &m_Bomb.clear_areas[0];
        area->x = 192.0f;
        area->y = 224.0f;
        area->width = 448.0f;
        area->height = 512.0f;
        return;
    }
    if (M_Starts()) {
        Item_CollectAll();
        M_ShowName();
        m_Bomb.duration = 300;
        Player_SetInvulnerableFrames(420);
        Player_StartBombAura();
        Player_EndBombStart();
        for (int32_t i = 0; i < M_PRIVATE_SQUARE_COUNT; i++) {
            BOMB_PART *const part = &m_Bomb.parts[i];
            part->state = M_PART_FLYING;
            Anm_StartScriptAtOrigin(
                &part->vms[0], i + M_PRIVATE_SQUARE_FIRST_SCRIPT);
            part->pos = player->pos;
            for (int32_t k = BOMB_TRAIL_COUNT - 1; k >= 0; k--) {
                part->trail[k] = part->pos;
            }
            part->velocity = (VEC3) {};
            part->acceleration = (VEC3) { 0.0f, -0.008f, 0.0f };
        }
        Player_SetSpeedScale(1.5f);
        Sound_Queue(SOUND_SPARK);
        M_SetDrain(6000, 0.29f);
    }
    // Acts on each call, not each frame.
    M_AddClearCircle(first->pos, 96.0f);
    BOMB_DAMAGE_BOX *const box = &m_Bomb.damage_boxes[0];
    box->pos.x = first->pos.x;
    box->pos.y = first->pos.y;
    box->size.x = 160.0f;
    box->size.y = 160.0f;
    box->damage = 1;
    if (M_HasTickedTo(40)) {
        ScreenEffect_Shake(60, 1, 7);
        Bullet_StopAll();
    }
    if (M_HasTickedTo(100)) {
        Bullet_StopAll();
        ScreenEffect_Shake(70, 24, 0);
    }
    for (int32_t i = 0; i < M_PRIVATE_SQUARE_COUNT; i++) {
        BOMB_PART *const part = &m_Bomb.parts[i];
        if (part->state == M_PART_FREE) {
            continue;
        }
        part->acceleration = Vec3_Scale(
            Vec3_Scale(Vec3_Sub(player->pos, part->pos), 1.0f / 1700.0f),
            GameTime_GetSpeed());
        part->velocity = Vec3_Add(
            part->velocity,
            Vec3_Scale(part->acceleration, GameTime_GetSpeed()));
        for (int32_t k = BOMB_TRAIL_COUNT - 1; k > 0; k--) {
            part->trail[k] = part->trail[k - 1];
        }
        part->trail[0] = part->pos;
        part->pos = Vec3_Add(
            part->pos, Vec3_Scale(part->velocity, GameTime_GetSpeed()));
        Anm_Step(&part->vms[0]);
    }
    M_Finish();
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

// Moves vm to pos in the play area, at depth 0.
static void M_Place(ANM_VM *const vm, const VEC3 pos)
{
    vm->pos = pos;
    vm->pos.x = g_Playfield->area.x + vm->pos.x;
    vm->pos.y = g_Playfield->area.y + vm->pos.y;
    vm->pos.z = 0.0f;
}

static void M_Turn(ANM_VM *const vm, const float angle)
{
    vm->rotation.z = angle;
    vm->rotation_changed = true;
}

static void M_DrawOrbs(const ANM_DRAW *const draw)
{
    for (int32_t i = 0; i < M_ORB_COUNT; i++) {
        BOMB_PART *const orb = &m_Bomb.parts[i];
        if (orb->state == 0) {
            continue;
        }
        for (int32_t k = 0; k < M_ORB_SPRITES; k++) {
            ANM_VM *const vm = &orb->vms[k];
            M_Place(vm, Vec3_Add(orb->pos, vm->pos_offset));
            Anm_DrawUnrotated(vm, draw);
        }
    }
}

static void M_DrawReimuA(const ANM_DRAW *const draw)
{
    M_DrawOrbs(draw);
}

static void M_DrawReimuAFocused(const ANM_DRAW *const draw)
{
    M_DrawOrbs(draw);
}

static void M_DrawReimuB(const ANM_DRAW *const draw)
{
    for (int32_t i = 0; i < M_BARRIER_COUNT; i++) {
        BOMB_PART *const barrier = &m_Bomb.parts[i];
        ANM_VM *const vm = &barrier->vms[0];
        M_Place(vm, Vec3_Add(barrier->pos, vm->pos_offset));
        Anm_Draw(vm, draw);
    }
}

static void M_DrawReimuBFocused(const ANM_DRAW *const draw)
{
    for (int32_t i = 0; i < M_BOUNDARY_SPRITES; i++) {
        ANM_VM *const vm = &m_Bomb.parts[0].vms[i];
        M_Place(vm, Vec3_Add(m_Bomb.start_pos, vm->pos_offset));
        Anm_Draw(vm, draw);
    }
}

// Draws each star three times, the trail behind it; the third draw moves
// twice before it draws, as th06's does.
static void M_DrawMarisaA(const ANM_DRAW *const draw)
{
    ANM_DRAW trail = *draw;
    for (int32_t i = 0; i < M_STAR_COUNT; i++) {
        BOMB_PART *const star = &m_Bomb.parts[i];
        ANM_VM *const vm = &star->vms[0];
        M_Place(vm, star->pos);
        vm->scale_x = 3.2f;
        vm->scale_y = 3.2f;
        trail.part = 0;
        Anm_Draw(vm, &trail);
        vm->pos = Vec3_Sub(vm->pos, Vec3_Scale(star->velocity, 6.0f));
        vm->pos.x += -32.0f;
        vm->pos.y += -32.0f;
        vm->pos.z = 0.0f;
        vm->scale_x = 2.2f;
        vm->scale_y = 2.2f;
        trail.part = 1;
        Anm_Draw(vm, &trail);
        vm->pos = Vec3_Sub(vm->pos, Vec3_Scale(star->velocity, 2.0f));
        vm->pos.x += 64.0f;
        vm->pos.y += 64.0f;
        vm->pos.z = 0.0f;
        vm->pos = Vec3_Sub(vm->pos, Vec3_Scale(star->velocity, 2.0f));
        vm->pos.x += -32.0f;
        vm->pos.y += -32.0f;
        vm->pos.z = 0.0f;
        vm->scale_x = 1.0f;
        vm->scale_y = 1.0f;
        trail.part = 2;
        Anm_Draw(vm, &trail);
    }
}

static void M_DrawMarisaAFocused(const ANM_DRAW *const draw)
{
    ANM_DRAW trail = *draw;
    for (int32_t i = 0; i < M_MILKY_WAY_STARS; i++) {
        BOMB_PART *const star = &m_Bomb.parts[i];
        if (star->state == 0) {
            continue;
        }
        ANM_VM *const vm = &star->vms[0];
        for (int32_t k = 0; k < (int32_t)ARRAY_SIZE(m_StarPasses); k++) {
            const M_STAR_PASS *const pass = &m_StarPasses[k];
            M_Place(vm, pass->trail < 0 ? star->pos : star->trail[pass->trail]);
            vm->pos.z = pass->z;
            vm->scale_x = pass->scale;
            vm->scale_y = pass->scale;
            trail.part = (uint32_t)k;
            Anm_Draw(vm, &trail);
        }
    }
}

// Places vm half its sprite's height along angle from the player, turned
// along it.
static void M_PlaceBeam(ANM_VM *const vm, const float angle)
{
    vm->pos = g_Player.pos;
    vm->pos.x += X87_Cos(angle) * vm->sprite_data->height * vm->scale_y / 2.0f;
    vm->pos.y += X87_Sin(angle) * vm->sprite_data->height * vm->scale_y / 2.0f;
    M_Turn(vm, Angle_AddNormalize(angle, MATH_HALF_PI));
    M_Place(vm, vm->pos);
}

static void M_DrawMarisaB(const ANM_DRAW *const draw)
{
    for (int32_t i = 0; i < M_LASER_COUNT; i++) {
        BOMB_PART *const laser = &m_Bomb.parts[i];
        M_PlaceBeam(&laser->vms[0], laser->laser_angle);
        Anm_Draw(&laser->vms[0], draw);
    }
}

static void M_DrawMarisaBFocused(const ANM_DRAW *const draw)
{
    for (int32_t i = 0; i < M_SPARK_SPRITES; i++) {
        ANM_VM *const vm = &m_Bomb.parts[0].vms[i];
        const float angle =
            0.62831855f * (float)i / 3.0f - MATH_PI + 1.2566371f;
        M_PlaceBeam(vm, angle);
        Anm_Draw(vm, draw);
    }
}

static void M_DrawSakuyaA(const ANM_DRAW *const draw)
{
    for (int32_t i = 0; i < M_KNIFE_COUNT; i++) {
        BOMB_PART *const knife = &m_Bomb.parts[i];
        if (knife->state == 0) {
            continue;
        }
        ANM_VM *const vm = &knife->vms[0];
        M_Turn(vm, Angle_AddNormalize(knife->angle, MATH_HALF_PI));
        // Leaves out the play area's offset, unlike the focused bomb.
        vm->pos = knife->pos;
        vm->pos.z = 0.0f;
        Anm_Draw(vm, draw);
    }
}

static void M_DrawSakuyaAFocused(const ANM_DRAW *const draw)
{
    for (int32_t i = 0; i < M_KNIFE_COUNT; i++) {
        BOMB_PART *const knife = &m_Bomb.parts[i];
        if (knife->state == 0) {
            continue;
        }
        ANM_VM *const vm = &knife->vms[0];
        M_Turn(vm, Angle_AddNormalize(knife->angle, MATH_HALF_PI));
        M_Place(vm, knife->pos);
        Anm_Draw(vm, draw);
    }
}

// Draws each square at its stored position, moved into the play area and
// back.
static void M_DrawSakuyaB(const ANM_DRAW *const draw)
{
    for (int32_t i = 0; i < M_SQUARE_COUNT; i++) {
        BOMB_PART *const square = &m_Bomb.parts[i];
        if (square->state == 0) {
            continue;
        }
        ANM_VM *const vm = &square->vms[0];
        M_Place(vm, vm->pos);
        Anm_Draw(vm, draw);
        vm->pos.x -= g_Playfield->area.x;
        vm->pos.y -= g_Playfield->area.y;
    }
}

// Draws each square, then every fourth position of its trail, fading out.
static void M_DrawSakuyaBFocused(const ANM_DRAW *const draw)
{
    ANM_DRAW trail = *draw;
    for (int32_t i = 0; i < M_PRIVATE_SQUARE_COUNT; i++) {
        BOMB_PART *const square = &m_Bomb.parts[i];
        if (square->state == 0) {
            continue;
        }
        ANM_VM *const vm = &square->vms[0];
        const int32_t alpha = (int32_t)(vm->color >> 24);
        M_Place(vm, square->pos);
        trail.part = 0;
        Anm_Draw(vm, &trail);
        for (int32_t k = 3; k < BOMB_TRAIL_COUNT; k += 4) {
            Anm_SetAlpha(vm, alpha - alpha * k / 32);
            M_Place(vm, square->trail[k]);
            trail.part = (uint32_t)k;
            Anm_Draw(vm, &trail);
        }
        Anm_SetAlpha(vm, alpha);
    }
}

void Bomb_Reset(void)
{
    memset(&m_Bomb, 0, sizeof(m_Bomb));
}

void Bomb_Start(const bool focused)
{
    m_Bomb.focused = focused;
    m_Bomb.running = true;
    Timer_Set(&m_Bomb.timer, 0);
    m_Bomb.duration = M_START_DURATION;
    M_Strategy()->update();
}

void Bomb_Update(void)
{
    if (Timer_HasTicked(&m_Bomb.timer)) {
        Session_SubCherry(m_Bomb.drain);
    }
    M_Strategy()->update();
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

void Bomb_AddClearArea(
    const VEC3 pos, const float width, const float height, const ITEM_TYPE item)
{
    M_AddClearArea(pos, width, height, item);
}

void Bomb_AddClearCircle(
    const VEC3 pos, const float radius, const float growth,
    const int32_t frames, const ITEM_TYPE item)
{
    BOMB_CLEAR_AREA *const area = M_FreeClearArea();
    area->x = pos.x;
    area->y = pos.y;
    area->radius = radius;
    area->radius_growth = growth;
    area->frames_left = frames;
    area->item = item;
}

void Bomb_Draw(const ANM_DRAW *const draw)
{
    M_Tint();
    M_Strategy()->draw(draw);
}

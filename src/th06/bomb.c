#include "th06/bomb.h"

#include "th06/anm.h"
#include "th06/effect.h"
#include "th06/gui.h"
#include "th06/item.h"
#include "th06/playfield.h"
#include "th06/screen_effect.h"
#include "th06/session.h"
#include "th06/sound.h"
#include "th06/strings.h"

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
#define M_ORB_SPRITES 4
#define M_ORB_FIRST_SCRIPT 0x485
#define M_ORB_FIRST_FRAME 60
#define M_ORB_LAST_FRAME 180
#define M_ORB_INTERVAL 16
#define M_ORB_BURST_DAMAGE 100
#define M_ORB_BURST_FRAMES 30
#define M_ORB_MAX_SPEED 10.0f
#define M_PILLAR_COUNT 4
#define M_PILLAR_FIRST_SCRIPT 0x489
#define M_STAR_COUNT 8
#define M_STAR_FIRST_SCRIPT 0x405
#define M_BEAM_SPRITES 4
#define M_BEAM_FIRST_SCRIPT 0x408
#define M_BEAM_SPEED_SCALE 0.3f
#define M_SHAKE_WARMUP_FRAMES 60
#define M_COLOR_SHOCKWAVE COLOR_ARGB(0xff, 0x40, 0x40, 0xff)

typedef struct {
    int32_t portrait; // the sprite beside the name
    STRING name;
    void (*update)(void);
    void (*draw)(const ANM_DRAW *draw);
} BOMB_STRATEGY;

// Holds the widths and heights of the pillars of Reimu B.
static const VEC2 m_PillarSizes[M_PILLAR_COUNT] = {
    { 62.0f, 448.0f },
    { 384.0f, 62.0f },
    { 62.0f, 448.0f },
    { 384.0f, 62.0f },
};

static BOMB m_Bomb;
const BOMB *const g_Bomb = &m_Bomb;
// Holds the player position and homing target that the running Bomb_Start,
// Bomb_Update or Bomb_Draw got.
static VEC3 m_PlayerPos;
static VEC3 m_Target;
// Holds what the running bomb asks of the player, from its start.
static int32_t m_InvulnerableFrames;
static float m_SpeedScale;

static void M_ReimuA(void);
static void M_ReimuB(void);
static void M_MarisaA(void);
static void M_MarisaB(void);
static void M_DrawReimuA(const ANM_DRAW *draw);
static void M_DrawReimuB(const ANM_DRAW *draw);
static void M_DrawMarisaA(const ANM_DRAW *draw);
static void M_DrawMarisaB(const ANM_DRAW *draw);

// Holds the bombs by character * 2 + shot_type.
static const BOMB_STRATEGY m_Bombs[] = {
    {
        .portrait = 0x4a1,
        .name = STRING_BOMB_NAME_REIMU_A,
        .update = M_ReimuA,
        .draw = M_DrawReimuA,
    },
    {
        .portrait = 0x4a3,
        .name = STRING_BOMB_NAME_REIMU_B,
        .update = M_ReimuB,
        .draw = M_DrawReimuB,
    },
    {
        .portrait = 0x4a3,
        .name = STRING_BOMB_NAME_MARISA_A,
        .update = M_MarisaA,
        .draw = M_DrawMarisaA,
    },
    {
        .portrait = 0x4a1,
        .name = STRING_BOMB_NAME_MARISA_B,
        .update = M_MarisaB,
        .draw = M_DrawMarisaB,
    },
};

// Returns the bomb of the run's character and shot type.
static const BOMB_STRATEGY *M_Strategy(void)
{
    const int32_t index =
        g_Session->run.character * 2 + g_Session->run.shot_type;
    ASSERT(index >= 0 && index < (int32_t)ARRAY_SIZE(m_Bombs));
    return &m_Bombs[index];
}

static void M_ShowName(void)
{
    const BOMB_STRATEGY *const bomb = M_Strategy();
    Gui_ShowBombName(bomb->portrait, g_Strings[bomb->name]);
}

static TIMER *M_Timer(void)
{
    return &m_Bomb.timer;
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

static bool M_Starts(void)
{
    return Timer_HasTicked(M_Timer()) && M_Timer()->current == 0;
}

// Returns whether the bomb sets its boxes this frame: on the frames that
// are not a multiple of every.
static bool M_SetsBoxes(const int32_t every)
{
    return Timer_HasTicked(M_Timer()) && M_Timer()->current % every != 0;
}

static void M_Finish(void)
{
    Timer_Tick(M_Timer());
}

static void M_LaunchOrb(const int32_t i)
{
    BOMB_PART *const orb = &m_Bomb.parts[i];
    orb->state = 1;
    orb->speed = 4.0f;
    orb->pos = m_PlayerPos;
    const float angle = Random_F32() * MATH_TWO_PI - MATH_PI;
    orb->velocity.x = X87_Cos(angle) * orb->speed;
    orb->velocity.y = X87_Sin(angle) * orb->speed;
    m_Bomb.damage_boxes[i].damage_dealt = 0;
    for (int32_t k = 0; k < M_ORB_SPRITES; k++) {
        Anm_StartScriptAtOrigin(
            &m_Bomb.vms[i * M_ORB_SPRITES + k], k + M_ORB_FIRST_SCRIPT);
    }
    Sound_Queue(SOUND_GUN);
}

static void M_BurstOrb(const int32_t i)
{
    BOMB_PART *const orb = &m_Bomb.parts[i];
    BOMB_DAMAGE_BOX *const box = &m_Bomb.damage_boxes[i];
    Effect_Spawn((EFFECT_TYPE)(EFFECT_PARTICLE + 2), orb->pos, 8, COLOR_WHITE);
    Effect_Spawn(EFFECT_SHOCKWAVE, orb->pos, 1, M_COLOR_SHOCKWAVE);
    orb->state = 2;
    for (int32_t k = 0; k < M_ORB_SPRITES; k++) {
        m_Bomb.vms[i * M_ORB_SPRITES + k].pending_interrupt = 1;
    }
    box->size.x = 256.0f;
    box->size.y = 256.0f;
    box->damage = 200;
    m_Bomb.clear_areas[i].width = 256.0f;
    m_Bomb.clear_areas[i].height = 256.0f;
    Sound_Queue(SOUND_SHOT_0_LOUD);
    ScreenEffect_Shake(16, 8, 0);
}

// Steers a flying orb to the homing target, or to the player when there
// is none, and bursts it after 100 damage or in the last 30 frames.
static void M_SteerOrb(const int32_t i)
{
    BOMB_PART *const orb = &m_Bomb.parts[i];
    BOMB_DAMAGE_BOX *const box = &m_Bomb.damage_boxes[i];
    const VEC3 aim = m_Target.x > M_NO_TARGET ? m_Target : m_PlayerPos;
    float x = aim.x - orb->pos.x;
    float y = aim.y - orb->pos.y;
    float len = X87_Sqrt(x * x + y * y) / (orb->speed / 8.0f);
    if (len < 1.0f) {
        len = 1.0f;
    }
    x = x / len + orb->velocity.x;
    y = y / len + orb->velocity.y;
    len = X87_Sqrt(x * x + y * y);
    orb->speed = len > M_ORB_MAX_SPEED ? M_ORB_MAX_SPEED : len;
    if (orb->speed < 1.0f) {
        orb->speed = 1.0f;
    }
    orb->velocity.x = x * orb->speed / len;
    orb->velocity.y = y * orb->speed / len;
    box->size.x = 48.0f;
    box->size.y = 48.0f;
    box->pos = orb->pos;
    box->damage = 8;
    m_Bomb.clear_areas[i] = (BOMB_CLEAR_AREA) {
        orb->pos.x,
        orb->pos.y,
        48.0f,
        48.0f,
    };
    if (box->damage_dealt >= M_ORB_BURST_DAMAGE
        || M_Timer()->current >= m_Bomb.duration - M_ORB_BURST_FRAMES) {
        M_BurstOrb(i);
    }
}

// Launches an orb every 16 frames from frame 80 to frame 176, into parts
// 1 to 7. Frame 64 would launch into part 0, which stays unused.
static void M_ReimuA(void)
{
    TIMER *const timer = M_Timer();
    if (M_Ends()) {
        return;
    }
    if (M_Starts()) {
        M_ShowName();
        m_Bomb.duration = 300;
        m_InvulnerableFrames = 360;
        for (int32_t i = 0; i < BOMB_PART_COUNT; i++) {
            m_Bomb.parts[i].state = 0;
        }
        Item_CollectAll();
        Effect_Spawn(EFFECT_SHOCKWAVE, m_PlayerPos, 1, M_COLOR_SHOCKWAVE);
        m_Bomb.clear_areas[8] = (BOMB_CLEAR_AREA) {
            m_PlayerPos.x,
            m_PlayerPos.y,
            256.0f,
            256.0f,
        };
    }
    if (timer->current >= M_ORB_FIRST_FRAME && timer->current < M_ORB_LAST_FRAME
        && timer->current % M_ORB_INTERVAL == 0) {
        const int32_t i = (timer->current - M_ORB_FIRST_FRAME) / M_ORB_INTERVAL;
        if (i != 0) {
            M_LaunchOrb(i);
        }
    }
    for (int32_t i = 0; i < BOMB_PART_COUNT; i++) {
        BOMB_PART *const orb = &m_Bomb.parts[i];
        if (orb->state == 0) {
            continue;
        }
        if (orb->state == 1) {
            if (Timer_HasTicked(timer)) {
                M_SteerOrb(i);
            }
        } else if (Timer_HasTicked(timer)) {
            orb->state++;
            if (orb->state >= M_ORB_BURST_FRAMES) {
                orb->state = 0;
            }
        }
        orb->pos.x += orb->velocity.x;
        orb->pos.y += orb->velocity.y;
        for (int32_t k = 0; k < M_ORB_SPRITES; k++) {
            Anm_Step(&m_Bomb.vms[i * M_ORB_SPRITES + k]);
        }
    }
    Timer_Tick(timer);
}

// Keeps two vertical and two horizontal pillars through where the player
// started the bomb. The boxes follow the sprites on the odd frames only.
// The clear areas keep their sizes on the even frames too, so they stay
// at the places of the frame before.
static void M_ReimuB(void)
{
    if (M_Ends()) {
        return;
    }
    if (M_Starts()) {
        Item_CollectAll();
        M_ShowName();
        m_Bomb.duration = 140;
        m_InvulnerableFrames = 200;
        for (int32_t i = 0; i < M_PILLAR_COUNT; i++) {
            Anm_StartScriptAtOrigin(&m_Bomb.vms[i], i + M_PILLAR_FIRST_SCRIPT);
        }
        Sound_Queue(SOUND_POWER_1);
        m_Bomb.parts[0].pos = (VEC3) { m_PlayerPos.x, 224.0f, 0.42f };
        m_Bomb.parts[1].pos = (VEC3) { 192.0f, m_PlayerPos.y, 0.415f };
        m_Bomb.parts[2].pos = (VEC3) { m_PlayerPos.x, 224.0f, 0.41f };
        m_Bomb.parts[3].pos = (VEC3) { 192.0f, m_PlayerPos.y, 0.405f };
        ScreenEffect_Shake(60, 2, 6);
    } else {
        if (M_Timer()->current == M_SHAKE_WARMUP_FRAMES) {
            ScreenEffect_Shake(80, 20, 0);
        }
        for (int32_t i = 0; i < M_PILLAR_COUNT; i++) {
            m_Bomb.clear_areas[i].width = m_PillarSizes[i].x;
            m_Bomb.clear_areas[i].height = m_PillarSizes[i].y;
        }
        for (int32_t i = 0; i < M_PILLAR_COUNT; i++) {
            const BOMB_PART *const pillar = &m_Bomb.parts[i];
            const ANM_VM *const vm = &m_Bomb.vms[i];
            BOMB_CLEAR_AREA *const area = &m_Bomb.clear_areas[i];
            BOMB_DAMAGE_BOX *const box = &m_Bomb.damage_boxes[i];
            Anm_Step(&m_Bomb.vms[i]);
            if (!M_SetsBoxes(2)) {
                continue;
            }
            area->x = pillar->pos.x + vm->pos_offset.x;
            area->y = pillar->pos.y + vm->pos_offset.y;
            box->size.x = area->width;
            box->size.y = area->height;
            box->pos = Vec3_Add(pillar->pos, vm->pos_offset);
            box->damage = 8;
        }
    }
    M_Finish();
}

// Sends eight stars out from the player. Their boxes act two frames in
// three.
static void M_MarisaA(void)
{
    if (M_Ends()) {
        return;
    }
    if (M_Starts()) {
        Item_CollectAll();
        M_ShowName();
        m_Bomb.duration = 250;
        m_InvulnerableFrames = 300;
        for (int32_t i = 0; i < M_STAR_COUNT; i++) {
            BOMB_PART *const star = &m_Bomb.parts[i];
            Anm_StartScriptAtOrigin(
                &m_Bomb.vms[i], i % 3 + M_STAR_FIRST_SCRIPT);
            star->pos = m_PlayerPos;
            const float angle = (float)i * MATH_TWO_PI / 8.0f;
            star->velocity.x = X87_Cos(angle) * 2.0f;
            star->velocity.y = X87_Sin(angle) * 2.0f;
            star->velocity.z = 0.0f;
        }
        Sound_Queue(SOUND_POWER_1);
        ScreenEffect_Shake(120, 4, 1);
    } else {
        for (int32_t i = 0; i < M_STAR_COUNT; i++) {
            BOMB_PART *const star = &m_Bomb.parts[i];
            star->pos = Vec3_Add(star->pos, star->velocity);
            if (M_SetsBoxes(3)) {
                BOMB_DAMAGE_BOX *const box = &m_Bomb.damage_boxes[i];
                m_Bomb.clear_areas[i] = (BOMB_CLEAR_AREA) {
                    star->pos.x,
                    star->pos.y,
                    128.0f,
                    128.0f,
                };
                box->size.x = 128.0f;
                box->size.y = 128.0f;
                box->pos = star->pos;
                box->damage = 8;
            }
            Anm_Step(&m_Bomb.vms[i]);
        }
    }
    M_Finish();
}

// Fires a beam from the player to the top of the play area, and slows
// the player while it runs. Its box acts three frames in four.
static void M_MarisaB(void)
{
    if (M_Ends()) {
        m_SpeedScale = 1.0f;
        return;
    }
    if (M_Starts()) {
        Item_CollectAll();
        M_ShowName();
        m_Bomb.duration = 300;
        m_InvulnerableFrames = 360;
        for (int32_t i = 0; i < M_BEAM_SPRITES; i++) {
            Anm_StartScriptAtOrigin(&m_Bomb.vms[i], i + M_BEAM_FIRST_SCRIPT);
            m_Bomb.parts[i].pos = m_PlayerPos;
        }
        Sound_Queue(SOUND_SPARK);
        m_SpeedScale = M_BEAM_SPEED_SCALE;
    } else {
        if (M_Timer()->current == M_SHAKE_WARMUP_FRAMES) {
            ScreenEffect_Shake(60, 1, 7);
        } else if (M_Timer()->current == 120) {
            ScreenEffect_Shake(200, 24, 0);
        }
        if (M_SetsBoxes(4)) {
            BOMB_CLEAR_AREA *const area = &m_Bomb.clear_areas[0];
            BOMB_DAMAGE_BOX *const box = &m_Bomb.damage_boxes[0];
            *area = (BOMB_CLEAR_AREA) {
                192.0f,
                m_PlayerPos.y / 2.0f,
                384.0f,
                m_PlayerPos.y,
            };
            box->size.x = 384.0f;
            box->size.y = m_PlayerPos.y;
            box->pos.x = area->x;
            box->pos.y = area->y;
            box->damage = 12;
        }
        for (int32_t i = 0; i < M_BEAM_SPRITES; i++) {
            Anm_Step(&m_Bomb.vms[i]);
        }
    }
    M_Finish();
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
    Anm_DrawRect((GFX_RECT) { 32, 16, 384, 448 }, (uint32_t)alpha << 24);
}

static void M_Place(ANM_VM *const vm, const VEC3 pos, const bool offset)
{
    vm->pos = offset ? Vec3_Add(pos, vm->pos_offset) : pos;
    vm->pos.x += g_Playfield->area.x;
    vm->pos.y += g_Playfield->area.y;
    vm->pos.z = 0.0f;
}

static void M_DrawReimuA(const ANM_DRAW *const draw)
{
    for (int32_t i = 0; i < BOMB_PART_COUNT; i++) {
        if (m_Bomb.parts[i].state == 0) {
            continue;
        }
        for (int32_t j = 0; j < 4; j++) {
            ANM_VM *const vm = &m_Bomb.vms[i * 4 + j];
            M_Place(vm, m_Bomb.parts[i].pos, true);
            Anm_DrawUnrotated(vm, draw);
        }
    }
}

static void M_DrawReimuB(const ANM_DRAW *const draw)
{
    for (int32_t i = 0; i < 4; i++) {
        ANM_VM *const vm = &m_Bomb.vms[i];
        M_Place(vm, m_Bomb.parts[i].pos, true);
        Anm_Draw(vm, draw);
    }
}

static void M_DrawMarisaA(const ANM_DRAW *const draw)
{
    ANM_DRAW trail = *draw;
    for (int32_t i = 0; i < BOMB_PART_COUNT; i++) {
        ANM_VM *const vm = &m_Bomb.vms[i];
        M_Place(vm, m_Bomb.parts[i].pos, false);
        vm->scale_x = 3.2f;
        vm->scale_y = 3.2f;
        trail.part = 0;
        Anm_Draw(vm, &trail);
        vm->pos = Vec3_Sub(vm->pos, Vec3_Scale(m_Bomb.parts[i].velocity, 6.0f));
        vm->pos.x += -32.0f;
        vm->pos.y += -32.0f;
        vm->pos.z = 0.0f;
        vm->scale_x = 2.2f;
        vm->scale_y = 2.2f;
        trail.part = 1;
        Anm_Draw(vm, &trail);
        vm->pos = Vec3_Sub(vm->pos, Vec3_Scale(m_Bomb.parts[i].velocity, 2.0f));
        vm->pos.x += 64.0f;
        vm->pos.y += 64.0f;
        vm->pos.z = 0.0f;
        vm->pos = Vec3_Sub(vm->pos, Vec3_Scale(m_Bomb.parts[i].velocity, 2.0f));
        vm->pos.x += -32.0f;
        vm->pos.y += -32.0f;
        vm->pos.z = 0.0f;
        vm->scale_x = 1.0f;
        vm->scale_y = 1.0f;
        trail.part = 2;
        Anm_Draw(vm, &trail);
    }
}

static void M_DrawMarisaB(const ANM_DRAW *const draw)
{
    for (int32_t i = 0; i < 4; i++) {
        ANM_VM *const vm = &m_Bomb.vms[i];
        if (vm->sprite_data == nullptr) {
            continue;
        }
        float angle = 0.62831855f * (float)i / 3.0f - 3.1415927f + 1.2566371f;
        vm->pos = m_PlayerPos;
        vm->pos.x +=
            X87_Cos(angle) * vm->sprite_data->height * vm->scale_y / 2.0f;
        vm->pos.y +=
            X87_Sin(angle) * vm->sprite_data->height * vm->scale_y / 2.0f;
        angle = 1.5707964f - angle;
        vm->rotation.z = Angle_AddNormalize(angle, 3.1415927f);
        vm->pos.x += g_Playfield->area.x;
        vm->pos.y += g_Playfield->area.y;
        vm->pos.z = 0.0f;
        Anm_Draw(vm, draw);
    }
}

static void M_ResetResult(void)
{
    m_InvulnerableFrames = 0;
    m_SpeedScale = 1.0f;
}

static BOMB_RESULT M_Result(void)
{
    return (BOMB_RESULT) {
        .invulnerable = m_Bomb.running,
        .invulnerable_frames = m_InvulnerableFrames,
        .speed_scale = m_SpeedScale,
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
    m_PlayerPos = player_pos;
    m_Target = target;
    m_Bomb.running = true;
    Timer_Set(&m_Bomb.timer, 0);
    m_Bomb.duration = 999;
    M_Strategy()->update();
    return M_Result();
}

BOMB_RESULT Bomb_Update(const VEC3 player_pos, const VEC3 target)
{
    m_PlayerPos = player_pos;
    m_Target = target;
    M_Strategy()->update();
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
    m_PlayerPos = player_pos;
    if (!m_Bomb.running) {
        return;
    }
    M_Dim();
    ANM_DRAW draw = Playfield_GetScreenDraw();
    draw.interpolate = true;
    M_Strategy()->draw(&draw);
}

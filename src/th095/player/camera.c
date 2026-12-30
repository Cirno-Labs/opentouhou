#include "th095/player/camera.h"

#include "th095/anm.h"
#include "th095/bullet_pool.h"
#include "th095/buttons.h"
#include "th095/frame_timer.h"
#include "th095/game_time.h"
#include "th095/laser_pool.h"
#include "th095/photo/print.h"
#include "th095/photo/score.h"
#include "th095/player/character.h"
#include "th095/render.h"
#include "th095/session.h"
#include "th095/sound.h"
#include "th095/stage.h"

#include "core/base/color.h"
#include "core/math/common.h"
#include "core/math/x87.h"
#include "stg/angle.h"
#include "stg/chain.h"
#include "stg/sse.h"

#include <float.h>
#include <math.h>
#include <string.h>

#define M_DRAW_PRIORITY 18

// photo.anm's scripts.
#define M_SCRIPT_FRAME 0x16
#define M_SCRIPT_FRAME_SHADOW 0x17
#define M_SCRIPT_BOTTOM_LEFT 0x18 // then the other corners and the middle
#define M_SCRIPT_FULL_CHARGE 0x1f
#define M_SCRIPT_BELOW_FULL_CHARGE 0x20
#define M_SCRIPT_ACCEPTED 0x21
#define M_SCRIPT_REJECTED 0x22
#define M_SCRIPT_GLYPH 0x24
#define M_SPRITE_DIGIT_0 0x0f
#define M_SPRITE_PERCENT 0x19
// photo.anm's interrupts. 2 means full charge to the frame, its shadow
// and the glyphs, and target acquired to the corners and the middle; 3
// below full charge and target lost.
#define M_INTERRUPT_DISMISS 1
#define M_INTERRUPT_FULL_CHARGE 2
#define M_INTERRUPT_TARGET_ACQUIRED 2
#define M_INTERRUPT_BELOW_FULL_CHARGE 3
#define M_INTERRUPT_TARGET_LOST 3
#define M_INTERRUPT_SHUTTER 5
// bullet.anm's script of the focused charge's particles.
#define M_SCRIPT_FOCUS_PARTICLE 0x124

#define M_START_CHARGE 0.5f
// The frame's colors, without their alpha: red while a photo target is
// in it.
#define M_WHITE 0xffffffu
#define M_RED 0xff2020u
// The glyphs sit left of the viewfinder's middle and above it.
#define M_GLYPH_ADVANCE 9.0f
#define M_GLYPH_Y -12.0f
// The tracking viewfinder leads Aya by 64 pixels upward, and eases 0.4 of
// the way to its goal a frame, within x -176 to 176 and y 16 to 432.
#define M_NO_TARGET_LEAD 64.0f
#define M_TRACKING_EASE 0.4f
#define M_TRACKING_LIMIT_X 176.0f
#define M_TRACKING_TOP 16.0f
#define M_TRACKING_BOTTOM 432.0f
// With a target, the viewfinder keeps 56 pixels from Aya toward it, or
// with aim held up to 88 pixels near where it is, 2 closer to her or the
// target; let go, the distance drifts back by 1 a frame. Without aim, it
// turns 0.04 of the way a frame to where Aya moves, or to the target while
// she moves less than the square root of 0.1.
#define M_TARGET_RADIUS 56.0f
#define M_TARGET_RADIUS_MAX 88.0f
#define M_TARGET_RADIUS_LEAD 2.0f
#define M_TARGET_RADIUS_IN 48.0f
#define M_TARGET_RADIUS_OUT 44.0f
#define M_TARGET_TURN 0.04f
#define M_STILL_SQUARED 0.1f
// The arrows aim the viewfinder at 3.3 pixels a frame along an axis and
// 2.33 on each axis of a diagonal.
#define M_AIM_SPEED 3.3f
#define M_AIM_DIAGONAL_SPEED 2.3334749f
// The aimed viewfinder is 96 pixels wide at no charge and 256 at full,
// three quarters as high; at full charge it shows 256 by 192.
#define M_FINDER_WIDTH 96.0f
#define M_FINDER_GROWTH 160.0f
#define M_FINDER_ASPECT 0.75f
#define M_FULL_FINDER_WIDTH 256.0f
#define M_FULL_FINDER_HEIGHT 192.0f
#define M_CENTER_SCALE 2.0f // the middle's scale at full charge
// The charge a frame: the base rate plus a ramp that grows over the
// first 60 frames (70 when focused) to 1/800 (3/800 when focused), then
// the cruise rate.
#define M_RAMP_FRAMES 60.0f
#define M_RAMP_DIVISOR 800.0f
#define M_BASE_RATE 0.000625f
#define M_CRUISE_RATE 0.001875f
#define M_FOCUS_GAIN 3.0f
#define M_FOCUS_BASE_RATE 0.00125f
#define M_FOCUS_CRUISE_RATE 0.005f
// Aiming slows the game to 0.25 from 0.35 charge up, and less below it.
#define M_SLOW_CHARGE 0.35f
#define M_SLOW_SPEED 0.25f
// The stage dims to these colors while aiming: at 0.35 charge and up, and
// from 0x80 down to 0x40 below it. Below it the alpha stays 0x80, which
// leaves the stage's alpha as it is.
#define M_SLOW_COLOR COLOR_ARGB(0x60, 0x40, 0x40, 0x40)
#define M_SLOW_TINT_ALPHA 0x80u
#define M_SLOW_TINT_BASE 0x40
#define M_SLOW_TINT_RANGE 64.0f
#define M_FOCUS_DELAY 5 // frames of photo and aim before the focus
// The focused charge spawns particles every other frame, then every frame
// after this many frames.
#define M_FOCUS_PARTICLE_FRAMES 60
#define M_FOCUS_RAMP_FRAMES 70
#define M_READY_FRAMES 60 // the camera's age when the charge shows
#define M_AIM_RELEASE_FRAMES 4 // aim let go this long allows a photo
#define M_DRAIN_DELAY 4 // aiming drains the charge from this frame
#define M_DRAIN_FRAMES 42 // over this many frames
#define M_VERDICT_FRAME 20 // when the photo shows as scored or not
#define M_CAPTURED_FRAMES 60
#define M_RECOVERY_FRAMES 20
#define M_CAPTURE_SOUND SOUND_EFFECT_SHOT_0_ALT
// A charge item's charge.
#define M_ITEM_CHARGE_PER_PHOTO 0.0002f
#define M_ITEM_CHARGE 0.0016f
#define M_ITEM_CHARGE_UNSCORED 0.004f

typedef enum {
    M_CHARGE_UI_BELOW_FULL = 0,
    M_CHARGE_UI_FULL = 1,
    M_CHARGE_UI_NONE = 2, // until the camera is 60 frames old
} M_CHARGE_UI;

typedef enum {
    M_VM_FRAME,
    M_VM_FRAME_SHADOW,
    M_VM_BOTTOM_LEFT,
    M_VM_TOP_LEFT,
    M_VM_TOP_RIGHT,
    M_VM_BOTTOM_RIGHT,
    M_VM_CENTER,
    M_VM_FULL_CHARGE,
    M_VM_BELOW_FULL_CHARGE,
    M_VM_COUNT,
} M_VM;

// The glyphs of the charge in percent: three digits and the sign.
#define M_GLYPH_COUNT 4

// Holds the camera's state that no other module reads.
typedef struct {
    float tracking_angle; // from Aya toward the viewfinder while aim is held
    float tracking_radius; // from Aya toward the target
    VEC3 tracking_origin; // Aya's position when it last tracked a target
    bool has_target;
    VEC3 target; // the first photo target's position
    FRAME_TIMER state_timer; // since the state began, at the game speed
    FRAME_TIMER charge_timer; // since the charge last ramped from its start
    FRAME_TIMER age; // since the camera was registered
    bool scored; // whether the last photo scored
    bool focused; // photo and aim held: the faster charge
    bool target_shown; // whether the corners last showed a target
    bool target_sound_played;
    M_CHARGE_UI charge_ui;
    // The frames that photo and aim were held together, then those of the
    // focused charge.
    int32_t focus_frames;
    int32_t aim_released_frames;
    bool capture_requested; // whether photo, let go, takes the photo
    ANM_ID vms[M_VM_COUNT];
    ANM_VM glyphs[M_GLYPH_COUNT]; // drawn around the viewfinder
} M_CAMERA;

static PLAYER_CAMERA m_Camera;
static M_CAMERA m_Private;
static CHAIN_ELEM m_DrawElem;

const PLAYER_CAMERA *const g_PlayerCamera = &m_Camera;

static bool M_Held(const uint16_t mask)
{
    return (g_PlayButtons->word & mask) != 0;
}

static bool M_Pressed(const uint16_t mask)
{
    return (g_PlayButtons->pressed & mask) != 0;
}

// Moves pos a share of the way to goal, as the tracking eases.
// Rounds x to 24 significant bits at any exponent, as the x87 rounds at
// 24-bit precision: below FLT_MIN it keeps the bits a float loses.
static double M_Round24(const double x)
{
    int exponent;
    const double mantissa = frexp(x, &exponent);
    return ldexp(nearbyint(ldexp(mantissa, 24)), exponent - 24);
}

// Returns (goal - pos) * M_TRACKING_EASE + pos as the original rounds it,
// which the cases show near FLT_MIN: from a normal pos, the product to 24
// bits at any exponent and the sum once to a float; from a subnormal pos,
// each step as a float.
static float M_EaseAxis(const float pos, const float goal)
{
    if (fabsf(pos) < FLT_MIN) {
        return (goal - pos) * M_TRACKING_EASE + pos;
    }
    const double diff = M_Round24((double)goal - pos);
    const double product = M_Round24(diff * M_TRACKING_EASE);
    return (float)(product + pos);
}

static VEC3 M_Ease(const VEC3 pos, const VEC3 goal)
{
    return (VEC3) {
        M_EaseAxis(pos.x, goal.x),
        M_EaseAxis(pos.y, goal.y),
        M_EaseAxis(pos.z, goal.z),
    };
}

static void M_SetColor(const ANM_ID id, const uint32_t rgb)
{
    ANM_VM *const vm = Anm_Find(id);
    if (vm != nullptr) {
        vm->color = (vm->color & 0xff000000u) | rgb;
    }
}

static void M_SetOffset(const ANM_ID id, const VEC3 pos)
{
    ANM_VM *const vm = Anm_Find(id);
    if (vm != nullptr) {
        vm->pos_offset = pos;
    }
}

static void M_InterruptGlyphs(const int16_t interrupt)
{
    for (int32_t i = 0; i < M_GLYPH_COUNT; i++) {
        m_Private.glyphs[i].pending_interrupt = interrupt;
    }
}

RESULT PlayerCamera_Load(void)
{
    return Anm_LoadCached(PHOTO_PRINT_ANM_SLOT, "photo.anm");
}

static void M_StartGlyph(const int32_t index, const int32_t sprite)
{
    ANM_VM *const glyph = &m_Private.glyphs[index];
    Anm_StartScript(glyph, PHOTO_PRINT_ANM_SLOT, M_SCRIPT_GLYPH);
    Anm_SetSprite(glyph, sprite);
    const float x = (float)(index - M_GLYPH_COUNT) * M_GLYPH_ADVANCE;
    glyph->pos = (VEC3) { x, M_GLYPH_Y, 0.0f };
}

static void M_BeginCharging(void)
{
    if (m_Camera.state != PLAYER_CAMERA_TRACKING) {
        return;
    }
    m_Camera.state = PLAYER_CAMERA_CHARGING;
    FrameTimer_Set(&m_Private.state_timer, 0);
    m_Private.target_sound_played = false;
    for (int32_t vm = M_VM_BOTTOM_LEFT; vm <= M_VM_CENTER; vm++) {
        const int32_t script = M_SCRIPT_BOTTOM_LEFT + vm - M_VM_BOTTOM_LEFT;
        m_Private.vms[vm] = Anm_Spawn(PHOTO_PRINT_ANM_SLOT, script);
    }
    Anm_Remove(&m_Private.vms[M_VM_FULL_CHARGE]);
    Anm_Remove(&m_Private.vms[M_VM_BELOW_FULL_CHARGE]);
    if (!g_Session->sounds_muted) {
        Sound_PlayEffect(SOUND_EFFECT_FOCUS);
    }
}

// Moves the viewfinder with the arrows while it charges, sizes it by the
// charge and places its corners and middle.
static void M_Aim(void)
{
    const PLAYER_DIRECTION direction =
        Player_ReadDirection(g_PlayButtons->word);
    const VEC2 step =
        Player_DirectionStep(direction, M_AIM_SPEED, M_AIM_DIAGONAL_SPEED);
    VEC3 *const pos = &m_Camera.finder_pos;
    pos->x = Math_Clamp(pos->x + step.x, -PLAYER_LIMIT_X, PLAYER_LIMIT_X);
    pos->y = Math_Clamp(pos->y + step.y, PLAYER_LIMIT_TOP, PLAYER_LIMIT_BOTTOM);
    const float width = m_Camera.charge * M_FINDER_GROWTH + M_FINDER_WIDTH;
    m_Camera.finder_size = (VEC3) { width, width * M_FINDER_ASPECT, 0.0f };

    const VEC3 screen = Player_ToScreen(*pos);
    const float half_w = m_Camera.finder_size.x / 2.0f;
    const float half_h = m_Camera.finder_size.y / 2.0f;
    const float left = screen.x - half_w;
    const float right = screen.x + half_w;
    const float top = screen.y - half_h;
    const float bottom = screen.y + half_h;
    const ANM_ID *const vms = m_Private.vms;
    M_SetOffset(vms[M_VM_BOTTOM_LEFT], (VEC3) { left, bottom, 0.0f });
    M_SetOffset(vms[M_VM_TOP_LEFT], (VEC3) { left, top, 0.0f });
    M_SetOffset(vms[M_VM_TOP_RIGHT], (VEC3) { right, top, 0.0f });
    M_SetOffset(vms[M_VM_BOTTOM_RIGHT], (VEC3) { right, bottom, 0.0f });
    ANM_VM *const center = Anm_Find(m_Private.vms[M_VM_CENTER]);
    if (center != nullptr) {
        center->scale_y = m_Camera.charge * M_CENTER_SCALE;
        center->scale_x = center->scale_y;
    }
    M_SetOffset(m_Private.vms[M_VM_CENTER], screen);
}

static void M_RemoveCorners(void)
{
    for (int32_t vm = M_VM_BOTTOM_LEFT; vm <= M_VM_CENTER; vm++) {
        Anm_Remove(&m_Private.vms[vm]);
    }
}

static void M_TakePhoto(void)
{
    M_RemoveCorners();
    BulletPool_SetClearRect(m_Camera.finder_pos, m_Camera.finder_size);
    if (!g_Session->sounds_muted) {
        Sound_PlayEffect(M_CAPTURE_SOUND);
    }
    LaserPool_SetClearRect(m_Camera.finder_pos, m_Camera.finder_size);
    m_Camera.photo = PhotoScore_Take(
        m_Camera.finder_pos, m_Camera.finder_size, g_Player->pos);
    m_Private.scored = (m_Camera.photo.flags & PHOTO_SCORE_TARGET) != 0;
    const int32_t width = (int32_t)m_Camera.finder_size.x;
    const int32_t height = (int32_t)m_Camera.finder_size.y;
    const int32_t slot = (m_Camera.photo.flags & PHOTO_SCORE_TARGET) != 0
        ? m_Camera.photos
        : PHOTO_PRINT_UNNUMBERED;
    const VEC3 center = m_Camera.finder_pos;
    PhotoPrint_Show(slot, center, width, height, &m_Camera.photo);
    if (m_Private.scored) {
        m_Camera.photos++;
    }
    m_Camera.photos_taken++;
    m_Camera.charge -= 1.0f;
    if (m_Camera.charge <= 0.0f) {
        m_Camera.charge = 0.0f;
    }
    if (m_Camera.photos >= m_Camera.photo_limit) {
        m_Camera.charge = 0.0f;
        m_Camera.state = PLAYER_CAMERA_DISABLED;
        Player_FinishPhotos();
    } else {
        m_Camera.state = PLAYER_CAMERA_CAPTURED;
    }
    GameTime_Resume();
    FrameTimer_Set(&m_Private.state_timer, 0);
    Sound_StopEffect(SOUND_EFFECT_FOCUS);
    if (!g_Session->sounds_muted) {
        Sound_PlayEffect(SOUND_EFFECT_SHUTTER);
    }
}

// Ends the charging once its charge ran out: a blank photo, and half the
// charge back.
static void M_CancelPhoto(void)
{
    M_RemoveCorners();
    memset(&m_Camera.photo, 0, sizeof(m_Camera.photo));
    const VEC3 center = m_Camera.finder_pos;
    PhotoPrint_Show(PHOTO_PRINT_UNNUMBERED, center, 0, 0, &m_Camera.photo);
    m_Camera.charge = M_START_CHARGE;
    GameTime_Resume();
    FrameTimer_Set(&m_Private.state_timer, 0);
    m_Private.scored = false;
    m_Camera.state = PLAYER_CAMERA_CAPTURED;
    Sound_StopEffect(SOUND_EFFECT_FOCUS);
}

static void M_ChargeNormally(void)
{
    const float ramp = m_Private.charge_timer.elapsed;
    const float speed = GameTime_GetSpeed();
    if (ramp < M_RAMP_FRAMES) {
        const float rate = ramp * 1.0f / M_RAMP_DIVISOR / M_RAMP_FRAMES;
        m_Camera.charge += (rate + M_BASE_RATE) * speed;
    } else {
        m_Camera.charge += M_CRUISE_RATE * speed;
    }
    if (m_Camera.charge > 1.0f) {
        m_Camera.charge = 1.0f;
    }
    FrameTimer_Tick(&m_Private.charge_timer, speed);
}

static void M_Unfocus(void)
{
    m_Private.focused = false;
    m_Private.focus_frames = 0;
    Sound_StopEffect(SOUND_EFFECT_CHARGE_0);
}

// Charges faster while photo and aim are held together. Returns false
// once the charge is full, which charges normally instead.
static bool M_ChargeFocused(void)
{
    const float speed = GameTime_GetSpeed();
    const int32_t frames = m_Private.focus_frames;
    if (frames < M_FOCUS_RAMP_FRAMES) {
        const float ramp = (float)frames * M_FOCUS_GAIN / M_RAMP_DIVISOR;
        const float rate = ramp / (float)M_FOCUS_RAMP_FRAMES;
        m_Camera.charge += (rate + M_FOCUS_BASE_RATE) * speed;
    } else {
        m_Camera.charge += M_FOCUS_CRUISE_RATE * speed;
    }
    if (m_Camera.charge > 1.0f) {
        m_Camera.charge = 1.0f;
        M_Unfocus();
        return false;
    }
    return true;
}

static void M_Charge(void)
{
    const bool photo_aim =
        M_Held(BUTTONS_MASK_photo) && M_Held(BUTTONS_MASK_aim);
    if (!m_Private.focused) {
        if (m_Camera.charge < 1.0f) {
            if (photo_aim) {
                m_Private.focus_frames++;
                if (m_Private.focus_frames >= M_FOCUS_DELAY) {
                    m_Private.focused = true;
                    if (!g_Session->sounds_muted) {
                        Sound_PlayEffect(SOUND_EFFECT_CHARGE_0);
                    }
                    FrameTimer_Reset(&m_Private.charge_timer);
                    if (M_ChargeFocused()) {
                        return;
                    }
                    M_ChargeNormally();
                    return;
                }
            } else {
                m_Private.focus_frames = 0;
            }
        }
        if (!M_Held(BUTTONS_MASK_aim)) {
            m_Private.aim_released_frames++;
        } else {
            m_Private.aim_released_frames = 0;
        }
        M_ChargeNormally();
        return;
    }
    if (g_Session->sounds_muted) {
        Sound_StopEffect(SOUND_EFFECT_CHARGE_0);
    }
    const FRAME_TIMER *const age = &m_Private.age;
    const bool even_frame =
        age->current != age->previous && age->current % 2 == 0;
    if (m_Private.focus_frames > M_FOCUS_PARTICLE_FRAMES || even_frame) {
        const VEC3 at = Player_ToScreen(g_Player->pos);
        Anm_SpawnAt(PLAYER_EFFECT_ANM_SLOT, M_SCRIPT_FOCUS_PARTICLE, at);
    }
    m_Private.focus_frames++;
    m_Private.aim_released_frames = 0;
    if (!photo_aim) {
        M_Unfocus();
        M_ChargeNormally();
        return;
    }
    if (!M_ChargeFocused()) {
        M_ChargeNormally();
    }
}

static float M_Distance2D(const VEC3 a, const VEC3 b)
{
    return sqrtf((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y));
}

// Sets how far from Aya the viewfinder tracks the target.
static void M_UpdateTargetRadius(const VEC3 aya)
{
    float *const radius = &m_Private.tracking_radius;
    if (g_Player->aim == PLAYER_AIM_SLOW) {
        *radius = M_TARGET_RADIUS;
    } else if (g_Player->aim == PLAYER_AIM_ON) {
        const float to_finder = M_Distance2D(aya, m_Camera.finder_pos);
        const float to_target = M_Distance2D(m_Private.target, aya);
        if (to_finder < M_TARGET_RADIUS) {
            *radius = M_TARGET_RADIUS;
        } else if (to_finder < to_target) {
            *radius = to_finder + M_TARGET_RADIUS_LEAD;
        } else if (to_finder > to_target) {
            *radius = to_finder - M_TARGET_RADIUS_LEAD;
        }
        if (*radius >= M_TARGET_RADIUS_MAX) {
            *radius = M_TARGET_RADIUS_MAX;
        }
    } else if (*radius >= M_TARGET_RADIUS_IN) {
        *radius -= 1.0f;
    } else if (*radius >= M_TARGET_RADIUS_OUT) {
        *radius += 1.0f;
    }
}

// Returns the goal of the viewfinder toward the target.
static VEC3 M_TargetGoal(const VEC3 aya)
{
    M_UpdateTargetRadius(aya);
    const float radius = m_Private.tracking_radius;
    VEC3 offset;
    if (g_Player->aim != PLAYER_AIM_OFF) {
        const VEC3 toward = Vec3_Sub(m_Private.target, aya);
        offset = Vec3_Scale(Sse_Vec3Normalize(toward), radius);
    } else {
        const VEC3 moved = Vec3_Sub(aya, m_Private.tracking_origin);
        float angle;
        if (moved.y * moved.y + moved.x * moved.x < M_STILL_SQUARED) {
            const VEC3 toward = Vec3_Sub(m_Private.target, aya);
            angle = toward.x == 0.0f && toward.y == 0.0f
                ? MATH_HALF_PI
                : X87_Atan2(toward.y, toward.x);
        } else {
            angle = X87_Atan2(moved.y, moved.x);
        }
        const float turn =
            Angle_AddNormalizeWide(angle - m_Private.tracking_angle, 0.0f);
        m_Private.tracking_angle += turn * M_TARGET_TURN;
        offset = (VEC3) { 0 };
        X87_SinCosScale(m_Private.tracking_angle, radius, &offset.x, &offset.y);
    }
    m_Private.tracking_origin = aya;
    return Vec3_Add(aya, offset);
}

// Follows Aya, ahead of her or around her toward the target, or on her
// while the charge is focused.
static void M_Track(void)
{
    const VEC3 aya = g_Player->pos;
    VEC3 goal = aya;
    if (!m_Private.focused) {
        if (m_Private.has_target) {
            goal = M_TargetGoal(aya);
        } else {
            goal.y -= M_NO_TARGET_LEAD;
        }
    }
    m_Camera.finder_pos = M_Ease(m_Camera.finder_pos, goal);
    if (!m_Private.focused && g_Player->aim != PLAYER_AIM_OFF) {
        const float dx = m_Camera.finder_pos.x - aya.x;
        const float dy = m_Camera.finder_pos.y - aya.y;
        m_Private.tracking_angle = X87_Atan2(dy, dx);
    }
    VEC3 *const pos = &m_Camera.finder_pos;
    pos->x = Math_Clamp(pos->x, -M_TRACKING_LIMIT_X, M_TRACKING_LIMIT_X);
    pos->y = Math_Clamp(pos->y, M_TRACKING_TOP, M_TRACKING_BOTTOM);
}

static void M_ShowFullCharge(void)
{
    if (m_Private.charge_ui != M_CHARGE_UI_FULL) {
        if (!g_Session->sounds_muted) {
            Sound_PlayEffect(SOUND_EFFECT_CHARGE_1);
        }
        Anm_Remove(&m_Private.vms[M_VM_BELOW_FULL_CHARGE]);
        if (m_Private.vms[M_VM_FULL_CHARGE] == 0) {
            m_Private.vms[M_VM_FULL_CHARGE] =
                Anm_Spawn(PHOTO_PRINT_ANM_SLOT, M_SCRIPT_FULL_CHARGE);
        }
        Anm_Interrupt(m_Private.vms[M_VM_FRAME], M_INTERRUPT_FULL_CHARGE);
        Anm_Interrupt(
            m_Private.vms[M_VM_FRAME_SHADOW], M_INTERRUPT_FULL_CHARGE);
        m_Private.charge_ui = M_CHARGE_UI_FULL;
        M_InterruptGlyphs(M_INTERRUPT_FULL_CHARGE);
    }
    m_Camera.finder_size =
        (VEC3) { M_FULL_FINDER_WIDTH, M_FULL_FINDER_HEIGHT, 0.0f };
    const VEC3 pos = m_Camera.finder_pos;
    const bool target = PhotoScore_CountTargets(pos, m_Camera.finder_size) != 0;
    M_SetColor(m_Private.vms[M_VM_FRAME], target ? M_RED : M_WHITE);
}

static void M_ShowBelowFullCharge(void)
{
    if (m_Private.charge_ui == M_CHARGE_UI_BELOW_FULL) {
        return;
    }
    Anm_Remove(&m_Private.vms[M_VM_FULL_CHARGE]);
    if (m_Private.vms[M_VM_BELOW_FULL_CHARGE] == 0) {
        m_Private.vms[M_VM_BELOW_FULL_CHARGE] =
            Anm_Spawn(PHOTO_PRINT_ANM_SLOT, M_SCRIPT_BELOW_FULL_CHARGE);
    }
    const int16_t interrupt = M_INTERRUPT_BELOW_FULL_CHARGE;
    Anm_Interrupt(m_Private.vms[M_VM_FRAME], interrupt);
    Anm_Interrupt(m_Private.vms[M_VM_FRAME_SHADOW], interrupt);
    m_Private.charge_ui = M_CHARGE_UI_BELOW_FULL;
    M_InterruptGlyphs(interrupt);
    M_SetColor(m_Private.vms[M_VM_FRAME], M_WHITE);
}

// Turns Aya toward the viewfinder, shows whether a target is in it and
// slows the game by the charge left.
static void M_Charging(void)
{
    const VEC3 aya = g_Player->pos;
    const float dx = m_Camera.finder_pos.x - aya.x;
    const float dy = m_Camera.finder_pos.y - aya.y;
    float angle = MATH_HALF_PI;
    if (dy != 0.0f || dx != 0.0f) {
        angle = X87_Atan2(dy, dx);
    }
    const float sector_angle = MATH_PI / 4.0f;
    angle += sector_angle / 2.0f;
    if (angle < 0.0f) {
        angle += 2.0f * MATH_PI;
    }
    Player_ShowCameraAim((int32_t)(angle / sector_angle));

    const VEC3 pos = m_Camera.finder_pos;
    if (PhotoScore_CountTargets(pos, m_Camera.finder_size) != 0) {
        if (!m_Private.target_sound_played) {
            if (!g_Session->sounds_muted) {
                Sound_PlayEffect(SOUND_EFFECT_FOCUS_IN);
            }
            m_Private.target_sound_played = true;
        }
        if (!m_Private.target_shown) {
            M_SetColor(m_Private.vms[M_VM_FRAME], M_RED);
            for (int32_t vm = M_VM_BOTTOM_LEFT; vm <= M_VM_CENTER; vm++) {
                Anm_Interrupt(m_Private.vms[vm], M_INTERRUPT_TARGET_ACQUIRED);
            }
            m_Private.target_shown = true;
        }
    } else {
        m_Private.target_sound_played = false;
        if (m_Private.target_shown) {
            M_SetColor(m_Private.vms[M_VM_FRAME], M_WHITE);
            for (int32_t vm = M_VM_BOTTOM_LEFT; vm <= M_VM_CENTER; vm++) {
                Anm_Interrupt(m_Private.vms[vm], M_INTERRUPT_TARGET_LOST);
            }
            m_Private.target_shown = false;
        }
    }

    Stage_SetPhotoArea(
        PHOTO_PRINT_ANM_SLOT, m_Camera.finder_pos, m_Camera.finder_size);
    if (m_Camera.charge >= M_SLOW_CHARGE) {
        GameTime_SlowDown(M_SLOW_SPEED);
        Stage_SetPhotoColor(M_SLOW_COLOR);
    } else {
        const float rate = (M_SLOW_CHARGE - m_Camera.charge) / M_SLOW_CHARGE;
        GameTime_SlowDown(rate * (1.0f - M_SLOW_SPEED) + M_SLOW_SPEED);
        const uint32_t tint =
            (uint32_t)(uint8_t)X87_Ftol(M_SLOW_TINT_RANGE * rate)
            + M_SLOW_TINT_BASE;
        Stage_SetPhotoColor(
            M_SLOW_TINT_ALPHA << 24 | tint << 16 | tint << 8 | tint);
    }
}

// Charges, shows the charge once the camera is ready and starts charging
// a photo when photo is held at full charge. Returns whether it started.
static bool M_ChargeAndAim(void)
{
    M_Charge();
    if (m_Private.age.current >= M_READY_FRAMES) {
        if (m_Camera.charge >= 1.0f) {
            M_ShowFullCharge();
        } else {
            M_ShowBelowFullCharge();
        }
    }
    const bool photo = M_Held(BUTTONS_MASK_photo);
    const bool aim = M_Held(BUTTONS_MASK_aim);
    if (M_Pressed(BUTTONS_MASK_photo)) {
        m_Private.capture_requested = true;
    } else if (!photo) {
        m_Private.capture_requested = false;
    } else if (aim) {
        m_Private.capture_requested = true;
    }
    const bool released_aim =
        m_Private.aim_released_frames > M_AIM_RELEASE_FRAMES
        || M_Pressed(BUTTONS_MASK_photo);
    if (m_Private.focused || m_Camera.charge < 1.0f || !photo || aim
        || !m_Private.capture_requested || !released_aim) {
        return false;
    }
    M_BeginCharging();
    m_Private.target_shown = true;
    return true;
}

static void M_Captured(void)
{
    const FRAME_TIMER *const timer = &m_Private.state_timer;
    if (timer->current != timer->previous
        && timer->current == M_VERDICT_FRAME) {
        const PLAYER_DIRECTION direction = g_Player->direction;
        if (direction == PLAYER_DIRECTION_NONE
            || direction == PLAYER_DIRECTION_UP
            || direction == PLAYER_DIRECTION_DOWN) {
            Player_ShowIdle();
        }
        const float x = m_Camera.finder_pos.x;
        const VEC3 at = Player_ToScreen(g_Player->pos);
        if (m_Private.scored) {
            Sound_PlayEffectAt(SOUND_EFFECT_CARD_GET, x);
            Anm_SpawnAt(PHOTO_PRINT_ANM_SLOT, M_SCRIPT_ACCEPTED, at);
        } else {
            Sound_PlayEffectAt(SOUND_EFFECT_INVALID, x);
            Anm_SpawnAt(PHOTO_PRINT_ANM_SLOT, M_SCRIPT_REJECTED, at);
        }
    }
    if (timer->current >= M_CAPTURED_FRAMES) {
        m_Camera.state = PLAYER_CAMERA_RECOVERING;
        FrameTimer_Reset(&m_Private.state_timer);
    }
}

static void M_Disabled(void)
{
    m_Camera.charge = 0.0f;
    if (m_Private.vms[M_VM_FRAME] != 0) {
        Anm_Interrupt(m_Private.vms[M_VM_FRAME], M_INTERRUPT_DISMISS);
        Anm_Interrupt(m_Private.vms[M_VM_FRAME_SHADOW], M_INTERRUPT_DISMISS);
        m_Private.vms[M_VM_FRAME] = 0;
        m_Private.vms[M_VM_FRAME_SHADOW] = 0;
    }
}

// Places the frame, its markers and the glyphs on the viewfinder, sets
// the glyphs to the charge in percent and steps them.
static void M_Place(void)
{
    const VEC3 screen = Player_ToScreen(m_Camera.finder_pos);
    M_SetOffset(m_Private.vms[M_VM_FRAME], screen);
    M_SetOffset(m_Private.vms[M_VM_FRAME_SHADOW], screen);
    M_SetOffset(m_Private.vms[M_VM_FULL_CHARGE], screen);
    M_SetOffset(m_Private.vms[M_VM_BELOW_FULL_CHARGE], screen);
    if (PhotoPrint_IsCaptureFrame()) {
        Anm_Interrupt(m_Private.vms[M_VM_FRAME], M_INTERRUPT_SHUTTER);
        Anm_Interrupt(m_Private.vms[M_VM_FRAME_SHADOW], M_INTERRUPT_SHUTTER);
        Anm_Interrupt(m_Private.vms[M_VM_FULL_CHARGE], M_INTERRUPT_SHUTTER);
        Anm_Interrupt(
            m_Private.vms[M_VM_BELOW_FULL_CHARGE], M_INTERRUPT_SHUTTER);
    }
    ANM_VM *const glyphs = m_Private.glyphs;
    for (int32_t i = 0; i < M_GLYPH_COUNT; i++) {
        glyphs[i].pos_offset = screen;
    }
    const int32_t percent = (int32_t)(m_Camera.charge * 100.0f);
    // The glyphs' script sets visible, so leading zeros hide through shown.
    glyphs[0].shown = percent / 100 != 0;
    if (glyphs[0].shown) {
        Anm_SetSprite(&glyphs[0], percent / 100 + M_SPRITE_DIGIT_0);
    }
    glyphs[1].shown = percent / 10 != 0;
    if (glyphs[1].shown) {
        Anm_SetSprite(&glyphs[1], percent / 10 % 10 + M_SPRITE_DIGIT_0);
    }
    Anm_SetSprite(&glyphs[2], percent % 10 + M_SPRITE_DIGIT_0);
    glyphs[2].shown = true;
    glyphs[3].shown = true;
    for (int32_t i = 0; i < M_GLYPH_COUNT; i++) {
        Anm_Step(&glyphs[i]);
    }
}

void PlayerCamera_Update(void)
{
    bool aiming = false;
    switch (m_Camera.state) {
    case PLAYER_CAMERA_TRACKING:
        M_Track();
        aiming = M_ChargeAndAim();
        break;
    case PLAYER_CAMERA_CHARGING:
        M_Aim();
        if (!M_Held(BUTTONS_MASK_photo)) {
            M_TakePhoto();
            break;
        }
        if (m_Private.state_timer.current >= M_DRAIN_DELAY) {
            m_Camera.charge -= 1.0f / M_DRAIN_FRAMES;
        }
        if (m_Camera.charge <= 0.0f) {
            M_CancelPhoto();
            break;
        }
        if (g_Session->sounds_muted) {
            Sound_StopEffect(SOUND_EFFECT_FOCUS);
        }
        aiming = true;
        break;
    case PLAYER_CAMERA_CAPTURED:
        M_Captured();
        break;
    case PLAYER_CAMERA_RECOVERING:
        if (m_Private.state_timer.current >= M_RECOVERY_FRAMES) {
            m_Camera.state = PLAYER_CAMERA_TRACKING;
        }
        aiming = M_ChargeAndAim();
        break;
    case PLAYER_CAMERA_DISABLED:
        M_Disabled();
        break;
    }
    if (aiming) {
        M_Charging();
    }
    M_Place();
    const float speed = GameTime_GetSpeed();
    FrameTimer_Tick(&m_Private.state_timer, speed);
    FrameTimer_Tick(&m_Private.age, speed);
}

// Draws the glyphs and hides the viewfinder's sprites while the shutter
// is open.
static CHAIN_STATUS M_Draw(void *const arg)
{
    const bool open = g_PhotoPrint->shutter == PHOTO_PRINT_SHUTTER_OPEN;
    if (!open) {
        for (int32_t i = 0; i < M_GLYPH_COUNT; i++) {
            Anm_DrawSprite(&m_Private.glyphs[i], Render_GetDraw());
        }
    }
    for (int32_t i = 0; i <= M_VM_CENTER; i++) {
        ANM_VM *const vm = Anm_Find(m_Private.vms[i]);
        if (vm != nullptr) {
            vm->visible = !open;
        }
    }
    return CHAIN_CONTINUE;
}

RESULT PlayerCamera_Register(void)
{
    memset(&m_Camera, 0, sizeof(m_Camera));
    memset(&m_Private, 0, sizeof(m_Private));
    m_Private.vms[M_VM_FRAME] = Anm_Spawn(PHOTO_PRINT_ANM_SLOT, M_SCRIPT_FRAME);
    m_Private.vms[M_VM_FRAME_SHADOW] =
        Anm_Spawn(PHOTO_PRINT_ANM_SLOT, M_SCRIPT_FRAME_SHADOW);
    m_Camera.finder_pos = (VEC3) { 0.0f, PLAYER_START_Y, 0.0f };
    m_Camera.charge = M_START_CHARGE;
    m_Private.charge_ui = M_CHARGE_UI_NONE;
    m_Private.capture_requested = true;
    m_Private.tracking_radius = M_TARGET_RADIUS;
    M_StartGlyph(0, M_SPRITE_DIGIT_0 + 1);
    M_StartGlyph(1, M_SPRITE_DIGIT_0);
    M_StartGlyph(2, M_SPRITE_DIGIT_0);
    M_StartGlyph(3, M_SPRITE_PERCENT);
    m_Private.tracking_angle = -MATH_HALF_PI;
    FrameTimer_Reset(&m_Private.state_timer);
    FrameTimer_Reset(&m_Private.charge_timer);
    FrameTimer_Reset(&m_Private.age);
    Chain_InitElem(&m_DrawElem, M_Draw, nullptr);
    return Chain_AddDraw(&m_DrawElem, M_DRAW_PRIORITY);
}

void PlayerCamera_Remove(void)
{
    Chain_Remove(&m_DrawElem);
    Anm_RemoveFile(PHOTO_PRINT_ANM_SLOT);
    memset(&m_Camera, 0, sizeof(m_Camera));
    memset(&m_Private, 0, sizeof(m_Private));
    GameTime_Resume();
}

void PlayerCamera_RequestCapture(void)
{
    m_Private.capture_requested = true;
}

void PlayerCamera_CollectItem(void)
{
    if (m_Private.scored) {
        // Each step rounds to a float, as the x87 does at 24-bit
        // precision.
        const float per_photo =
            (float)m_Camera.photos * M_ITEM_CHARGE_PER_PHOTO;
        m_Camera.charge += per_photo + M_ITEM_CHARGE;
    } else {
        m_Camera.charge += M_ITEM_CHARGE_UNSCORED;
    }
    if (m_Camera.charge > 1.0f) {
        m_Camera.charge = 1.0f;
    }
}

void PlayerCamera_SetPhotoLimit(const int32_t limit)
{
    m_Camera.photo_limit = limit;
    PhotoPrint_SetAlbumSize(limit);
}

void PlayerCamera_SetTarget(const VEC3 *const pos)
{
    m_Private.has_target = pos != nullptr;
    m_Private.target = pos != nullptr ? *pos : (VEC3) { 0 };
}

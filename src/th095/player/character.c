#include "th095/player/character.h"

#include "th095/anm.h"
#include "th095/buttons.h"
#include "th095/frame_timer.h"
#include "th095/game_time.h"
#include "th095/player/camera.h"
#include "th095/render.h"
#include "th095/session.h"
#include "th095/sound.h"

#include "core/host.h"
#include "core/io/reader.h"
#include "core/math/common.h"
#include "core/math/x87.h"
#include "core/vfs.h"
#include "stg/chain.h"

#include <math.h>
#include <string.h>

#define M_CALC_PRIORITY 11
#define M_DRAW_PRIORITY 11

#define M_SHT_HITBOX_OFFSET 0x04
#define M_SHT_ITEM_BOX_OFFSET 0x10
#define M_SHT_SPEED_OFFSET 0x14
#define M_SHT_SIZE 0x1c

// player.anm's scripts.
#define M_SCRIPT_IDLE 0
#define M_SCRIPT_MOVE_LEFT 1
#define M_SCRIPT_RETURN_FROM_LEFT 2
#define M_SCRIPT_MOVE_RIGHT 3
#define M_SCRIPT_RETURN_FROM_RIGHT 4
#define M_SCRIPT_CAMERA_AIM 5
#define M_SPRITE_CAMERA_AIM 0x18 // toward +x; seven more follow

// bullet.anm's scripts.
#define M_SCRIPT_AIM_MARKER 0x11f
#define M_SCRIPT_DEATH 0x121
#define M_SCRIPT_DEATH_PARTICLE 0x122
#define M_AIM_MARKER_RELEASE 1 // the interrupt that ends the aim marker

#define M_ENTRY_START_Y 480.0f
#define M_ENTRY_DISTANCE 80.0f
#define M_ENTRY_FRAMES 60
#define M_DYING_FRAMES 30
#define M_DYING_SPEED 0.5f
#define M_DEATH_PARTICLES 32
#define M_HITBOX_HALF_DEPTH 5.0f
#define M_AIM_SLOW_RATE 0.22f
// The play area's top middle on the screen: x is added in two steps,
// so a point a hair left of the middle rounds onto it.
#define M_SCREEN_X_1 128.0f
#define M_SCREEN_X_2 192.0f
#define M_SCREEN_Y 16.0f

// Holds a box as its corners.
typedef struct {
    VEC3 min;
    VEC3 max;
} M_BOX;

static PLAYER m_Player;
// The box that enemy bullets test, pos +- hitbox_size; it stays where it
// was while Aya enters.
static M_BOX m_Hitbox;
// The horizontal step of the last frame, at full speed.
static float m_SpeedX;
static CHAIN_ELEM m_CalcElem;
static CHAIN_ELEM m_DrawElem;
static PLAYER_PHOTOS_DONE_FN m_PhotosDone;

const PLAYER *const g_Player = &m_Player;

VEC3 Player_ToScreen(const VEC3 pos)
{
    const float x = pos.x + M_SCREEN_X_1;
    return (VEC3) { x + M_SCREEN_X_2, pos.y + M_SCREEN_Y, pos.z };
}

void Player_SetMoveScale(const float scale)
{
    m_Player.move_scale = scale;
}

// Spawns script of bullet.anm and then places it at pos, after its first
// frame.
static ANM_ID M_SpawnEffect(const int32_t script, const VEC3 pos)
{
    const ANM_ID id = Anm_Spawn(PLAYER_EFFECT_ANM_SLOT, script);
    ANM_VM *const vm = Anm_Find(id);
    if (vm != nullptr) {
        vm->pos_offset = pos;
    }
    return id;
}

RESULT Player_Load(void)
{
    MUST(Anm_LoadCached(PLAYER_ANM_SLOT, "player.anm"));
    MUST(Anm_LoadCached(PLAYER_EFFECT_ANM_SLOT, "bullet.anm"));
    READER reader;
    MUST(
        Vfs_Open(Host_GetFiles(), "player.sht", VFS_IN_MEMORY, &reader),
        "player.sht");
    Reader_Seek(&reader, M_SHT_HITBOX_OFFSET);
    const float hitbox = Reader_ReadF32(&reader);
    Reader_Seek(&reader, M_SHT_ITEM_BOX_OFFSET);
    const float item_box = Reader_ReadF32(&reader);
    Reader_Seek(&reader, M_SHT_SPEED_OFFSET);
    const float unfocused = Reader_ReadF32(&reader);
    const float focused = Reader_ReadF32(&reader);
    const bool failed = Reader_Failed(&reader);
    Reader_Close(&reader);
    FAIL_IF(failed, "player.sht is shorter than %d bytes", M_SHT_SIZE);
    const float diagonal = (float)sin(MATH_QUARTER_PI);
    m_Player.speed.unfocused = unfocused;
    m_Player.speed.focused = focused;
    m_Player.speed.diagonal = diagonal * unfocused;
    m_Player.speed.diagonal_focused = diagonal * focused;
    m_Player.hitbox_size =
        (VEC3) { hitbox / 2.0f, hitbox / 2.0f, M_HITBOX_HALF_DEPTH };
    m_Player.item_box_size =
        (VEC3) { item_box / 2.0f, item_box / 2.0f, M_HITBOX_HALF_DEPTH };
    return OK;
}

PLAYER_DIRECTION Player_ReadDirection(const uint16_t word)
{
    const uint16_t up_left = BUTTONS_MASK_up | BUTTONS_MASK_left;
    const uint16_t down_left = BUTTONS_MASK_down | BUTTONS_MASK_left;
    const uint16_t up_right = BUTTONS_MASK_up | BUTTONS_MASK_right;
    const uint16_t down_right = BUTTONS_MASK_down | BUTTONS_MASK_right;
    if ((word & up_left) == up_left) {
        return PLAYER_DIRECTION_UP_LEFT;
    }
    if ((word & down_left) == down_left) {
        return PLAYER_DIRECTION_DOWN_LEFT;
    }
    if ((word & up_right) == up_right) {
        return PLAYER_DIRECTION_UP_RIGHT;
    }
    if ((word & down_right) == down_right) {
        return PLAYER_DIRECTION_DOWN_RIGHT;
    }
    if ((word & BUTTONS_MASK_down) != 0) {
        return PLAYER_DIRECTION_DOWN;
    }
    if ((word & BUTTONS_MASK_up) != 0) {
        return PLAYER_DIRECTION_UP;
    }
    if ((word & BUTTONS_MASK_left) != 0) {
        return PLAYER_DIRECTION_LEFT;
    }
    if ((word & BUTTONS_MASK_right) != 0) {
        return PLAYER_DIRECTION_RIGHT;
    }
    return PLAYER_DIRECTION_NONE;
}

VEC2 Player_DirectionStep(
    const PLAYER_DIRECTION direction, const float axis, const float diagonal)
{
    switch (direction) {
    case PLAYER_DIRECTION_RIGHT:
        return (VEC2) { axis, 0.0f };
    case PLAYER_DIRECTION_LEFT:
        return (VEC2) { -axis, 0.0f };
    case PLAYER_DIRECTION_UP:
        return (VEC2) { 0.0f, -axis };
    case PLAYER_DIRECTION_DOWN:
        return (VEC2) { 0.0f, axis };
    case PLAYER_DIRECTION_UP_LEFT:
        return (VEC2) { -diagonal, -diagonal };
    case PLAYER_DIRECTION_DOWN_LEFT:
        return (VEC2) { -diagonal, diagonal };
    case PLAYER_DIRECTION_UP_RIGHT:
        return (VEC2) { diagonal, -diagonal };
    case PLAYER_DIRECTION_DOWN_RIGHT:
        return (VEC2) { diagonal, diagonal };
    default:
        return (VEC2) {};
    }
}

// Starts the script of a turn as the horizontal step changes sign.
static void M_Turn(const float speed_x)
{
    const float last = m_SpeedX;
    int32_t script = -1;
    if (speed_x < 0.0f && last >= 0.0f) {
        script = M_SCRIPT_MOVE_LEFT;
    } else if (speed_x == 0.0f && last < 0.0f) {
        script = M_SCRIPT_RETURN_FROM_LEFT;
    }
    if (script >= 0) {
        Anm_StartScript(&m_Player.vm, PLAYER_ANM_SLOT, script);
    }
    script = -1;
    if (speed_x > 0.0f && last <= 0.0f) {
        script = M_SCRIPT_MOVE_RIGHT;
    } else if (speed_x == 0.0f && last > 0.0f) {
        script = M_SCRIPT_RETURN_FROM_RIGHT;
    }
    if (script >= 0) {
        Anm_StartScript(&m_Player.vm, PLAYER_ANM_SLOT, script);
    }
}

static void M_Move(void)
{
    const uint16_t word = g_PlayButtons->word;
    // The arrows aim the viewfinder instead while the camera charges.
    const bool charging = g_PlayerCamera->state == PLAYER_CAMERA_CHARGING;
    m_Player.direction =
        charging ? PLAYER_DIRECTION_NONE : Player_ReadDirection(word);
    float axis_speed = m_Player.speed.unfocused;
    float diagonal_speed = m_Player.speed.diagonal;
    if ((word & BUTTONS_MASK_aim) != 0) {
        m_Player.aim = PLAYER_AIM_ON;
        if (m_Player.aim_vm == 0) {
            m_Player.aim_vm =
                Anm_Spawn(PLAYER_EFFECT_ANM_SLOT, M_SCRIPT_AIM_MARKER);
        }
        axis_speed = m_Player.speed.focused;
        diagonal_speed = m_Player.speed.diagonal_focused;
    } else {
        m_Player.aim = PLAYER_AIM_OFF;
        if (m_Player.aim_vm != 0) {
            Anm_Interrupt(m_Player.aim_vm, M_AIM_MARKER_RELEASE);
            m_Player.aim_vm = 0;
        }
    }
    VEC2 step =
        Player_DirectionStep(m_Player.direction, axis_speed, diagonal_speed);
    if (m_Player.aim != PLAYER_AIM_OFF && (word & BUTTONS_MASK_photo) != 0) {
        step.x *= M_AIM_SLOW_RATE;
        step.y *= M_AIM_SLOW_RATE;
        m_Player.aim = PLAYER_AIM_SLOW;
    }
    step.x *= m_Player.move_scale;
    step.y *= m_Player.move_scale;
    M_Turn(step.x);
    m_SpeedX = step.x;

    const float speed = GameTime_GetSpeed();
    VEC3 pos = m_Player.pos;
    pos.x += step.x * speed;
    pos.y += step.y * speed;
    // Positions keep hundredths, rounded down.
    pos.x = floorf(pos.x * 100.0f) / 100.0f;
    pos.y = floorf(pos.y * 100.0f) / 100.0f;
    pos.x = Math_Clamp(pos.x, -PLAYER_LIMIT_X, PLAYER_LIMIT_X);
    pos.y = Math_Clamp(pos.y, PLAYER_LIMIT_TOP, PLAYER_LIMIT_BOTTOM);
    m_Player.pos = pos;
    m_Hitbox.min = Vec3_Sub(pos, m_Player.hitbox_size);
    m_Hitbox.max = Vec3_Add(pos, m_Player.hitbox_size);

    ANM_VM *const marker = Anm_Find(m_Player.aim_vm);
    if (marker != nullptr) {
        marker->pos_offset = Player_ToScreen(pos);
    }
}

// Raises Aya along her entry. Returns true once it has ended, which
// starts her alive.
static bool M_Enter(void)
{
    const float rise = -M_ENTRY_DISTANCE * m_Player.state_timer.elapsed;
    m_Player.pos.y = rise / (float)M_ENTRY_FRAMES + M_ENTRY_START_Y;
    if (m_Player.state_timer.current < M_ENTRY_FRAMES) {
        return false;
    }
    m_Player.state = PLAYER_ALIVE;
    FrameTimer_Reset(&m_Player.state_timer);
    return true;
}

static CHAIN_STATUS M_Update(void *const arg)
{
    if (Anm_IsPhotoHeld()) {
        return CHAIN_CONTINUE;
    }
    if (Anm_IsPhotoTransition()) {
        if ((g_PlayButtons->pressed & BUTTONS_MASK_photo) != 0) {
            PlayerCamera_RequestCapture();
        }
        return CHAIN_CONTINUE;
    }
    switch (m_Player.state) {
    case PLAYER_ENTERING:
        if (!M_Enter()) {
            break;
        }
        [[fallthrough]];
    case PLAYER_ALIVE:
        M_Move();
        PlayerCamera_Update();
        break;
    case PLAYER_DYING:
        if (m_Player.state_timer.current >= M_DYING_FRAMES) {
            m_Player.failed = true;
            GameTime_Resume();
        }
        break;
    case PLAYER_PHOTOS_DONE:
        if (m_PhotosDone != nullptr) {
            m_PhotosDone(m_Player.state_timer.current);
        }
        break;
    }
    m_Player.move_scale = 1.0f;
    Anm_Step(&m_Player.vm);
    FrameTimer_Tick(&m_Player.state_timer, GameTime_GetSpeed());
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_Draw(void *const arg)
{
    if (m_Player.state != PLAYER_DYING) {
        m_Player.vm.pos_offset = Player_ToScreen(m_Player.pos);
        Anm_DrawSprite(&m_Player.vm, Render_GetDraw());
    }
    return CHAIN_CONTINUE;
}

RESULT Player_Register(const PLAYER_PHOTOS_DONE_FN photos_done)
{
    m_PhotosDone = photos_done;
    m_Player.state = PLAYER_ENTERING;
    m_Player.pos = (VEC3) { 0.0f, PLAYER_START_Y, 0.0f };
    m_SpeedX = 0.0f;
    m_Player.direction = PLAYER_DIRECTION_NONE;
    m_Player.aim = PLAYER_AIM_OFF;
    m_Player.move_scale = 1.0f;
    memset(&m_Hitbox, 0, sizeof(m_Hitbox));
    m_Player.aim_vm = 0;
    m_Player.failed = false;
    FrameTimer_Reset(&m_Player.state_timer);
    Anm_StartScript(&m_Player.vm, PLAYER_ANM_SLOT, M_SCRIPT_IDLE);
    Chain_InitElem(&m_CalcElem, M_Update, nullptr);
    MUST(Chain_AddCalc(&m_CalcElem, M_CALC_PRIORITY));
    Chain_InitElem(&m_DrawElem, M_Draw, nullptr);
    return Chain_AddDraw(&m_DrawElem, M_DRAW_PRIORITY);
}

void Player_Remove(void)
{
    Chain_Remove(&m_CalcElem);
    Chain_Remove(&m_DrawElem);
    Anm_Remove(&m_Player.aim_vm);
    Anm_RemoveFile(PLAYER_ANM_SLOT);
    Anm_RemoveFile(PLAYER_EFFECT_ANM_SLOT);
    memset(&m_Player, 0, sizeof(m_Player));
    memset(&m_Hitbox, 0, sizeof(m_Hitbox));
    m_SpeedX = 0.0f;
}

static void M_Die(void)
{
    m_Player.state = PLAYER_DYING;
    const VEC3 pos = Player_ToScreen(m_Player.pos);
    M_SpawnEffect(M_SCRIPT_DEATH, pos);
    for (int32_t i = 0; i < M_DEATH_PARTICLES; i++) {
        M_SpawnEffect(M_SCRIPT_DEATH_PARTICLE, pos);
    }
    FrameTimer_Reset(&m_Player.state_timer);
    if (!g_Session->sounds_muted) {
        Sound_PlayEffect(SOUND_EFFECT_PLAYER_DEATH);
    }
    GameTime_SlowDown(M_DYING_SPEED);
}

bool Player_HitIfTouching(const VEC3 pos, const VEC3 size)
{
    const M_BOX *const hitbox = &m_Hitbox;
    const float min_x = pos.x - size.x / 2.0f;
    const float min_y = pos.y - size.y / 2.0f;
    const float max_x = size.x / 2.0f + pos.x;
    const float max_y = size.y / 2.0f + pos.y;
    if (hitbox->min.x > max_x || hitbox->min.y > max_y || hitbox->max.x < min_x
        || hitbox->max.y < min_y) {
        return false;
    }
    if (m_Player.state == PLAYER_DYING
        || m_Player.state == PLAYER_PHOTOS_DONE) {
        return false;
    }
    M_Die();
    return true;
}

bool Player_HitIfOnLaser(
    const VEC3 origin, const float angle, const float width, const float length)
{
    const VEC3 offset = Vec3_Sub(m_Player.pos, origin);
    const float sine = X87_Sin(-angle);
    const float cosine = X87_Cos(-angle);
    // Rounds each sum once, as the x87 keeps the products.
    const VEC3 turned = {
        (float)((double)offset.x * cosine - (double)offset.y * sine),
        (float)((double)offset.y * cosine + (double)offset.x * sine),
        0.0f,
    };
    const VEC3 min = Vec3_Sub(turned, m_Player.hitbox_size);
    const VEC3 max = Vec3_Add(turned, m_Player.hitbox_size);
    if (min.x > length || width / 2.0f < min.y || max.x < 0.0f
        || max.y < -width / 2.0f) {
        return false;
    }
    if (m_Player.state == PLAYER_DYING
        || m_Player.state == PLAYER_PHOTOS_DONE) {
        return false;
    }
    M_Die();
    return true;
}

float Player_AngleFrom(const VEC3 pos)
{
    const float dx = m_Player.pos.x - pos.x;
    const float dy = m_Player.pos.y - pos.y;
    if (dy == 0.0f && dx == 0.0f) {
        return MATH_HALF_PI;
    }
    return X87_Atan2(dy, dx);
}

void Player_ShowCameraAim(const int32_t sector)
{
    Anm_StartScript(&m_Player.vm, PLAYER_ANM_SLOT, M_SCRIPT_CAMERA_AIM);
    Anm_SetSprite(&m_Player.vm, M_SPRITE_CAMERA_AIM + sector);
}

void Player_ShowIdle(void)
{
    Anm_StartScript(&m_Player.vm, PLAYER_ANM_SLOT, M_SCRIPT_IDLE);
}

void Player_FinishPhotos(void)
{
    m_Player.state = PLAYER_PHOTOS_DONE;
    FrameTimer_Reset(&m_Player.state_timer);
}

void Player_Fail(void)
{
    m_Player.failed = true;
}

#include "th11/bullet_pool.h"

#include "th11/anm.h"
#include "th11/chain.h"
#include "th11/game_time.h"
#include "th11/item_pool.h"
#include "th11/playfield.h"
#include "th11/random.h"
#include "th11/render.h"
#include "th11/session.h"
#include "th11/sound.h"

#include "core/base/assert.h"
#include "core/math/common.h"
#include "core/math/x87.h"
#include "stg/angle.h"

#include <math.h>
#include <stddef.h>
#include <string.h>

#define M_CALC_PRIORITY 20
#define M_DRAW_PRIORITY 29
#define M_FIRE_OUTSIDE_FRAMES 10
#define M_START_FAST_FRAMES 16
#define M_GRAZE_SCRIPT 156
#define M_GRAZE_SOUND 28
#define M_CANCEL_ITEM_SPEED 0.6f
#define M_SPRITE_FLY 2
#define M_SPRITE_CANCEL 1
#define M_SPRITE_SPAWN_1 7
#define M_OWN_ANGLE -990.0f
#define M_PLAYER_ANGLE 990.0f
#define M_OWN_SPEED -999.0f
#define M_PLAY_LEFT -192.0f
#define M_PLAY_RIGHT 192.0f
#define M_PLAY_TOP 0.0f
#define M_PLAY_BOTTOM 448.0f
#define M_PLAY_WIDTH 384.0f
#define M_PLAY_HEIGHT 448.0f
#define M_LEAVE_TOP -64.0f

typedef struct {
    int32_t script;
    int32_t sprites[48];
    float hitbox_size;
    int32_t layer;
    int32_t cancel_kind;
} M_BULLET_TYPE;

static const M_BULLET_TYPE m_Types[BULLET_TYPE_COUNT] = {
    {
        0,
        {
            0,  211, 224, 1,  212, 225, 2,  212, 226, 3,  212, 227,
            4,  212, 228, 5,  213, 229, 6,  213, 230, 7,  213, 231,
            8,  213, 232, 9,  214, 233, 10, 214, 234, 11, 214, 235,
            12, 215, 236, 13, 215, 237, 14, 215, 238, 15, 211, 239,
        },
        4.0f,
        5,
        0,
    },
    {
        34,
        {
            32, 211, 224, 33, 212, 225, 34, 212, 226, 35, 213, 227,
            36, 213, 228, 37, 214, 229, 38, 214, 230, 39, 215, 231,
            40, 215, 232, 41, 216, 233, 42, 216, 234, 43, 216, 235,
            44, 217, 236, 45, 217, 237, 46, 217, 238, 47, 218, 239,
        },
        6.0f,
        3,
        0,
    },
    {
        35,
        {
            48, 211, 224, 49, 212, 225, 50, 212, 226, 51, 213, 227,
            52, 213, 228, 53, 214, 229, 54, 214, 230, 55, 215, 231,
            56, 215, 232, 57, 216, 233, 58, 216, 234, 59, 216, 235,
            60, 217, 236, 61, 217, 237, 62, 217, 238, 63, 218, 239,
        },
        6.0f,
        3,
        0,
    },
    {
        36,
        {
            64, 211, 224, 65, 212, 225, 66, 212, 226, 67, 213, 227,
            68, 213, 228, 69, 214, 229, 70, 214, 230, 71, 215, 231,
            72, 215, 232, 73, 216, 233, 74, 216, 234, 75, 216, 235,
            76, 217, 236, 77, 217, 237, 78, 217, 238, 79, 218, 239,
        },
        4.0f,
        4,
        0,
    },
    {
        37,
        {
            80, 211, 224, 81, 212, 225, 82, 212, 226, 83, 213, 227,
            84, 213, 228, 85, 214, 229, 86, 214, 230, 87, 215, 231,
            88, 215, 232, 89, 216, 233, 90, 216, 234, 91, 216, 235,
            92, 217, 236, 93, 217, 237, 94, 217, 238, 95, 218, 239,
        },
        4.0f,
        4,
        0,
    },
    {
        38,
        {
            96,  211, 224, 97,  212, 225, 98,  212, 226, 99,  213, 227,
            100, 213, 228, 101, 214, 229, 102, 214, 230, 103, 215, 231,
            104, 215, 232, 105, 216, 233, 106, 216, 234, 107, 216, 235,
            108, 217, 236, 109, 217, 237, 110, 217, 238, 111, 218, 239,
        },
        4.0f,
        4,
        0,
    },
    {
        39,
        {
            112, 211, 224, 113, 212, 225, 114, 212, 226, 115, 213, 227,
            116, 213, 228, 117, 214, 229, 118, 214, 230, 119, 215, 231,
            120, 215, 232, 121, 216, 233, 122, 216, 234, 123, 216, 235,
            124, 217, 236, 125, 217, 237, 126, 217, 238, 127, 218, 239,
        },
        4.0f,
        3,
        0,
    },
    {
        40,
        {
            128, 211, 224, 129, 212, 225, 130, 212, 226, 131, 213, 227,
            132, 213, 228, 133, 214, 229, 134, 214, 230, 135, 215, 231,
            136, 215, 232, 137, 216, 233, 138, 216, 234, 139, 216, 235,
            140, 217, 236, 141, 217, 237, 142, 217, 238, 143, 218, 239,
        },
        4.0f,
        4,
        0,
    },
    {
        41,
        {
            144, 211, 224, 145, 212, 225, 146, 212, 226, 147, 213, 227,
            148, 213, 228, 149, 214, 229, 150, 214, 230, 151, 215, 231,
            152, 215, 232, 153, 216, 233, 154, 216, 234, 155, 216, 235,
            156, 217, 236, 157, 217, 237, 158, 217, 238, 159, 218, 239,
        },
        4.0f,
        4,
        0,
    },
    {
        42,
        {
            160, 211, 224, 161, 212, 225, 162, 212, 226, 163, 213, 227,
            164, 213, 228, 165, 214, 229, 166, 214, 230, 167, 215, 231,
            168, 215, 232, 169, 216, 233, 170, 216, 234, 171, 216, 235,
            172, 217, 236, 173, 217, 237, 174, 217, 238, 175, 218, 239,
        },
        0.0f,
        4,
        0,
    },
    {
        43,
        {
            176, 211, 224, 177, 212, 225, 178, 212, 226, 179, 213, 227,
            180, 213, 228, 181, 214, 229, 182, 214, 230, 183, 215, 231,
            184, 215, 232, 185, 216, 233, 186, 216, 234, 187, 216, 235,
            188, 217, 236, 189, 217, 237, 190, 217, 238, 191, 218, 239,
        },
        4.0f,
        4,
        0,
    },
    {
        44,
        {
            192, 211, 224, 193, 212, 225, 194, 212, 226, 195, 213, 227,
            196, 213, 228, 197, 214, 229, 198, 214, 230, 199, 215, 231,
            200, 215, 232, 201, 216, 233, 202, 216, 234, 203, 216, 235,
            204, 217, 236, 205, 217, 237, 206, 217, 238, 207, 218, 239,
        },
        6.0f,
        3,
        0,
    },
    {
        63,
        {
            256, 211, 0, 257, 212, 0, 258, 213, 0, 259, 214, 0,
            260, 215, 0, 261, 216, 0, 262, 217, 0, 263, 218, 0,
            0,   0,   0, 0,   0,   0, 0,   0,   0, 0,   0,   0,
            0,   0,   0, 0,   0,   0, 0,   0,   0, 0,   0,   0,
        },
        10.0f,
        1,
        1,
    },
    {
        64,
        {
            264, 211, 0, 265, 212, 0, 266, 213, 0, 267, 214, 0,
            268, 215, 0, 269, 216, 0, 270, 217, 0, 271, 218, 0,
            0,   0,   0, 0,   0,   0, 0,   0,   0, 0,   0,   0,
            0,   0,   0, 0,   0,   0, 0,   0,   0, 0,   0,   0,
        },
        8.0f,
        2,
        1,
    },
    {
        65,
        {
            272, 211, 0, 273, 212, 0, 274, 213, 0, 275, 214, 0,
            276, 215, 0, 277, 216, 0, 278, 217, 0, 279, 218, 0,
            0,   0,   0, 0,   0,   0, 0,   0,   0, 0,   0,   0,
            0,   0,   0, 0,   0,   0, 0,   0,   0, 0,   0,   0,
        },
        8.0f,
        2,
        1,
    },
    {
        66,
        {
            280, 211, 0, 281, 212, 0, 282, 213, 0, 283, 214, 0,
            284, 215, 0, 285, 216, 0, 286, 217, 0, 287, 218, 0,
            0,   0,   0, 0,   0,   0, 0,   0,   0, 0,   0,   0,
            0,   0,   0, 0,   0,   0, 0,   0,   0, 0,   0,   0,
        },
        8.0f,
        2,
        1,
    },
    {
        67,
        {
            288, 211, 0, 289, 212, 0, 290, 213, 0, 291, 214, 0,
            292, 215, 0, 293, 216, 0, 294, 217, 0, 295, 218, 0,
            0,   0,   0, 0,   0,   0, 0,   0,   0, 0,   0,   0,
            0,   0,   0, 0,   0,   0, 0,   0,   0, 0,   0,   0,
        },
        8.0f,
        2,
        1,
    },
    {
        72,
        {
            296, 0, 0, 297, 0, 0, 298, 0, 0, 299, 0, 0, 0, 0, 0, 0,
            0,   0, 0, 0,   0, 0, 0,   0, 0, 0,   0, 0, 0, 0, 0, 0,
            0,   0, 0, 0,   0, 0, 0,   0, 0, 0,   0, 0, 0, 0, 0, 0,
        },
        14.0f,
        0,
        2,
    },
    {
        95,
        {
            -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
            -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
            -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
        },
        6.0f,
        2,
        3,
    },
    {
        68,
        {
            256, 211, 0, 257, 212, 0, 258, 213, 0, 259, 214, 0,
            260, 215, 0, 261, 216, 0, 262, 217, 0, 263, 218, 0,
            0,   0,   0, 0,   0,   0, 0,   0,   0, 0,   0,   0,
            0,   0,   0, 0,   0,   0, 0,   0,   0, 0,   0,   0,
        },
        10.0f,
        2,
        1,
    },
    {
        69,
        {
            264, 211, 0, 265, 212, 0, 266, 213, 0, 267, 214, 0,
            268, 215, 0, 269, 216, 0, 270, 217, 0, 271, 218, 0,
            0,   0,   0, 0,   0,   0, 0,   0,   0, 0,   0,   0,
            0,   0,   0, 0,   0,   0, 0,   0,   0, 0,   0,   0,
        },
        8.0f,
        2,
        1,
    },
    {
        70,
        {
            272, 211, 0, 273, 212, 0, 274, 213, 0, 275, 214, 0,
            276, 215, 0, 277, 216, 0, 278, 217, 0, 279, 218, 0,
            0,   0,   0, 0,   0,   0, 0,   0,   0, 0,   0,   0,
            0,   0,   0, 0,   0,   0, 0,   0,   0, 0,   0,   0,
        },
        8.0f,
        1,
        1,
    },
    {
        71,
        {
            280, 211, 0, 281, 212, 0, 282, 213, 0, 283, 214, 0,
            284, 215, 0, 285, 216, 0, 286, 217, 0, 287, 218, 0,
            0,   0,   0, 0,   0,   0, 0,   0,   0, 0,   0,   0,
            0,   0,   0, 0,   0,   0, 0,   0,   0, 0,   0,   0,
        },
        8.0f,
        2,
        1,
    },
    {
        45,
        {
            208, 217, 228, 209, 218, 224, 210, 212, 225, 0, 0, 0, 0, 0, 0, 0,
            0,   0,   0,   0,   0,   0,   0,   0,   0,   0, 0, 0, 0, 0, 0, 0,
            0,   0,   0,   0,   0,   0,   0,   0,   0,   0, 0, 0, 0, 0, 0, 0,
        },
        6.0f,
        3,
        0,
    },
    {
        33,
        {
            16, 211, 224, 17, 212, 225, 18, 212, 226, 19, 212, 227,
            20, 212, 228, 21, 213, 229, 22, 213, 230, 23, 213, 231,
            24, 213, 232, 25, 214, 233, 26, 214, 234, 27, 214, 235,
            28, 215, 236, 29, 215, 237, 30, 215, 238, 31, 211, 239,
        },
        4.0f,
        5,
        0,
    },
    {
        96,
        {
            -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
            -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
            -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
        },
        6.0f,
        2,
        4,
    },
    {
        46,
        {
            64, 211, 224, 65, 212, 225, 66, 212, 226, 67, 213, 227,
            68, 213, 228, 69, 214, 229, 70, 214, 230, 71, 215, 231,
            72, 215, 232, 73, 216, 233, 74, 216, 234, 75, 216, 235,
            76, 217, 236, 77, 217, 237, 78, 217, 238, 79, 218, 239,
        },
        4.0f,
        4,
        0,
    },
    {
        191,
        {
            377, 211, 0, 378, 212, 0, 379, 213, 0, 380, 214, 0,
            381, 215, 0, 382, 216, 0, 383, 217, 0, 384, 218, 0,
            0,   0,   0, 0,   0,   0, 0,   0,   0, 0,   0,   0,
            0,   0,   0, 0,   0,   0, 0,   0,   0, 0,   0,   0,
        },
        10.0f,
        3,
        1,
    },
    {
        193,
        {
            385, 0, 0, 386, 0, 0, 387, 0, 0, 388, 0, 0, 0, 0, 0, 0,
            0,   0, 0, 0,   0, 0, 0,   0, 0, 0,   0, 0, 0, 0, 0, 0,
            0,   0, 0, 0,   0, 0, 0,   0, 0, 0,   0, 0, 0, 0, 0, 0,
        },
        14.0f,
        0,
        2,
    },
};

static const int32_t m_CancelByColor[8] = {
    2, 6, 10, 14, 18, 22, 26, 32,
};

static const int32_t m_GrazeValues[5] = {
    800, 500, 500, 500, 500,
};

static BULLET_POOL m_Pool;
const BULLET_POOL *const g_BulletPool = &m_Pool;

static CHAIN_ELEM m_CalcElem;
static CHAIN_ELEM m_DrawElem;
static const BULLET_INPUT *m_Input;

static void M_SetPolar(VEC3 *const out, const float angle, const float speed)
{
    X87_SinCosScale(angle, speed, &out->x, &out->y);
}

static float M_AngleTo(const VEC3 from, const VEC3 to)
{
    const float dx = to.x - from.x;
    const float dy = to.y - from.y;
    if (dy == 0.0f && dx == 0.0f) {
        return MATH_PI / 2.0f;
    }
    return X87_Atan2(dy, dx);
}

static void M_DropItem(const VEC3 pos)
{
    ItemPool_Spawn(
        pos, ITEM_CANCEL, 0xffffffff, -MATH_HALF_PI, M_CANCEL_ITEM_SPEED);
}

static float M_AngleDifference(const float first, const float second)
{
    if (first - second > MATH_PI) {
        return (float)(first - (second + (double)MATH_TWO_PI));
    }
    if (second - first > MATH_PI) {
        return (float)(first - (second - (double)MATH_TWO_PI));
    }
    return first - second;
}

static void M_PlaySound(const int32_t sound)
{
    if (sound >= 0) {
        Sound_PlayEffect(sound);
    }
}

static void M_SpawnEffect(const int32_t script, const VEC3 pos)
{
    Anm_SpawnAt(
        ANM_SPAWN_PRIMARY_BACK, BULLET_ANM_SLOT, script, 22,
        Playfield_ToScreen(pos));
}

static bool M_IsOutside(
    const VEC3 pos, const float width, const float height, const float top)
{
    const double half_width = width * 0.5;
    if (half_width + pos.x <= M_PLAY_LEFT
        || pos.x - half_width >= M_PLAY_RIGHT) {
        return true;
    }
    const double half_height = height * 0.5;
    return half_height + pos.y <= top || pos.y - half_height >= M_PLAY_BOTTOM;
}

static bool M_IsOutsideMargin(const VEC3 pos, const float margin)
{
    return pos.x + margin <= M_PLAY_LEFT || pos.x - margin >= M_PLAY_RIGHT
        || pos.y + margin <= M_PLAY_TOP || pos.y - margin >= M_PLAY_BOTTOM;
}

static float M_CommandAngle(const BULLET *const bullet, const float value)
{
    if (value <= M_OWN_ANGLE) {
        return bullet->angle;
    }
    if (value >= M_PLAYER_ANGLE) {
        return M_AngleTo(bullet->pos, *m_Input->player_pos);
    }
    return value;
}

static int32_t M_TransformSprite(ANM_VM *const vm, const int32_t sprite)
{
    const BULLET *const bullet =
        (const BULLET *)((const char *)vm - offsetof(BULLET, sprite));
    const M_BULLET_TYPE *const type = &m_Types[bullet->type];
    if (type->sprites[0] < 0) {
        return sprite;
    }
    return type->sprites[sprite + bullet->color * 3];
}

static void M_StartSprite(BULLET *const bullet, const int32_t script)
{
    Anm_InitVm(&bullet->sprite);
    bullet->sprite.transform_sprite = M_TransformSprite;
    Anm_ChangeScript(&bullet->sprite, BULLET_ANM_SLOT, script);
}

static int32_t M_CancelScript(const int16_t type, const int16_t color)
{
    switch (m_Types[type].cancel_kind) {
    case 0:
        return color * 2 + 2;
    case 1:
        return m_CancelByColor[color];
    case 3:
        return 14;
    case 4:
        return 4;
    default:
        return -1;
    }
}

static void M_ChangeAppearance(
    BULLET *const bullet, const BULLET_COMMAND *const command,
    const bool signal)
{
    bullet->type = (int16_t)command->frames;
    bullet->color = (int16_t)command->count;
    const float size = m_Types[command->frames].hitbox_size;
    bullet->hitbox_size = (VEC2) { size, size };
    M_StartSprite(bullet, m_Types[command->frames].script);
    bullet->circle_hitbox = m_Types[bullet->type].cancel_kind == 2;
    bullet->cancel_script = M_CancelScript(bullet->type, bullet->color);
    if (signal) {
        bullet->sprite.pending_interrupt = 2;
    }
}

static void M_FireChild(BULLET *const bullet, const BULLET_COMMAND *command)
{
    BULLET_SHOOTER shooter = {};
    const uint32_t packed = (uint32_t)command->frames;
    shooter.pos = bullet->pos;
    shooter.aim = (BULLET_AIM)((packed >> 24) & 0x7f);
    shooter.type = (int16_t)((packed >> 16) & 0xff);
    shooter.color = (int8_t)(packed >> 8);
    shooter.speed1 = command->args[0];
    shooter.speed2 = command->args[1];
    shooter.first_command = packed & 0xff;
    shooter.columns = (int16_t)command->count;
    const BULLET_COMMAND *const next = command + 1;
    shooter.rows = (int16_t)next->frames;
    shooter.flags = (uint32_t)next->count;
    shooter.angle1 = next->args[0];
    shooter.angle2 = next->args[1];
    shooter.bullet_sound = -1;
    memcpy(shooter.commands, bullet->commands, sizeof(shooter.commands));
    BulletPool_FirePattern(&shooter);
}

static bool M_IsCancellable(const BULLET *const bullet)
{
    return bullet->state == BULLET_FLYING || bullet->state == BULLET_SPAWNING;
}

static void M_RunCommands(BULLET *const bullet)
{
    while (bullet->next_command < BULLET_COMMAND_COUNT) {
        const int32_t index = bullet->next_command;
        const BULLET_COMMAND *const command = &bullet->commands[index];
        const uint32_t flag = command->flag;
        if (flag == 0) {
            return;
        }
        if (command->concurrent == 0 && bullet->running != 0) {
            return;
        }
        switch (flag) {
        case BULLET_FLAG_NOP:
            bullet->next_command = index + 1;
            continue;
        case BULLET_FLAG_START_FAST:
            bullet->running |= flag;
            FrameTimer_Set(&bullet->start_fast.timer, 0);
            break;
        case BULLET_FLAG_ACCELERATE:
            bullet->running |= flag;
            bullet->accelerate.speed = command->args[0];
            bullet->accelerate.angle = M_CommandAngle(bullet, command->args[1]);
            FrameTimer_Set(&bullet->accelerate.timer, 0);
            bullet->accelerate.frames = command->frames;
            M_SetPolar(
                &bullet->accelerate.accel, bullet->accelerate.angle,
                bullet->accelerate.speed);
            if (index != 0) {
                M_PlaySound(bullet->sound);
            }
            break;
        case BULLET_FLAG_CURVE:
            bullet->running |= flag;
            bullet->curve.speed = command->args[0];
            bullet->curve.angle = command->args[1];
            FrameTimer_Set(&bullet->curve.timer, 0);
            bullet->curve.frames = command->frames;
            if (index != 0) {
                M_PlaySound(bullet->sound);
            }
            break;
        case BULLET_FLAG_TURN:
        case BULLET_FLAG_TURN_AT_PLAYER:
        case BULLET_FLAG_TURN_TO:
            bullet->running |= flag;
            bullet->turn.angle = M_CommandAngle(bullet, command->args[0]);
            bullet->turn.speed = command->args[1] > M_OWN_SPEED
                ? command->args[1]
                : bullet->speed;
            FrameTimer_Reset(&bullet->turn.timer);
            bullet->turn.frames = command->frames;
            bullet->turn.max = command->count;
            bullet->turn.count = 0;
            break;
        case BULLET_FLAG_BOUNCE:
            bullet->running |= flag;
            bullet->bounce.speed = command->args[0];
            bullet->bounce.max = command->frames;
            bullet->bounce.count = 0;
            bullet->bounce.sides = (uint32_t)command->count;
            break;
        case BULLET_FLAG_COUNTDOWN:
            bullet->countdown = command->frames;
            break;
        case BULLET_FLAG_STAY_OUTSIDE:
            bullet->keep_outside_frames = command->frames;
            bullet->next_command = index + 1;
            continue;
        case BULLET_FLAG_CHANGE_TYPE:
        case BULLET_FLAG_CHANGE_TYPE_FLY:
            M_ChangeAppearance(
                bullet, command, flag == BULLET_FLAG_CHANGE_TYPE_FLY);
            break;
        case BULLET_FLAG_WAIT:
            bullet->running |= flag;
            FrameTimer_Set(&bullet->wait.timer, command->frames);
            break;
        case BULLET_FLAG_CANCEL:
            Bullet_Clear(bullet);
            break;
        case BULLET_FLAG_PLAY_SOUND:
            Sound_PlayEffectAt(command->frames, bullet->pos.x);
            break;
        case BULLET_FLAG_WRAP_X:
            bullet->running |= flag;
            FrameTimer_Set(&bullet->wrap.x, command->frames);
            break;
        case BULLET_FLAG_WRAP_Y:
            bullet->running |= flag;
            FrameTimer_Set(&bullet->wrap.y, command->frames);
            break;
        case BULLET_FLAG_FIRE: {
            M_FireChild(bullet, command);
            bullet->next_command = index + 2;
            if (((uint32_t)command->frames & 0x80000000u) == 0) {
                continue;
            }
            // Detaching also advances past the command following the pair.
            Bullet_Clear(bullet);
            break;
        }
        case BULLET_FLAG_STORE:
            bullet->command_value = command->frames;
            bullet->next_command = index + 1;
            continue;
        case BULLET_FLAG_JUMP:
            bullet->next_command = command->frames;
            continue;
        case BULLET_FLAG_HOME:
            bullet->running |= flag;
            bullet->home.rate = command->args[0];
            bullet->home.angle = command->args[1];
            FrameTimer_Reset(&bullet->home.timer);
            bullet->home.frames = command->frames;
            break;
        case BULLET_FLAG_MOVE: {
            bullet->running |= flag;
            VEC3 goal = {
                command->args[0],
                command->args[1],
                0.0f,
            };
            if ((command->count & 0x100) != 0) {
                goal = Vec3_Add(goal, bullet->pos);
            }
            goal.z = 0.0f;
            bullet->move.goal = goal;
            bullet->move.speed = bullet->speed;
            bullet->move.frames = command->frames;
            FrameTimer_Set(&bullet->move.timer, 0);
            Anm_StartInterp(
                &bullet->move.interp, command->frames,
                (ANM_EASE)(command->count & 0xff), &bullet->pos.x, &goal.x, 3);
            break;
        }
        case BULLET_FLAG_SET_VELOCITY:
            if (command->args[0] >= 990.0) {
                bullet->angle = Angle_AddNormalizeWide(
                    M_AngleTo(bullet->pos, *m_Input->player_pos),
                    (float)(command->args[0] - 999.0));
            } else if (command->args[0] >= -990.0) {
                bullet->angle = command->args[0];
            }
            if (command->args[1] >= -990.0) {
                bullet->speed = command->args[1];
            }
            M_SetPolar(&bullet->velocity, bullet->angle, bullet->speed);
            break;
        case BULLET_FLAG_DRIFT:
            bullet->running |= flag;
            M_SetPolar(
                &bullet->drift.velocity, command->args[0], command->args[1]);
            bullet->drift.velocity.z = 0.0f;
            bullet->drift.frames = command->frames;
            FrameTimer_Reset(&bullet->drift.timer);
            break;
        case BULLET_FLAG_BLEND:
            bullet->sprite.blend_mode =
                command->frames != 0 ? ANM_BLEND_ADD : ANM_BLEND_ALPHA;
            break;
        default:
            break;
        }
        bullet->next_command++;
    }
}

static void M_StepStartFast(BULLET *const bullet, const float speed)
{
    FRAME_TIMER *const timer = &bullet->start_fast.timer;
    if (timer->current <= M_START_FAST_FRAMES) {
        float fast = (float)(5.0 - timer->elapsed * 5.0 * 0.0625);
        fast += bullet->speed;
        M_SetPolar(&bullet->velocity, bullet->angle, fast);
    } else {
        bullet->running ^= BULLET_FLAG_START_FAST;
    }
    FrameTimer_Tick(timer, speed);
}

static void M_StepAccelerate(BULLET *const bullet, const float speed)
{
    if (bullet->accelerate.timer.current >= bullet->accelerate.frames) {
        bullet->running &= ~(uint32_t)BULLET_FLAG_ACCELERATE;
    } else {
        bullet->speed += speed * bullet->accelerate.speed;
        bullet->velocity = Vec3_Add(
            bullet->velocity, Vec3_Scale(bullet->accelerate.accel, speed));
        if (fabsf(bullet->velocity.x) > 0.0001f
            || fabsf(bullet->velocity.y) > 0.0001f) {
            bullet->angle = X87_Atan2(bullet->velocity.y, bullet->velocity.x);
        }
    }
    FrameTimer_Tick(&bullet->accelerate.timer, speed);
}

static void M_StepCurve(BULLET *const bullet, const float speed)
{
    if (bullet->curve.timer.current >= bullet->curve.frames) {
        bullet->running &= ~(uint32_t)BULLET_FLAG_CURVE;
    } else {
        bullet->angle =
            Angle_AddNormalizeWide(bullet->angle, speed * bullet->curve.angle);
        bullet->speed = speed * bullet->curve.speed + bullet->speed;
        M_SetPolar(&bullet->velocity, bullet->angle, bullet->speed);
    }
    FrameTimer_Tick(&bullet->curve.timer, speed);
}

static void M_StepTurn(BULLET *const bullet, const uint32_t flag, float speed)
{
    FRAME_TIMER *const timer = &bullet->turn.timer;
    float magnitude;
    if (timer->current >= bullet->turn.frames) {
        M_PlaySound(bullet->sound);
        if ((bullet->turn.count = (int32_t)((uint32_t)bullet->turn.count + 1u))
            >= bullet->turn.max) {
            bullet->running &= ~flag;
        }
        if (flag == BULLET_FLAG_TURN) {
            bullet->angle = bullet->turn.angle + bullet->angle;
        } else if (flag == BULLET_FLAG_TURN_TO) {
            bullet->angle = bullet->turn.angle;
        } else {
            const float aim = M_AngleTo(bullet->pos, *m_Input->player_pos);
            bullet->angle = Angle_AddNormalizeWide(aim, bullet->turn.angle);
        }
        bullet->speed = bullet->turn.speed;
        magnitude = bullet->speed;
        FrameTimer_Reset(timer);
    } else {
        magnitude = bullet->speed
            - timer->elapsed * bullet->speed / (float)bullet->turn.frames;
    }
    M_SetPolar(&bullet->velocity, bullet->angle, magnitude);
    FrameTimer_Tick(timer, speed);
}

static void M_StepBounce(BULLET *const bullet)
{
    VEC3 *const pos = &bullet->pos;
    if (!M_IsOutsideMargin(*pos, 0.0f)) {
        return;
    }
    bool bounced = false;
    const uint32_t sides = bullet->bounce.sides;
    if ((sides & 1) != 0 && pos->y < 0.0f) {
        bullet->angle = -bullet->angle;
        pos->y = -pos->y;
        bounced = true;
    }
    if ((sides & 2) != 0 && pos->y >= 448.0f) {
        bullet->angle = -bullet->angle;
        pos->y = (float)((448.0 - pos->y) + 448.0);
        bounced = true;
    }
    if ((sides & 8) != 0 && pos->x >= 192.0f) {
        bullet->angle = Angle_AddNormalizeWide(
            (float)(-bullet->angle - (double)MATH_PI), 0.0f);
        pos->x = (float)(384.0 - pos->x);
        bounced = true;
    }
    if ((sides & 4) != 0 && pos->x < -192.0f) {
        bullet->angle = Angle_AddNormalizeWide(
            (float)(-bullet->angle - (double)MATH_PI), 0.0f);
        pos->x = (float)(-384.0 - pos->x);
        bounced = true;
    }
    if (bullet->bounce.speed > -990.0) {
        bullet->speed = bullet->bounce.speed;
    }
    M_SetPolar(&bullet->velocity, bullet->angle, bullet->speed);
    if (bounced) {
        bullet->bounce.count = (int32_t)((uint32_t)bullet->bounce.count + 1u);
        M_PlaySound(bullet->sound);
    }
    if (bullet->bounce.count >= bullet->bounce.max) {
        bullet->running &= ~(uint32_t)BULLET_FLAG_BOUNCE;
    }
}

static void M_StepHome(BULLET *const bullet, const float speed)
{
    if (bullet->home.timer.current >= bullet->home.frames) {
        bullet->running &= ~(uint32_t)BULLET_FLAG_HOME;
    } else {
        const float aim = M_AngleTo(bullet->pos, *m_Input->player_pos);
        const float target = Angle_AddNormalizeWide(bullet->home.angle, aim);
        const float turn = M_AngleDifference(target, bullet->angle)
            * bullet->home.rate * speed;
        bullet->angle = Angle_AddNormalizeWide(bullet->angle, turn);
        M_SetPolar(&bullet->velocity, bullet->angle, bullet->speed);
    }
    FrameTimer_Tick(&bullet->home.timer, speed);
}

static void M_StepWrap(
    BULLET *const bullet, const VEC2 size, const bool y, const float speed)
{
    if (!M_IsOutside(bullet->pos, size.x, size.y, M_PLAY_TOP)) {
        return;
    }
    float *const coord = y ? &bullet->pos.y : &bullet->pos.x;
    const float low = y ? M_PLAY_TOP : M_PLAY_LEFT;
    const float high = y ? M_PLAY_BOTTOM : M_PLAY_RIGHT;
    const double span = (double)(y ? size.y : size.x) + (y ? 448.0 : 384.0);
    FRAME_TIMER *const timer = y ? &bullet->wrap.y : &bullet->wrap.x;
    if (*coord < low) {
        *coord = (float)(span + *coord);
    } else if (*coord > high) {
        *coord = (float)(*coord - span);
    } else {
        goto check;
    }
    FrameTimer_Advance(timer, -1.0f, speed);
    M_PlaySound(bullet->sound);
check:
    if (timer->current <= 0) {
        bullet->running ^= y ? BULLET_FLAG_WRAP_Y : BULLET_FLAG_WRAP_X;
    }
}

static void M_StepMove(BULLET *const bullet, const float speed)
{
    if (bullet->move.timer.current >= bullet->move.frames) {
        bullet->running &= ~(uint32_t)BULLET_FLAG_MOVE;
        bullet->speed = bullet->move.speed;
        bullet->pos = bullet->move.goal;
        M_SetPolar(&bullet->velocity, bullet->angle, bullet->speed);
    } else {
        VEC3 next;
        Anm_StepInterp(&bullet->move.interp, 3, &next.x, speed);
        bullet->velocity = Vec3_Sub(next, bullet->pos);
        if (fabsf(bullet->velocity.x) > 0.0001f
            || fabsf(bullet->velocity.y) > 0.0001f) {
            bullet->angle = X87_Atan2(bullet->velocity.y, bullet->velocity.x);
        }
    }
    bullet->velocity.z = 0.0f;
    FrameTimer_Tick(&bullet->move.timer, speed);
}

static void M_StepDrift(BULLET *const bullet, const float speed)
{
    if (bullet->drift.timer.current >= bullet->drift.frames) {
        // Expiry clears CURVE and SPAWN, while DRIFT keeps running.
        bullet->running &= ~0xau;
    } else {
        bullet->pos =
            Vec3_Add(bullet->pos, Vec3_Scale(bullet->drift.velocity, speed));
    }
    FrameTimer_Reset(&bullet->drift.timer);
}

static void M_StepRunning(BULLET *const bullet, const float speed)
{
    const uint32_t running = bullet->running;
    if ((running & BULLET_FLAG_START_FAST) != 0) {
        M_StepStartFast(bullet, speed);
    }
    if ((bullet->running & BULLET_FLAG_ACCELERATE) != 0) {
        M_StepAccelerate(bullet, speed);
    }
    if ((bullet->running & BULLET_FLAG_CURVE) != 0) {
        M_StepCurve(bullet, speed);
    }
    if ((bullet->running & BULLET_FLAG_TURN) != 0) {
        M_StepTurn(bullet, BULLET_FLAG_TURN, speed);
    }
    if ((bullet->running & BULLET_FLAG_TURN_TO) != 0) {
        M_StepTurn(bullet, BULLET_FLAG_TURN_TO, speed);
    }
    if ((bullet->running & BULLET_FLAG_TURN_AT_PLAYER) != 0) {
        M_StepTurn(bullet, BULLET_FLAG_TURN_AT_PLAYER, speed);
    }
    if ((bullet->running & BULLET_FLAG_BOUNCE) != 0) {
        M_StepBounce(bullet);
    }
    if ((bullet->running & BULLET_FLAG_HOME) != 0) {
        M_StepHome(bullet, speed);
    }
    if ((bullet->running & BULLET_FLAG_MOVE) != 0) {
        M_StepMove(bullet, speed);
    }
    if ((bullet->running & BULLET_FLAG_DRIFT) != 0) {
        M_StepDrift(bullet, speed);
    }
    if ((bullet->running & BULLET_FLAG_WAIT) != 0) {
        if (bullet->wait.timer.current <= 0) {
            bullet->running ^= BULLET_FLAG_WAIT;
        } else {
            FrameTimer_Advance(&bullet->wait.timer, -1.0f, speed);
        }
    }
}

static void M_TestPlayer(BULLET *const bullet)
{
    const int32_t contact = bullet->circle_hitbox
        ? m_Input->check_circle(bullet->pos, bullet->hitbox_size.x)
        : m_Input->check_rectangle(bullet->pos, bullet->hitbox_size);
    if (contact == 1) {
        bullet->state = BULLET_CANCELLED;
        bullet->sprite.pending_interrupt = M_SPRITE_CANCEL;
        if (bullet->cancel_script >= 0) {
            M_SpawnEffect(bullet->cancel_script, bullet->pos);
        }
    } else if (contact == 2 && !bullet->grazed) {
        Session_AddGraze();
        bullet->grazed = true;
        M_SpawnEffect(M_GRAZE_SCRIPT, bullet->pos);
        ASSERT(g_Session->run.difficulty >= 0 && g_Session->run.difficulty < 5);
        Session_AddGauge(m_GrazeValues[g_Session->run.difficulty]);
        Sound_PlayEffectAt(M_GRAZE_SOUND, bullet->pos.x);
    }
}

static bool M_Tick(BULLET *const bullet)
{
    if (bullet->removed) {
        return false;
    }
    const float speed = GameTime_GetSpeed();
    switch (bullet->state) {
    case BULLET_CANCELLED:
        bullet->pos = Vec3_Add(
            bullet->pos, Vec3_Scale(Vec3_Scale(bullet->velocity, speed), 0.5f));
        break;
    case BULLET_SPAWNING:
        bullet->pos = Vec3_Add(
            bullet->pos, Vec3_Scale(Vec3_Scale(bullet->velocity, speed), 0.5f));
        if (bullet->sprite.int_vars[0] == 0) {
            break;
        }
        bullet->state = BULLET_FLYING;
        [[fallthrough]];
    case BULLET_FLYING:
        M_RunCommands(bullet);
        if (bullet->running != 0) {
            M_StepRunning(bullet, speed);
        }
        bullet->pos =
            Vec3_Add(bullet->pos, Vec3_Scale(bullet->velocity, speed));
        if (bullet->harmful) {
            M_TestPlayer(bullet);
        }
        break;
    default:
        break;
    }
    const ANM_SPRITE *const sprite = bullet->sprite.sprite_data;
    if (sprite != nullptr) {
        const VEC2 size = { sprite->width, sprite->height };
        if ((bullet->running & BULLET_FLAG_WRAP_X) != 0) {
            M_StepWrap(bullet, size, false, speed);
        }
        if ((bullet->running & BULLET_FLAG_WRAP_Y) != 0) {
            M_StepWrap(bullet, size, true, speed);
        }
        if (bullet->keep_outside_frames <= 0
            && M_IsOutside(bullet->pos, size.x, size.y, M_LEAVE_TOP)) {
            return false;
        }
    }
    if (bullet->countdown != 0) {
        bullet->countdown = (int32_t)((uint32_t)bullet->countdown - 1u);
    }
    if (bullet->keep_outside_frames > 0) {
        bullet->keep_outside_frames--;
    }
    return !Anm_Step(&bullet->sprite);
}

static void M_ResetBullet(BULLET *const bullet)
{
    bullet->state = BULLET_FREE;
    FrameTimer_Reset(&bullet->timer);
    FrameTimer_Reset(&bullet->auxiliary_timer);
}

static CHAIN_STATUS M_Update(void *const arg)
{
    if (m_Input->blocks_updates || m_Input->hides_bullets) {
        return CHAIN_CONTINUE;
    }
    BULLET *tails[BULLET_LAYER_COUNT] = {};
    memset(m_Pool.layers, 0, sizeof(m_Pool.layers));
    m_Pool.count = 0;
    const float speed = GameTime_GetSpeed();
    for (int32_t i = 0; i < BULLET_COUNT; i++) {
        BULLET *const bullet = &m_Pool.bullets[i];
        if (bullet->state == BULLET_FREE) {
            continue;
        }
        if (!m_Input->freezes_bullets && !M_Tick(bullet)) {
            M_ResetBullet(bullet);
            continue;
        }
        const int32_t layer = bullet->layer;
        if (tails[layer] != nullptr) {
            tails[layer]->next_drawn = bullet;
        } else {
            m_Pool.layers[layer] = bullet;
        }
        tails[layer] = bullet;
        bullet->next_drawn = nullptr;
        m_Pool.count++;
        FrameTimer_Tick(&bullet->timer, speed);
    }
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_Draw(void *const arg)
{
    if (m_Input->hides_bullets) {
        return CHAIN_CONTINUE;
    }
    for (int32_t layer = 0; layer < BULLET_LAYER_COUNT; layer++) {
        BULLET *next = m_Pool.layers[layer];
        while (next != nullptr) {
            BULLET *const bullet = next;
            next = bullet->next_drawn;
            ANM_VM *const vm = &bullet->sprite;
            vm->pos = Playfield_ToScreen(bullet->pos);
            if (vm->flag_27) {
                vm->rotation.z =
                    Angle_AddNormalizeWide(bullet->angle, MATH_PI / 2.0f);
                vm->rotation_changed = true;
            }
            Anm_DrawSprite(vm, Render_GetDraw());
        }
    }
    return CHAIN_CONTINUE;
}

static void M_Deleted(void *const arg)
{
    Chain_Remove(&m_DrawElem);
    BulletPool_Reset();
    memset(&m_Pool, 0, sizeof(m_Pool));
    m_Input = nullptr;
}

static BULLET *M_FindFree(void)
{
    BULLET *bullet = m_Pool.next_free;
    for (int32_t i = 0; i < BULLET_COUNT; i++) {
        if (bullet->state == BULLET_FREE) {
            return bullet;
        }
        bullet++;
        if (bullet == &m_Pool.bullets[BULLET_COUNT]) {
            bullet = m_Pool.bullets;
        }
    }
    return nullptr;
}

static float M_RandomBetween(const float high, const float low)
{
    const float range = high - low;
    const float unit =
        (float)((float)Random_U32() * 2.3283064365386962890625e-10);
    const float delta = unit * range;
    return low + delta;
}

static float M_CellAngle(
    const BULLET_SHOOTER *const shooter, const int32_t column,
    const int32_t row, const float aim, float *const speed)
{
    float angle = 0.0f;
    switch (shooter->aim) {
    case BULLET_AIM_FAN_AT_PLAYER:
    case BULLET_AIM_FAN:
        if ((shooter->columns & 1) != 0) {
            angle = ((column + 1) / 2) * shooter->angle2 + 0.0f;
        } else {
            angle = (float)(shooter->angle2 * 0.5
                            + (column / 2) * shooter->angle2 + 0.0f);
        }
        if ((column & 1) != 0) {
            angle = (float)(angle * -1.0);
        }
        if (shooter->aim == BULLET_AIM_FAN_AT_PLAYER) {
            angle += aim;
        }
        angle = shooter->angle1 + angle;
        break;
    case BULLET_AIM_RING_AT_PLAYER:
    case BULLET_AIM_RING:
    case BULLET_AIM_RING_OFFSET_AT_PLAYER:
    case BULLET_AIM_RING_OFFSET:
    case BULLET_AIM_RING_RANDOM_SPEED: {
        if (shooter->aim == BULLET_AIM_RING_AT_PLAYER
            || shooter->aim == BULLET_AIM_RING_OFFSET_AT_PLAYER) {
            angle = aim + 0.0f;
        }
        if (shooter->aim == BULLET_AIM_RING_OFFSET_AT_PLAYER
            || shooter->aim == BULLET_AIM_RING_OFFSET) {
            angle = (float)((double)MATH_PI / shooter->columns + angle);
        }
        if (shooter->aim == BULLET_AIM_RING_RANDOM_SPEED) {
            *speed = M_RandomBetween(shooter->speed1, shooter->speed2);
        }
        const float ring =
            (float)(column * (double)MATH_TWO_PI / shooter->columns + angle);
        angle = shooter->angle2 * row + shooter->angle1 + ring;
        break;
    }
    case BULLET_AIM_RANDOM_ANGLE:
        angle = M_RandomBetween(shooter->angle1, shooter->angle2);
        break;
    case BULLET_AIM_RANDOM:
        angle = M_RandomBetween(shooter->angle1, shooter->angle2);
        *speed = M_RandomBetween(shooter->speed1, shooter->speed2);
        break;
    }
    return angle;
}

static int32_t M_FireCell(
    const BULLET_SHOOTER *const shooter, const int32_t column,
    const int32_t row, const float aim)
{
    BULLET *const bullet = M_FindFree();
    if (bullet == nullptr) {
        return 1;
    }
    float speed = shooter->speed1;
    if (shooter->rows > 1) {
        const float drop = (shooter->speed1 - shooter->speed2) * row;
        speed = shooter->speed1 - drop / shooter->rows;
    }
    const float angle = M_CellAngle(shooter, column, row, aim, &speed);
    bullet->speed = speed;
    bullet->angle = Angle_AddNormalizeWide(angle, 0.0f);
    bullet->pos = shooter->pos;
    if (shooter->spawn_distance != 0.0f) {
        VEC3 offset = {};
        M_SetPolar(&offset, bullet->angle, shooter->spawn_distance);
        bullet->pos.x += offset.x;
        bullet->pos.y += offset.y;
    }
    bullet->pos.z = 0.1f;
    if (m_Pool.spawn_distance_squared > 0.0f) {
        const float dx = bullet->pos.x - m_Input->player_pos->x;
        const float dy = bullet->pos.y - m_Input->player_pos->y;
        const float distance = dx * dx + dy * dy;
        if (m_Pool.spawn_distance_squared > distance) {
            return -1;
        }
    }
    bullet->state = BULLET_FLYING;
    FrameTimer_Reset(&bullet->timer);
    FrameTimer_Reset(&bullet->auxiliary_timer);
    M_SetPolar(&bullet->velocity, angle, speed);
    bullet->color = shooter->color;
    bullet->type = shooter->type;
    bullet->harmful = true;
    bullet->grazed = false;
    bullet->removed = false;
    bullet->conversion = 0;
    M_StartSprite(bullet, m_Types[shooter->type].script);
    bullet->circle_hitbox = m_Types[shooter->type].cancel_kind == 2;
    bullet->cancel_script = M_CancelScript(shooter->type, shooter->color);
    bullet->layer = m_Types[shooter->type].layer;
    bullet->sound = shooter->bullet_sound;
    bullet->keep_outside_frames = M_FIRE_OUTSIDE_FRAMES;
    const float hitbox = m_Types[shooter->type].hitbox_size;
    bullet->hitbox_size = (VEC2) { hitbox, hitbox };
    int16_t interrupt = M_SPRITE_FLY;
    if (shooter->commands[0].flag == BULLET_FLAG_SPAWN) {
        interrupt =
            (int16_t)((int16_t)shooter->commands[0].frames + M_SPRITE_SPAWN_1);
        bullet->state = BULLET_SPAWNING;
        bullet->pos = Vec3_Sub(bullet->pos, Vec3_Scale(bullet->velocity, 4.0f));
    }
    bullet->sprite.pending_interrupt = interrupt;
    memcpy(bullet->commands, shooter->commands, sizeof(bullet->commands));
    bullet->flags = shooter->flags;
    bullet->running = 0;
    bullet->next_command = shooter->first_command;
    M_RunCommands(bullet);
    Anm_Step(&bullet->sprite);
    BULLET *next = bullet + 1;
    m_Pool.next_free =
        next == &m_Pool.bullets[BULLET_COUNT] ? m_Pool.bullets : next;
    return 0;
}

static bool M_IsCancelRestricted(void)
{
    return m_Input->spell_active && m_Input->spell_id >= 158
        && m_Input->spell_id <= 161;
}

static void M_ClearCircle(
    const VEC3 pos, float radius, const bool to_items,
    const bool spare_countdown)
{
    if (M_IsCancelRestricted()) {
        radius = (float)(radius / 3.0);
    }
    for (int32_t i = 0; i < BULLET_COUNT; i++) {
        BULLET *const bullet = &m_Pool.bullets[i];
        if (!M_IsCancellable(bullet)
            || (spare_countdown && bullet->countdown != 0)) {
            continue;
        }
        const float dx = bullet->pos.x - pos.x;
        const float dy = bullet->pos.y - pos.y;
        const float reach = bullet->hitbox_size.x * 0.5f + radius;
        if (dx * dx + dy * dy > reach * reach) {
            continue;
        }
        Bullet_Clear(bullet);
        if (to_items && !M_IsOutsideMargin(bullet->pos, 2.0f)) {
            M_DropItem(bullet->pos);
        }
    }
}

void Bullet_Clear(BULLET *const bullet)
{
    if (!M_IsCancellable(bullet)) {
        return;
    }
    bullet->state = BULLET_CANCELLED;
    bullet->sprite.pending_interrupt = M_SPRITE_CANCEL;
    if (M_IsOutsideMargin(bullet->pos, 8.0f)) {
        bullet->removed = true;
        return;
    }
    if (bullet->cancel_script >= 0) {
        M_SpawnEffect(bullet->cancel_script, bullet->pos);
    }
    FrameTimer_Reset(&bullet->timer);
}

RESULT BulletPool_Register(const BULLET_INPUT *const input)
{
    BulletPool_Remove();
    FAIL_IF(
        input == nullptr || input->player_pos == nullptr
            || input->check_rectangle == nullptr
            || input->check_circle == nullptr,
        "bullet player collision owners are missing");
    MUST(Anm_LoadCached(BULLET_ANM_SLOT, "bullet.anm"));
    const ANM_FILE *const file = Anm_GetFile(BULLET_ANM_SLOT);
    for (int32_t type = 0; type < BULLET_TYPE_COUNT; type++) {
        FAIL_IF(
            m_Types[type].script >= file->script_count
                || file->scripts[m_Types[type].script].count == 0,
            "bullet script %d is missing", m_Types[type].script);
    }
    memset(&m_Pool, 0, sizeof(m_Pool));
    m_Pool.next_free = m_Pool.bullets;
    m_Input = input;
    Chain_InitElem(&m_CalcElem, M_Update, nullptr);
    m_CalcElem.deleted = M_Deleted;
    m_CalcElem.disabled = true;
    RESULT result = Chain_AddCalc(&m_CalcElem, M_CALC_PRIORITY);
    if (!IS_OK(result)) {
        BulletPool_Remove();
        return result;
    }
    Chain_InitElem(&m_DrawElem, M_Draw, nullptr);
    m_DrawElem.disabled = true;
    result = Chain_AddDraw(&m_DrawElem, M_DRAW_PRIORITY);
    if (!IS_OK(result)) {
        BulletPool_Remove();
    }
    return result;
}

void BulletPool_Remove(void)
{
    Chain_Remove(&m_CalcElem);
}

void BulletPool_SetEnabled(const bool enabled)
{
    m_CalcElem.disabled = !enabled;
    m_DrawElem.disabled = !enabled;
}

void BulletPool_Reset(void)
{
    Anm_RemoveFile(BULLET_ANM_SLOT);
    for (int32_t i = 0; i < BULLET_COUNT; i++) {
        Anm_InitVm(&m_Pool.bullets[i].sprite);
    }
    memset(m_Pool.bullets, 0, sizeof(m_Pool.bullets));
    m_Pool.next_free = m_Pool.bullets;
}

void BulletPool_ResetShooter(BULLET_SHOOTER *const shooter)
{
    memset(shooter, 0, sizeof(*shooter));
    shooter->columns = 1;
    shooter->rows = 1;
    shooter->speed1 = 2.0f;
    shooter->sound = 7;
    shooter->bullet_sound = 0x18;
    shooter->flags =
        BULLET_FLAG_START_FAST | BULLET_FLAG_SPAWN | BULLET_FLAG_SOUND;
}

void BulletPool_FirePattern(const BULLET_SHOOTER *const shooter)
{
    const float aim = M_AngleTo(shooter->pos, *m_Input->player_pos);
    for (int32_t row = 0; row < shooter->rows; row++) {
        for (int32_t column = 0; column < shooter->columns; column++) {
            if (M_FireCell(shooter, column, row, aim) == 1) {
                goto full;
            }
        }
    }
full:
    if ((shooter->flags & BULLET_FLAG_SOUND) != 0) {
        Sound_PlayEffectAt(shooter->sound, shooter->pos.x);
    }
}

void BulletPool_SetSpawnDistanceSquared(const float distance_squared)
{
    m_Pool.spawn_distance_squared = distance_squared;
}

void BulletPool_ClearAll(void)
{
    if (M_IsCancelRestricted()) {
        return;
    }
    for (int32_t i = 0; i < BULLET_COUNT; i++) {
        Bullet_Clear(&m_Pool.bullets[i]);
    }
}

void BulletPool_ClearAllButCountdown(void)
{
    if (M_IsCancelRestricted()) {
        return;
    }
    for (int32_t i = 0; i < BULLET_COUNT; i++) {
        if (m_Pool.bullets[i].countdown == 0) {
            Bullet_Clear(&m_Pool.bullets[i]);
        }
    }
}

void BulletPool_ClearCircle(const VEC3 pos, const float radius)
{
    M_ClearCircle(pos, radius, false, false);
}

void BulletPool_ClearCircleToItems(const VEC3 pos, const float radius)
{
    M_ClearCircle(pos, radius, true, false);
}

void BulletPool_ClearCircleButCountdown(
    const VEC3 pos, const float radius, const bool items)
{
    M_ClearCircle(pos, radius, items, true);
}

int32_t BulletPool_CountNearby(const VEC3 pos, float radius)
{
    radius *= radius;
    int32_t count = 0;
    for (int32_t i = 0; i < BULLET_COUNT; i++) {
        const BULLET *const bullet = &m_Pool.bullets[i];
        if (!M_IsCancellable(bullet)) {
            continue;
        }
        VEC2 left = {
            (float)(bullet->pos.x - bullet->hitbox_size.x * 0.5),
            (float)(bullet->pos.y - bullet->hitbox_size.y * 0.5),
        };
        VEC2 right = {
            (float)(bullet->pos.x + bullet->hitbox_size.x * 0.5),
            (float)(bullet->pos.y + bullet->hitbox_size.y * 0.5),
        };
        const VEC2 corners[4] = {
            left,
            {
                left.x,
                left.y + bullet->hitbox_size.y,
            },
            right,
            {
                right.x,
                right.y - bullet->hitbox_size.y,
            },
        };
        bool outside = true;
        for (int32_t c = 0; c < 4; c++) {
            const float dx = pos.x - corners[c].x;
            const float dy = pos.y - corners[c].y;
            const float distance = dx * dx + dy * dy;
            if (!(distance > radius)) {
                outside = false;
            }
        }
        if (outside || bullet->sprite.sprite_data == nullptr) {
            continue;
        }
        const float width = bullet->sprite.sprite_data->width;
        if (width <= 8.0f) {
            count++;
        } else if (width <= 16.0f) {
            count++;
        } else if (width <= 32.0f) {
            count += 4;
        } else if (width <= 64.0f) {
            count += 10;
        }
    }
    return count;
}

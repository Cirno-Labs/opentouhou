#include "th095/photo/score.h"

#include "th095/bullet_pool.h"
#include "th095/enemy/pool.h"
#include "th095/laser_pool.h"
#include "th095/session.h"

#include "core/math/x87.h"

#include <string.h>

// Bullets and lasers within this distance of Aya count as near her.
#define M_NEAR_RADIUS 22.0f
// A photo target counts in the frame with an 8 by 8 box, and Aya with a
// 16 by 16 one.
#define M_TARGET_SIZE 8.0f
#define M_SELF_SIZE 16.0f
#define M_HALF_WIDTH 192.0f
#define M_HEIGHT 448.0f
#define M_NO_TARGET_DISTANCE 999.0f
// A bullet's points by its sprite width: up to 8, 16, 32 and 64 pixels.
#define M_WIDTH_TINY 8.0f
#define M_WIDTH_SMALL 16.0f
#define M_WIDTH_MEDIUM 32.0f
#define M_WIDTH_LARGE 64.0f
#define M_POINTS_TINY 10
#define M_POINTS_SMALL 20
#define M_POINTS_MEDIUM 40
#define M_POINTS_LARGE 150
// From 6 a bullet's points are 4 times; from 2 they grow with the speed.
#define M_FASTEST_SPEED 6.0f
#define M_FAST_SPEED 2.0f
#define M_FASTEST_TIMES 4
#define M_SPEED_GAIN 4.0f
#define M_SPEED_RANGE 4.0f
#define M_STEP 10 // scores round down to it
#define M_ENEMY_POINTS 170
#define M_LASER_PIECE_POINTS 10
#define M_NO_BULLETS_BONUS 100
#define M_COLOR_BONUS 300
#define M_COLORFUL_BONUS 900
#define M_RAINBOW_BONUS 2100
#define M_COLOR_BULLETS 100
#define M_COLORFUL_BULLETS 20
#define M_COLORFUL_COLORS 3
#define M_NEARBY_FREE 2 // the near bullets that earn nothing
#define M_NEARBY_MAX 20
#define M_NEARBY_POINTS 100
#define M_CLOSE_DISTANCE 8.0f
#define M_FAR_DISTANCE 96.0f
#define M_CLOSE_RATE 2.0f
#define M_FAR_RATE 1.2f
#define M_DISTANCE_SPAN 0.8f
#define M_BOSS_FULL_PULSE 0.8f
#define M_BOSS_FULL_RATE 1.5f
#define M_BOSS_BASE_RATE 1.2f
#define M_BOSS_SPAN 0.3f
#define M_TWO_SHOT_RATE 1.5f
#define M_SELF_RATE 1.2f
// The bullet types past this one have no colors that count.
#define M_LAST_COLORED_TYPE 11

typedef enum {
    M_RED,
    M_PURPLE,
    M_BLUE,
    M_CYAN,
    M_GREEN,
    M_YELLOW,
    M_ORANGE,
    M_COLOR_COUNT,
} M_COLOR;

// The color group of each bullet color, -1 for none.
static const int8_t m_ColorGroups[16] = {
    -1,     M_RED,   M_RED,   M_PURPLE, M_PURPLE, M_BLUE,   M_BLUE,   M_CYAN,
    M_CYAN, M_GREEN, M_GREEN, M_GREEN,  M_YELLOW, M_YELLOW, M_ORANGE, -1,
};

// Returns whether the box of size around pos lies inside the box of
// frame_size around center.
static bool M_Contains(
    const VEC3 pos, const float size, const VEC3 center, const VEC3 frame_size)
{
    const float half = size * 0.5f;
    const float half_w = frame_size.x * 0.5f;
    const float half_h = frame_size.y * 0.5f;
    return pos.x - half >= center.x - half_w
        && pos.x + half <= center.x + half_w
        && pos.y - half >= center.y - half_h
        && pos.y + half <= center.y + half_h;
}

static bool M_IsOffscreen(const VEC3 pos)
{
    return pos.x + M_TARGET_SIZE <= -M_HALF_WIDTH
        || pos.x - M_TARGET_SIZE >= M_HALF_WIDTH
        || pos.y + M_TARGET_SIZE <= 0.0f || pos.y - M_TARGET_SIZE >= M_HEIGHT;
}

// Counts the shown photo targets in the frame, and sets *distance to the
// closest one's from the frame's middle and *pulse to the most that a
// pulsing one's pulse has left.
static int32_t M_CountTargets(
    const VEC3 center, const VEC3 size, float *const distance,
    float *const pulse)
{
    int32_t count = 0;
    float closest = M_NO_TARGET_DISTANCE * M_NO_TARGET_DISTANCE;
    float highest = 0.0f;
    for (int32_t i = 0; i < ENEMY_POOL_PHOTO_TARGET_COUNT; i++) {
        const ENEMY *const target = g_EnemyPool->photo_targets[i];
        if (target == nullptr || target->flags.hidden
            || target->flags.untargetable || target->script.marker.shown) {
            continue;
        }
        if (M_IsOffscreen(target->pos)
            || !M_Contains(target->pos, M_TARGET_SIZE, center, size)) {
            continue;
        }
        const double dx = (double)target->pos.x - center.x;
        const double dy = (double)target->pos.y - center.y;
        const float d = X87_Sqrt((float)(dx * dx + dy * dy));
        if (d < closest) {
            closest = d;
        }
        const ECL_MARKER *const marker = &target->script.marker;
        if (marker->pulse_timer.current > 0) {
            const float left =
                marker->pulse_timer.elapsed / marker->pulse_duration.elapsed;
            if (left > highest) {
                highest = left;
            }
        }
        count++;
    }
    *distance = closest;
    *pulse = highest;
    return count;
}

int32_t PhotoScore_CountTargets(const VEC3 center, const VEC3 size)
{
    float distance = 0.0f;
    float pulse = 0.0f;
    return M_CountTargets(center, size, &distance, &pulse);
}

// Returns the points of a bullet in the frame, from those of the bullet
// before it, which a bullet wider than 64 pixels keeps.
static int32_t M_BulletPoints(const BULLET *const bullet, int32_t points)
{
    const ANM_SPRITE *const sprite = bullet->vm.sprite_data;
    if (sprite == nullptr || sprite->width <= M_WIDTH_TINY) {
        points = M_POINTS_TINY;
    } else if (sprite->width <= M_WIDTH_SMALL) {
        points = M_POINTS_SMALL;
    } else if (sprite->width <= M_WIDTH_MEDIUM) {
        points = M_POINTS_MEDIUM;
    } else if (sprite->width <= M_WIDTH_LARGE) {
        points = M_POINTS_LARGE;
    }
    if (bullet->speed >= M_FASTEST_SPEED) {
        points *= M_FASTEST_TIMES;
    } else if (bullet->speed >= M_FAST_SPEED) {
        // Rounds once, as the x87 keeps the products.
        const double over = (double)bullet->speed - M_FAST_SPEED;
        const double gain = (double)points * over * M_SPEED_GAIN;
        points += (int32_t)(gain / M_SPEED_RANGE);
    }
    return points - points % M_STEP;
}

// Adds the bonuses of the bullets' colors.
static int32_t M_ScoreColors(
    const BULLET *const first, int32_t score, uint32_t *const flags)
{
    int32_t counts[M_COLOR_COUNT] = {};
    for (const BULLET *b = first; b != nullptr; b = b->next_captured) {
        if (b->type > M_LAST_COLORED_TYPE || b->color < 0 || b->color >= 16) {
            continue;
        }
        const int32_t group = m_ColorGroups[b->color];
        if (group >= 0) {
            counts[group]++;
        }
    }
    int32_t colorful = 0;
    int32_t present = 0;
    for (int32_t c = 0; c < M_COLOR_COUNT; c++) {
        if (counts[c] >= M_COLOR_BULLETS) {
            *flags |= (uint32_t)PHOTO_SCORE_RED << c;
            score += M_COLOR_BONUS;
        }
    }
    for (int32_t c = 0; c < M_COLOR_COUNT; c++) {
        colorful += counts[c] >= M_COLORFUL_BULLETS ? 1 : 0;
        present += counts[c] >= 1 ? 1 : 0;
    }
    if (colorful >= M_COLORFUL_COLORS) {
        *flags |= PHOTO_SCORE_COLORFUL;
        score += M_COLORFUL_BONUS;
    }
    if (present >= M_COLOR_COUNT) {
        *flags |= PHOTO_SCORE_RAINBOW;
        score += M_RAINBOW_BONUS;
    }
    return score;
}

PHOTO_SCORE PhotoScore_Take(const VEC3 center, const VEC3 size, const VEC3 aya)
{
    PHOTO_SCORE photo = {};
    photo.nearby = BulletPool_CountNear(aya, M_NEAR_RADIUS);
    photo.nearby += LaserPool_CountNear(aya, M_NEAR_RADIUS);
    const int32_t pieces = LaserPool_CountInRect(center, size);
    const int32_t enemies = EnemyPool_PhotographRect(center, size);
    const BULLET *const first = BulletPool_CaptureRect(center, size);

    int32_t score = 0;
    int32_t points = 0;
    for (const BULLET *b = first; b != nullptr; b = b->next_captured) {
        photo.bullets++;
        points = M_BulletPoints(b, points);
        score += points;
    }
    score += enemies * M_ENEMY_POINTS;
    score += pieces * M_LASER_PIECE_POINTS;
    photo.base = score;

    float distance = 0.0f;
    float pulse = 0.0f;
    const bool target = M_CountTargets(center, size, &distance, &pulse) != 0;
    if (distance >= M_FAR_DISTANCE) {
        photo.distance_rate = M_FAR_RATE;
    } else if (distance <= M_CLOSE_DISTANCE) {
        photo.distance_rate = M_CLOSE_RATE;
    } else {
        const double share = ((double)distance - M_CLOSE_DISTANCE)
            / (M_FAR_DISTANCE - M_CLOSE_DISTANCE);
        photo.distance_rate = (float)(M_CLOSE_RATE - share * M_DISTANCE_SPAN);
    }
    if (pulse >= M_BOSS_FULL_PULSE) {
        photo.boss_rate = M_BOSS_FULL_RATE;
    } else {
        const double rate =
            (double)pulse * M_BOSS_SPAN / M_BOSS_FULL_PULSE + M_BOSS_BASE_RATE;
        photo.boss_rate = (float)rate;
    }
    const bool self = M_Contains(aya, M_SELF_SIZE, center, size);
    photo.flags |= target ? PHOTO_SCORE_TARGET : 0;
    photo.flags |= self ? PHOTO_SCORE_SELF : 0;
    photo.flags |= pulse > 0.0f ? PHOTO_SCORE_BOSS_RATE : 0;
    if (target != self && photo.bullets == 0) {
        photo.flags |= PHOTO_SCORE_NO_BULLETS;
        score += M_NO_BULLETS_BONUS;
    } else if (!target && !self && photo.bullets == 0) {
        photo.flags |= PHOTO_SCORE_EMPTY;
    }
    if (photo.nearby > M_NEARBY_FREE) {
        const int32_t near =
            photo.nearby >= M_NEARBY_MAX ? M_NEARBY_MAX : photo.nearby;
        photo.nearby_bonus = near * M_NEARBY_POINTS;
        photo.flags |= PHOTO_SCORE_NEARBY;
    }
    score = M_ScoreColors(first, score, &photo.flags);

    // Each product rounds once, as the x87 keeps them.
    if (target && self) {
        photo.flags |= PHOTO_SCORE_TWO_SHOT;
        const double scaled = (double)score * photo.distance_rate;
        score = (int32_t)(scaled * M_TWO_SHOT_RATE * M_SELF_RATE);
    } else if (target) {
        score = (int32_t)((double)score * photo.distance_rate);
    } else if (self) {
        score = (int32_t)((double)score * M_SELF_RATE);
    }
    if (pulse > 0.0f) {
        score = (int32_t)((double)score * photo.boss_rate);
    }
    score = (int32_t)((double)score * g_Session->score_multiplier);
    photo.score = score - score % M_STEP;
    return photo;
}

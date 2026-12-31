#include "th11/enemy/ripple.h"

#include "th11/angle.h"
#include "th11/d3dx.h"
#include "th11/playfield.h"
#include "th11/spell_card.h"

#include "core/base/color.h"
#include "core/base/result.h"
#include "core/math/common.h"
#include "core/math/x87.h"

// The points of the grid across and down.
#define M_GRID_POINTS 17
// The radius that a ripple starts at.
#define M_START_RADIUS 16.0f
// The radius that a ripple grows by each frame until it reaches its limit.
#define M_GROWTH 2.0
// The space between the disc and the edge of its grid.
#define M_MARGIN 20.0
// The pixels that the middle of the disc pushes its points outward.
#define M_PUSH 32.0
// The pixels that the middle of the disc sways.
#define M_SWAY 8.0f

// The spell whose ripples are faint: they push and sway less, and fade in.
#define M_FAINT_CARD 0xad
#define M_FAINT_PUSH 4.0
#define M_FAINT_SWAY 1.0f
// A faint ripple is clear below this radius.
#define M_FAINT_FADE_FROM 32.0f
// A faint ripple is opaque from this radius.
#define M_FAINT_FADE_TO 64.0f

void EnemyRipple_Start(
    ENEMY_RIPPLE *const ripple, const float limit, const uint32_t color)
{
    EnemyRipple_Destroy(ripple);
    ripple->limit = limit;
    ripple->radius = M_START_RADIUS;
    ripple->color = color;
    if (limit > 0.0f) {
        // A grid that cannot be made stays empty: the ripple still grows
        // but draws nothing.
        Result_Ignore(
            Mesh_Create(&ripple->mesh, M_GRID_POINTS, M_GRID_POINTS, false));
    }
}

// Moves each channel of a point's color from white toward color by
// weight, and sets its alpha.
static uint32_t M_Color(
    const uint32_t color, const float weight, const uint8_t alpha)
{
    uint32_t result = COLOR_BYTE(alpha, 3);
    for (int32_t i = 0; i < 3; i++) {
        const int32_t channel = (int32_t)((color >> (i * 8)) & 0xff);
        const double value = 255.0 - weight * (float)(255 - channel);
        result |= COLOR_BYTE((uint8_t)(int32_t)value, i);
    }
    return result;
}

// Returns the alpha of a faint ripple's middle at radius.
static uint8_t M_FaintAlpha(const float radius)
{
    if (radius < M_FAINT_FADE_FROM) {
        return 0;
    }
    if (radius < M_FAINT_FADE_TO) {
        const double scale = 1.0 / (M_FAINT_FADE_TO - M_FAINT_FADE_FROM);
        const double faded = (radius - (double)M_FAINT_FADE_FROM) * 255.0;
        return (uint8_t)(int32_t)(faded * scale);
    }
    return 255;
}

void EnemyRipple_Update(ENEMY_RIPPLE *const ripple, const VEC3 pos)
{
    if (!(ripple->limit > 0.0f)) {
        return;
    }
    MESH *const mesh = &ripple->mesh;
    // The grid takes this frame's radius; the growth shows from the next.
    const float radius = ripple->radius;
    const bool faint = g_SpellCard->card == M_FAINT_CARD;
    const float sway = faint ? M_FAINT_SWAY : M_SWAY;
    if (ripple->radius < ripple->limit) {
        ripple->radius = (float)(ripple->radius + M_GROWTH);
    }
    const uint8_t alpha = M_FaintAlpha(ripple->radius);
    const float extent = (float)(radius * 2.0 + M_MARGIN * 2);
    const float left = (float)((pos.x - radius) - M_MARGIN);
    const float top = (float)((pos.y - radius) - M_MARGIN);
    Mesh_Reset(mesh, left, top, extent, extent);
    // The grid's points are in screen pixels.
    const VEC3 center = Playfield_ToScreen(pos);
    const float squared_radius = radius * radius;
    float phase_x = ripple->phase.x;
    float phase_y = ripple->phase.y;
    for (int32_t i = 0; i < mesh->rows * mesh->columns; i++) {
        ANM_VERTEX *const vertex = &mesh->vertices[i];
        VEC3 *const point = &mesh->positions[i];
        const VEC3 difference = Vec3_Sub(*point, center);
        const float distance =
            difference.x * difference.x + difference.y * difference.y;
        const float remainder = squared_radius - distance;
        if (remainder >= 0.0f) {
            const float weight = remainder / squared_radius;
            const uint8_t point_alpha =
                faint ? (uint8_t)(int32_t)(alpha * weight) : 255;
            vertex->color = M_Color(ripple->color, weight, point_alpha);
            const double push = faint ? M_FAINT_PUSH : M_PUSH;
            VEC3 delta = Vec3_Scale(
                D3dx_Vec3Normalize(difference), (float)(weight * push));
            delta.x = X87_Sin(phase_x) * weight * sway + delta.x;
            delta.y = X87_Sin(phase_y) * weight * sway + delta.y;
            vertex->pos.x += delta.x;
            vertex->pos.y += delta.y;
            vertex->pos.z = 0.0f;
            point->z = 0.0f;
        } else {
            vertex->color &= 0x00ffffff;
        }
        phase_x = Angle_Normalize((float)(phase_x + MATH_PI_RATIO(1, 32)));
        phase_y = Angle_Normalize((float)(phase_y - MATH_PI_RATIO(1, 64)));
    }
    ripple->phase.x =
        Angle_Normalize((float)(ripple->phase.x + MATH_PI_RATIO(1, 16)));
    ripple->phase.y =
        Angle_Normalize((float)(ripple->phase.y + MATH_PI_RATIO(1, 32)));
}

void EnemyRipple_Destroy(ENEMY_RIPPLE *const ripple)
{
    Mesh_Destroy(&ripple->mesh);
    *ripple = (ENEMY_RIPPLE) {};
}

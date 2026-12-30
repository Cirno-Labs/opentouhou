#include "core/gfx/draw.h"

#include "core/base/array.h"
#include "core/base/assert.h"
#include "core/base/hash_map.h"
#include "core/base/log.h"
#include "core/base/memory.h"
#include "core/gfx/backend.h"
#include "core/math/common.h"

#include <math.h>
#include <string.h>

#define M_NONE (-1)

typedef struct {
    uint64_t id;
    int32_t view;
    int32_t object;
    bool has_motion;
    GFX_MOTION motion;
    bool has_uv_scroll;
    VEC2 uv_scroll;
    bool repeat;
    int32_t partner;
} M_QUAD;

typedef enum {
    M_SPLIT_OK,
    M_SPLIT_ZERO_SCALE,
    M_SPLIT_SHEAR,
} M_SPLIT;

typedef struct {
    VEC3 scale;
    VEC4 rotation;
    VEC3 translation;
} M_POSE;

typedef struct {
    MAT4 world;
    VEC3 local[4];
    M_SPLIT split;
    M_POSE pose;
    bool turns;
    VEC4 turned_from;
} M_OBJECT;

typedef struct {
    uint32_t id;
    VIEWPORT viewport;
    float offset_x;
    float offset_y;
    uint32_t pretransformed;
} M_VIEW_KEY;

static_assert(sizeof(M_VIEW_KEY) == 10 * sizeof(uint32_t));

typedef struct {
    int32_t view;
    bool shared;
} M_KEY_VIEWS;

typedef struct {
    int32_t count;
    int32_t view;
} M_ID_VIEWS;

typedef enum {
    M_COMMAND_CLEAR,
    M_COMMAND_TARGET,
    M_COMMAND_UPLOAD,
    M_COMMAND_INDICES,
    M_COMMAND_PALETTE,
} M_COMMAND_KIND;

typedef struct {
    M_COMMAND_KIND kind;
    GFX_TEXTURE *texture;
    GFX_RECT rectangle;
    void *pixels;
    int32_t at_batch;
    int32_t view;
    uint32_t flags;
    GFX_COLOR color;
} M_COMMAND;

typedef ARRAY(GFX_VERTEX) M_VERTEX_ARRAY;
typedef ARRAY(M_QUAD) M_QUAD_ARRAY;
typedef ARRAY(GFX_BATCH) M_BATCH_ARRAY;
typedef ARRAY(M_COMMAND) M_COMMAND_ARRAY;
typedef ARRAY(GFX_VIEW) M_VIEW_ARRAY;
typedef ARRAY(GFX_PASS_VIEW) M_PASS_VIEW_ARRAY;
typedef HASH_MAP(uint64_t, int32_t) M_QUAD_INDEX;
typedef HASH_MAP(M_VIEW_KEY, M_KEY_VIEWS) M_VIEW_INDEX;
typedef HASH_MAP(uint32_t, M_ID_VIEWS) M_VIEW_ID_INDEX;
typedef ARRAY(int32_t) M_PARTNER_ARRAY;
typedef ARRAY(M_OBJECT) M_OBJECT_ARRAY;
typedef ARRAY(uint32_t) M_NUMBER_ARRAY;
typedef ARRAY(GFX_PASS_OBJECT) M_RECORD_ARRAY;

typedef struct {
    M_VERTEX_ARRAY vertices;
    M_QUAD_ARRAY quads;
    M_BATCH_ARRAY batches;
    M_COMMAND_ARRAY commands;
    M_VIEW_ARRAY views;
    M_QUAD_INDEX quad_ids;
    M_VIEW_INDEX view_keys;
    M_VIEW_ID_INDEX view_ids;
    M_PARTNER_ARRAY view_partners;
    M_OBJECT_ARRAY objects;
    M_NUMBER_ARRAY numbers;
    M_RECORD_ARRAY records;
    GFX_COLOR clear;
    GFX_KEEP keep;
    bool drawn;
    bool cut;
} M_TICK;

typedef struct {
    GFX_TEXTURE *texture;
    void *handle;
} M_RETIRED;

typedef ARRAY(M_RETIRED) M_RETIRED_ARRAY;

typedef struct {
    const GFX_BACKEND *backend;
    bool started;
    GFX_KEEP keep;
    int32_t width;
    int32_t height;
    M_TICK ticks[2];
    int32_t current;
    bool in_tick;
    GFX_TEXTURE *target;
    int32_t view;
    int32_t flushed;
    M_RETIRED_ARRAY retired;
    M_PASS_VIEW_ARRAY pass_views;
    M_VERTEX_ARRAY blended;
    bool screen_16bit; // the depth the backend holds
    bool takes_objects; // as the backend's takes_objects
    bool warned_records;
} M_FRONTEND;

static M_FRONTEND m_Frontend;
static GFX_PAIR_STATS m_PairStats;
static bool m_Screen16Bit;

static M_TICK *M_Current(void)
{
    return &m_Frontend.ticks[m_Frontend.current];
}

static M_TICK *M_Previous(void)
{
    return &m_Frontend.ticks[1 - m_Frontend.current];
}

static void M_InitTick(M_TICK *const tick)
{
    Array_Create(&tick->vertices, &g_HeapAllocator);
    Array_Create(&tick->quads, &g_HeapAllocator);
    Array_Create(&tick->batches, &g_HeapAllocator);
    Array_Create(&tick->commands, &g_HeapAllocator);
    Array_Create(&tick->views, &g_HeapAllocator);
    HashMap_Create(&tick->quad_ids, &g_HeapAllocator);
    HashMap_Create(&tick->view_keys, &g_HeapAllocator);
    HashMap_Create(&tick->view_ids, &g_HeapAllocator);
    Array_Create(&tick->view_partners, &g_HeapAllocator);
    Array_Create(&tick->objects, &g_HeapAllocator);
    Array_Create(&tick->numbers, &g_HeapAllocator);
    Array_Create(&tick->records, &g_HeapAllocator);
    Array_Append(&tick->records, (GFX_PASS_OBJECT) {});
    tick->drawn = false;
    tick->cut = false;
}

static void M_FreeCommands(M_TICK *const tick)
{
    for (int32_t i = 0; i < tick->commands.count; i++) {
        Mem_Free(tick->commands.items[i].pixels);
    }
    Array_Clear(&tick->commands);
}

static void M_ClearTick(M_TICK *const tick)
{
    Array_Clear(&tick->vertices);
    Array_Clear(&tick->quads);
    Array_Clear(&tick->batches);
    M_FreeCommands(tick);
    Array_Clear(&tick->views);
    HashMap_Clear(&tick->quad_ids);
    HashMap_Clear(&tick->view_keys);
    HashMap_Clear(&tick->view_ids);
    Array_Clear(&tick->view_partners);
    Array_Clear(&tick->objects);
    Array_Clear(&tick->numbers);
    Array_Clear(&tick->records);
    Array_Append(&tick->records, (GFX_PASS_OBJECT) {});
    tick->drawn = false;
    tick->cut = false;
}

static void M_FreeTick(M_TICK *const tick)
{
    Array_Free(&tick->vertices);
    Array_Free(&tick->quads);
    Array_Free(&tick->batches);
    M_FreeCommands(tick);
    Array_Free(&tick->commands);
    Array_Free(&tick->views);
    HashMap_Free(&tick->quad_ids);
    HashMap_Free(&tick->view_keys);
    HashMap_Free(&tick->view_ids);
    Array_Free(&tick->view_partners);
    Array_Free(&tick->objects);
    Array_Free(&tick->numbers);
    Array_Free(&tick->records);
}

static void M_ReleaseRetired(void)
{
    for (int32_t i = m_Frontend.retired.count - 1; i >= 0; i--) {
        const M_RETIRED *const retired = &m_Frontend.retired.items[i];
        if (retired->handle != nullptr) {
            m_Frontend.backend->free_texture(retired->handle);
        }
        Mem_Free(retired->texture);
    }
    Array_Clear(&m_Frontend.retired);
}

static bool M_SameMatrix(const MAT4 *const a, const MAT4 *const b)
{
    for (int32_t row = 0; row < 4; row++) {
        for (int32_t col = 0; col < 4; col++) {
            if (a->m[row][col] != b->m[row][col]) {
                return false;
            }
        }
    }
    return true;
}

static bool M_SameColor(const GFX_COLOR a, const GFX_COLOR b)
{
    return a.red == b.red && a.green == b.green && a.blue == b.blue
        && a.alpha == b.alpha;
}

static bool M_SameView(const GFX_VIEW *const a, const GFX_VIEW *const b)
{
    return a->id == b->id && M_SameMatrix(&a->view, &b->view)
        && M_SameMatrix(&a->projection, &b->projection)
        && a->viewport.x == b->viewport.x && a->viewport.y == b->viewport.y
        && a->viewport.width == b->viewport.width
        && a->viewport.height == b->viewport.height
        && a->viewport.min_z == b->viewport.min_z
        && a->viewport.max_z == b->viewport.max_z
        && a->fog.enabled == b->fog.enabled && a->fog.mode == b->fog.mode
        && a->fog.begin == b->fog.begin && a->fog.end == b->fog.end
        && M_SameColor(a->fog.color, b->fog.color)
        && a->pretransformed == b->pretransformed && a->offset_x == b->offset_x
        && a->offset_y == b->offset_y;
}

static bool M_SameState(const GFX_STATE *const a, const GFX_STATE *const b)
{
    return a->blend == b->blend
        && (a->blend != GFX_BLEND_CUSTOM
            || (a->source_factor == b->source_factor
                && a->destination_factor == b->destination_factor))
        && a->color_op == b->color_op && a->depth_test == b->depth_test
        && a->depth_write == b->depth_write && a->alpha_ref == b->alpha_ref
        && a->factor_color == b->factor_color && a->repeat == b->repeat
        && a->filter == b->filter;
}

static MAT4 M_MultiplyDxvk(const MAT4 *const a, const MAT4 *const b)
{
    MAT4 result;
    for (int32_t i = 0; i < 4; i++) {
        for (int32_t j = 0; j < 4; j++) {
            float sum = a->m[i][0] * b->m[0][j];
            sum += a->m[i][1] * b->m[1][j];
            sum += a->m[i][2] * b->m[2][j];
            sum += a->m[i][3] * b->m[3][j];
            result.m[i][j] = sum;
        }
    }
    return result;
}

static MAT4 M_OffsetProjection(
    const MAT4 *const projection, const VIEWPORT *const viewport, const float x,
    const float y)
{
    MAT4 shifted = *projection;
    const float dx = viewport->width > 0.0f ? x * 2.0f / viewport->width : 0.0f;
    const float dy =
        viewport->height > 0.0f ? -y * 2.0f / viewport->height : 0.0f;
    for (int32_t row = 0; row < 4; row++) {
        shifted.m[row][0] += dx * projection->m[row][3];
        shifted.m[row][1] += dy * projection->m[row][3];
    }
    return shifted;
}

static GFX_PASS_VIEW M_PassView(const GFX_VIEW *const view)
{
    const VIEWPORT *const viewport = &view->viewport;
    const MAT4 projection = M_OffsetProjection(
        &view->projection, viewport, view->offset_x, view->offset_y);
    MAT4 remap = {};
    remap.m[0][0] = viewport->width / 2.0f;
    remap.m[1][1] = -viewport->height / 2.0f;
    remap.m[2][2] = viewport->max_z - viewport->min_z;
    remap.m[3][0] = viewport->x + viewport->width / 2.0f;
    remap.m[3][1] = viewport->y + viewport->height / 2.0f;
    remap.m[3][2] = viewport->min_z;
    remap.m[3][3] = 1.0f;
    return (GFX_PASS_VIEW) {
        .view = view->view,
        .projection = Mat4_Multiply(&projection, &remap),
        .view_projection = Mat4_Multiply(&view->view, &view->projection),
        .fog = view->fog,
        .pretransformed = view->pretransformed,
        .offset_x = view->offset_x,
        .offset_y = view->offset_y,
        .min_z = viewport->min_z,
        .max_z = viewport->max_z,
        .scissor_x = viewport->x,
        .scissor_y = viewport->y,
        .scissor_width = viewport->width,
        .scissor_height = viewport->height,
    };
}

static void M_BuildPassViews(const M_VIEW_ARRAY *const views)
{
    Array_Clear(&m_Frontend.pass_views);
    for (int32_t i = 0; i < views->count; i++) {
        Array_Append(&m_Frontend.pass_views, M_PassView(&views->items[i]));
    }
}

static GFX_PASS_OUTPUT M_ScreenOutput(void)
{
    return (GFX_PASS_OUTPUT) {
        .width = m_Frontend.width,
        .height = m_Frontend.height,
        .scale_x = 1.0f,
        .scale_y = 1.0f,
        .rect = { 0, 0, m_Frontend.width, m_Frontend.height },
    };
}

static void M_AddView(M_TICK *const tick, const GFX_VIEW *const view)
{
    m_Frontend.view = tick->views.count;
    Array_Append(&tick->views, *view);
}

static uint32_t M_AddRecord(M_TICK *const tick, const MAT4 *const world)
{
    const GFX_VIEW *const view = &tick->views.items[m_Frontend.view];
    if (!m_Frontend.takes_objects || view->pretransformed) {
        return 0;
    }
    if (tick->records.count >= GFX_PASS_OBJECT_LIMIT) {
        if (!m_Frontend.warned_records) {
            m_Frontend.warned_records = true;
            LOG_WARNING(
                "A tick holds more than %d quads with a world",
                GFX_PASS_OBJECT_LIMIT - 1);
        }
        return 0;
    }
    Array_Append(&tick->records, GfxObject_Project(world, view));
    return (uint32_t)(tick->records.count - 1);
}

static void M_AddQuad(
    const GFX_STATE *const state, GFX_TEXTURE *const texture,
    const GFX_VERTEX vertices[4], const GFX_OBJECT *const object)
{
    if (!m_Frontend.in_tick) {
        return;
    }
    M_TICK *const tick = M_Current();
    const int32_t first = tick->vertices.count;
    const uint64_t id = object->id;
    if (id != 0) {
        bool duplicate;
        *HashMap_GetOrPut(&tick->quad_ids, id, &duplicate) = tick->quads.count;
#ifndef NDEBUG
        ASSERT(!duplicate);
#endif
    }
    const GFX_MOTION *const motion = object->motion;
    const VEC2 *const uv_scroll = object->uv_scroll;
    Array_Append(
        &tick->quads,
        ((M_QUAD) {
            .id = id,
            .view = m_Frontend.view,
            .object = object->world != nullptr ? tick->objects.count : M_NONE,
            .has_motion = motion != nullptr,
            .motion = motion != nullptr ? *motion : (GFX_MOTION) {},
            .has_uv_scroll = uv_scroll != nullptr,
            .uv_scroll = uv_scroll != nullptr ? *uv_scroll : (VEC2) {},
            .repeat = state->repeat,
            .partner = M_NONE,
        }));
    GFX_VERTEX drawn[4];
    memcpy(drawn, vertices, sizeof(drawn));
    uint32_t number = 0;
    if (object->world != nullptr) {
        M_OBJECT added = { .world = *object->world, .split = M_SPLIT_OK };
        for (int32_t i = 0; i < 4; i++) {
            added.local[i] = vertices[i].position;
        }
        Array_Append(&tick->objects, added);
        number = M_AddRecord(tick, object->world);
    }
    if (object->world != nullptr && number == 0) {
        for (int32_t i = 0; i < 4; i++) {
            drawn[i].position =
                Mat4_TransformCoord(vertices[i].position, object->world);
        }
    }
    Array_AppendSlice(&tick->vertices, drawn, 4);
    for (int32_t i = 0; i < 4; i++) {
        Array_Append(&tick->numbers, number);
    }
    GFX_BATCH *const last = tick->batches.count > m_Frontend.flushed
        ? &tick->batches.items[tick->batches.count - 1]
        : nullptr;
    if (last != nullptr && last->texture == texture
        && last->view == m_Frontend.view && M_SameState(&last->state, state)) {
        last->count += 4;
        return;
    }
    Array_Append(
        &tick->batches,
        ((GFX_BATCH) {
            .state = *state,
            .texture = texture,
            .view = m_Frontend.view,
            .first = first,
            .count = 4,
        }));
}

static M_VIEW_KEY M_KeyOf(const GFX_VIEW *const view)
{
    return (M_VIEW_KEY) {
        .id = view->id,
        .viewport = view->viewport,
        .offset_x = view->offset_x,
        .offset_y = view->offset_y,
        .pretransformed = view->pretransformed ? 1 : 0,
    };
}

static void M_IndexViews(M_TICK *const tick)
{
    for (int32_t i = 0; i < tick->views.count; i++) {
        const GFX_VIEW *const view = &tick->views.items[i];
        if (view->id == 0) {
            continue;
        }
        bool found = false;
        M_KEY_VIEWS *const views =
            HashMap_GetOrPut(&tick->view_keys, M_KeyOf(view), &found);
        if (!found) {
            views->view = i;
            M_ID_VIEWS *const ids = HashMap_GetOrPut(&tick->view_ids, view->id);
            ids->count++;
            ids->view = i;
        } else if (!M_SameView(&tick->views.items[views->view], view)) {
            views->shared = true;
        }
    }
    for (int32_t i = 0; i < tick->views.count; i++) {
        const GFX_VIEW *const view = &tick->views.items[i];
        if (view->id == 0) {
            continue;
        }
        const M_KEY_VIEWS *const views =
            HashMap_Get(&tick->view_keys, M_KeyOf(view));
        if (views->shared) {
            m_PairStats.unpaired_views++;
        }
    }
}

static int32_t M_FindViewPartner(
    const M_TICK *const current, const M_TICK *const previous,
    const GFX_VIEW *const view)
{
    const M_VIEW_KEY key = M_KeyOf(view);
    if (HashMap_Get(&current->view_keys, key)->shared) {
        return M_NONE;
    }
    const M_KEY_VIEWS *views = HashMap_Get(&previous->view_keys, key);
    if (views == nullptr) {
        const M_ID_VIEWS *const ids = HashMap_Get(&current->view_ids, view->id);
        const M_ID_VIEWS *const old =
            HashMap_Get(&previous->view_ids, view->id);
        if (old == nullptr || old->count != 1 || ids->count != 1) {
            return M_NONE;
        }
        const M_VIEW_KEY old_key = M_KeyOf(&previous->views.items[old->view]);
        views = HashMap_Get(&previous->view_keys, old_key);
    }
    return views->shared ? M_NONE : views->view;
}

static VEC3 M_Eye(const MAT4 *const view)
{
    float eye[3] = {};
    for (int32_t row = 0; row < 3; row++) {
        for (int32_t col = 0; col < 3; col++) {
            eye[row] -= view->m[3][col] * view->m[row][col];
        }
    }
    return (VEC3) { eye[0], eye[1], eye[2] };
}

static void M_MeasureCameraStep(
    const GFX_VIEW *const previous, const GFX_VIEW *const current)
{
    const VEC3 from = M_Eye(&previous->view);
    const VEC3 to = M_Eye(&current->view);
    const float dx = to.x - from.x;
    const float dy = to.y - from.y;
    const float dz = to.z - from.z;
    const float step = sqrtf(dx * dx + dy * dy + dz * dz);
    if (step > m_PairStats.largest_camera_step) {
        m_PairStats.largest_camera_step = step;
    }
}

static VEC4 M_Quaternion(const float rows[3][3])
{
    const float trace = rows[0][0] + rows[1][1] + rows[2][2];
    VEC4 q = {};
    if (trace > 0.0f) {
        const float s = sqrtf(trace + 1.0f) * 2.0f;
        q = (VEC4) {
            (rows[1][2] - rows[2][1]) / s,
            (rows[2][0] - rows[0][2]) / s,
            (rows[0][1] - rows[1][0]) / s,
            0.25f * s,
        };
    } else if (rows[0][0] > rows[1][1] && rows[0][0] > rows[2][2]) {
        const float s =
            sqrtf(1.0f + rows[0][0] - rows[1][1] - rows[2][2]) * 2.0f;
        q = (VEC4) {
            0.25f * s,
            (rows[0][1] + rows[1][0]) / s,
            (rows[2][0] + rows[0][2]) / s,
            (rows[1][2] - rows[2][1]) / s,
        };
    } else if (rows[1][1] > rows[2][2]) {
        const float s =
            sqrtf(1.0f + rows[1][1] - rows[0][0] - rows[2][2]) * 2.0f;
        q = (VEC4) {
            (rows[0][1] + rows[1][0]) / s,
            0.25f * s,
            (rows[1][2] + rows[2][1]) / s,
            (rows[2][0] - rows[0][2]) / s,
        };
    } else {
        const float s =
            sqrtf(1.0f + rows[2][2] - rows[0][0] - rows[1][1]) * 2.0f;
        q = (VEC4) {
            (rows[2][0] + rows[0][2]) / s,
            (rows[1][2] + rows[2][1]) / s,
            0.25f * s,
            (rows[0][1] - rows[1][0]) / s,
        };
    }
    const float length = sqrtf(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
    return (VEC4) { q.x / length, q.y / length, q.z / length, q.w / length };
}

static float M_RowDot(const float a[3], const float b[3])
{
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

static M_SPLIT M_SplitWorld(const MAT4 *const world, M_POSE *const pose)
{
    const float zero_length = 1e-6f;
    const float skew = 1e-3f;
    if (world->m[0][3] != 0.0f || world->m[1][3] != 0.0f
        || world->m[2][3] != 0.0f || world->m[3][3] != 1.0f) {
        return M_SPLIT_SHEAR;
    }
    float rows[3][3] = {};
    float scale[3] = {};
    for (int32_t row = 0; row < 3; row++) {
        const float *const m = world->m[row];
        const float length = sqrtf(m[0] * m[0] + m[1] * m[1] + m[2] * m[2]);
        if (!(length > zero_length)) {
            return M_SPLIT_ZERO_SCALE;
        }
        scale[row] = length;
        for (int32_t col = 0; col < 3; col++) {
            rows[row][col] = m[col] / length;
        }
    }
    if (fabsf(M_RowDot(rows[0], rows[1])) > skew
        || fabsf(M_RowDot(rows[0], rows[2])) > skew
        || fabsf(M_RowDot(rows[1], rows[2])) > skew) {
        return M_SPLIT_SHEAR;
    }
    const float cross[3] = {
        rows[1][1] * rows[2][2] - rows[1][2] * rows[2][1],
        rows[1][2] * rows[2][0] - rows[1][0] * rows[2][2],
        rows[1][0] * rows[2][1] - rows[1][1] * rows[2][0],
    };
    if (M_RowDot(rows[0], cross) < 0.0f) {
        scale[1] = -scale[1];
        for (int32_t col = 0; col < 3; col++) {
            rows[1][col] = -rows[1][col];
        }
    }
    *pose = (M_POSE) {
        .scale = { scale[0], scale[1], scale[2] },
        .rotation = M_Quaternion(rows),
        .translation = { world->m[3][0], world->m[3][1], world->m[3][2] },
    };
    return M_SPLIT_OK;
}

static float M_QuaternionDot(const VEC4 a, const VEC4 b)
{
    return a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w;
}

static void M_PairWorld(M_OBJECT *const current, const M_OBJECT *const previous)
{
    m_PairStats.paired_worlds++;
    const M_SPLIT split =
        current->split != M_SPLIT_OK ? current->split : previous->split;
    if (split == M_SPLIT_ZERO_SCALE) {
        m_PairStats.zero_scale_worlds++;
        return;
    }
    if (split == M_SPLIT_SHEAR) {
        m_PairStats.sheared_worlds++;
        return;
    }
    if ((current->pose.scale.y < 0.0f) != (previous->pose.scale.y < 0.0f)) {
        m_PairStats.flipped_worlds++;
        return;
    }
    VEC4 from = previous->pose.rotation;
    if (M_QuaternionDot(from, current->pose.rotation) < 0.0f) {
        from = (VEC4) { -from.x, -from.y, -from.z, -from.w };
    }
    current->turns = true;
    current->turned_from = from;
}

static void M_Pair(M_TICK *const current, const M_TICK *const previous)
{
    M_IndexViews(current);
    const bool views_pair = previous->drawn && !current->cut;
    for (int32_t i = 0; i < current->views.count; i++) {
        const GFX_VIEW *const view = &current->views.items[i];
        const int32_t partner = views_pair && view->id != 0
            ? M_FindViewPartner(current, previous, view)
            : M_NONE;
        Array_Append(&current->view_partners, partner);
        if (partner != M_NONE) {
            M_MeasureCameraStep(&previous->views.items[partner], view);
        }
    }
    for (int32_t i = 0; i < current->objects.count; i++) {
        M_OBJECT *const object = &current->objects.items[i];
        object->split = M_SplitWorld(&object->world, &object->pose);
    }
    if (!previous->drawn) {
        return;
    }
    for (int32_t i = 0; i < current->quads.count; i++) {
        M_QUAD *const quad = &current->quads.items[i];
        const int32_t *const match = quad->id != 0
            ? HashMap_Get(&previous->quad_ids, quad->id)
            : nullptr;
        quad->partner = match != nullptr ? *match : M_NONE;
        if (quad->partner == M_NONE || quad->object == M_NONE) {
            continue;
        }
        const M_QUAD *const old = &previous->quads.items[quad->partner];
        if (old->object != M_NONE) {
            M_PairWorld(
                &current->objects.items[quad->object],
                &previous->objects.items[old->object]);
        }
    }
}

static float M_Lerp(const float a, const float b, const float t)
{
    return a + (b - a) * t;
}

static uint8_t M_BlendChannel(const uint8_t a, const uint8_t b, const float t)
{
    return (uint8_t)(M_Lerp(a, b, t) + 0.5f);
}

static GFX_COLOR M_BlendColor(
    const GFX_COLOR previous, const GFX_COLOR current, const float t)
{
    return (GFX_COLOR) {
        M_BlendChannel(previous.red, current.red, t),
        M_BlendChannel(previous.green, current.green, t),
        M_BlendChannel(previous.blue, current.blue, t),
        M_BlendChannel(previous.alpha, current.alpha, t),
    };
}

static GFX_VIEW M_BlendView(
    const GFX_VIEW *const previous, const GFX_VIEW *const current,
    const float t)
{
    GFX_VIEW view = *current;
    for (int32_t row = 0; row < 4; row++) {
        for (int32_t col = 0; col < 4; col++) {
            view.view.m[row][col] = M_Lerp(
                previous->view.m[row][col], current->view.m[row][col], t);
            view.projection.m[row][col] = M_Lerp(
                previous->projection.m[row][col],
                current->projection.m[row][col], t);
        }
    }
    view.viewport = (VIEWPORT) {
        M_Lerp(previous->viewport.x, current->viewport.x, t),
        M_Lerp(previous->viewport.y, current->viewport.y, t),
        M_Lerp(previous->viewport.width, current->viewport.width, t),
        M_Lerp(previous->viewport.height, current->viewport.height, t),
        M_Lerp(previous->viewport.min_z, current->viewport.min_z, t),
        M_Lerp(previous->viewport.max_z, current->viewport.max_z, t),
    };
    view.fog.begin = M_Lerp(previous->fog.begin, current->fog.begin, t);
    view.fog.end = M_Lerp(previous->fog.end, current->fog.end, t);
    view.fog.color = M_BlendColor(previous->fog.color, current->fog.color, t);
    return view;
}

static void M_BlendViews(const float t)
{
    const M_TICK *const current = M_Current();
    const M_TICK *const previous = M_Previous();
    Array_Clear(&m_Frontend.pass_views);
    for (int32_t i = 0; i < current->views.count; i++) {
        const GFX_VIEW *const view = &current->views.items[i];
        const int32_t partner = current->view_partners.items[i];
        const GFX_VIEW blended = partner != M_NONE
            ? M_BlendView(&previous->views.items[partner], view, t)
            : *view;
        Array_Append(&m_Frontend.pass_views, M_PassView(&blended));
    }
}

static float M_ShorterTurn(const float from, const float to)
{
    float turn = fmodf(to - from, 2.0f * MATH_PI);
    if (turn > MATH_PI) {
        turn -= 2.0f * MATH_PI;
    } else if (turn < -MATH_PI) {
        turn += 2.0f * MATH_PI;
    }
    return turn;
}

static float M_Ratio(const float to, const float from)
{
    return from != 0.0f ? to / from : 1.0f;
}

static void M_BlendSprite(
    GFX_VERTEX vertices[4], const GFX_MOTION *const previous,
    const GFX_MOTION *const current, const float t)
{
    const VEC2 center = {
        M_Lerp(previous->center.x, current->center.x, t),
        M_Lerp(previous->center.y, current->center.y, t),
    };
    const float ratio_x = M_Ratio(
        M_Lerp(previous->scale.x, current->scale.x, t), current->scale.x);
    const float ratio_y = M_Ratio(
        M_Lerp(previous->scale.y, current->scale.y, t), current->scale.y);
    const float turn =
        (t - 1.0f) * M_ShorterTurn(previous->rotation, current->rotation);
    const float sine = sinf(turn);
    const float cosine = cosf(turn);
    for (int32_t i = 0; i < 4; i++) {
        const float x = (vertices[i].position.x - current->center.x) * ratio_x;
        const float y = (vertices[i].position.y - current->center.y) * ratio_y;
        vertices[i].position.x = center.x + x * cosine + y * sine;
        vertices[i].position.y = center.y - x * sine + y * cosine;
    }
}

static void M_ViewPositions(
    const M_TICK *const tick, const int32_t index, VEC3 positions[4])
{
    const M_QUAD *const quad = &tick->quads.items[index];
    if (quad->object == M_NONE) {
        for (int32_t i = 0; i < 4; i++) {
            positions[i] = tick->vertices.items[index * 4 + i].position;
        }
        return;
    }
    const M_OBJECT *const object = &tick->objects.items[quad->object];
    for (int32_t i = 0; i < 4; i++) {
        positions[i] = Mat4_TransformCoord(object->local[i], &object->world);
    }
}

static VEC4 M_Slerp(const VEC4 from, const VEC4 to, const float t)
{
    const float dot = M_QuaternionDot(from, to);
    float a = 1.0f - t;
    float b = t;
    if (dot < 0.9995f) {
        const float angle = acosf(dot);
        const float sine = sinf(angle);
        a = sinf((1.0f - t) * angle) / sine;
        b = sinf(t * angle) / sine;
    }
    const VEC4 q = {
        a * from.x + b * to.x,
        a * from.y + b * to.y,
        a * from.z + b * to.z,
        a * from.w + b * to.w,
    };
    const float length = sqrtf(M_QuaternionDot(q, q));
    return (VEC4) { q.x / length, q.y / length, q.z / length, q.w / length };
}

static MAT4 M_BlendedWorld(
    const M_OBJECT *const previous, const M_OBJECT *const current,
    const float t)
{
    MAT4 world = Mat4_Identity();
    if (!current->turns) {
        for (int32_t row = 0; row < 4; row++) {
            for (int32_t col = 0; col < 4; col++) {
                world.m[row][col] = M_Lerp(
                    previous->world.m[row][col], current->world.m[row][col], t);
            }
        }
        return world;
    }
    const M_POSE *const from = &previous->pose;
    const M_POSE *const to = &current->pose;
    world =
        Mat4_RotationQuaternion(M_Slerp(current->turned_from, to->rotation, t));
    const float scale[3] = {
        M_Lerp(from->scale.x, to->scale.x, t),
        M_Lerp(from->scale.y, to->scale.y, t),
        M_Lerp(from->scale.z, to->scale.z, t),
    };
    for (int32_t row = 0; row < 3; row++) {
        for (int32_t col = 0; col < 3; col++) {
            world.m[row][col] *= scale[row];
        }
    }
    world.m[3][0] = M_Lerp(from->translation.x, to->translation.x, t);
    world.m[3][1] = M_Lerp(from->translation.y, to->translation.y, t);
    world.m[3][2] = M_Lerp(from->translation.z, to->translation.z, t);
    return world;
}

static void M_BlendWorld(
    GFX_VERTEX vertices[4], const M_OBJECT *const previous,
    const M_OBJECT *const current, const float t)
{
    const MAT4 world = M_BlendedWorld(previous, current, t);
    for (int32_t i = 0; i < 4; i++) {
        vertices[i].position = Mat4_TransformCoord(current->local[i], &world);
    }
}

static float M_ScrollStep(const float from, const float to, const bool repeat)
{
    const float step = to - from;
    return repeat ? step - roundf(step) : step;
}

static void M_BlendScroll(
    GFX_VERTEX vertices[4], const VEC2 *const previous,
    const M_QUAD *const quad, const float t)
{
    const float back = 1.0f - t;
    const float du =
        back * M_ScrollStep(previous->x, quad->uv_scroll.x, quad->repeat);
    const float dv =
        back * M_ScrollStep(previous->y, quad->uv_scroll.y, quad->repeat);
    for (int32_t k = 0; k < 4; k++) {
        vertices[k].uv.x -= du;
        vertices[k].uv.y -= dv;
    }
}

static void M_BlendVertices(const float t)
{
    const M_TICK *const current = M_Current();
    const M_TICK *const previous = M_Previous();
    Array_Clear(&m_Frontend.blended);
    Array_AppendSlice(
        &m_Frontend.blended, current->vertices.items, current->vertices.count);
    for (int32_t i = 0; i < current->quads.count; i++) {
        const M_QUAD *const quad = &current->quads.items[i];
        GFX_VERTEX *const vertices = &m_Frontend.blended.items[i * 4];
        VEC3 to[4];
        M_ViewPositions(current, i, to);
        for (int32_t k = 0; k < 4; k++) {
            vertices[k].position = to[k];
        }
        if (quad->partner == M_NONE) {
            continue;
        }
        const M_QUAD *const old = &previous->quads.items[quad->partner];
        const GFX_VERTEX *const before =
            &previous->vertices.items[quad->partner * 4];
        for (int32_t k = 0; k < 4; k++) {
            const GFX_COLOR was = before[k].color;
            const GFX_COLOR now = vertices[k].color;
            if (memcmp(&was, &now, sizeof(now)) != 0) {
                vertices[k].color = M_BlendColor(was, now, t);
            }
        }
        if (quad->has_uv_scroll && old->has_uv_scroll
            && (quad->uv_scroll.x != old->uv_scroll.x
                || quad->uv_scroll.y != old->uv_scroll.y)) {
            M_BlendScroll(vertices, &old->uv_scroll, quad, t);
        }
        if (quad->object != M_NONE && old->object != M_NONE) {
            M_BlendWorld(
                vertices, &previous->objects.items[old->object],
                &current->objects.items[quad->object], t);
            continue;
        }
        if (quad->has_motion && old->has_motion) {
            M_BlendSprite(vertices, &old->motion, &quad->motion, t);
            continue;
        }
        VEC3 from[4];
        M_ViewPositions(previous, quad->partner, from);
        for (int32_t k = 0; k < 4; k++) {
            vertices[k].position = (VEC3) {
                M_Lerp(from[k].x, to[k].x, t),
                M_Lerp(from[k].y, to[k].y, t),
                M_Lerp(from[k].z, to[k].z, t),
            };
        }
    }
}

static void M_ApplyCommand(const M_COMMAND *const command)
{
    const GFX_BACKEND *const backend = m_Frontend.backend;
    void *const handle = command->texture != nullptr
        ? GfxTexture_GetHandle(command->texture)
        : nullptr;
    switch (command->kind) {
    case M_COMMAND_CLEAR:
        backend->clear(
            command->flags, command->color,
            &m_Frontend.pass_views.items[command->view]);
        break;
    case M_COMMAND_TARGET:
        backend->set_target(handle);
        break;
    case M_COMMAND_UPLOAD: {
        const IMAGE image = {
            .width = command->rectangle.width,
            .height = command->rectangle.height,
            .pixels = command->pixels,
        };
        backend->upload_texture(handle, command->rectangle, &image);
        break;
    }
    case M_COMMAND_INDICES:
        backend->upload_indices(handle, command->rectangle, command->pixels);
        break;
    case M_COMMAND_PALETTE:
        backend->upload_palette(
            handle, command->rectangle.x, command->rectangle.width,
            command->pixels);
        break;
    }
}

static void M_RecordUpload(
    const M_COMMAND_KIND kind, GFX_TEXTURE *const texture,
    const GFX_RECT rectangle, const void *const pixels, const size_t size)
{
    Gfx_Flush();
    M_COMMAND command = {
        .kind = kind,
        .texture = texture,
        .rectangle = rectangle,
        .pixels = (void *)pixels,
    };
    if (m_Frontend.in_tick) {
        command.at_batch = M_Current()->batches.count;
        command.pixels = Mem_Alloc(size);
        memcpy(command.pixels, pixels, size);
        Array_Append(&M_Current()->commands, command);
    }
    M_ApplyCommand(&command);
}

static RESULT M_ApplyScreenDepth(void)
{
    if (m_Frontend.screen_16bit == m_Screen16Bit) {
        return OK;
    }
    m_Frontend.screen_16bit = m_Screen16Bit;
    m_Frontend.ticks[0].drawn = false;
    m_Frontend.ticks[1].drawn = false;
    if (m_Frontend.backend->set_screen_16bit == nullptr) {
        return OK;
    }
    return m_Frontend.backend->set_screen_16bit(m_Screen16Bit);
}

bool Gfx_IsStarted(void)
{
    return m_Frontend.started;
}

uint64_t Gfx_GetQuadId(const int32_t index)
{
    return Array_Get(&M_Current()->quads, index)->id;
}

int32_t Gfx_GetQuadCount(void)
{
    return M_Current()->quads.count;
}

GFX_QUAD_DRAW Gfx_GetQuadDraw(const int32_t index)
{
    const M_TICK *const tick = M_Current();
    const M_QUAD *const quad = Array_Get(&tick->quads, index);
    GFX_QUAD_DRAW draw = {
        .view = tick->views.items[quad->view],
        .world = Mat4_Identity(),
    };
    memcpy(
        draw.vertices, &tick->vertices.items[index * 4], sizeof(draw.vertices));
    if (quad->object != M_NONE) {
        const M_OBJECT *const object = &tick->objects.items[quad->object];
        draw.has_world = true;
        draw.world = object->world;
        for (int32_t i = 0; i < 4; i++) {
            draw.vertices[i].position = object->local[i];
        }
    }
    return draw;
}

GFX_PASS_OBJECT GfxObject_Project(
    const MAT4 *const world, const GFX_VIEW *const view)
{
    const MAT4 world_view = M_MultiplyDxvk(world, &view->view);
    return (GFX_PASS_OBJECT) {
        .world_view_projection =
            M_MultiplyDxvk(&world_view, &view->projection),
        .world_view_z = {
            world_view.m[0][2],
            world_view.m[1][2],
            world_view.m[2][2],
            world_view.m[3][2],
        },
    };
}

GFX_PASS_OUTPUT GfxOutput_Fit(
    const GFX_OUTPUT *const output, const int32_t width, const int32_t height)
{
    float scale = fminf(
        (float)output->width / (float)width,
        (float)output->height / (float)height);
    if (output->integer_scale && scale >= 1.0f) {
        scale = floorf(scale);
    }
    const int32_t fit_width = (int32_t)lroundf((float)width * scale);
    const int32_t fit_height = (int32_t)lroundf((float)height * scale);
    const GFX_RECT rect = {
        (output->width - fit_width) / 2,
        (output->height - fit_height) / 2,
        fit_width,
        fit_height,
    };
    return (GFX_PASS_OUTPUT) {
        .width = output->width,
        .height = output->height,
        .scale_x = (float)fit_width / (float)width,
        .scale_y = (float)fit_height / (float)height,
        .offset_x = (float)rect.x,
        .offset_y = (float)rect.y,
        .rect = rect,
        .border = output->border,
        .filter = output->filter,
    };
}

GFX_VIEW GfxView_GetScreen(void)
{
    GFX_VIEW view = {
        .view = Mat4_Identity(),
        .projection = Mat4_Identity(),
    };
    if (m_Frontend.width > 0 && m_Frontend.height > 0) {
        view.projection.m[0][0] = 2.0f / (float)m_Frontend.width;
        view.projection.m[1][1] = -2.0f / (float)m_Frontend.height;
        view.projection.m[3][0] = -1.0f;
        view.projection.m[3][1] = 1.0f;
        view.viewport = (VIEWPORT) {
            0.0f, 0.0f, (float)m_Frontend.width, (float)m_Frontend.height,
            0.0f, 1.0f,
        };
    }
    return view;
}

GFX_VIEW GfxView_OffsetPixels(
    const GFX_VIEW *const view, const float x, const float y)
{
    GFX_VIEW shifted = *view;
    shifted.offset_x += x;
    shifted.offset_y += y;
    return shifted;
}

RESULT Gfx_SetScreen16Bit(const bool on)
{
    m_Screen16Bit = on;
    if (!m_Frontend.started || m_Frontend.in_tick) {
        return OK;
    }
    return M_ApplyScreenDepth();
}

void Gfx_BeginTick(const GFX_COLOR clear)
{
    if (!m_Frontend.started) {
        return;
    }
    if (m_Frontend.in_tick) {
        Gfx_EndTick();
    }
    Result_Log(M_ApplyScreenDepth(), LOG_LEVEL_ERROR);
    M_ReleaseRetired();
    m_Frontend.current = 1 - m_Frontend.current;
    M_TICK *const tick = M_Current();
    M_ClearTick(tick);
    tick->clear = clear;
    tick->keep = m_Frontend.keep;
    m_Frontend.in_tick = true;
    m_Frontend.target = nullptr;
    m_Frontend.flushed = 0;
    const GFX_VIEW screen = GfxView_GetScreen();
    M_AddView(tick, &screen);
    const GFX_PASS_OUTPUT output = M_ScreenOutput();
    m_Frontend.backend->begin_pass(GFX_PASS_SCREEN, clear, &output, tick->keep);
}

void Gfx_SetPersistentScreen(const GFX_KEEP keep)
{
    m_Frontend.keep = keep;
}

RESULT Gfx_SetTarget(GFX_TEXTURE *const texture)
{
    if (!m_Frontend.started) {
        return OK;
    }
    FAIL_IF(!m_Frontend.in_tick, "Target switch outside a tick");
    FAIL_IF(
        texture != nullptr
            && (!GfxTexture_IsTarget(texture)
                || GfxTexture_GetWidth(texture) != m_Frontend.width
                || GfxTexture_GetHeight(texture) != m_Frontend.height),
        "Target must match the logical screen");
    FAIL_IF(
        m_Frontend.backend->set_target == nullptr,
        "Render targets are not supported by this backend");
    if (m_Frontend.target == texture) {
        return OK;
    }
    Gfx_Flush();
    const M_COMMAND command = {
        .kind = M_COMMAND_TARGET,
        .texture = texture,
        .at_batch = M_Current()->batches.count,
    };
    Array_Append(&M_Current()->commands, command);
    M_ApplyCommand(&command);
    m_Frontend.target = texture;
    return OK;
}

void Gfx_UploadTexture(
    GFX_TEXTURE *const texture, const GFX_RECT rect, const IMAGE *const image)
{
    M_RecordUpload(
        M_COMMAND_UPLOAD, texture, rect, image->pixels,
        (size_t)rect.width * (size_t)rect.height * 4);
}

void Gfx_UploadIndices(
    GFX_TEXTURE *const texture, const GFX_RECT rect,
    const uint8_t *const indices)
{
    M_RecordUpload(
        M_COMMAND_INDICES, texture, rect, indices,
        (size_t)rect.width * (size_t)rect.height);
}

void Gfx_UploadPalette(
    GFX_TEXTURE *const texture, const int32_t first, const int32_t count,
    const GFX_COLOR *const colors)
{
    M_RecordUpload(
        M_COMMAND_PALETTE, texture, (GFX_RECT) { first, 0, count, 1 }, colors,
        (size_t)count * sizeof(*colors));
}

void Gfx_SetView(const GFX_VIEW *const view)
{
    if (!m_Frontend.in_tick) {
        return;
    }
    M_TICK *const tick = M_Current();
    if (M_SameView(&tick->views.items[m_Frontend.view], view)) {
        return;
    }
    if (M_SameView(&tick->views.items[tick->views.count - 1], view)) {
        m_Frontend.view = tick->views.count - 1;
        return;
    }
    M_AddView(tick, view);
}

void Gfx_DrawObject(
    const GFX_STATE *const state, GFX_TEXTURE *const texture,
    const GFX_VERTEX vertices[4], const GFX_OBJECT *const object)
{
    M_AddQuad(state, texture, vertices, object);
}

void Gfx_DrawQuad(
    const GFX_STATE *const state, GFX_TEXTURE *const texture,
    const GFX_VERTEX vertices[4], const uint64_t id)
{
    const GFX_OBJECT object = { .id = id };
    Gfx_DrawObject(state, texture, vertices, &object);
}

void Gfx_DrawSprite(
    const GFX_STATE *const state, GFX_TEXTURE *const texture,
    const GFX_VERTEX vertices[4], const GFX_MOTION *const motion,
    const uint64_t id)
{
    const GFX_OBJECT object = { .motion = motion, .id = id };
    Gfx_DrawObject(state, texture, vertices, &object);
}

void Gfx_Clear(const uint32_t flags, const GFX_COLOR color)
{
    if (!m_Frontend.in_tick) {
        return;
    }
    Gfx_Flush();
    M_TICK *const tick = M_Current();
    M_BuildPassViews(&tick->views);
    Array_Append(
        &tick->commands,
        ((M_COMMAND) {
            .kind = M_COMMAND_CLEAR,
            .at_batch = tick->batches.count,
            .view = m_Frontend.view,
            .flags = flags,
            .color = color,
        }));
    m_Frontend.backend->clear(
        flags, color, &m_Frontend.pass_views.items[m_Frontend.view]);
}

void Gfx_EndTick(void)
{
    if (!m_Frontend.in_tick) {
        return;
    }
    Gfx_Flush();
    m_Frontend.backend->end_pass();
    m_Frontend.in_tick = false;
    m_Frontend.target = nullptr;
    M_Pair(M_Current(), M_Previous());
    M_Current()->drawn = true;
}

void Gfx_CutViews(void)
{
    if (m_Frontend.in_tick) {
        M_Current()->cut = true;
    }
}

GFX_PAIR_STATS Gfx_GetPairStats(void)
{
    return m_PairStats;
}

void Gfx_ResetPairStats(void)
{
    memset(&m_PairStats, 0, sizeof(m_PairStats));
}

RESULT Gfx_Present(
    const bool interpolate, const float t, const GFX_OUTPUT *const output)
{
    if (!m_Frontend.started || output->width <= 0 || output->height <= 0) {
        return OK;
    }
    FAIL_IF(!isfinite(t) || t < 0.0f || t > 1.0f, "Invalid blend factor");
    if (m_Frontend.in_tick) {
        Gfx_EndTick();
    }
    const GFX_PASS_OUTPUT fit =
        GfxOutput_Fit(output, m_Frontend.width, m_Frontend.height);
    const M_TICK *const current = M_Current();
    if (!current->drawn) {
        m_Frontend.backend->begin_pass(
            GFX_PASS_WINDOW, output->border, &fit, current->keep);
        m_Frontend.backend->end_pass();
        return OK;
    }
    if (!interpolate) {
        m_Frontend.backend->blit_screen(&fit);
        return OK;
    }
    M_BlendViews(t);
    M_BlendVertices(t);
    m_Frontend.backend->begin_pass(
        GFX_PASS_WINDOW, current->clear, &fit, current->keep);
    int32_t drawn = 0;
    for (int32_t i = 0; i < current->commands.count; i++) {
        const M_COMMAND *const command = &current->commands.items[i];
        if (command->at_batch > drawn) {
            m_Frontend.backend->draw(
                m_Frontend.pass_views.items, current->batches.items + drawn,
                command->at_batch - drawn, m_Frontend.blended.items, nullptr);
        }
        M_ApplyCommand(command);
        drawn = command->at_batch;
    }
    if (current->batches.count > drawn) {
        m_Frontend.backend->draw(
            m_Frontend.pass_views.items, current->batches.items + drawn,
            current->batches.count - drawn, m_Frontend.blended.items, nullptr);
    }
    m_Frontend.backend->end_pass();
    return OK;
}

void Gfx_Flush(void)
{
    M_TICK *const tick = M_Current();
    if (!m_Frontend.in_tick || tick->batches.count == m_Frontend.flushed) {
        return;
    }
    M_BuildPassViews(&tick->views);
    const GFX_PASS_OBJECTS objects = {
        .numbers = tick->numbers.items,
        .records = tick->records.items,
        .count = tick->records.count,
    };
    m_Frontend.backend->draw(
        m_Frontend.pass_views.items, tick->batches.items + m_Frontend.flushed,
        tick->batches.count - m_Frontend.flushed, tick->vertices.items,
        m_Frontend.takes_objects ? &objects : nullptr);
    m_Frontend.flushed = tick->batches.count;
}

void Gfx_StartDraw(
    const GFX_BACKEND *const backend, const int32_t width, const int32_t height)
{
    memset(&m_Frontend, 0, sizeof(m_Frontend));
    m_Frontend.backend = backend;
    m_Frontend.started = true;
    m_Frontend.width = width;
    m_Frontend.height = height;
    m_Frontend.takes_objects =
        backend->takes_objects != nullptr && backend->takes_objects();
    M_InitTick(&m_Frontend.ticks[0]);
    M_InitTick(&m_Frontend.ticks[1]);
    Array_Create(&m_Frontend.pass_views, &g_HeapAllocator);
    Array_Create(&m_Frontend.blended, &g_HeapAllocator);
    Array_Create(&m_Frontend.retired, &g_HeapAllocator);
}

void Gfx_StopDraw(void)
{
    M_ReleaseRetired();
    M_FreeTick(&m_Frontend.ticks[0]);
    M_FreeTick(&m_Frontend.ticks[1]);
    Array_Free(&m_Frontend.pass_views);
    Array_Free(&m_Frontend.blended);
    Array_Free(&m_Frontend.retired);
    memset(&m_Frontend, 0, sizeof(m_Frontend));
}

const GFX_BACKEND *Gfx_GetBackend(void)
{
    return m_Frontend.backend;
}

void Gfx_GetScreenSize(int32_t *const width, int32_t *const height)
{
    *width = m_Frontend.width;
    *height = m_Frontend.height;
}

void Gfx_RetireTexture(GFX_TEXTURE *const texture, void *const handle)
{
    if (m_Frontend.in_tick && m_Frontend.target == texture) {
        Result_Log(Gfx_SetTarget(nullptr), LOG_LEVEL_ERROR);
    }
    Array_Append(
        &m_Frontend.retired,
        ((M_RETIRED) { .texture = texture, .handle = handle }));
}

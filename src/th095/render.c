#include "th095/render.h"

#include "th095/anm.h"

#include "core/base/color.h"
#include "core/base/utils.h"
#include "core/gfx.h"
#include "core/math/common.h"
#include "stg/chain.h"
#include "stg/sse.h"

#include <math.h>

#define M_FRAME_PRIORITY 0
#define M_UPDATE_PRIORITY 9
#define M_NEAR 30.0f
#define M_FAR 1800.0f
#define M_DEFAULT_FOV MATH_PI_RATIO(1, 6)
// The lens of the flat camera.
#define M_FLAT_FOV MATH_PI_RATIO(1, 10)
#define M_FLAT_NEAR 1.0f
#define M_FLAT_FAR 10000.0f

typedef enum {
    M_LAYER_PLAIN,
    M_LAYER_UNSHAKEN, // drops the play area's shake first
    M_LAYER_FLAT_SCREEN, // selects the flat screen first
} M_LAYER_SETUP;

typedef struct {
    int16_t priority;
    int32_t layer;
    M_LAYER_SETUP setup;
} M_LAYER_DRAW;

static const M_LAYER_DRAW m_LayerDraws[] = {
    { 5, 0, M_LAYER_PLAIN },        { 7, 1, M_LAYER_PLAIN },
    { 8, 2, M_LAYER_PLAIN },        { 9, 3, M_LAYER_PLAIN },
    { 12, 4, M_LAYER_PLAIN },       { 15, 5, M_LAYER_PLAIN },
    { 17, 6, M_LAYER_UNSHAKEN },    { 24, 7, M_LAYER_FLAT_SCREEN },
    { 25, 8, M_LAYER_FLAT_SCREEN },
};

typedef struct {
    RENDER_CAMERA cameras[RENDER_STAGE_COUNT];
    RENDER_STAGE selected;
    bool flat; // whether the stage was selected with M_SelectFlat
    bool fog;
    VEC3 right; // from the camera selected last with Render_Select
    ANM_DRAW draw; // through the selected stage
    ANM_CAMERA anm_camera; // its view goes through the selected camera
    uint32_t clear_color;
} M_STATE;

static M_STATE m_State;
static CHAIN_ELEM m_FrameElem;
static CHAIN_ELEM m_UpdateElem;
static CHAIN_ELEM m_LayerElems[ARRAY_SIZE(m_LayerDraws)];

static GFX_COLOR M_Rgba(const uint32_t color)
{
    return (GFX_COLOR) {
        (uint8_t)(color >> 16),
        (uint8_t)(color >> 8),
        (uint8_t)color,
        (uint8_t)(color >> 24),
    };
}

RENDER_CAMERA *Render_GetCamera(const RENDER_STAGE stage)
{
    return &m_State.cameras[stage];
}

// Hands ANM the camera with view and projection on stage's viewport.
static void M_Apply(
    const RENDER_STAGE stage, const MAT4 *const view,
    const MAT4 *const projection)
{
    const RENDER_CAMERA *const camera = &m_State.cameras[stage];
    m_State.anm_camera = (ANM_CAMERA) {
        .view = {
            .view = *view,
            .projection = *projection,
            .viewport = camera->viewport,
            .fog = {
                .enabled = m_State.fog,
                .mode = GFX_FOG_PER_VERTEX,
                .begin = camera->fog_near,
                .end = camera->fog_far,
                .color = M_Rgba(camera->fog_color),
            },
            .id = ANM_VIEW_WORLD,
        },
        .right = m_State.right,
        .origin = camera->origin,
    };
    Anm_SetCamera(&m_State.anm_camera);
    Anm_SetFadeEye(m_State.cameras[RENDER_STAGE_PLAY_AREA].position);
    const uint32_t id =
        stage == RENDER_STAGE_PLAY_AREA ? ANM_VIEW_PLAY_AREA : ANM_VIEW_SCREEN;
    m_State.draw = Anm_GetScreenDraw();
    m_State.draw.view = Anm_GetScreenView(camera->viewport, id);
    m_State.selected = stage;
}

void Render_Select(const RENDER_STAGE stage)
{
    const RENDER_CAMERA *const camera = &m_State.cameras[stage];
    const VEC3 at = Vec3_Add(camera->position, camera->direction);
    const VEC3 eye = Vec3_Add(camera->position, camera->eye_offset);
    const VIEWPORT *const viewport = &camera->viewport;
    const float aspect = viewport->width / viewport->height;
    const MAT4 view = Sse_MatrixLookAtLH(eye, at, camera->up);
    const MAT4 projection =
        Mat4_PerspectiveFovLH(camera->fov, aspect, M_NEAR, M_FAR);
    m_State.right = Vec3_Normalize(Vec3_Cross(camera->direction, camera->up));
    m_State.flat = false;
    M_Apply(stage, &view, &projection);
}

// Like Render_Select, with the flat camera that looks straight at the
// viewport's pixels instead of the stage's own. Projected sprites keep the
// size of the camera selected last with Render_Select.
static void M_SelectFlat(const RENDER_STAGE stage)
{
    const VIEWPORT *const viewport = &m_State.cameras[stage].viewport;
    const float middle = viewport->width / 2.0f;
    const float half_height = viewport->height / 2.0f;
    const float aspect = viewport->width / viewport->height;
    const float distance = half_height / tanf(M_FLAT_FOV / 2.0f);
    const MAT4 view = Sse_MatrixLookAtLH(
        (VEC3) { middle, half_height, distance },
        (VEC3) { middle, half_height, 0.0f }, (VEC3) { 0.0f, -1.0f, 0.0f });
    const MAT4 projection =
        Mat4_PerspectiveFovLH(M_FLAT_FOV, aspect, M_FLAT_NEAR, M_FLAT_FAR);
    m_State.flat = true;
    M_Apply(stage, &view, &projection);
}

void Render_Reset(void)
{
    const RENDER_CAMERA base = {
        .position = { 0.0f, 0.0f, 1000.0f },
        .up = { 0.0f, 1.0f, 0.0f },
        .fov = M_DEFAULT_FOV,
    };
    RENDER_CAMERA *const play_area = &m_State.cameras[RENDER_STAGE_PLAY_AREA];
    *play_area = base;
    play_area->viewport =
        (VIEWPORT) { 128.0f, 16.0f, 384.0f, 448.0f, 0.0f, 1.0f };
    RENDER_CAMERA *const screen = &m_State.cameras[RENDER_STAGE_SCREEN];
    *screen = base;
    screen->viewport = (VIEWPORT) { 0.0f, 0.0f, 640.0f, 480.0f, 0.0f, 1.0f };
    m_State.clear_color = COLOR_ARGB(0xff, 0x00, 0x00, 0x00);
    m_State.fog = false;
    m_State.right = (VEC3) {};
    Anm_ResetDrawState();
    M_SelectFlat(RENDER_STAGE_SCREEN);
}

void Render_SetFog(const bool enabled)
{
    m_State.fog = enabled;
    if (m_State.flat) {
        M_SelectFlat(m_State.selected);
    } else {
        Render_Select(m_State.selected);
    }
}

const GFX_VIEW *Render_GetWorldView(void)
{
    return &m_State.anm_camera.view;
}

const ANM_DRAW *Render_GetDraw(void)
{
    return &m_State.draw;
}

void Render_SetClearColor(const uint32_t color)
{
    m_State.clear_color = color;
}

void Render_BeginCalc(void)
{
    M_SelectFlat(RENDER_STAGE_SCREEN);
}

void Render_BeginDraw(void)
{
    Render_SetFog(false);
}

static CHAIN_STATUS M_Frame(void *const arg)
{
    Render_Select(RENDER_STAGE_SCREEN);
    if (m_State.clear_color != 0) {
        Gfx_Clear(GFX_CLEAR_COLOR, M_Rgba(m_State.clear_color));
    }
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_Update(void *const arg)
{
    Anm_Update();
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_DrawLayer(void *const arg)
{
    const M_LAYER_DRAW *const layer = arg;
    if (layer->setup == M_LAYER_UNSHAKEN) {
        // Drops the selected stage's shake from ANM too, whichever it is,
        // but keeps the screen's for its next selection.
        m_State.cameras[RENDER_STAGE_PLAY_AREA].origin = (VEC2) {};
        m_State.anm_camera.origin = (VEC2) {};
        Anm_SetCamera(&m_State.anm_camera);
    } else if (layer->setup == M_LAYER_FLAT_SCREEN) {
        M_SelectFlat(RENDER_STAGE_SCREEN);
    }
    Anm_DrawLayer(layer->layer, &m_State.draw);
    return CHAIN_CONTINUE;
}

RESULT Render_Register(void)
{
    Chain_InitElem(&m_FrameElem, M_Frame, nullptr);
    MUST(Chain_AddDraw(&m_FrameElem, M_FRAME_PRIORITY));
    Chain_InitElem(&m_UpdateElem, M_Update, nullptr);
    MUST(Chain_AddCalc(&m_UpdateElem, M_UPDATE_PRIORITY));
    for (size_t i = 0; i < ARRAY_SIZE(m_LayerDraws); i++) {
        const M_LAYER_DRAW *const layer = &m_LayerDraws[i];
        Chain_InitElem(&m_LayerElems[i], M_DrawLayer, (void *)layer);
        MUST(Chain_AddDraw(&m_LayerElems[i], layer->priority));
    }
    return OK;
}

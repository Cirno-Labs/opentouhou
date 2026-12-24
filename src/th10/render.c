#include "th10/render.h"

#include "th10/anm.h"
#include "th10/playfield.h"

#include "core/base/color.h"
#include "core/base/utils.h"
#include "core/gfx.h"
#include "core/math/common.h"
#include "stg/chain.h"
#include "stg/sse.h"

#define M_FRAME_PRIORITY 1
#define M_FRAME_END_PRIORITY 0x32
#define M_UPDATE_SECONDARY_PRIORITY 8
#define M_UPDATE_PRIMARY_PRIORITY 26
#define M_NEAR 30.0f
#define M_FAR 1800.0f
#define M_DEFAULT_FOV MATH_PI_RATIO(1, 6)

// A draw element of the ANM layers: the layer that it draws, the stage
// that it selects first, or -1 to draw through the one selected last, and
// whether it drops the shake first.
typedef struct {
    int16_t priority;
    int32_t layer;
    int32_t stage;
    bool unshaken;
} M_LAYER_DRAW;

// Layers 17 and 18 are drawn by the modules that use them.
static const M_LAYER_DRAW m_LayerDraws[] = {
    { 9, 0, -1, false },
    { 11, 1, -1, false },
    { 13, 2, -1, false },
    { 15, 3, RENDER_STAGE_PLAY_AREA, false },
    { 16, 4, -1, false },
    { 17, 5, -1, false },
    { 18, 6, -1, false },
    { 19, 7, -1, false },
    { 21, 8, -1, false },
    { 23, 9, -1, false },
    { 24, 10, -1, false },
    { 26, 11, -1, false },
    { 28, 12, -1, false },
    { 33, 13, -1, false },
    { 36, 14, -1, true }, // 0x00448740
    { 41, 15, RENDER_STAGE_SCREEN, false },
    { 42, 16, RENDER_STAGE_SCREEN, false },
    { 45, ANM_LAYER_SECONDARY, RENDER_STAGE_SCREEN, false },
};

typedef struct {
    RENDER_CAMERA cameras[RENDER_STAGE_COUNT];
    RENDER_STAGE selected;
    bool fog;
    ANM_DRAW draw; // through the selected stage
    GFX_VIEW world_view; // through the selected stage's camera
    uint32_t clear_color;
    VEC2 shake;
} M_STATE;

static M_STATE m_State;
static CHAIN_ELEM m_FrameElem;
static CHAIN_ELEM m_FrameEndElem;
static CHAIN_ELEM m_UpdatePrimaryElem;
static CHAIN_ELEM m_UpdateSecondaryElem;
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

void Render_Reset(void)
{
    const RENDER_CAMERA base = {
        .position = { 0.0f, 0.0f, 1000.0f },
        .up = { 0.0f, 1.0f, 0.0f },
        .fov = M_DEFAULT_FOV,
    };
    RENDER_CAMERA *const play_area = &m_State.cameras[RENDER_STAGE_PLAY_AREA];
    *play_area = base;
    play_area->viewport = g_Playfield->viewport;
    RENDER_CAMERA *const screen = &m_State.cameras[RENDER_STAGE_SCREEN];
    *screen = base;
    screen->viewport = (VIEWPORT) { 0.0f, 0.0f, 640.0f, 480.0f, 0.0f, 1.0f };
    m_State.clear_color = COLOR_ARGB(0xff, 0x00, 0x00, 0x00);
    m_State.shake = (VEC2) {};
    m_State.fog = false;
    Render_Select(RENDER_STAGE_SCREEN);
}

RENDER_CAMERA *Render_GetCamera(const RENDER_STAGE stage)
{
    return &m_State.cameras[stage];
}

void Render_Select(const RENDER_STAGE stage)
{
    const RENDER_CAMERA *const camera = &m_State.cameras[stage];
    const VEC3 at = Vec3_Add(camera->position, camera->direction);
    const VEC3 eye = Vec3_Add(camera->position, camera->eye_offset);
    const VIEWPORT *const viewport = &camera->viewport;
    const float aspect = viewport->width / viewport->height;
    const ANM_CAMERA anm_camera = {
        .view = {
            .view = Sse_MatrixLookAtLH(eye, at, camera->up),
            .projection =
                Mat4_PerspectiveFovLH(camera->fov, aspect, M_NEAR, M_FAR),
            .viewport = *viewport,
            .fog = {
                .enabled = m_State.fog,
                .mode = GFX_FOG_PER_VERTEX,
                .begin = camera->fog_near,
                .end = camera->fog_far,
                .color = M_Rgba(camera->fog_color),
            },
            .id = ANM_VIEW_WORLD,
        },
        .right = Vec3_Normalize(Vec3_Cross(camera->direction, camera->up)),
        .origin = camera->origin,
    };
    Anm_SetCamera(&anm_camera);
    m_State.world_view = anm_camera.view;
    const uint32_t id =
        stage == RENDER_STAGE_PLAY_AREA ? ANM_VIEW_PLAY_AREA : ANM_VIEW_SCREEN;
    m_State.draw = Anm_GetScreenDraw();
    m_State.draw.view = Anm_GetScreenView(*viewport, id);
    m_State.selected = stage;
}

void Render_SetFog(const bool enabled)
{
    m_State.fog = enabled;
    Render_Select(m_State.selected);
}

const GFX_VIEW *Render_GetWorldView(void)
{
    return &m_State.world_view;
}

const ANM_DRAW *Render_GetDraw(void)
{
    return &m_State.draw;
}

void Render_SetShake(const VEC2 shake)
{
    m_State.shake = shake;
}

VEC2 Render_GetShake(void)
{
    return m_State.shake;
}

void Render_SetClearColor(const uint32_t color)
{
    m_State.clear_color = color;
}

static CHAIN_STATUS M_Frame(void *const arg)
{
    Anm_ResetColorModulation();
    Render_Select(RENDER_STAGE_SCREEN);
    Gfx_Clear(GFX_CLEAR_COLOR, M_Rgba(m_State.clear_color));
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_FrameEnd(void *const arg)
{
    m_State.shake = (VEC2) {};
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_UpdatePrimary(void *const arg)
{
    Anm_UpdatePrimary();
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_UpdateSecondary(void *const arg)
{
    Anm_UpdateSecondary();
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_DrawLayer(void *const arg)
{
    const M_LAYER_DRAW *const layer = arg;
    if (layer->unshaken) {
        // The original clears the shake and the sprites' origin, so that
        // this layer and the rest of the frame stand still.
        m_State.shake = (VEC2) {};
        m_State.cameras[RENDER_STAGE_PLAY_AREA].origin = (VEC2) {};
        Render_Select(m_State.selected);
    }
    if (layer->stage >= 0) {
        Render_Select(layer->stage);
    }
    Anm_DrawLayer(layer->layer, &m_State.draw);
    return CHAIN_CONTINUE;
}

RESULT Render_Register(void)
{
    Chain_InitElem(&m_FrameElem, M_Frame, nullptr);
    MUST(Chain_AddDraw(&m_FrameElem, M_FRAME_PRIORITY));
    Chain_InitElem(&m_FrameEndElem, M_FrameEnd, nullptr);
    MUST(Chain_AddDraw(&m_FrameEndElem, M_FRAME_END_PRIORITY));
    Chain_InitElem(&m_UpdateSecondaryElem, M_UpdateSecondary, nullptr);
    MUST(Chain_AddCalc(&m_UpdateSecondaryElem, M_UPDATE_SECONDARY_PRIORITY));
    Chain_InitElem(&m_UpdatePrimaryElem, M_UpdatePrimary, nullptr);
    MUST(Chain_AddCalc(&m_UpdatePrimaryElem, M_UPDATE_PRIMARY_PRIORITY));
    for (size_t i = 0; i < ARRAY_SIZE(m_LayerDraws); i++) {
        const M_LAYER_DRAW *const layer = &m_LayerDraws[i];
        Chain_InitElem(&m_LayerElems[i], M_DrawLayer, (void *)layer);
        MUST(Chain_AddDraw(&m_LayerElems[i], layer->priority));
    }
    return OK;
}

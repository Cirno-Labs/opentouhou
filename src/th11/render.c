#include "th11/render.h"

#include "th11/anm.h"
#include "th11/chain.h"
#include "th11/d3dx.h"
#include "th11/playfield.h"
#include "th11/settings.h"

#include "core/base/assert.h"
#include "core/base/color.h"
#include "core/base/hook.h"
#include "core/base/memory.h"
#include "core/base/utils.h"
#include "core/math/common.h"
#include "core/math/x87.h"

#include <string.h>

#define M_TEXT_SLOT 0

typedef struct {
    int16_t priority;
    int16_t layer;
} M_LAYER;

typedef struct {
    RENDER_CAMERA cameras[RENDER_STAGE_COUNT];
    RENDER_STAGE selected;
    bool perspective;
    bool fog;
    GFX_FOG device_fog;
    bool subscribed;
    bool viewport_overridden;
    ANM_DRAW draw;
    ANM_CAMERA anm_camera;
    GFX_VIEW world_view;
    uint32_t clear_color;
    VEC2 shake;
    GFX_TEXTURE *primary;
    GFX_TEXTURE *secondary;
    ANM_VM composites[3];
} M_STATE;

static const M_LAYER m_Layers[] = {
    { 4, 0 },
    { 6, 1 },
    { 8, 2 },
    { 10, 3 },
    { 12, 4 },
    { 15, 5 },
    { 16, 6 },
    { 17, 7 },
    { 18, 8 },
    { 19, 9 },
    { 21, 10 },
    { 23, 11 },
    { 24, 12 },
    { 26, 13 },
    { 28, 14 },
    { 32, 15 },
    { 34, 16 },
    { 36, 17 },
    { 39, 18 },
    { 40, 19 },
    { 48, 20 },
    { 49, 21 },
    { 50, 22 },
    { 60, 23 },
    { 61, 24 },
    { 62, ANM_LAYER_SECONDARY_FRONT },
    { 63, ANM_LAYER_SECONDARY },
};

static M_STATE m_State;
static CHAIN_ELEM m_Frame;
static CHAIN_ELEM m_SwitchSecondary;
static CHAIN_ELEM m_CompositePrimary;
static CHAIN_ELEM m_SwitchPrimary;
static CHAIN_ELEM m_CompositeSecondary;
static CHAIN_ELEM m_SwitchScreen;
static CHAIN_ELEM m_CompositeOverlay;
static CHAIN_ELEM m_FrameEnd;
static CHAIN_ELEM m_UpdatePrimary;
static CHAIN_ELEM m_UpdateSecondary;
static CHAIN_ELEM m_LayerElems[ARRAY_SIZE(m_Layers)];

static GFX_COLOR M_Unpack(const uint32_t color)
{
    return (GFX_COLOR) {
        (uint8_t)(color >> 16),
        (uint8_t)(color >> 8),
        (uint8_t)color,
        (uint8_t)(color >> 24),
    };
}

static void M_Select(const RENDER_STAGE stage, const bool perspective)
{
    ASSERT(stage >= 0 && stage < RENDER_STAGE_COUNT);
    RENDER_CAMERA *const camera = &m_State.cameras[stage];
    const VIEWPORT viewport = camera->viewport;
    const float aspect = viewport.width / viewport.height;
    VEC3 eye;
    VEC3 at;
    VEC3 up;
    float fov;
    float near;
    float far;
    if (perspective) {
        eye = Vec3_Add(camera->eye_offset, camera->position);
        at = Vec3_Add(camera->direction, camera->position);
        up = camera->up;
        fov = camera->fov;
        near = 30.0f;
        far = 1800.0f;
        camera->right =
            D3dx_Vec3Normalize(Vec3_Cross(camera->direction, camera->up));
    } else {
        const float x = viewport.width * 0.5f;
        const float y = viewport.height * 0.5f;
        eye = (VEC3) { x, y, y / X87_Tan(MATH_PI_RATIO(1, 20)) };
        at = (VEC3) { x, y, 0.0f };
        up = (VEC3) { 0.0f, -1.0f, 0.0f };
        fov = MATH_PI_RATIO(1, 10);
        near = 1.0f;
        far = 10000.0f;
    }
    ANM_CAMERA anm = {
        .view = {
            .view = D3dx_MatrixLookAtLH(eye, at, up),
            .projection = Mat4_PerspectiveFovLH(fov, aspect, near, far),
            .viewport = viewport,
            .fog = m_State.device_fog,
            .id = ANM_VIEW_WORLD + (uint32_t)stage * 2 + (perspective ? 1u : 0u),
        },
        .right = camera->right,
        .origin = { camera->origin.x + m_State.shake.x,
                    camera->origin.y + m_State.shake.y, },
        .position = camera->position,
        .fog_position = m_State.cameras[RENDER_STAGE_PLAY_AREA].position,
        .fog_start = m_State.cameras[RENDER_STAGE_PLAY_AREA].fog_near,
        .fog_color = {
            m_State.cameras[RENDER_STAGE_PLAY_AREA].fog_channels[2],
            m_State.cameras[RENDER_STAGE_PLAY_AREA].fog_channels[1],
            m_State.cameras[RENDER_STAGE_PLAY_AREA].fog_channels[0],
        },
    };
    m_State.anm_camera = anm;
    Anm_SetCamera(&anm);
    Anm_SetDistanceFade(camera->fog_near, camera->fog_far, camera->fog_color);
    m_State.world_view = anm.view;
    m_State.draw = Anm_GetScreenDraw();
    uint32_t id = ANM_VIEW_BACKGROUND;
    if (stage == RENDER_STAGE_SCREEN) {
        id = ANM_VIEW_SCREEN;
    } else if (stage == RENDER_STAGE_PLAY_AREA) {
        id = ANM_VIEW_PLAY_AREA;
    }
    m_State.draw.view = Anm_GetScreenView(viewport, id);
    m_State.draw.interpolate = true;
    m_State.selected = stage;
    m_State.perspective = perspective;
    m_State.viewport_overridden = false;
}

static void M_FreeTargets(void)
{
    m_State.primary = nullptr;
    m_State.secondary = nullptr;
    for (size_t i = 0; i < ARRAY_SIZE(m_State.composites); i++) {
        Anm_InitVm(&m_State.composites[i]);
    }
}

static void M_RefreshCamera(void)
{
    Anm_SetCamera(&m_State.anm_camera);
    if (m_State.viewport_overridden) {
        Anm_SetViewport(m_State.draw.view.viewport);
    }
}

static void M_FileFree(void *const arg, void *const data)
{
    if (*(const int32_t *)data == M_TEXT_SLOT) {
        M_FreeTargets();
    }
}

static void M_EnsureTargets(void)
{
    if (m_State.primary != nullptr || Anm_GetFile(M_TEXT_SLOT) == nullptr) {
        return;
    }
    GFX_TEXTURE *const primary =
        Anm_GetTexture(ANM_SLOT_TEXTURE(M_TEXT_SLOT, 2));
    GFX_TEXTURE *const secondary =
        Anm_GetTexture(ANM_SLOT_TEXTURE(M_TEXT_SLOT, 3));
    if (!GfxTexture_IsTarget(primary) || !GfxTexture_IsTarget(secondary)) {
        return;
    }
    m_State.primary = primary;
    m_State.secondary = secondary;
    Anm_StartScript(&m_State.composites[0], M_TEXT_SLOT, 81);
    Anm_StartScript(&m_State.composites[1], M_TEXT_SLOT, 82);
    Anm_StartScript(&m_State.composites[2], M_TEXT_SLOT, 81);
}

// Binds texture, or the screen when it is nullptr, as Direct3D 9's
// SetRenderTarget does: the viewport becomes the whole target until the next
// camera select.
static void M_BindTarget(GFX_TEXTURE *const texture)
{
    Result_Log(Gfx_SetTarget(texture), LOG_LEVEL_ERROR);
    int32_t width = 0;
    int32_t height = 0;
    if (texture == nullptr) {
        Gfx_GetScreenSize(&width, &height);
    } else {
        width = GfxTexture_GetWidth(texture);
        height = GfxTexture_GetHeight(texture);
    }
    Render_SetViewport((VIEWPORT) { 0, 0, (float)width, (float)height, 0, 1 });
}

static void M_ClearRegion(void)
{
    const GFX_VIEW view =
        Anm_GetScreenView(m_State.cameras[RENDER_STAGE_BACKGROUND].viewport, 0);
    Gfx_SetView(&view);
    Gfx_Clear(GFX_CLEAR_COLOR | GFX_CLEAR_DEPTH, M_Unpack(m_State.clear_color));
}

static void M_ClearScreen(const uint32_t color)
{
    const GFX_VIEW view = GfxView_GetScreen();
    Gfx_SetView(&view);
    Gfx_Clear(GFX_CLEAR_COLOR | GFX_CLEAR_DEPTH, M_Unpack(color));
}

static CHAIN_STATUS M_BeginFrame(void *const arg)
{
    M_EnsureTargets();
    Anm_ResetDrawState();
    m_State.shake = (VEC2) {};
    if (m_State.primary != nullptr) {
        M_ClearScreen(COLOR_WHITE);
        M_BindTarget(m_State.primary);
        M_ClearRegion();
    } else {
        M_ClearScreen(m_State.clear_color);
    }
    Render_SelectPerspective(RENDER_STAGE_SCREEN);
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_BindSecondary(void *const arg)
{
    if (m_State.primary != nullptr) {
        M_BindTarget(m_State.secondary);
        M_ClearRegion();
    }
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_BindPrimary(void *const arg)
{
    if (m_State.primary != nullptr) {
        M_BindTarget(m_State.primary);
        M_ClearRegion();
    }
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_BindScreen(void *const arg)
{
    if (m_State.primary != nullptr) {
        M_BindTarget(nullptr);
        M_ClearScreen(m_State.clear_color);
    }
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_DrawPrimary(void *const arg)
{
    if (m_State.primary != nullptr) {
        Anm_DrawSprite(&m_State.composites[0], &m_State.draw);
        Anm_DrawLayer(27, &m_State.draw);
        Gfx_Flush();
    }
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_DrawSecondary(void *const arg)
{
    if (m_State.primary != nullptr) {
        Anm_DrawSprite(&m_State.composites[1], &m_State.draw);
        Anm_DrawLayer(28, &m_State.draw);
        Gfx_Flush();
    }
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_DrawOverlay(void *const arg)
{
    if (m_State.primary != nullptr) {
        m_State.draw.part = 1;
        Anm_DrawSprite(&m_State.composites[2], &m_State.draw);
        m_State.draw.part = 0;
        Render_ClearOverlayColor();
        Gfx_Flush();
    }
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_EndFrame(void *const arg)
{
    Gfx_Flush();
    m_State.cameras[RENDER_STAGE_PLAY_AREA].origin = (VEC2) {};
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_StepPrimary(void *const arg)
{
    Anm_UpdatePrimary();
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_StepSecondary(void *const arg)
{
    Anm_UpdateSecondary();
    return CHAIN_CONTINUE;
}

static CHAIN_STATUS M_DrawLayer(void *const arg)
{
    const M_LAYER *const layer = arg;
    switch (layer->priority) {
    case 10:
        Render_Select(RENDER_STAGE_BACKGROUND);
        Render_SetFog(false);
        break;
    case 40:
        m_State.cameras[RENDER_STAGE_BACKGROUND].origin = (VEC2) {};
        m_State.shake = (VEC2) {};
        m_State.anm_camera.origin = (VEC2) {};
        M_RefreshCamera();
        break;
    case 48:
    case 63:
        Render_Select(RENDER_STAGE_SCREEN);
        break;
    case 62:
        Render_Select(RENDER_STAGE_PLAY_AREA);
        break;
    }
    Anm_DrawLayer(layer->layer, &m_State.draw);
    if (layer->priority == 62) {
        Render_Select(RENDER_STAGE_SCREEN);
    }
    return CHAIN_CONTINUE;
}

static RESULT M_AddDraw(
    CHAIN_ELEM *const element, CHAIN_STATUS (*const callback)(void *),
    const int16_t priority)
{
    Chain_InitElem(element, callback, nullptr);
    return Chain_AddDraw(element, priority);
}

void Render_ResetCameras(void)
{
    for (int32_t i = 0; i < RENDER_STAGE_COUNT; i++) {
        RENDER_CAMERA *const camera = &m_State.cameras[i];
        camera->position = (VEC3) { 0.0f, 0.0f, 1000.0f };
        camera->direction = (VEC3) {};
        camera->up = (VEC3) { 0.0f, 1.0f, 0.0f };
        camera->eye_offset = (VEC3) {};
        camera->fov = MATH_PI_RATIO(1, 6);
        camera->viewport =
            (VIEWPORT) { 0.0f, 0.0f, 640.0f, 480.0f, 0.0f, 1.0f };
    }
    m_State.cameras[RENDER_STAGE_SCREEN].position = (VEC3) {};
    // The stage's main enemy script runs once before the stage's first
    // update, and its effects read this camera.
    const ANM_STAGE_VIEW view = {
        .position = m_State.cameras[RENDER_STAGE_BACKGROUND].position,
    };
    Anm_SetStageView(&view);
}

void Render_Reset(void)
{
    Render_Shutdown();
    memset(&m_State, 0, sizeof(m_State));
    Render_ResetCameras();
    m_State.cameras[RENDER_STAGE_PLAY_AREA].viewport = g_Playfield->viewport;
    m_State.cameras[RENDER_STAGE_BACKGROUND].viewport =
        (VIEWPORT) { 13.0f, 0.0f, 422.0f, 480.0f, 0.0f, 1.0f };
    m_State.clear_color = COLOR_ARGB(0xff, 0, 0, 0);
    m_State.device_fog.enabled = true;
    m_State.device_fog.mode = GFX_FOG_PER_VERTEX;
    Render_SetFogParameters(1000.0f, 5000.0f, COLOR_ARGB(0xff, 160, 160, 160));
    Anm_ResetDrawState();
    Anm_SetDepthWrite(true);
    Render_SelectPerspective(RENDER_STAGE_SCREEN);
    Result_Log(
        Gfx_SetScreen16Bit(g_Settings->color == SETTINGS_COLOR_16),
        LOG_LEVEL_ERROR);
}

const RENDER_CAMERA *Render_GetCamera(const RENDER_STAGE stage)
{
    ASSERT(stage >= 0 && stage < RENDER_STAGE_COUNT);
    return &m_State.cameras[stage];
}

void Render_SetCamera(
    const RENDER_STAGE stage, const RENDER_CAMERA *const camera)
{
    ASSERT(stage >= 0 && stage < RENDER_STAGE_COUNT);
    m_State.cameras[stage] = *camera;
}

void Render_Select(const RENDER_STAGE stage)
{
    M_Select(stage, false);
}

void Render_SelectPerspective(const RENDER_STAGE stage)
{
    M_Select(stage, true);
}

void Render_SetViewport(const VIEWPORT viewport)
{
    m_State.viewport_overridden = true;
    m_State.draw.view.viewport = viewport;
    m_State.world_view.viewport = viewport;
    Anm_SetViewport(viewport);
}

void Render_SetFog(const bool enabled)
{
    if (m_State.fog == enabled) {
        return;
    }
    m_State.fog = enabled;
    m_State.device_fog.enabled = enabled;
    m_State.anm_camera.view.fog = m_State.device_fog;
    m_State.world_view.fog = m_State.device_fog;
    M_RefreshCamera();
}

void Render_SetFogParameters(
    const float near, const float far, const uint32_t color)
{
    m_State.device_fog.begin = near;
    m_State.device_fog.end = far;
    m_State.device_fog.color = M_Unpack(color);
    m_State.anm_camera.view.fog = m_State.device_fog;
    m_State.world_view.fog = m_State.device_fog;
    M_RefreshCamera();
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
    const VEC2 origin = m_State.cameras[m_State.selected].origin;
    m_State.anm_camera.origin =
        (VEC2) { origin.x + shake.x, origin.y + shake.y };
    M_RefreshCamera();
}

VEC2 Render_GetShake(void)
{
    return m_State.shake;
}

void Render_SetClearColor(const uint32_t color)
{
    m_State.clear_color = color;
}

RESULT Render_Register(void)
{
    MUST(Hook_Subscribe(ANM_EVENT_FILE_FREE, M_FileFree, nullptr));
    m_State.subscribed = true;
    MUST(M_AddDraw(&m_Frame, M_BeginFrame, 1));
    MUST(M_AddDraw(&m_SwitchSecondary, M_BindSecondary, 11));
    MUST(M_AddDraw(&m_CompositePrimary, M_DrawPrimary, 13));
    MUST(M_AddDraw(&m_SwitchPrimary, M_BindPrimary, 35));
    MUST(M_AddDraw(&m_CompositeSecondary, M_DrawSecondary, 37));
    MUST(M_AddDraw(&m_SwitchScreen, M_BindScreen, 46));
    MUST(M_AddDraw(&m_CompositeOverlay, M_DrawOverlay, 47));
    MUST(M_AddDraw(&m_FrameEnd, M_EndFrame, 68));
    Chain_InitElem(&m_UpdatePrimary, M_StepPrimary, nullptr);
    MUST(Chain_AddCalc(&m_UpdatePrimary, 26));
    Chain_InitElem(&m_UpdateSecondary, M_StepSecondary, nullptr);
    MUST(Chain_AddCalc(&m_UpdateSecondary, 8));
    for (size_t i = 0; i < ARRAY_SIZE(m_Layers); i++) {
        Chain_InitElem(&m_LayerElems[i], M_DrawLayer, (void *)&m_Layers[i]);
        MUST(Chain_AddDraw(&m_LayerElems[i], m_Layers[i].priority));
    }
    return OK;
}

void Render_PrepareTargets(void)
{
    M_EnsureTargets();
}

void Render_Shutdown(void)
{
    if (m_State.subscribed) {
        Hook_Unsubscribe(ANM_EVENT_FILE_FREE, M_FileFree, nullptr);
        m_State.subscribed = false;
    }
    M_FreeTargets();
}

void Render_InterruptPrimary(const int16_t interrupt)
{
    m_State.composites[0].pending_interrupt = interrupt;
}

void Render_StepPrimary(void)
{
    Anm_Step(&m_State.composites[0]);
}

void Render_SetOverlayColor(const uint32_t color)
{
    m_State.composites[2].color = color;
}

void Render_ClearOverlayColor(void)
{
    m_State.composites[2].color = COLOR_WHITE;
}

uint32_t Render_GetOverlayColor(void)
{
    return m_State.composites[2].color;
}

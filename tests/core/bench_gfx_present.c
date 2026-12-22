// Times one interpolated Gfx_Present of a tick of 1500 quads that all pair
// with the tick before, a third of them sprites with a motion and a third
// with a turning world: on the null backend, the blend alone, and on
// OpenGL, the blend and its uploads.

#include "core/base/log.h"
#include "core/gfx.h"
#include "core/gfx/backend.h"
#include "core/math/mat4.h"

#include <SDL3/SDL.h>
#include <math.h>
#include <stdio.h>

#define M_QUADS 1500
#define M_FRAMES 2000
#define M_WIDTH 640
#define M_HEIGHT 480

// Draws a tick of M_QUADS quads through one camera view, all moved by x.
static void M_DrawTick(const float x)
{
    Gfx_BeginTick((GFX_COLOR) { 0, 0, 0, 255 });
    GFX_VIEW view = GfxView_GetScreen();
    view.id = 1;
    view.view.m[3][0] = x;
    Gfx_SetView(&view);
    const GFX_STATE state = { .blend = GFX_BLEND_ALPHA };
    const GFX_COLOR white = { 255, 255, 255, 255 };
    for (int32_t i = 0; i < M_QUADS; i++) {
        const float left = (float)(i % 40) * 16.0f + x;
        const float top = (float)(i / 40) * 12.0f;
        const GFX_VERTEX vertices[4] = {
            { { left, top, 0.5f }, white, { 0.0f, 0.0f } },
            { { left + 16.0f, top, 0.5f }, white, { 1.0f, 0.0f } },
            { { left + 16.0f, top + 12.0f, 0.5f }, white, { 1.0f, 1.0f } },
            { { left, top + 12.0f, 0.5f }, white, { 0.0f, 1.0f } },
        };
        const uint64_t id = (uint64_t)i + 1;
        if (i % 3 == 1) {
            Gfx_DrawQuad(&state, nullptr, vertices, id);
            continue;
        }
        if (i % 3 == 2) {
            // Turns the quad about its center, through its world.
            const float angle = x * 0.25f;
            MAT4 world = Mat4_Identity();
            world.m[0][0] = cosf(angle);
            world.m[0][1] = sinf(angle);
            world.m[1][0] = -sinf(angle);
            world.m[1][1] = cosf(angle);
            world.m[3][0] = left + 8.0f;
            world.m[3][1] = top + 6.0f;
            GFX_VERTEX local[4];
            for (int32_t k = 0; k < 4; k++) {
                local[k] = vertices[k];
                local[k].position.x -= left + 8.0f;
                local[k].position.y -= top + 6.0f;
            }
            const GFX_OBJECT object = { .world = &world, .id = id };
            Gfx_DrawObject(&state, nullptr, local, &object);
            continue;
        }
        const GFX_MOTION motion = {
            .center = { left + 8.0f, top + 6.0f },
            .scale = { 1.0f, 1.0f },
            .rotation = x * 0.25f,
        };
        Gfx_DrawSprite(&state, nullptr, vertices, &motion, id);
    }
    Gfx_EndTick();
}

// Returns the microseconds of one present, averaged over M_FRAMES.
static double M_TimePresent(void)
{
    M_DrawTick(0.0f);
    M_DrawTick(1.0f);
    const GFX_OUTPUT output = { .width = M_WIDTH * 2, .height = M_HEIGHT * 2 };
    Result_Log(Gfx_Present(true, 0.5f, &output), LOG_LEVEL_ERROR);
    const uint64_t start = SDL_GetPerformanceCounter();
    for (int32_t i = 0; i < M_FRAMES; i++) {
        const float t = (float)(i % 16) / 16.0f;
        Result_Log(Gfx_Present(true, t, &output), LOG_LEVEL_ERROR);
    }
    const uint64_t ticks = SDL_GetPerformanceCounter() - start;
    const double seconds =
        (double)ticks / (double)SDL_GetPerformanceFrequency();
    return seconds * 1e6 / M_FRAMES;
}

// Leaves SDL and its window open when it fails, as the program then ends.
static RESULT M_TimeGl(double *const out)
{
    FAIL_IF(!SDL_Init(SDL_INIT_VIDEO), "%s", SDL_GetError());
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
    SDL_GL_SetAttribute(
        SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_Window *const window = SDL_CreateWindow(
        "bench", M_WIDTH, M_HEIGHT, SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN);
    FAIL_IF(window == nullptr, "%s", SDL_GetError());
    const SDL_GLContext context = SDL_GL_CreateContext(window);
    FAIL_IF(context == nullptr, "%s", SDL_GetError());
    MUST(Gfx_Init(window, M_WIDTH, M_HEIGHT));
    *out = M_TimePresent();
    Gfx_Shutdown();
    SDL_GL_DestroyContext(context);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return OK;
}

int main(void)
{
    const RESULT started =
        Gfx_InitBackend(&g_GfxBackendNull, nullptr, M_WIDTH, M_HEIGHT);
    if (!Result_Log(started, LOG_LEVEL_ERROR)) {
        return 1;
    }
    const double blend = M_TimePresent();
    Gfx_Shutdown();
    printf("null backend: %.1f us per present\n", blend);
    double gl = 0.0;
    if (!Result_Log(M_TimeGl(&gl), LOG_LEVEL_WARNING)) {
        printf("OpenGL: not started\n");
        return 0;
    }
    printf("OpenGL: %.1f us per present\n", gl);
    return 0;
}

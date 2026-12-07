#include "core/host/sdl/window.h"

#include "core/base/log.h"
#include "core/gfx.h"

#include <SDL3/SDL.h>
#include <stdint.h>

static SDL_Window *m_Window;
static SDL_GLContext m_GlContext;
static bool m_Vsync;
static bool m_Fullscreen;
// Holds the window mode asked for: -1 for none, 0 for windowed and 1 for
// fullscreen.
static int32_t m_FullscreenRequest = -1;

static void M_SetGlAttributes(void)
{
#ifdef __EMSCRIPTEN__
    // The browser offers WebGL 2, which is OpenGL ES 3.0.
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
#else
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
    SDL_GL_SetAttribute(
        SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
#endif
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
#ifdef __APPLE__
    // macOS offers a 3.3 core context only when it is forward-compatible.
    SDL_GL_SetAttribute(
        SDL_GL_CONTEXT_FLAGS, SDL_GL_CONTEXT_FORWARD_COMPATIBLE_FLAG);
#endif
}

RESULT SdlHost_OpenWindow(
    const char *const title, const int width, const int height)
{
    FAIL_IF(
        !SDL_Init(SDL_INIT_VIDEO), "Cannot initialize SDL: %s", SDL_GetError());
    M_SetGlAttributes();

    m_Window = SDL_CreateWindow(
        title, width, height, SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE);
    FAIL_IF(
        m_Window == nullptr, "Cannot create the window: %s", SDL_GetError());

    m_GlContext = SDL_GL_CreateContext(m_Window);
    FAIL_IF(
        m_GlContext == nullptr, "Cannot create an OpenGL 3.3 core context: %s",
        SDL_GetError());

    MUST(Gfx_Init(m_Window, width, height));

    m_Vsync = SDL_GL_SetSwapInterval(1);
    if (!m_Vsync) {
        LOG_INFO("Vsync is not available: %s", SDL_GetError());
    }
    return OK;
}

RESULT SdlHost_DrawFrame(const SDL_HOST_SETTINGS *const settings, const float t)
{
    int width;
    int height;
    SDL_GetWindowSizeInPixels(m_Window, &width, &height);
    const bool smooth = settings->scaling == SDL_HOST_SCALING_SMOOTH;
    const GFX_OUTPUT output = {
        .width = width,
        .height = height,
        .integer_scale = settings->scaling == SDL_HOST_SCALING_INTEGER,
        .border = { 0, 0, 0, 255 },
        .filter = smooth ? GFX_FILTER_LINEAR : GFX_FILTER_NEAREST,
    };
    return Gfx_Present(settings->interpolation, t, &output);
}

void SdlHost_SwapWindow(void)
{
    SDL_GL_SwapWindow(m_Window);
}

bool SdlHost_HasVsync(void)
{
    return m_Vsync;
}

void SdlHost_HandleWindowEvent(const SDL_Event *const event)
{
    if (event->type == SDL_EVENT_WINDOW_ENTER_FULLSCREEN) {
        m_Fullscreen = true;
    } else if (event->type == SDL_EVENT_WINDOW_LEAVE_FULLSCREEN) {
        m_Fullscreen = false;
    }
}

static RESULT M_SetFullscreen(const bool fullscreen)
{
    FAIL_IF(
        !SDL_SetWindowFullscreen(m_Window, fullscreen),
        "Cannot change fullscreen mode: %s", SDL_GetError());
    m_Fullscreen = fullscreen;
    return OK;
}

void SdlHost_SetFullscreen(const bool fullscreen)
{
    Result_Log(M_SetFullscreen(fullscreen), LOG_LEVEL_WARNING);
}

bool SdlHost_IsFullscreen(void)
{
    return m_Fullscreen;
}

void SdlHost_RequestFullscreen(const bool fullscreen)
{
    m_FullscreenRequest = fullscreen ? 1 : 0;
}

void SdlHost_ApplyFullscreenRequest(void)
{
    if (m_FullscreenRequest < 0) {
        return;
    }
    const bool fullscreen = m_FullscreenRequest != 0;
    m_FullscreenRequest = -1;
    if (fullscreen != m_Fullscreen) {
        SdlHost_SetFullscreen(fullscreen);
    }
}

void SdlHost_CloseWindow(void)
{
    Gfx_Shutdown();
    if (m_GlContext != nullptr) {
        SDL_GL_DestroyContext(m_GlContext);
    }
    if (m_Window != nullptr) {
        SDL_DestroyWindow(m_Window);
    }
}

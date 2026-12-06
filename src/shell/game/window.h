#pragma once

#include "core/base/result.h"
#include "shell/game/settings.h"

// Opens the game's window with its OpenGL context, switches it between
// windowed and fullscreen, and shows each display frame in it.

typedef union SDL_Event SDL_Event;

// Starts SDL's video and opens a window of title with an OpenGL context,
// and core/gfx in it for a screen of width by height pixels.
RESULT Shell_OpenWindow(const char *title, int width, int height);

// Draws the last tick into the window, t of the way to the next tick, as
// settings scale it.
RESULT Shell_DrawFrame(const SHELL_SETTINGS *settings, float t);

// Shows the frame that Shell_DrawFrame drew.
void Shell_SwapWindow(void);

// Returns whether the window waits for the display's vertical sync.
bool Shell_HasVsync(void);

// Follows a change of the window mode that event reports.
void Shell_HandleWindowEvent(const SDL_Event *event);

// Switches the window to fullscreen or windowed mode now. Logs a failure
// as a warning and keeps the mode.
void Shell_SetFullscreen(bool fullscreen);

// Returns whether the window is fullscreen.
bool Shell_IsFullscreen(void);

// Asks for the fullscreen or the windowed mode, as the fullscreen hotkey
// toggles it.
void Shell_RequestFullscreen(bool fullscreen);

// Switches to the mode that Shell_RequestFullscreen asked for, if any.
void Shell_ApplyFullscreenRequest(void);

// Closes core/gfx, the OpenGL context and the window.
void Shell_CloseWindow(void);

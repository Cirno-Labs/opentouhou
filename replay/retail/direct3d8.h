#pragma once

#include "core/base/result.h"
#include "core/image.h"

#include <windows.h>
#include <d3d8.h>
#include <stdio.h>

// Hooks module's Direct3DCreate8 so that every device it creates calls
// present before each Present. Returns whether module imports
// Direct3DCreate8.
bool Direct3d8_Install(
    HMODULE module, void (*present)(IDirect3DDevice8 *device));

// Makes the devices draw, or drop every draw, clear and presentation until
// the next call. They draw from Direct3d8_Install on.
void Direct3d8_SetDrawing(bool draw);

// Writes each draw of the devices to file, as replay/harness/draw_dump.h
// does, from 0 on, until the next call; nullptr writes none.
void Direct3d8_DumpDraws(FILE *file);

// Controls whether M_Present forwards to the real Present after reading the
// back buffer. Enabled by default; offscreen/lockstep runs can disable it.
void Direct3d8_SetPresenting(bool present);

// Reads device's back buffer, in X8R8G8B8, A8R8G8B8 or R5G6B5, as an RGBA8
// image with full alpha: into out's pixels when it has some, which must be
// the back buffer's size, else into a new image.
RESULT Direct3d8_ReadBackBuffer(IDirect3DDevice8 *device, IMAGE *out);

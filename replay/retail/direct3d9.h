#pragma once

#include "core/base/result.h"
#include "core/image.h"

#include <windows.h>
#include <stdio.h>

// Hooks a Direct3D 9 program as direct3d8.h hooks a Direct3D 8 one.

// Declares IDirect3DDevice9 alone, since d3d8.h and d3d9.h clash.
typedef struct IDirect3DDevice9 IDirect3DDevice9;

// Hooks module's Direct3DCreate9 so that every device it creates calls
// present before each Present. Returns whether module imports
// Direct3DCreate9.
bool Direct3d9_Install(
    HMODULE module, void (*present)(IDirect3DDevice9 *device));

// Makes the devices draw, or drop every draw, clear and presentation until
// the next call. They draw from Direct3d9_Install on.
void Direct3d9_SetDrawing(bool draw);

// Writes each draw of the devices to file, as replay/harness/draw_dump.h
// does, from 0 on, until the next call; nullptr writes none.
void Direct3d9_DumpDraws(FILE *file);

// Controls whether the devices forward Present to the real one. Enabled
// by default.
void Direct3d9_SetPresenting(bool present);

// Reads device's back buffer, in X8R8G8B8, A8R8G8B8 or R5G6B5, as an RGBA8
// image with full alpha: into out's pixels when it has some, which must be
// the back buffer's size, else into a new image.
RESULT Direct3d9_ReadBackBuffer(IDirect3DDevice9 *device, IMAGE *out);

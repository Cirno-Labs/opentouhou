#pragma once

#include <windows.h>

// Hooks a Direct3D 9 program as direct3d.h hooks a Direct3D 8 one, without
// screenshots or draw dumps.

// Hooks module's Direct3DCreate9 so that every device it creates calls
// present before each Present. Returns whether module imports
// Direct3DCreate9.
bool Direct3d9_Install(HMODULE module, void (*present)(void));

// Makes the devices draw, or drop every draw, clear and presentation until
// the next call. They draw from Direct3d9_Install on.
void Direct3d9_SetDrawing(bool draw);

// Controls whether the devices forward Present to the real one. Enabled
// by default.
void Direct3d9_SetPresenting(bool present);

#pragma once

#include <windows.h>

// Keeps a program's window active by dropping the messages that deactivate
// it or take its focus, so that the program keeps running its frames on a
// display without a window manager.

// Makes window ignore deactivation from now on and tells it that it is
// active. Only the first window that this is called with is kept.
void Window_KeepActive(HWND window);

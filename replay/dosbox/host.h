#pragma once

#include <stdint.h>

// Connects the places that dosbox-x.patch changes in DOSBox-X to host.cpp,
// which implements hook.h's host side. Every call does nothing without a
// library.

// Tells whether the library has set a site, so that the CPU core checks
// each instruction.
extern bool g_HarnessSites;
// Tells whether the library owns the VSync, and the vblank bit that it set.
extern bool g_HarnessOwnsVsync;
extern bool g_HarnessVblank;
// Tells whether the library pinned the clock, so that port accesses
// report to host.cpp.
extern bool g_HarnessPinned;

// Takes -harness LIBRARY out of the command line and everything from "--"
// on, then loads the library and attaches it. Exits with status 2 on an
// error.
void Harness_Load(int *argc, char **argv);

// Runs on_site when address is a site that has not just run. Returns
// whether the CPU core must stop before the instruction, because the
// registers changed, the CPU halted or emulation ends.
bool Harness_Site(uint32_t address);

// Keeps emulated time at the pinned clock after the CPU decoder ran, when
// busy says that it was the normal core, so that instructions take no
// time; otherwise the CPU halted and the clock takes the time that passed.
void Harness_Decoded(bool busy);

// Brings emulated time back to the pinned clock before the guest accesses
// a port, so that what the port answers or starts follows that clock.
void Harness_AccessPort(void);

// Records a PC-98 make/break code and returns whether ownership consumed it.
bool Harness_RecordKey(uint8_t code);

// Makes a read of a device's port that repeats the previous port access, a
// read of the same port at the same site with the same value and no halt
// between, wait as HLT does until the next event: polling waits. A port
// that no device answers never changes, so reading it never waits.
void Harness_ReadPort(uint16_t port, uint32_t value, bool device);

void Harness_Start(void);
void Harness_Exec(const char *path, uint16_t psp);
void Harness_Exit(uint16_t psp, uint8_t status);

// Returns the exit status of the emulator, given the one that it would
// return.
int Harness_Shutdown(int status);

// Draws the shown screen into 640 by 400 pixels; vga_draw.cpp gives it.
void Harness_Render(uint32_t *pixels);

// Copies raw graphics pages and the analog palette; vga_draw.cpp gives it.
void Harness_ReadGraphics(uint8_t *pages, uint8_t *palette);

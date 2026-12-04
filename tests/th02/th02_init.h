#pragma once

// Readies g_Program for scene inits as the program does at startup, over
// no files and a blank FONT.ROM; TestInit_End frees it all.

#include "tests/test.h"
#include "tests/th02/fakes/program.h"
#include "th02/program.h"

#include "core/base/arena.h"
#include "core/base/memory.h"
#include "core/io/reader.h"
#include "core/text/font_rom.h"
#include "core/vfs.h"

#define TEST_INIT_FONT_ROM_SIZE 288768

static inline void TestInit_Begin(void)
{
    Arena_Init(&g_Program.assets.arena, "scene inits", 1024 * 1024);
    fake_ProgramFiles = Vfs_Create(&g_HeapAllocator);
    uint8_t *const rom = Mem_AllocZ(TEST_INIT_FONT_ROM_SIZE);
    READER reader;
    Reader_OpenBuffer(&reader, rom, TEST_INIT_FONT_ROM_SIZE, nullptr);
    CHECK(Result_Ignore(FontRom_ReadT98(&reader, &g_Program.display.font.rom)));
    Reader_Close(&reader);
    Mem_Free(rom);
}

static inline void TestInit_End(void)
{
    FontRom_Free(g_Program.display.font.rom);
    g_Program.display.font.rom = nullptr;
    Vfs_Destroy(fake_ProgramFiles);
    fake_ProgramFiles = nullptr;
    Arena_Free(&g_Program.assets.arena);
}

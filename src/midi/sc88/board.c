// license:BSD-3-Clause
// copyright-holders:AJR, superctr

// Ported from MAME's src/mame/roland/roland_sc88.cpp, at MAME revision
// e1ff15862c475179f010c9b0581d7b399088c9d4.

#include "midi/sc88/board.h"

#include "core/hash/sha1.h"
#include "core/io/reader.h"
#include "core/vfs/mount.h"
#include "midi/sc88/h8500.h"
#include "midi/sc88/lsp.h"
#include "midi/sc88/sub.h"
#include "midi/sc88/xp.h"

#include <stdio.h>
#include <string.h>

// Sets how many board ticks one main CPU cycle (10 MHz) takes.
#define M_CPU_TICKS 1536
// Sets how many board ticks one XP cycle (8.192 MHz) takes.
#define M_XP_TICKS 1875
#define M_MICROSECOND (MIDI_SC88_TICK_RATE / 1000000)
// Sets how many board ticks one byte takes on a MIDI cable: ten bits at
// 31250 baud.
#define M_MIDI_BYTE_TICKS (320 * M_MICROSECOND)
// Sets how much later than one byte time the first byte after a pause
// lands. MAME's line starts a byte one bit late and takes it in half a bit
// before its stop bit ends.
#define M_MIDI_IDLE_TICKS (16 * M_MICROSECOND)
#define M_OUTPUT_TICKS (MIDI_SC88_TICK_RATE / MIDI_SC88_SAMPLE_RATE)
// Sets the longest stretch the main CPU runs ahead of the XP.
#define M_SLICE_TICKS (4 * M_MICROSECOND)
// Sets how long the board runs before its output starts. The SC-88Pro
// firmware mutes its output for its first 0.8 s, and drops MIDI early on.
#define M_BOOT_TICKS MIDI_SC88_TICK_RATE

#define M_RAM_SIZE 0x10000
#define M_MIDI_QUEUE 8192
#define M_FRAME_QUEUE 8
#define M_LCD_FIFO 13
#define M_SCALE (1.0f / (float)(1 << 23))

// Names the gate array registers the board acts on.
#define M_GA_INT_SOURCE 0x04
#define M_GA_INT_MASK 0x05
#define M_GA_LCD_STROBE 0x1e
#define M_GA_LCD_COMMAND 0x1f
#define M_GA_LCD_DATA 0x20

// Describes a control ROM that MAME knows.
typedef struct {
    MIDI_SC88_MODEL model;
    const char *sha1;
    // Is whether MAME loads the dump with each byte pair swapped.
    bool swapped;
} M_CONTROL_ROM;

// Describes a wave ROM chip that MAME knows.
typedef struct {
    MIDI_SC88_MODEL model;
    const char *sha1;
    const char *name;
} M_WAVE_ROM;

// Lists the control ROMs of each model, the preferred one first.
// clang-format off
static const M_CONTROL_ROM m_ControlRoms[] = {
    { MIDI_SC88_MODEL_SC88, "3bc9a68703bd09459283b6b45d01d08feaffb744", false },
    { MIDI_SC88_MODEL_SC88, "6a25d46b608b317d2604b6424fea7b50978b5d32", true },
    { MIDI_SC88_MODEL_SC88, "9291a4e4ac0fea9fb5a39777be501ab3d34877c8", true },
    { MIDI_SC88_MODEL_SC88, "3a20f8f8cefd0d5e1edb103046f6fe94bb73ac7a", true },
    { MIDI_SC88_MODEL_SC88PRO, "6d06f00a1f8195a76b3af600ca708003f9a3abdc", false },
    { MIDI_SC88_MODEL_SC88PRO, "19906eea7655bc105ef5077ce4fac10c21678225", false },
};
// clang-format on

// Lists the wave ROM chips of each model in address order.
// clang-format off
static const M_WAVE_ROM m_WaveRoms[] = {
    { MIDI_SC88_MODEL_SC88, "860dcd9804ded4cd46aab38bfc3764a1ad7a6b65", "sc88-pcm-ic-325.ic14" },
    { MIDI_SC88_MODEL_SC88, "ac95c26c46c40aacb944f5d45634c93bee9e6d90", "sc88-pcm-ic-326.ic8" },
    { MIDI_SC88_MODEL_SC88, "d88bf13c3d74097991b783295d95ccfae2c9282d", "sc88-pcm-ic-327.ic7" },
    { MIDI_SC88_MODEL_SC88, "03e70ae2efd190f41af24be01b1abaa84bfa93d9", "sc88-pcm-ic-328.ic6" },
    { MIDI_SC88_MODEL_SC88PRO, "1af429154193dfcda17d609fd73719750c133220", "roland-r01017834-378.ic20" },
    { MIDI_SC88_MODEL_SC88PRO, "5a453a1bd93d1ddee7cc809430768d4a08739d2b", "roland-r01017845-379.ic21" },
    { MIDI_SC88_MODEL_SC88PRO, "78b17450d969c23fba5e9e3f8e4cbc4178096674", "roland-r01124778-519.ic22" },
    { MIDI_SC88_MODEL_SC88PRO, "a6b29144b165248162bef8ba4cded49efa4f5b90", "roland-r01124789-520.ic23" },
    { MIDI_SC88_MODEL_SC88PRO, "e2ad5f0b2e5bdad84e42d080fc2e2fad523cb84b", "roland-r01124790-521.ic24" },
};
// clang-format on

// Gives the board wiring of the wave ROMs: wave address bit n comes from
// chip address bit m_AddressLines[n] within each 256 KiB block.
static const uint8_t m_AddressLines[18] = {
    0, 4, 2, 3, 1, 13, 7, 12, 5, 10, 16, 9, 6, 8, 14, 17, 11, 15,
};

// Gives the data wiring: data bit n comes from chip data bit
// m_DataLines[n].
static const uint8_t m_DataLines[8] = { 2, 0, 4, 5, 7, 6, 3, 1 };

// Holds a byte waiting on the MIDI cable.
typedef struct {
    uint8_t data;
    // Is when the byte's stop bit ends.
    uint64_t time;
} M_MIDI_BYTE;

// Holds one XP output frame.
typedef struct {
    float left;
    float right;
    // Is when the frame ended.
    uint64_t time;
} M_FRAME;

struct MIDI_SC88 {
    const ALLOCATOR *allocator;
    MIDI_SC88_MODEL model;
    MIDI_SC88_H8500 *cpu;
    MIDI_SC88_XP *xp;
    MIDI_SC88_SUB *sub;
    // Is the Pro's effect processor, nullptr on the SC-88.
    MIDI_SC88_LSP *lsp;
    uint8_t *rom;
    uint32_t rom_size;
    uint8_t *wave;
    uint32_t chip_size;
    uint32_t chips;
    uint8_t ram[M_RAM_SIZE];

    uint8_t ga_regs[0x100];
    uint8_t ga_int_mask;
    uint8_t ga_int_pending;
    uint8_t lcd_fifo_count;
    bool lcd_command_pending;
    // Is when the LCD transfer raises interrupt source 0, or MIDI_SC88_NEVER.
    uint64_t lcd_time;
    bool xp_int;
    bool lsp_mute;

    // Is the board time the XP has reached, in ticks.
    uint64_t time;
    uint64_t xp_cycles;

    M_MIDI_BYTE midi[M_MIDI_QUEUE];
    uint32_t midi_head;
    uint32_t midi_count;
    // Is when the MIDI cable is free for the next byte.
    uint64_t midi_free;

    M_FRAME frames[M_FRAME_QUEUE];
    uint32_t frame_head;
    uint32_t frame_count;

    // Is the frame before the output position.
    M_FRAME previous;
    // Is the frame after the output position.
    M_FRAME current;
    // Is the board time of the next output frame.
    uint64_t output_time;
};

// ---------------------------------------------------------------------------
// ROM identification

// Collects the ROMs found while listing the folder.
typedef struct {
    MIDI_SC88 *sc88;
    VFS *files;
    const char *folder;
    // Is the index in m_ControlRoms of the control ROM in sc88->rom, or -1.
    int control;
    bool wave_found[8];
} M_LOADER;

static bool M_HashIs(
    const void *const data, const size_t size, const char *const hex)
{
    char digest[SHA1_HEX_SIZE];
    Sha1_ToHex(Sha1_Compute(data, size), digest);
    return strcmp(digest, hex) == 0;
}

static void M_SwapPairs(uint8_t *const data, const size_t size)
{
    for (size_t i = 0; i + 1 < size; i += 2) {
        const uint8_t byte = data[i];
        data[i] = data[i + 1];
        data[i + 1] = byte;
    }
}

// Checks a file the size of the control ROM, as stored and byte-swapped,
// and keeps it when it beats the one found so far.
static void M_TryControl(M_LOADER *const loader, const uint8_t *const data)
{
    MIDI_SC88 *const sc88 = loader->sc88;
    const uint32_t size = sc88->rom_size;
    uint8_t *const swapped = Allocator_AllocZ(sc88->allocator, size);
    memcpy(swapped, data, size);
    M_SwapPairs(swapped, size);
    const int count = (int)(sizeof(m_ControlRoms) / sizeof(m_ControlRoms[0]));
    for (int i = 0; i < count; i++) {
        const M_CONTROL_ROM *const rom = &m_ControlRoms[i];
        if (rom->model != sc88->model) {
            continue;
        }
        if (loader->control >= 0 && loader->control <= i) {
            break;
        }
        const bool as_stored = M_HashIs(data, size, rom->sha1);
        if (!as_stored && !M_HashIs(swapped, size, rom->sha1)) {
            continue;
        }
        // MAME's region holds the dump, swapped when the entry says so.
        const bool swap = as_stored == rom->swapped;
        memcpy(sc88->rom, swap ? swapped : data, size);
        loader->control = i;
        break;
    }
    Allocator_Free(sc88->allocator, swapped, size);
}

// Places each chip-sized piece of a file that matches a wave chip.
static void M_TryWave(
    M_LOADER *const loader, const uint8_t *const data, const size_t size)
{
    MIDI_SC88 *const sc88 = loader->sc88;
    const int count = (int)(sizeof(m_WaveRoms) / sizeof(m_WaveRoms[0]));
    for (size_t offset = 0; offset < size; offset += sc88->chip_size) {
        const uint8_t *const piece = data + offset;
        char digest[SHA1_HEX_SIZE];
        Sha1_ToHex(Sha1_Compute(piece, sc88->chip_size), digest);
        uint32_t chip = 0;
        for (int i = 0; i < count; i++) {
            if (m_WaveRoms[i].model != sc88->model) {
                continue;
            }
            if (strcmp(digest, m_WaveRoms[i].sha1) == 0) {
                memcpy(
                    sc88->wave + chip * sc88->chip_size, piece,
                    sc88->chip_size);
                loader->wave_found[chip] = true;
            }
            chip++;
        }
    }
}

static void M_VisitFile(void *const user, const char *const name)
{
    M_LOADER *const loader = user;
    MIDI_SC88 *const sc88 = loader->sc88;
    char path[1024];
    const char *const separator = loader->folder[0] != '\0' ? "/" : "";
    snprintf(path, sizeof(path), "%s%s%s", loader->folder, separator, name);
    READER reader;
    if (!Result_Ignore(Vfs_Open(loader->files, path, VFS_IN_MEMORY, &reader))) {
        return;
    }
    const size_t size = Reader_Size(&reader);
    const size_t wave_size = (size_t)sc88->chip_size * sc88->chips;
    const bool control = size == sc88->rom_size;
    const bool wave =
        size > 0 && size % sc88->chip_size == 0 && size <= wave_size;
    if (control || wave) {
        const uint8_t *const data = Reader_Borrow(&reader, size);
        if (data != nullptr && control) {
            M_TryControl(loader, data);
        }
        if (data != nullptr && wave) {
            M_TryWave(loader, data, size);
        }
    }
    Reader_Close(&reader);
}

// Rewires the wave ROMs as the board does.
static void M_Descramble(MIDI_SC88 *const sc88)
{
    const uint32_t block = 0x40000;
    uint8_t data_map[256];
    for (int source = 0; source < 256; source++) {
        uint8_t data = 0;
        for (int bit = 0; bit < 8; bit++) {
            data |= (uint8_t)(((source >> m_DataLines[bit]) & 1) << bit);
        }
        data_map[source] = data;
    }
    uint32_t *const address_map =
        Allocator_AllocZ(sc88->allocator, block * sizeof(uint32_t));
    for (uint32_t i = 0; i < block; i++) {
        uint32_t address = 0;
        for (int bit = 0; bit < 18; bit++) {
            address |= ((i >> bit) & 1) << m_AddressLines[bit];
        }
        address_map[i] = address;
    }
    uint8_t *const scrambled = Allocator_AllocZ(sc88->allocator, block);
    const uint32_t size = sc88->chip_size * sc88->chips;
    for (uint32_t base = 0; base < size; base += block) {
        memcpy(scrambled, sc88->wave + base, block);
        for (uint32_t i = 0; i < block; i++) {
            sc88->wave[base + i] = data_map[scrambled[address_map[i]]];
        }
    }
    Allocator_Free(sc88->allocator, scrambled, block);
    Allocator_Free(sc88->allocator, address_map, block * sizeof(uint32_t));
}

static RESULT M_LoadRoms(
    MIDI_SC88 *const sc88, VFS *const files, const char *const folder)
{
    M_LOADER loader = {
        .sc88 = sc88,
        .files = files,
        .folder = folder,
        .control = -1,
    };
    Vfs_List(files, folder, M_VisitFile, &loader);
    char missing[1024] = "";
    size_t used = 0;
    if (loader.control < 0) {
        used += (size_t)snprintf(missing, sizeof(missing), " control ROM,");
    }
    const int count = (int)(sizeof(m_WaveRoms) / sizeof(m_WaveRoms[0]));
    uint32_t chip = 0;
    for (int i = 0; i < count && used < sizeof(missing); i++) {
        if (m_WaveRoms[i].model != sc88->model) {
            continue;
        }
        if (!loader.wave_found[chip]) {
            const char *const name = m_WaveRoms[i].name;
            const size_t left = sizeof(missing) - used;
            used +=
                (size_t)snprintf(missing + used, left, " wave ROM %s,", name);
        }
        chip++;
    }
    if (missing[0] != '\0') {
        missing[strlen(missing) - 1] = '\0';
        const char *const model =
            sc88->model == MIDI_SC88_MODEL_SC88PRO ? "SC-88Pro" : "SC-88";
        return FAIL("The %s ROMs in \"%s\" lack the%s", model, folder, missing);
    }
    M_Descramble(sc88);
    return OK;
}

// ---------------------------------------------------------------------------
// Gate array

static void M_GaIntUpdate(MIDI_SC88 *const sc88)
{
    const bool active = (sc88->ga_int_pending & ~sc88->ga_int_mask) != 0;
    MidiSc88H8500_SetInput(sc88->cpu, MIDI_SC88_H8500_INPUT_IRQ0, active);
}

static uint8_t M_GaRead(MIDI_SC88 *const sc88, const uint32_t offset)
{
    if (offset != M_GA_INT_SOURCE) {
        return sc88->ga_regs[offset];
    }
    // Returns 1 + the lowest pending source, 0 when none, and acknowledges
    // it.
    const uint8_t active = sc88->ga_int_pending & (uint8_t)~sc88->ga_int_mask;
    for (int source = 0; source < 8; source++) {
        if ((active >> source) & 1) {
            sc88->ga_int_pending &= (uint8_t)~(1 << source);
            M_GaIntUpdate(sc88);
            return (uint8_t)(source + 1);
        }
    }
    return 0;
}

static void M_GaWrite(
    MIDI_SC88 *const sc88, const uint32_t offset, const uint8_t data,
    const uint64_t now)
{
    sc88->ga_regs[offset] = data;
    if (offset == M_GA_INT_MASK) {
        sc88->ga_int_mask = data;
        M_GaIntUpdate(sc88);
    } else if (offset == M_GA_LCD_STROBE) {
        // The LCD takes 40 us per byte, plus one more, then raises source 0.
        const uint64_t bytes =
            sc88->lcd_fifo_count + (sc88->lcd_command_pending ? 1 : 0);
        sc88->lcd_command_pending = false;
        sc88->lcd_fifo_count = 0;
        sc88->lcd_time = now + 40 * M_MICROSECOND * (bytes + 1);
    } else if (offset == M_GA_LCD_COMMAND) {
        sc88->lcd_command_pending = true;
    } else if (offset >= M_GA_LCD_DATA && offset < M_GA_LCD_DATA + M_LCD_FIFO) {
        if (sc88->lcd_fifo_count < M_LCD_FIFO) {
            sc88->lcd_fifo_count++;
        }
    }
}

// ---------------------------------------------------------------------------
// Main CPU bus

// Names the devices on the main CPU bus.
typedef enum {
    M_DEVICE_NONE,
    M_DEVICE_ROM,
    M_DEVICE_RAM,
    M_DEVICE_XP,
    M_DEVICE_SUB,
    M_DEVICE_GA,
    M_DEVICE_LSP,
} M_DEVICE;

// Finds the device at address and sets *offset to the address within it.
static M_DEVICE M_Decode(
    const MIDI_SC88 *const sc88, const uint32_t address, uint32_t *const offset)
{
    if (sc88->model == MIDI_SC88_MODEL_SC88PRO) {
        if (address < 0x100000) {
            *offset = address;
            return M_DEVICE_ROM;
        }
        if (address >= 0xc00000 && address < 0xc10000) {
            *offset = address - 0xc00000;
            return M_DEVICE_RAM;
        }
        if (address >= 0xc80000 && address < 0xc84000) {
            *offset = address - 0xc80000;
            return M_DEVICE_XP;
        }
        if (address >= 0xe00000 && address < 0xe00100) {
            *offset = address - 0xe00000;
            return M_DEVICE_SUB;
        }
        if (address >= 0xefc100 && address < 0xefc200) {
            *offset = address - 0xefc100;
            return M_DEVICE_GA;
        }
        if (address >= 0xf00000 && address < 0xf00100) {
            *offset = address - 0xf00000;
            return M_DEVICE_LSP;
        }
        return M_DEVICE_NONE;
    }
    // The upper half of RAM also shows at 0x8000 and 0xE8000, over the ROM.
    if ((address >= 0x8000 && address < 0x10000)
        || (address >= 0xe8000 && address < 0xf0000)) {
        *offset = 0x8000 + (address & 0x7fff);
        return M_DEVICE_RAM;
    }
    if (address < 0x80000) {
        *offset = address;
        return M_DEVICE_ROM;
    }
    if (address >= 0x80000 && address < 0x90000) {
        *offset = address - 0x80000;
        return M_DEVICE_RAM;
    }
    if (address >= 0xe0000 && address < 0xe4000) {
        *offset = address - 0xe0000;
        return M_DEVICE_XP;
    }
    if (address >= 0xf0000 && address < 0xf0100) {
        *offset = address - 0xf0000;
        return M_DEVICE_SUB;
    }
    if (address >= 0xfc100 && address < 0xfc200) {
        *offset = address - 0xfc100;
        return M_DEVICE_GA;
    }
    return M_DEVICE_NONE;
}

static uint64_t M_CpuTime(const MIDI_SC88 *const sc88)
{
    return MidiSc88H8500_GetCycles(sc88->cpu) * M_CPU_TICKS;
}

static uint8_t M_Read8(void *const context, const uint32_t address)
{
    MIDI_SC88 *const sc88 = context;
    uint32_t offset = 0;
    switch (M_Decode(sc88, address, &offset)) {
    case M_DEVICE_ROM:
        return sc88->rom[offset];
    case M_DEVICE_RAM:
        return sc88->ram[offset];
    case M_DEVICE_XP: {
        // The XP is a 16-bit device: a byte read takes its lane.
        const uint16_t word = MidiSc88Xp_Read(sc88->xp, offset);
        return (uint8_t)((offset & 1) ? word : word >> 8);
    }
    case M_DEVICE_SUB:
        return MidiSc88Sub_Read(sc88->sub, offset, M_CpuTime(sc88));
    case M_DEVICE_GA:
        return M_GaRead(sc88, offset);
    case M_DEVICE_LSP:
        return MidiSc88Lsp_HostRead(sc88->lsp, offset);
    case M_DEVICE_NONE:
        break;
    }
    return 0;
}

static void M_Write8(
    void *const context, const uint32_t address, const uint8_t value)
{
    MIDI_SC88 *const sc88 = context;
    uint32_t offset = 0;
    switch (M_Decode(sc88, address, &offset)) {
    case M_DEVICE_RAM:
        sc88->ram[offset] = value;
        break;
    case M_DEVICE_XP: {
        // A byte write puts the byte in its lane and zeros the other.
        const uint16_t word = (offset & 1) ? value : (uint16_t)(value << 8);
        MidiSc88Xp_Write(sc88->xp, offset, word);
        break;
    }
    case M_DEVICE_SUB:
        MidiSc88Sub_Write(sc88->sub, offset, value, M_CpuTime(sc88));
        break;
    case M_DEVICE_GA:
        M_GaWrite(sc88, offset, value, M_CpuTime(sc88));
        break;
    case M_DEVICE_LSP:
        MidiSc88Lsp_HostWrite(sc88->lsp, offset, value);
        break;
    case M_DEVICE_ROM:
    case M_DEVICE_NONE:
        break;
    }
}

static uint16_t M_Read16(void *const context, const uint32_t address)
{
    MIDI_SC88 *const sc88 = context;
    uint32_t offset = 0;
    if (M_Decode(sc88, address, &offset) == M_DEVICE_XP) {
        return MidiSc88Xp_Read(sc88->xp, offset);
    }
    const uint8_t high = M_Read8(context, address);
    return (uint16_t)(high << 8 | M_Read8(context, address + 1));
}

static void M_Write16(
    void *const context, const uint32_t address, const uint16_t value)
{
    MIDI_SC88 *const sc88 = context;
    uint32_t offset = 0;
    if (M_Decode(sc88, address, &offset) == M_DEVICE_XP) {
        MidiSc88Xp_Write(sc88->xp, offset, value);
        return;
    }
    M_Write8(context, address, (uint8_t)(value >> 8));
    M_Write8(context, address + 1, (uint8_t)value);
}

static uint8_t M_ReadPort(void *const context, const MIDI_SC88_H8500_PORT port)
{
    const MIDI_SC88 *const sc88 = context;
    switch (port) {
    case MIDI_SC88_H8500_PORT_5:
        // Is the option strap block.
        return 0x2d;
    case MIDI_SC88_H8500_PORT_8:
        // Bit 1 shows the XP interrupt pin, active low.
        return sc88->xp_int ? 0xfd : 0xff;
    default:
        return 0xff;
    }
}

static void M_WritePort(
    void *const context, const MIDI_SC88_H8500_PORT port, const uint8_t data,
    uint8_t)
{
    MIDI_SC88 *const sc88 = context;
    // The CPU resets its ports before the sub CPU exists.
    if (port == MIDI_SC88_H8500_PORT_4 && sc88->sub != nullptr) {
        MidiSc88Sub_SetResetPin(sc88->sub, data & 1);
    } else if (port == MIDI_SC88_H8500_PORT_3 && sc88->lsp != nullptr) {
        // P3-7 is LSPMUTE, active low.
        sc88->lsp_mute = !(data & 0x80);
    }
}

static uint16_t M_ReadAdc(void *, const int channel)
{
    // Channel 0 is the battery. The others read the rear switch, at MIDI.
    return channel == 0 ? 0x2a0 : 0;
}

// ---------------------------------------------------------------------------
// XP and sub CPU wiring

static void M_XpIrq(void *const context, const bool state)
{
    MIDI_SC88 *const sc88 = context;
    sc88->xp_int = state;
    MidiSc88H8500_SetInput(sc88->cpu, MIDI_SC88_H8500_INPUT_IRQ1, state);
}

// Sends port B's pair to the LSP and runs its program once the right half
// is in.
static void M_LspSerialWrite(
    void *const context, const int port, const uint32_t data)
{
    MIDI_SC88 *const sc88 = context;
    if (port >> 1 != 0) {
        return;
    }
    MidiSc88Lsp_SerialWrite(sc88->lsp, port & 1, (int32_t)data);
    if (port & 1) {
        MidiSc88Lsp_RunSample(sc88->lsp);
    }
}

// Returns the effect return the XP takes on port A, silent while muted.
// It comes back eight bits down and inverted.
static uint32_t M_LspSerialRead(void *const context, const int strobe)
{
    const MIDI_SC88 *const sc88 = context;
    if (sc88->lsp_mute) {
        return 0;
    }
    return (uint32_t)-(MidiSc88Lsp_SerialRead(sc88->lsp, strobe & 1) >> 8);
}

static void M_SubIrq(void *const context, const bool state)
{
    MIDI_SC88 *const sc88 = context;
    MidiSc88H8500_SetInput(sc88->cpu, MIDI_SC88_H8500_INPUT_IRQ2, state);
}

// ---------------------------------------------------------------------------
// Scheduling

static uint64_t M_Min(const uint64_t a, const uint64_t b)
{
    return a < b ? a : b;
}

static uint64_t M_NextEvent(const MIDI_SC88 *const sc88)
{
    uint64_t next = M_Min(MidiSc88Sub_GetNextEvent(sc88->sub), sc88->lcd_time);
    if (sc88->midi_count > 0) {
        next = M_Min(next, sc88->midi[sc88->midi_head].time);
    }
    return next;
}

static void M_RunEvents(MIDI_SC88 *const sc88, const uint64_t now)
{
    while (sc88->midi_count > 0 && sc88->midi[sc88->midi_head].time <= now) {
        const M_MIDI_BYTE byte = sc88->midi[sc88->midi_head];
        sc88->midi_head = (sc88->midi_head + 1) % M_MIDI_QUEUE;
        sc88->midi_count--;
        MidiSc88Sub_RunEvents(sc88->sub, byte.time);
        MidiSc88Sub_Receive(sc88->sub, 0, byte.data, byte.time);
    }
    MidiSc88Sub_RunEvents(sc88->sub, now);
    if (sc88->lcd_time <= now) {
        sc88->lcd_time = MIDI_SC88_NEVER;
        sc88->ga_int_pending |= 1;
        M_GaIntUpdate(sc88);
    }
}

static void M_PushFrame(MIDI_SC88 *const sc88)
{
    int32_t outputs[MIDI_SC88_XP_OUTPUTS];
    MidiSc88Xp_GetOutputs(sc88->xp, outputs);
    if (sc88->frame_count == M_FRAME_QUEUE) {
        sc88->frame_head = (sc88->frame_head + 1) % M_FRAME_QUEUE;
        sc88->frame_count--;
    }
    const uint32_t tail =
        (sc88->frame_head + sc88->frame_count) % M_FRAME_QUEUE;
    // Outputs 2 and 3 carry the main left and right channels.
    sc88->frames[tail] = (M_FRAME) {
        .left = (float)outputs[2] * M_SCALE,
        .right = (float)outputs[3] * M_SCALE,
        .time = sc88->time,
    };
    sc88->frame_count++;
}

// Runs the main CPU, then the XP, up to the next event or one slice on,
// then fires the events that are due.
static void M_RunSlice(MIDI_SC88 *const sc88)
{
    const uint64_t target =
        M_Min(sc88->time + M_SLICE_TICKS, M_NextEvent(sc88));
    if (target > sc88->time) {
        const uint64_t cycles = (target + M_CPU_TICKS - 1) / M_CPU_TICKS;
        // An illegal instruction stops the CPU; the board plays on.
        (void)Result_Ignore(MidiSc88H8500_Run(sc88->cpu, cycles));
        while (sc88->time < target) {
            const bool frame_end = MidiSc88Xp_Step(sc88->xp);
            sc88->xp_cycles++;
            sc88->time = sc88->xp_cycles * M_XP_TICKS;
            if (frame_end) {
                M_PushFrame(sc88);
            }
        }
    }
    M_RunEvents(sc88, sc88->time);
}

// Moves the output window on by one XP frame.
static void M_NextFrame(MIDI_SC88 *const sc88)
{
    while (sc88->frame_count == 0) {
        M_RunSlice(sc88);
    }
    sc88->previous = sc88->current;
    sc88->current = sc88->frames[sc88->frame_head];
    sc88->frame_head = (sc88->frame_head + 1) % M_FRAME_QUEUE;
    sc88->frame_count--;
}

// ---------------------------------------------------------------------------
// Public interface

void MidiSc88_Send(
    MIDI_SC88 *const sc88, const uint8_t *const data, const uint32_t size)
{
    uint64_t start = sc88->midi_free;
    if (start < sc88->output_time + M_MIDI_IDLE_TICKS) {
        start = sc88->output_time + M_MIDI_IDLE_TICKS;
    }
    for (uint32_t i = 0; i < size && sc88->midi_count < M_MIDI_QUEUE; i++) {
        start += M_MIDI_BYTE_TICKS;
        const uint32_t tail =
            (sc88->midi_head + sc88->midi_count) % M_MIDI_QUEUE;
        sc88->midi[tail] = (M_MIDI_BYTE) { .data = data[i], .time = start };
        sc88->midi_count++;
    }
    sc88->midi_free = start;
}

void MidiSc88_Render(
    MIDI_SC88 *const sc88, float *const out, const size_t frames)
{
    for (size_t i = 0; i < frames; i++) {
        const uint64_t time = sc88->output_time;
        while (sc88->current.time < time) {
            M_NextFrame(sc88);
        }
        // Interpolates linearly between the two frames around the output.
        const M_FRAME *const a = &sc88->previous;
        const M_FRAME *const b = &sc88->current;
        float weight = 1.0f;
        if (b->time > a->time) {
            weight = (float)(time - a->time) / (float)(b->time - a->time);
        }
        out[i * 2] = a->left + (b->left - a->left) * weight;
        out[i * 2 + 1] = a->right + (b->right - a->right) * weight;
        sc88->output_time += M_OUTPUT_TICKS;
    }
}

static RESULT M_CreateDevices(MIDI_SC88 *const sc88)
{
    // The devices drive the CPU's interrupt inputs as they reset.
    const MIDI_SC88_H8500_BUS cpu_bus = {
        .context = sc88,
        .read8 = M_Read8,
        .read16 = M_Read16,
        .write8 = M_Write8,
        .write16 = M_Write16,
        .read_port = M_ReadPort,
        .write_port = M_WritePort,
        .read_adc = M_ReadAdc,
    };
    MUST(MidiSc88H8500_Create(&cpu_bus, sc88->allocator, &sc88->cpu));
    const MIDI_SC88_SUB_BUS sub_bus = {
        .context = sc88,
        .irq = M_SubIrq,
    };
    MUST(MidiSc88Sub_Create(&sub_bus, sc88->allocator, &sc88->sub));
    const bool pro = sc88->model == MIDI_SC88_MODEL_SC88PRO;
    if (pro) {
        MUST(MidiSc88Lsp_Create(sc88->allocator, &sc88->lsp));
    }
    const MIDI_SC88_XP_BUS xp_bus = {
        .context = sc88,
        .wave = sc88->wave,
        .chip_size = sc88->chip_size,
        .chips = sc88->chips,
        .irq = M_XpIrq,
        .port_out = pro ? M_LspSerialWrite : nullptr,
        .port_a_in = pro ? M_LspSerialRead : nullptr,
    };
    MUST(MidiSc88Xp_Create(&xp_bus, sc88->allocator, &sc88->xp));
    return OK;
}

RESULT MidiSc88_Create(
    const MIDI_SC88_MODEL model, VFS *const files, const char *const folder,
    const ALLOCATOR *const allocator, MIDI_SC88 **const out)
{
    *out = nullptr;
    MIDI_SC88 *const sc88 = Allocator_AllocZ(allocator, sizeof(*sc88));
    sc88->allocator = allocator;
    sc88->model = model;
    const bool pro = model == MIDI_SC88_MODEL_SC88PRO;
    sc88->rom_size = pro ? 0x100000 : 0x80000;
    sc88->chip_size = pro ? 0x400000 : 0x200000;
    sc88->chips = pro ? 5 : 4;
    sc88->rom = Allocator_AllocZ(allocator, sc88->rom_size);
    sc88->wave =
        Allocator_AllocZ(allocator, (size_t)sc88->chip_size * sc88->chips);
    sc88->ga_int_mask = 0xff;
    sc88->lcd_time = MIDI_SC88_NEVER;
    sc88->lsp_mute = true;
    RESULT result = M_LoadRoms(sc88, files, folder);
    if (IS_OK(result)) {
        result = M_CreateDevices(sc88);
    }
    if (!IS_OK(result)) {
        MidiSc88_Destroy(sc88);
        return result;
    }
    // Boots the firmware, so that MIDI sent right away is heard.
    while (sc88->time < M_BOOT_TICKS) {
        M_RunSlice(sc88);
    }
    sc88->output_time = sc88->time;
    *out = sc88;
    return OK;
}

void MidiSc88_Destroy(MIDI_SC88 *const sc88)
{
    if (sc88 == nullptr) {
        return;
    }
    MidiSc88H8500_Destroy(sc88->cpu);
    MidiSc88Xp_Destroy(sc88->xp);
    MidiSc88Sub_Destroy(sc88->sub);
    MidiSc88Lsp_Destroy(sc88->lsp);
    const ALLOCATOR *const allocator = sc88->allocator;
    Allocator_Free(
        allocator, sc88->wave, (size_t)sc88->chip_size * sc88->chips);
    Allocator_Free(allocator, sc88->rom, sc88->rom_size);
    Allocator_Free(allocator, sc88, sizeof(*sc88));
}

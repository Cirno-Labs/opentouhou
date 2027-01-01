// license:BSD-3-Clause
// copyright-holders:superctr

// Ported from MAME's src/devices/sound/roland_lsp.cpp and roland_lsp.h
// (superctr, thanks to giulioz). MAME leaves the DRAM row and column walk,
// the INT pin and the serial word width unknown; so does this port.

#include "midi/sc88/lsp.h"

#include <string.h>

#define M_PROGRAM_SIZE 384
#define M_PROGRAM_BASE 0x080
#define M_ADDRESS_MASK 0x1ff
#define M_IRAM_SIZE 0x80
#define M_ERAM_SIZE 0x10000

// Names the host registers.
#define M_HOST_ADDRESS_LOW 0x00
#define M_HOST_ADDRESS_HIGH 0x01
#define M_HOST_DATA_LOW 0x02
#define M_HOST_DATA_MID 0x03
#define M_HOST_DATA_HIGH 0x04
#define M_HOST_CONFIGURE 0x06
#define M_HOST_READ_LOW 0x08
#define M_HOST_READ_HIGH 0x09

// Names the opcode families.
#define M_OP_MAC_A 0
#define M_OP_SET_A 1
#define M_OP_MAC_B 2
#define M_OP_SET_B 3
#define M_OP_MUL 4
#define M_OP_ABS 5
#define M_OP_SPECIAL_A 6

// Names the slots of the special opcodes.
#define M_SLOT_JUMP_NEGATIVE 0x0d
#define M_SLOT_JUMP_POSITIVE 0x0e
#define M_SLOT_JUMP 0x0f
#define M_SLOT_ERAM_WRITE 0x10
#define M_SLOT_TAP 0x13
#define M_SLOT_MULTIPLIER 0x14
#define M_SLOT_AUDIO_OUT 0x18
#define M_SLOT_ERAM_READ 0x1a
#define M_SLOT_AUDIO_IN 0x1e

// Gives the power-of-two operands that offsets 1 to 4 stand for.
static const int32_t m_Immediate[5] = { 0, 1 << 7, 1 << 12, 1 << 17, 1 << 22 };

// Holds one instruction word split into its fields.
typedef struct {
    uint8_t opcode;
    uint8_t store;
    uint8_t eram_cmd;
    uint8_t offset;
    uint8_t coefficient;
    uint8_t shift;
} M_INSTRUCTION;

struct MIDI_SC88_LSP {
    const ALLOCATOR *allocator;
    int32_t eram[M_ERAM_SIZE];
    uint32_t program[M_PROGRAM_SIZE];
    int32_t iram[M_IRAM_SIZE];
    uint16_t pc;
    // Counts the slots of the sample, which a jump does not move.
    uint16_t slot;
    uint16_t configuration;
    bool running;
    int32_t acc[2];
    // Holds each accumulator as it stood one, two and three slots ago.
    int32_t history[2][3];
    int32_t eram_read;
    uint8_t prev_offset;
    int32_t multiplier[2];
    // Holds the external RAM fields of the last 16 slots, newest first.
    uint8_t eram_cmd[16];
    // Holds the external RAM address of the last read, then the last write.
    uint16_t eram_base[2];
    bool eram_tap2[2];
    int32_t eram_latch;
    uint16_t tap;
    uint8_t buffer_pos;
    uint16_t eram_pos;
    uint16_t jump_target;
    uint8_t jump_delay;
    int32_t serial_in[2];
    int32_t serial_out[2];
    int32_t audio_out;
    uint32_t host_data;
    uint32_t host_read;
    uint16_t host_address;
};

static int32_t M_Narrow(const uint32_t value)
{
    return (int32_t)((value & 0xffffff) ^ 0x800000) - 0x800000;
}

static uint32_t M_InternalRead(
    const MIDI_SC88_LSP *const lsp, const uint32_t address)
{
    if (address < M_PROGRAM_BASE) {
        return (uint32_t)lsp->iram[address] & 0xffffff;
    }
    return lsp->program[address - M_PROGRAM_BASE];
}

static void M_InternalWrite(
    MIDI_SC88_LSP *const lsp, const uint32_t address, const uint32_t data)
{
    if (address < M_PROGRAM_BASE) {
        lsp->iram[address] = M_Narrow(data);
    } else {
        lsp->program[address - M_PROGRAM_BASE] = data & 0xffffff;
    }
}

// Sets the configuration word. Bit 12 stops the program; clearing it
// starts the program from the top.
static void M_Configure(MIDI_SC88_LSP *const lsp, const uint16_t word)
{
    lsp->configuration = word;
    if ((word >> 12) & 1) {
        lsp->running = false;
    } else if (!lsp->running) {
        lsp->running = true;
        lsp->pc = M_PROGRAM_BASE;
        lsp->slot = 0;
        lsp->jump_delay = 0;
    }
}

uint8_t MidiSc88Lsp_HostRead(
    const MIDI_SC88_LSP *const lsp, const uint32_t offset)
{
    switch (offset & 0x0f) {
    case M_HOST_ADDRESS_LOW:
        return (uint8_t)lsp->host_read;
    case M_HOST_ADDRESS_HIGH:
        return (uint8_t)(lsp->host_read >> 8);
    case M_HOST_DATA_LOW:
        return (uint8_t)(lsp->host_read >> 16);
    default:
        return 0;
    }
}

void MidiSc88Lsp_HostWrite(
    MIDI_SC88_LSP *const lsp, const uint32_t offset, const uint8_t data)
{
    switch (offset & 0x0f) {
    case M_HOST_ADDRESS_LOW:
        lsp->host_address = (uint16_t)((lsp->host_address & 0xff00) | data);
        M_InternalWrite(lsp, lsp->host_address & 0x1ff, lsp->host_data);
        break;
    case M_HOST_ADDRESS_HIGH:
    case M_HOST_READ_HIGH:
        lsp->host_address =
            (uint16_t)((lsp->host_address & 0x00ff) | (data << 8));
        break;
    case M_HOST_DATA_LOW:
        lsp->host_data = (lsp->host_data & 0xffff00) | data;
        break;
    case M_HOST_DATA_MID:
        lsp->host_data = (lsp->host_data & 0xff00ff) | ((uint32_t)data << 8);
        break;
    case M_HOST_DATA_HIGH:
        lsp->host_data = (lsp->host_data & 0x00ffff) | ((uint32_t)data << 16);
        break;
    case M_HOST_CONFIGURE:
        M_Configure(lsp, (uint16_t)lsp->host_data);
        break;
    case M_HOST_READ_LOW:
        lsp->host_address = (uint16_t)((lsp->host_address & 0xff00) | data);
        lsp->host_read = M_InternalRead(lsp, lsp->host_address & 0x1ff);
        break;
    default:
        break;
    }
}

// ---------------------------------------------------------------------------
// Program

static int32_t M_Saturate(const int32_t value)
{
    return value < -0x800000 ? -0x800000 : value > 0x7fffff ? 0x7fffff : value;
}

static int32_t M_Add(const int32_t accumulator, const int32_t term)
{
    return (int32_t)((uint32_t)accumulator + (uint32_t)term);
}

// Returns operand times a signed coefficient, shifted down.
static int32_t M_Scale(
    const int32_t operand, const int8_t coefficient, const int shift)
{
    return (int32_t)(((int64_t)operand * coefficient) >> shift);
}

static M_INSTRUCTION M_Decode(const uint32_t word)
{
    return (M_INSTRUCTION) {
        .opcode = (word >> 21) & 7,
        .store = (word >> 19) & 3,
        .eram_cmd = (word >> 16) & 7,
        .offset = (word >> 8) & 0x7f,
        .coefficient = word & 0xff,
        .shift = (word >> 15) & 1 ? 5 : 7,
    };
}

static bool M_IsImmediate(const int offset)
{
    return offset >= 1 && offset <= 4;
}

static int M_IramAddress(const MIDI_SC88_LSP *const lsp, const int offset)
{
    return (offset + lsp->buffer_pos) & 0x7f;
}

static bool M_FirstHalf(const MIDI_SC88_LSP *const lsp)
{
    return lsp->slot < M_PROGRAM_SIZE / 2;
}

// Shifts command into the external RAM field history and latches the
// address of a transaction whose opener is due.
static void M_EramClock(MIDI_SC88_LSP *const lsp, const uint8_t command)
{
    memmove(&lsp->eram_cmd[1], &lsp->eram_cmd[0], 15);
    lsp->eram_cmd[0] = command;
    // Bits 2:1 of an opener say what it opens: nothing, a read, a read on
    // the second tap, or a write. Its address is the six commands after it,
    // least significant first; reads take it 12 slots on, writes 8.
    for (int read = 0; read < 2; read++) {
        const int delay = read ? 12 : 8;
        const uint8_t *const cmd = lsp->eram_cmd;
        const uint8_t kind = (cmd[delay] >> 1) & 3;
        if (read ? kind != 1 && kind != 2 : kind != 3) {
            continue;
        }
        if (kind == 2) {
            lsp->eram_base[read] = cmd[delay - 1] == 2 ? 1 : 0;
            lsp->eram_tap2[read] = true;
            continue;
        }
        uint16_t base = 0;
        for (int n = 0; n < 5; n++) {
            base = (uint16_t)(base + (cmd[delay - 1 - n] << (n * 3)));
        }
        if (cmd[delay - 6] & 1) {
            base = (uint16_t)(base + (cmd[delay - 6] << 15));
        }
        lsp->eram_base[read] = base;
        lsp->eram_tap2[read] = false;
    }
}

static uint16_t M_EramAddress(const MIDI_SC88_LSP *const lsp, const bool read)
{
    const uint16_t tap = read && lsp->eram_tap2[read] ? lsp->tap : 0;
    return (uint16_t)(lsp->eram_pos + lsp->eram_base[read] + tap);
}

// Returns the accumulator a store writes: as it stood three slots earlier,
// narrowed by store field 3 and saturated by the others.
static int32_t M_Source(
    const MIDI_SC88_LSP *const lsp, const M_INSTRUCTION *const s)
{
    const int32_t value = lsp->history[s->store == 2][2];
    return s->store == 3 ? M_Narrow((uint32_t)value) : M_Saturate(value);
}

static void M_Multiply(
    MIDI_SC88_LSP *const lsp, const M_INSTRUCTION *const s,
    const int32_t operand)
{
    const uint8_t code = s->coefficient;
    const int32_t reg = lsp->multiplier[(code >> 1) & 1];
    int32_t *const acc = &lsp->acc[(code >> 4) & 1];
    int32_t product;
    if ((code >> 6) & 1) {
        product =
            (int32_t)((((int64_t)operand * ((reg & 0xffff) >> 9)) >> s->shift)
                      >> 7);
    } else {
        product = (int32_t)(((int64_t)operand * (reg >> 16)) >> s->shift);
    }
    if ((code >> 2) & 1) {
        product = -product;
    }
    const bool replace = ((code >> 3) & 1) && !((code >> 6) & 1);
    *acc = replace ? product : M_Add(M_Saturate(*acc), product);
}

static void M_Special(MIDI_SC88_LSP *const lsp, const M_INSTRUCTION *const s)
{
    const int slot = s->offset & 0x1f;
    const bool replace = (s->offset >> 5) & 1;
    int32_t value = s->store ? M_Source(lsp, s) : 0;
    int32_t *const acc = &lsp->acc[s->opcode & 1];
    switch (slot) {
    case M_SLOT_JUMP_NEGATIVE:
    case M_SLOT_JUMP_POSITIVE:
    case M_SLOT_JUMP:
        if (slot == M_SLOT_JUMP
            || (value < 0) == (slot == M_SLOT_JUMP_NEGATIVE)) {
            lsp->jump_target =
                (uint16_t)((s->coefficient << 1) & M_ADDRESS_MASK);
            lsp->jump_delay = 2;
        }
        return;
    case M_SLOT_ERAM_WRITE:
        if (s->store) {
            lsp->eram_latch = value;
        } else {
            const int offset = lsp->prev_offset;
            const int32_t previous = M_IsImmediate(offset)
                ? m_Immediate[offset]
                : lsp->iram[M_IramAddress(lsp, offset)];
            const int64_t product = ((int64_t)previous * s->coefficient) >> 8;
            *acc = M_Add(replace ? 0 : *acc, (int32_t)(product >> s->shift));
        }
        return;
    case M_SLOT_TAP:
        if (s->store == 3) {
            const int32_t raw = lsp->history[0][2];
            lsp->tap = (uint16_t)((raw >> 10) & 0xffff);
            lsp->multiplier[0] = (raw & 0x3ff) << 13;
        }
        return;
    case M_SLOT_MULTIPLIER:
    case M_SLOT_MULTIPLIER + 1:
        lsp->multiplier[slot - M_SLOT_MULTIPLIER] = value;
        return;
    case M_SLOT_AUDIO_OUT:
        lsp->audio_out = value;
        if (M_FirstHalf(lsp)) {
            lsp->serial_out[1] = value;
        }
        break;
    case M_SLOT_ERAM_READ:
    case M_SLOT_ERAM_READ + 1:
    case M_SLOT_ERAM_READ + 2:
    case M_SLOT_ERAM_READ + 3:
        if (s->store) {
            const int32_t word = lsp->eram[M_EramAddress(lsp, true)];
            lsp->eram_read = (int32_t)((uint32_t)word << 4);
        }
        value = lsp->eram_read;
        break;
    case M_SLOT_AUDIO_IN:
        value = lsp->serial_in[M_FirstHalf(lsp)];
        break;
    default:
        return;
    }
    lsp->iram[M_IramAddress(lsp, 0x60 + slot)] = value;
    *acc = M_Add(
        replace ? 0 : *acc, M_Scale(value, (int8_t)s->coefficient, s->shift));
}

// Runs one slot of the program.
static void M_Step(MIDI_SC88_LSP *const lsp)
{
    // Addresses below the program store fetch nothing known: nops.
    const uint32_t raw =
        lsp->pc >= M_PROGRAM_BASE ? lsp->program[lsp->pc - M_PROGRAM_BASE] : 0;
    const M_INSTRUCTION s = M_Decode(raw);
    M_EramClock(lsp, s.eram_cmd);
    const bool special = raw != 0 && s.opcode >= M_OP_SPECIAL_A;
    if (special) {
        M_Special(lsp, &s);
    } else if (raw != 0) {
        const int address = M_IramAddress(lsp, s.offset);
        if (s.store) {
            lsp->iram[address] = M_Source(lsp, &s);
        }
        const int32_t operand = M_IsImmediate(s.offset) //
            ? m_Immediate[s.offset]
            : lsp->iram[address];
        const int32_t product =
            M_Scale(operand, (int8_t)s.coefficient, s.shift);
        switch (s.opcode) {
        case M_OP_MAC_A:
            lsp->acc[0] = M_Add(lsp->acc[0], product);
            break;
        case M_OP_SET_A:
            lsp->acc[0] = product;
            break;
        case M_OP_MAC_B:
            lsp->acc[1] = M_Add(lsp->acc[1], product);
            break;
        case M_OP_SET_B:
            lsp->acc[1] = product;
            break;
        case M_OP_MUL:
            M_Multiply(lsp, &s, operand);
            break;
        case M_OP_ABS:
            lsp->acc[0] = product < 0 ? -product : product;
            break;
        default:
            break;
        }
    }
    for (int n = 0; n < 2; n++) {
        lsp->history[n][2] = lsp->history[n][1];
        lsp->history[n][1] = lsp->history[n][0];
        lsp->history[n][0] = lsp->acc[n];
    }
    lsp->prev_offset = s.offset;
    // A store to external RAM lands after the slot, at the write address.
    if (special && (s.offset & 0x1f) == M_SLOT_ERAM_WRITE && s.store) {
        lsp->eram[M_EramAddress(lsp, false)] = lsp->eram_latch >> 4;
    }
    if (lsp->jump_delay != 0 && --lsp->jump_delay == 0) {
        lsp->pc = lsp->jump_target;
    } else {
        lsp->pc = (lsp->pc + 1) & M_ADDRESS_MASK;
    }
    if (++lsp->slot >= M_PROGRAM_SIZE) {
        // The delay lines step back once a sample.
        lsp->serial_out[0] = lsp->audio_out;
        lsp->jump_delay = 0;
        lsp->buffer_pos = (lsp->buffer_pos - 1) & 0x7f;
        lsp->eram_pos--;
        lsp->pc = M_PROGRAM_BASE;
        lsp->slot = 0;
    }
}

void MidiSc88Lsp_SerialWrite(
    MIDI_SC88_LSP *const lsp, const int channel, const int32_t sample)
{
    lsp->serial_in[channel & 1] = sample;
}

int32_t MidiSc88Lsp_SerialRead(
    const MIDI_SC88_LSP *const lsp, const int channel)
{
    return lsp->serial_out[channel & 1];
}

void MidiSc88Lsp_RunSample(MIDI_SC88_LSP *const lsp)
{
    for (int n = 0; lsp->running && n < M_PROGRAM_SIZE; n++) {
        M_Step(lsp);
        if (lsp->slot == 0) {
            break;
        }
    }
}

void MidiSc88Lsp_Reset(MIDI_SC88_LSP *const lsp)
{
    const ALLOCATOR *const allocator = lsp->allocator;
    memset(lsp, 0, sizeof(*lsp));
    lsp->allocator = allocator;
    lsp->pc = M_PROGRAM_BASE;
    lsp->jump_target = M_PROGRAM_BASE;
}

RESULT MidiSc88Lsp_Create(
    const ALLOCATOR *const allocator, MIDI_SC88_LSP **const out)
{
    MIDI_SC88_LSP *const lsp = Allocator_AllocZ(allocator, sizeof(*lsp));
    lsp->allocator = allocator;
    MidiSc88Lsp_Reset(lsp);
    *out = lsp;
    return OK;
}

void MidiSc88Lsp_Destroy(MIDI_SC88_LSP *const lsp)
{
    if (lsp == nullptr) {
        return;
    }
    Allocator_Free(lsp->allocator, lsp, sizeof(*lsp));
}

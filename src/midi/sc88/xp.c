// license:BSD-3-Clause
// copyright-holders:superctr, giulioz

// Ported from MAME's src/devices/sound/roland_xp.cpp and roland_xp.h
// (superctr, giulioz). The comment at the top of roland_xp.cpp describes
// the chip: the voice pages, the ramps, the reader and the DSP datapath.

#include "midi/sc88/xp.h"

#include <stdlib.h>
#include <string.h>

#define M_VOICES 64
#define M_DSP_SLOTS 288
#define M_IRAM_CELLS 192
#define M_ERAM_SIZE 0x10000
#define M_REGS 0x2000

// Names the voice pages by index.
#define M_CONTROL 0x00
#define M_ADDRESS 0x01
#define M_LOOP 0x02
#define M_END 0x03
#define M_EXPONENTS 0x04
#define M_PREDICTOR 0x0c
#define M_INCREMENT 0x0d
#define M_PHASE 0x0e
#define M_SERVICE 0x10
#define M_RESO_TARGET 0x11
#define M_PITCH_TARGET 0x12
#define M_TVF_TARGET 0x13
#define M_TVA2_TARGET 0x14
#define M_TVA1_TARGET 0x15
#define M_RESO_CONTROL 0x16
#define M_PITCH_CONTROL 0x17
#define M_TVF_CONTROL 0x18
#define M_TVA2_CONTROL 0x19
#define M_TVA1_CONTROL 0x1a
#define M_PITCH_SEED 0x1b
#define M_TVF_SEED 0x1c
#define M_TVA2_SEED 0x1d
#define M_TVA1_SEED 0x1e
#define M_FILTER 0x20
#define M_RESO_SEED 0x21
#define M_CUTOFF 0x22
#define M_AMPLITUDE 0x23
#define M_PITCH_STEP 0x24
#define M_TVF_STEP 0x25
#define M_TVA1_STEP 0x26
#define M_SMOOTH 0x27
#define M_FILTER_BAND 0x28
#define M_FILTER_LOW 0x29
#define M_OUTPUT 0x2a

// Names the host window's byte addresses.
#define M_CRAM_BASE 0x2c00
#define M_IRAM_BASE 0x3000
#define M_IRAM3_TARGET_BASE 0x3300
#define M_PRAM_BASE 0x3400
#define M_RUN_MASK 0x3900
#define M_ROM_SELECT 0x3908
#define M_READBACK_LOW 0x3910
#define M_READBACK_HIGH 0x3912
#define M_HIGHEST_VOICE 0x3914
#define M_DSP_MODE 0x3916
#define M_IRQ_STATUS 0x3918
#define M_IRQ_ACK 0x391a
#define M_STATUS 0x391c
#define M_ROM_PAGE 0x3920
#define M_ROM_BANK 0x3922
#define M_SERIAL_CONFIG 0x3924
#define M_DSP_CONFIG 0x3926
#define M_IRAM3_RATE 0x3928
#define M_DIAG_SELECT 0x3930
#define M_SERIAL_FORMAT 0x3932
#define M_VOICE_SELECT 0x3934
#define M_VOICE_WINDOW 0x3940
#define M_VOICE_WINDOW_END 0x39f0
#define M_SEND_WINDOW 0x39f8
#define M_SEND_BASE 0x3a00
#define M_ROM_WINDOW 0x3c00

// Names the interrupt reasons.
#define M_IRQ_RESO_DONE 0
#define M_IRQ_TVF_DONE 1
#define M_IRQ_PITCH_DONE 2
#define M_IRQ_TVA2_DONE 3
#define M_IRQ_VOICE_DONE 4
#define M_IRQ_LOOP_REACHED 5
#define M_IRQ_LOOP_ALTERNATE 6
#define M_IRQ_MUTE_CHANGED 8

// Names the serial output ports.
#define M_PORT_B 0
#define M_PORT_COUNT 3

// Names the five ramps.
typedef enum {
    M_RAMP_PITCH,
    M_RAMP_TVF,
    M_RAMP_RESO,
    M_RAMP_TVA2,
    M_RAMP_TVA1,
} M_RAMP;

// Lists the steps of a voice's launch.
typedef enum {
    M_IDLE,
    M_PRELOAD,
    M_INITIALIZE,
    M_STARTING,
    M_RUNNING,
} M_LAUNCH;

// Names the DSP's multiply inputs, which also select the specials.
typedef enum {
    M_INPUT_PREVIOUS,
    M_INPUT_ACC,
    M_INPUT_R,
    M_INPUT_LATCH,
} M_INPUT;

#define M_SPECIAL_BRANCH 1
#define M_SPECIAL_INDEXED_READ 2
#define M_SPECIAL_PARALLEL 3

// Holds the pages one ramp runs on.
typedef struct {
    uint8_t current;
    uint8_t control;
    uint8_t target;
    // Is 0 for a ramp without a step register.
    uint8_t step;
    uint8_t reason;
} M_RAMP_PAGES;

typedef struct {
    uint8_t phase;
    // Holds CONTROL bit 9 over bit 7, latched at the launch.
    uint8_t format;
    // Is set by a host write of TVA1_CONTROL.
    uint8_t fade_entry;
} M_VOICE;

typedef struct {
    uint32_t address;
    bool backward;
} M_ADDRESS_STEP;

typedef struct {
    int32_t mantissa;
    int exponent;
} M_WAVE_CELL;

typedef struct {
    uint8_t st;
    uint8_t word;
    uint8_t input;
    uint8_t function;
    uint8_t ext;
    uint8_t eram_op;
    // Is set on the second slot of an ERAM access.
    uint8_t eram_second;
    uint16_t eram_offset;
    uint16_t cram;
    int32_t coefficient;
    // Is the immediate of the ALU functions.
    int32_t raw;
} M_SLOT;

typedef struct {
    int32_t acc;
    int32_t product;
    int32_t r;
    int32_t input;
    int32_t now;
    int32_t latch;
    int32_t gain;
    uint8_t now_valid;
    uint16_t cursor;
} M_DSP;

struct MIDI_SC88_XP {
    const ALLOCATOR *allocator;
    MIDI_SC88_XP_BUS bus;
    uint16_t regs[M_REGS];
    M_VOICE voices[M_VOICES];
    uint64_t bus_written;
    uint64_t run_mask;
    uint64_t run_pending;
    uint32_t read_latch;
    uint16_t write_latch;
    uint32_t frame_counter;
    uint16_t irq_event;
    bool irq_active;
    // Is set once an event has been raised this frame.
    bool irq_frame_used;
    bool int_state;
    int32_t eram[M_ERAM_SIZE];
    int32_t iram[M_IRAM_CELLS];
    uint8_t iram_ramping[64];
    M_SLOT program[M_DSP_SLOTS];
    M_DSP dsp;
    // Holds the ERAM reads in flight, one and two slots from landing.
    int32_t landing[2];
    uint8_t landing_valid;
    bool program_dirty;
    bool dsp_enabled;
    uint8_t parity;
    int32_t pc;
    uint16_t cycle;
    uint8_t position;
    uint8_t strobe_a;
    uint8_t strobe_bcd;
    int32_t port_word[M_PORT_COUNT][2];
    int32_t port_a_in;
    int32_t port_b_in;
    bool port_in_enabled;
};

// Gives the interpolator's weights for the three taps by phase.
static const int16_t m_InterpWeights[3][128] = {
    {
        3385, 3401, 3417, 3432, 3448, 3463, 3478, 3492, 3506, 3521, 3535, 3548,
        3562, 3575, 3588, 3601, 3614, 3626, 3638, 3650, 3662, 3673, 3685, 3696,
        3707, 3718, 3728, 3739, 3749, 3759, 3768, 3778, 3787, 3796, 3805, 3814,
        3823, 3831, 3839, 3847, 3855, 3863, 3870, 3878, 3885, 3892, 3899, 3905,
        3912, 3918, 3924, 3930, 3936, 3942, 3948, 3953, 3958, 3963, 3968, 3973,
        3978, 3983, 3987, 3991, 3995, 4000, 4004, 4007, 4011, 4015, 4018, 4022,
        4025, 4028, 4031, 4034, 4037, 4040, 4042, 4045, 4047, 4050, 4052, 4054,
        4057, 4059, 4061, 4063, 4064, 4066, 4068, 4070, 4071, 4073, 4074, 4076,
        4077, 4078, 4079, 4081, 4082, 4083, 4084, 4085, 4086, 4086, 4087, 4088,
        4089, 4089, 4090, 4091, 4091, 4092, 4092, 4093, 4093, 4094, 4094, 4094,
        4094, 4095, 4095, 4095, 4095, 4095, 4095, 4095,
    },
    {
        710,  726,  742,  758,  775,  792,  809,  826,  844,  861,  879,  897,
        915,  933,  952,  971,  990,  1009, 1028, 1047, 1067, 1087, 1106, 1126,
        1147, 1167, 1188, 1208, 1229, 1250, 1271, 1292, 1314, 1335, 1357, 1379,
        1400, 1423, 1445, 1467, 1489, 1512, 1534, 1557, 1580, 1602, 1625, 1648,
        1671, 1695, 1718, 1741, 1764, 1788, 1811, 1835, 1858, 1882, 1906, 1929,
        1953, 1977, 2000, 2024, 2048, 2071, 2095, 2119, 2143, 2166, 2190, 2214,
        2237, 2261, 2284, 2308, 2331, 2355, 2378, 2401, 2425, 2448, 2471, 2494,
        2517, 2539, 2562, 2585, 2607, 2630, 2652, 2674, 2696, 2718, 2740, 2762,
        2783, 2805, 2826, 2847, 2868, 2889, 2910, 2931, 2951, 2971, 2991, 3011,
        3031, 3051, 3070, 3089, 3108, 3127, 3146, 3164, 3182, 3200, 3218, 3236,
        3253, 3271, 3288, 3304, 3321, 3338, 3354, 3370,
    },
    {
        0,   0,   0,   1,   1,   1,   2,   2,   3,   3,   3,   4,   4,
        5,   5,   6,   6,   7,   8,   8,   9,   10,  10,  11,  12,  13,
        14,  15,  16,  17,  18,  19,  20,  22,  23,  24,  26,  27,  29,
        30,  32,  34,  36,  38,  40,  42,  44,  46,  49,  51,  53,  56,
        59,  62,  65,  68,  71,  74,  77,  81,  84,  88,  92,  96,  100,
        104, 109, 113, 118, 122, 127, 132, 137, 143, 148, 154, 160, 165,
        171, 178, 184, 191, 197, 204, 211, 219, 226, 234, 241, 249, 257,
        266, 274, 283, 292, 301, 310, 319, 329, 339, 349, 359, 369, 380,
        391, 402, 413, 424, 436, 448, 460, 472, 484, 497, 510, 523, 536,
        549, 563, 577, 591, 605, 619, 634, 648, 663, 679, 694,
    },
};

// Gives round(2^(14 + i / 256)) for i from 0 to 256, as MAME computes it.
static const int32_t m_ExpTable[257] = {
    16384, 16428, 16473, 16518, 16562, 16607, 16652, 16697, 16743, 16788, 16834,
    16879, 16925, 16971, 17017, 17063, 17109, 17156, 17202, 17249, 17296, 17343,
    17390, 17437, 17484, 17531, 17579, 17627, 17674, 17722, 17770, 17819, 17867,
    17915, 17964, 18013, 18061, 18110, 18160, 18209, 18258, 18308, 18357, 18407,
    18457, 18507, 18557, 18607, 18658, 18708, 18759, 18810, 18861, 18912, 18963,
    19015, 19066, 19118, 19170, 19222, 19274, 19326, 19379, 19431, 19484, 19537,
    19590, 19643, 19696, 19750, 19803, 19857, 19911, 19965, 20019, 20073, 20127,
    20182, 20237, 20292, 20347, 20402, 20457, 20513, 20568, 20624, 20680, 20736,
    20792, 20849, 20905, 20962, 21019, 21076, 21133, 21190, 21247, 21305, 21363,
    21421, 21479, 21537, 21595, 21654, 21713, 21772, 21831, 21890, 21949, 22009,
    22068, 22128, 22188, 22248, 22309, 22369, 22430, 22491, 22552, 22613, 22674,
    22735, 22797, 22859, 22921, 22983, 23045, 23108, 23170, 23233, 23296, 23359,
    23423, 23486, 23550, 23614, 23678, 23742, 23806, 23871, 23936, 24001, 24066,
    24131, 24196, 24262, 24328, 24394, 24460, 24526, 24593, 24659, 24726, 24793,
    24860, 24928, 24995, 25063, 25131, 25199, 25268, 25336, 25405, 25474, 25543,
    25612, 25681, 25751, 25821, 25891, 25961, 26031, 26102, 26173, 26244, 26315,
    26386, 26458, 26530, 26601, 26674, 26746, 26818, 26891, 26964, 27037, 27110,
    27184, 27258, 27332, 27406, 27480, 27554, 27629, 27704, 27779, 27855, 27930,
    28006, 28082, 28158, 28234, 28311, 28388, 28464, 28542, 28619, 28697, 28774,
    28852, 28931, 29009, 29088, 29167, 29246, 29325, 29405, 29484, 29564, 29644,
    29725, 29805, 29886, 29967, 30048, 30130, 30212, 30293, 30376, 30458, 30541,
    30623, 30706, 30790, 30873, 30957, 31041, 31125, 31209, 31294, 31379, 31464,
    31549, 31635, 31720, 31806, 31893, 31979, 32066, 32153, 32240, 32327, 32415,
    32503, 32591, 32679, 32768,
};

static const uint32_t m_HoldMasks[4] = { 0, 7, 31, 127 };
static const uint8_t m_PhaseDither[4] = { 3, 0, 2, 1 };
static const uint8_t m_ShiftSelect[4] = { 0, 1, 2, 4 };

// clang-format off
static const M_RAMP_PAGES m_Ramps[5] = {
    { M_PITCH_SEED, M_PITCH_CONTROL, M_PITCH_TARGET, M_PITCH_STEP, M_IRQ_PITCH_DONE },
    { M_TVF_SEED, M_TVF_CONTROL, M_TVF_TARGET, M_TVF_STEP, M_IRQ_TVF_DONE },
    { M_RESO_SEED, M_RESO_CONTROL, M_RESO_TARGET, 0, M_IRQ_RESO_DONE },
    { M_TVA2_SEED, M_TVA2_CONTROL, M_TVA2_TARGET, 0, M_IRQ_TVA2_DONE },
    { M_TVA1_SEED, M_TVA1_CONTROL, M_TVA1_TARGET, M_TVA1_STEP, M_IRQ_VOICE_DONE },
};
// clang-format on

static inline bool M_Bit(const uint64_t value, const int bit)
{
    return (value >> bit) & 1;
}

// Sign-extends the low bits of value.
static inline int32_t M_Sext(const uint32_t value, const int bits)
{
    const uint32_t sign = 1u << (bits - 1);
    const uint32_t low = value & ((sign << 1) - 1);
    return (int32_t)(low ^ sign) - (int32_t)sign;
}

static inline int32_t M_Shl(const int32_t value, const int shift)
{
    return (int32_t)((uint32_t)value << shift);
}

static inline int64_t M_Clamp64(
    const int64_t value, const int64_t low, const int64_t high)
{
    return value < low ? low : value > high ? high : value;
}

static inline int32_t M_Min(const int32_t a, const int32_t b)
{
    return a < b ? a : b;
}

static inline int32_t M_Max(const int32_t a, const int32_t b)
{
    return a > b ? a : b;
}

static inline int32_t M_Clamp24(const int64_t value)
{
    return (int32_t)M_Clamp64(value, -0x800000, 0x7fffff);
}

static inline int32_t M_Clamp29(const int64_t value)
{
    return (int32_t)M_Clamp64(value, -0x10000000, 0x0fffffff);
}

static inline int32_t M_Wrap29(const int64_t value)
{
    return M_Sext((uint32_t)value, 29);
}

static inline int32_t M_Wrap24(const int32_t value)
{
    return M_Sext((uint32_t)value, 24);
}

static inline int32_t M_Wrap20(const int32_t value)
{
    return M_Sext((uint32_t)value, 20);
}

static inline int32_t M_Wrap18(const int32_t value)
{
    return M_Sext((uint32_t)value, 18);
}

// Returns the readback latch's mask for a voice page.
static uint32_t M_PageMask(const int index)
{
    if (index <= 0x04 || (index >= 0x20 && index <= 0x26)) {
        return 0xfffff;
    }
    if (index >= 0x08 && index <= 0x0b) {
        return 0xfff;
    }
    if (index >= 0x0c && index <= 0x1e) {
        return 0x3ffff;
    }
    if (index == 0x27) {
        return 0xffff;
    }
    if (index >= 0x28 && index <= 0x2a) {
        return 0xffffff;
    }
    return 0xffffffff;
}

static int M_BitReverse4(const int v)
{
    return ((v & 1) << 3) | ((v & 2) << 1) | ((v & 4) >> 1) | ((v & 8) >> 3);
}

static int M_VoiceCount(const MIDI_SC88_XP *const xp)
{
    return (xp->regs[M_HIGHEST_VOICE >> 1] & 0x3f) + 1;
}

static int M_SlotCount(const MIDI_SC88_XP *const xp)
{
    return M_VoiceCount(xp) * 4;
}

static int M_RampBase(const MIDI_SC88_XP *const xp)
{
    return 256 - ((xp->regs[M_DSP_CONFIG >> 1] >> 8) & 0x1f);
}

static int M_PageWord(const int voice, const int index)
{
    return ((index & 0xff) << 7) | ((voice & 63) << 1);
}

static uint32_t M_Page(
    const MIDI_SC88_XP *const xp, const int voice, const int index)
{
    const int word = M_PageWord(voice, index);
    return ((uint32_t)xp->regs[word] << 16) | xp->regs[word | 1];
}

static void M_SetPage(
    MIDI_SC88_XP *const xp, const int voice, const int index,
    const uint32_t value)
{
    const int word = M_PageWord(voice, index);
    xp->regs[word] = (uint16_t)(value >> 16);
    xp->regs[word | 1] = (uint16_t)value;
}

static uint16_t M_Send(
    const MIDI_SC88_XP *const xp, const int voice, const int bank)
{
    return xp->regs[(M_SEND_BASE >> 1) + (bank & 3) * 64 + (voice & 63)];
}

static bool M_Running(const MIDI_SC88_XP *const xp, const int voice)
{
    return M_Bit(xp->run_mask, voice & 63);
}

// Reads a wave ROM byte; an address past the chips reads 0, as MAME's
// unmapped space does.
static uint8_t M_WaveByte(const MIDI_SC88_XP *const xp, const uint32_t address)
{
    const uint32_t chip = (address >> 24) & 7;
    const uint32_t offset = address & 0xffffff;
    if (chip >= xp->bus.chips || offset >= xp->bus.chip_size) {
        return 0;
    }
    return xp->bus.wave[chip * xp->bus.chip_size + offset];
}

static uint8_t M_RomByte(
    const MIDI_SC88_XP *const xp, const uint32_t region, const uint32_t offset)
{
    return M_WaveByte(xp, ((region & 0x7f) << 20) | (offset & 0xfffff));
}

static void M_UpdateInt(MIDI_SC88_XP *const xp)
{
    if (xp->irq_active != xp->int_state) {
        xp->int_state = xp->irq_active;
        xp->bus.irq(xp->bus.context, xp->int_state);
    }
}

// Raises an event for reason when it is enabled. Returns false when the
// line is busy, so the source offers the event again later.
static bool M_OfferIrq(
    MIDI_SC88_XP *const xp, const int voice, const int reason)
{
    if (!M_Bit(xp->regs[M_IRQ_STATUS >> 1], reason)) {
        return true;
    }
    if (xp->irq_active || xp->irq_frame_used) {
        return false;
    }
    xp->irq_event = (uint16_t)((voice << 8) | reason);
    xp->irq_active = true;
    xp->irq_frame_used = true;
    M_UpdateInt(xp);
    return true;
}

static int M_HostCell(const uint32_t address)
{
    return (int)((address - M_IRAM_BASE) >> 2);
}

// Maps a DSP word to its IRAM cell; words 00-7F swap banks with parity.
static int M_CellOf(const int word, const int parity)
{
    if (word < 0x80) {
        return ((((word >> 6) & 1) ^ parity) << 6) | (word & 0x3f);
    }
    if (word < 0xc0) {
        return (((word >> 5) & 1) << 6) | 0x20 | (word & 0x1f);
    }
    return 0x80 | (word & 0x3f);
}

static int M_Cell(const MIDI_SC88_XP *const xp, const int word)
{
    return M_CellOf(word, xp->parity);
}

// Loads the readback latch from a read of address.
static void M_LoadLatch(MIDI_SC88_XP *const xp, const uint32_t address)
{
    const bool low = (address >> 1) & 1;
    if (address < M_CRAM_BASE) {
        if (low) {
            const int index = (int)(address >> 8);
            const uint32_t page = M_Page(xp, (address >> 2) & 63, index);
            xp->read_latch = page & M_PageMask(index);
        }
    } else if (address < M_IRAM_BASE) {
        xp->read_latch = xp->regs[address >> 1];
    } else if (address < M_IRAM3_TARGET_BASE) {
        if (low) {
            const int c = M_HostCell(address);
            const uint32_t mask = c >= 128 ? 0x3ffffff : 0xffffff;
            xp->read_latch = (uint32_t)xp->iram[c] & mask;
        }
    } else if (address < M_PRAM_BASE) {
        xp->read_latch = 0;
    } else if (address < M_RUN_MASK) {
        if (low) {
            const uint32_t high = xp->regs[(address >> 1) & ~1u];
            const uint32_t word = (high << 16) | xp->regs[address >> 1];
            xp->read_latch = word & 0x0fffffff;
        }
    } else if (address >= M_SEND_BASE && address < M_ROM_WINDOW) {
        xp->read_latch = xp->regs[address >> 1];
    } else if (address >= M_ROM_WINDOW) {
        const uint32_t bank = xp->regs[M_ROM_BANK >> 1] & 0x7f;
        const uint32_t page = xp->regs[M_ROM_PAGE >> 1] & 0x3ff;
        const uint32_t byte =
            (bank << 20) | (page << 10) | (address - M_ROM_WINDOW);
        xp->read_latch =
            M_WaveByte(xp, byte) | ((uint32_t)M_WaveByte(xp, byte + 1) << 8);
    }
}

static void M_WriteRunMask(
    MIDI_SC88_XP *const xp, const int word, const uint16_t data)
{
    const uint64_t written = (uint64_t)data << (word * 16);
    const uint64_t field = (uint64_t)0xffff << (word * 16);
    const uint64_t cleared = xp->run_mask & field & ~written;

    xp->run_mask &= ~cleared;
    xp->run_pending = (xp->run_pending & ~field) | (written & ~xp->run_mask);
    for (int n = word * 16; n < word * 16 + 16; n++) {
        if (M_Bit(cleared, n)) {
            xp->voices[n].phase = M_IDLE;
        }
    }
}

static void M_CommitRunMask(MIDI_SC88_XP *const xp)
{
    const uint64_t launched = xp->run_pending;
    if (!launched) {
        return;
    }
    xp->run_mask |= launched;
    xp->run_pending = 0;
    for (int n = 0; n < M_VOICES; n++) {
        if (M_Bit(launched, n)) {
            xp->voices[n].phase = M_PRELOAD;
        }
    }
}

// Maps the voice and send windows onto the voice selected at 0x3934.
static uint32_t M_Window(const MIDI_SC88_XP *const xp, const uint32_t address)
{
    const uint32_t voice = xp->regs[M_VOICE_SELECT >> 1] & 0x3f;
    if (address >= M_VOICE_WINDOW && address < M_VOICE_WINDOW_END) {
        const uint32_t page = (address - M_VOICE_WINDOW) >> 2;
        return page * 0x100 + voice * 4 + (address & 2);
    }
    if (address >= M_SEND_WINDOW && address < M_SEND_BASE) {
        const uint32_t bank = (address - M_SEND_WINDOW) >> 1;
        return M_SEND_BASE + bank * 0x80 + voice * 2;
    }
    return address;
}

uint16_t MidiSc88Xp_Read(MIDI_SC88_XP *const xp, const uint32_t byte_address)
{
    const uint32_t address = M_Window(xp, byte_address & 0x3ffe);
    if (address < M_RUN_MASK || address >= M_SEND_BASE) {
        M_LoadLatch(xp, address);
        return 0;
    }
    if (address < M_ROM_SELECT) {
        M_CommitRunMask(xp);
    }
    switch (address) {
    case M_RUN_MASK:
    case M_RUN_MASK + 2:
    case M_RUN_MASK + 4:
    case M_RUN_MASK + 6:
    case M_DSP_MODE:
    case M_VOICE_SELECT:
        return 0;
    case M_READBACK_LOW:
        return (uint16_t)xp->read_latch;
    case M_READBACK_HIGH:
        return (uint16_t)(xp->read_latch >> 16);
    case M_IRQ_STATUS:
        return xp->irq_event;
    case M_IRQ_ACK:
        xp->irq_active = false;
        M_UpdateInt(xp);
        return 0;
    case M_STATUS: {
        const bool diag = (xp->regs[M_DIAG_SELECT >> 1] & 0x7ff) >= 0x5a0;
        return (uint16_t)((xp->regs[M_STATUS >> 1] & ~0x40)
                          | (diag ? 0x40 : 0));
    }
    default:
        return xp->regs[address >> 1];
    }
}

static void M_WriteIram(
    MIDI_SC88_XP *const xp, const int c, const uint32_t value)
{
    if (c >= 0x80) {
        xp->iram[c] = M_Sext(value, 26);
        xp->iram_ramping[c & 0x3f] = 0;
    } else {
        xp->iram[c] = M_Wrap24((int32_t)value);
    }
}

static void M_WriteIramTarget(
    MIDI_SC88_XP *const xp, const int word, const uint16_t value)
{
    const int c = M_Cell(xp, word);
    if (word >= M_RampBase(xp)) {
        xp->iram[c] = (xp->iram[c] & ~0x3ff) | (value & 0x3ff);
        xp->iram_ramping[c & 0x3f] = 1;
    } else {
        xp->iram[c] = value;
        xp->iram_ramping[c & 0x3f] = 0;
    }
}

void MidiSc88Xp_Write(
    MIDI_SC88_XP *const xp, const uint32_t byte_address, const uint16_t data)
{
    const uint32_t address = M_Window(xp, byte_address & 0x3ffe);
    const bool low = (address >> 1) & 1;
    if (address < M_CRAM_BASE) {
        if (!low) {
            xp->write_latch = data;
            return;
        }
        xp->regs[(address >> 1) & ~1u] = xp->write_latch;
        xp->regs[address >> 1] = data;
        if ((address >> 8) == M_TVA1_CONTROL) {
            xp->voices[(address >> 2) & 0x3f].fade_entry = 1;
        }
    } else if (address < M_IRAM_BASE) {
        xp->regs[address >> 1] = data;
        xp->program_dirty = true;
    } else if (address < M_IRAM3_TARGET_BASE) {
        if (!low) {
            xp->write_latch = data;
            return;
        }
        const uint32_t value = ((uint32_t)xp->write_latch << 16) | data;
        M_WriteIram(xp, M_HostCell(address), value);
    } else if (address < M_PRAM_BASE) {
        xp->regs[address >> 1] = data;
        M_WriteIramTarget(xp, 0xe0 + (int)((address >> 1) & 0x1f), data);
    } else if (address < M_RUN_MASK) {
        if (!low) {
            xp->write_latch = data;
            return;
        }
        xp->regs[(address >> 1) & ~1u] = xp->write_latch;
        xp->regs[address >> 1] = data;
        xp->program_dirty = true;
    } else if (address < M_SEND_BASE) {
        xp->regs[address >> 1] = data;
        if (address < M_ROM_SELECT) {
            M_WriteRunMask(xp, (int)((address - M_RUN_MASK) >> 1), data);
        } else if (address == M_HIGHEST_VOICE || address == M_DSP_CONFIG) {
            xp->program_dirty = true;
        }
    } else if (address < M_ROM_WINDOW) {
        xp->regs[address >> 1] = data;
    }
}

// Decodes a pitch or cutoff code: an exponent over a table fraction.
static int32_t M_ExpDecode(const int32_t value)
{
    if (value == 0) {
        return 0;
    }
    const int index = (value >> 6) & 0xff;
    const int fraction = value & 0x3f;
    const int32_t v = (((64 - fraction) * m_ExpTable[index]) >> 2)
        + ((fraction * m_ExpTable[index + 1]) >> 2);
    return (v >> 1) >> (15 - ((value >> 14) & 15));
}

static bool M_LinearLaw(const int index, const uint32_t control)
{
    switch (index) {
    case M_RAMP_PITCH:
    case M_RAMP_TVF:
    case M_RAMP_TVA1:
        return ((control >> 14) & 3) == 1;
    default:
        return false;
    }
}

static int32_t M_LinearStep(
    const int32_t target, const int32_t current, const int rate)
{
    const int32_t diff = target - current;
    return 2 * (((diff >> 3) * rate) >> 10) + (diff > 0 ? 1 : 0);
}

static bool M_SCurveLaw(const int index, const uint32_t control)
{
    return index == M_RAMP_TVA1 && ((control >> 14) & 3) >= 2;
}

// Reports that ramp k of voice n reached its target.
static void M_RampDone(
    MIDI_SC88_XP *const xp, const int n, const M_RAMP_PAGES *const rp,
    uint32_t control)
{
    if (M_Bit(control, 16) && M_OfferIrq(xp, n, rp->reason)) {
        control |= 0x20000;
    }
    M_SetPage(xp, n, rp->control, control);
}

static void M_ServiceRamp(
    MIDI_SC88_XP *const xp, const int n, const int k, const bool launching)
{
    const M_RAMP_PAGES *const rp = &m_Ramps[k];
    uint32_t control = M_Page(xp, n, rp->control);
    if (M_Bit(control, 17)) {
        return;
    }

    const int curve = (control >> 14) & 3;
    const bool linear = M_LinearLaw(k, control);
    const bool s_curve = M_SCurveLaw(k, control);
    const int rate = control & 0xfff;
    const bool reso = k == M_RAMP_RESO;
    const uint32_t tpage = M_Page(xp, n, rp->target);
    const int32_t reso_target = M_Shl((int32_t)(tpage & 0x3fffe), 2);
    const int32_t plain_target = (int32_t)(tpage & 0x3fffe);
    const int32_t target = s_curve ? 0 : reso ? reso_target : plain_target;
    const uint32_t current_mask = reso ? 0xfffff : 0x3ffff;
    int32_t current = (int32_t)(M_Page(xp, n, rp->current) & current_mask);
    int32_t step = rp->step ? M_Wrap20((int32_t)M_Page(xp, n, rp->step)) : 0;

    const bool fresh = k == M_RAMP_TVA1 && xp->voices[n].fade_entry;
    if (k == M_RAMP_TVA1) {
        xp->voices[n].fade_entry = 0;
    }

    if (launching) {
        if (linear) {
            step = M_LinearStep(target, current, rate);
        }
    } else if (s_curve) {
        if (curve == 2 && (!M_Bit(tpage, 0) || fresh)) {
            M_SetPage(xp, n, rp->target, ((uint32_t)current >> 1) | 1);
            M_SetPage(xp, n, rp->step, 0);
            return;
        }
    } else if (!M_Bit(tpage, 0)) {
        M_SetPage(xp, n, rp->target, tpage | 1);
        if (linear) {
            const int32_t fresh_step = M_LinearStep(target, current, rate);
            M_SetPage(xp, n, rp->step, (uint32_t)fresh_step & 0xfffff);
            return;
        }
    }

    const uint32_t tick =
        k == M_RAMP_TVA1 ? xp->frame_counter >> 1 : xp->frame_counter >> 3;
    if (tick & m_HoldMasks[(control >> 12) & 3]) {
        return;
    }
    int32_t parity;
    switch (k) {
    case M_RAMP_TVA1:
        parity = (M_Page(xp, n, M_SERVICE) >> 1) & 1;
        break;
    case M_RAMP_TVA2:
        parity = (xp->frame_counter >> 3) & 1;
        break;
    case M_RAMP_RESO:
        parity = 0;
        break;
    default:
        parity = (~xp->frame_counter >> 3) & 1;
        break;
    }

    if (s_curve) {
        const int32_t previous = current;
        const int32_t next = current + ((step + parity) >> 1);
        current = (next < 0 || next > 0x3ffff) ? 0 : next;
        const int32_t threshold = (int32_t)(tpage & 0x3fffe);
        const int32_t delta = previous > threshold ? -rate : rate;
        M_SetPage(xp, n, rp->step, (uint32_t)(step + delta) & 0xfffff);
        M_SetPage(xp, n, rp->current, (uint32_t)current);
        if (previous && !current) {
            M_RampDone(xp, n, rp, control | 0x4000);
        }
        return;
    }
    if (linear) {
        if (current != target) {
            const int32_t moved = current + ((step + parity) >> 1);
            current =
                target > current ? M_Min(moved, target) : M_Max(moved, target);
        }
    } else {
        const int32_t diff = target - current;
        const int quantum = reso ? 4 : 1;
        int32_t s = ((((diff / quantum) >> 3) * rate) >> 10) * quantum;
        if ((diff > 0 && current + s < target) || (!rate && diff)) {
            s += reso ? 2 : parity;
        }
        const int32_t mask = reso ? 0xffffe : 0x3ffff;
        current = M_Max(current + s, 0) & mask;
    }
    M_SetPage(xp, n, rp->current, (uint32_t)current);
    if (current == target) {
        M_RampDone(xp, n, rp, control);
    }
}

static void M_UpdateAmplitude(MIDI_SC88_XP *const xp, const int n)
{
    const int32_t tva1 = (int32_t)(M_Page(xp, n, M_TVA1_SEED) & 0x3ffff);
    const int32_t tva2 = (int32_t)(M_Page(xp, n, M_TVA2_SEED) & 0x3ffff);
    int32_t amplitude;
    if (M_Bit(M_Page(xp, n, M_TVA2_CONTROL), 14)) {
        const int64_t sum = ((int64_t)tva1 + tva2) * 4;
        amplitude = (int32_t)M_Clamp64(sum, 0, 0xffffe) & ~1;
    } else {
        amplitude = (int32_t)(((int64_t)(tva1 >> 3) * (tva2 >> 4)) >> 8) & ~1;
    }
    M_SetPage(xp, n, M_AMPLITUDE, (uint32_t)amplitude);
}

// Reads the wave cell at address in the voice's format: 8-bit linear,
// the compressed byte format, or DPCM with a shared exponent per 16 bytes.
static M_WAVE_CELL M_CellAt(
    const MIDI_SC88_XP *const xp, const int n, const uint32_t control,
    const uint32_t address)
{
    const uint8_t byte = M_RomByte(xp, control, address);
    const M_VOICE *const v = &xp->voices[n];
    if ((v->format >> 1) & 1) {
        const int shift = (byte >> 4) & 7;
        const int mantissa = shift ? (byte & 0x0f) + 16 : byte & 0x0f;
        const int32_t signed_mantissa = (byte & 0x80) ? -mantissa : mantissa;
        return (M_WAVE_CELL) { signed_mantissa, shift ? shift + 5 : 6 };
    }
    if (v->format & 1) {
        return (M_WAVE_CELL) { (int8_t)byte, 0 };
    }
    const uint8_t shifts = M_RomByte(xp, control, address >> 5);
    const int exponent = ((address >> 4) & 1) ? shifts >> 4 : shifts & 0x0f;
    return (M_WAVE_CELL) { exponent > 10 ? 0 : (int8_t)byte, exponent };
}

static int32_t M_DeltaOf(const M_WAVE_CELL c)
{
    return M_Shl(c.mantissa, c.exponent);
}

static int32_t M_Tap(const int32_t weight, const M_WAVE_CELL c)
{
    const int32_t p = (weight * c.mantissa) & ~3;
    if (c.exponent <= 10) {
        return p >> (10 - c.exponent);
    }
    return M_Shl(p, c.exponent - 10);
}

static void M_LoadExponents(
    MIDI_SC88_XP *const xp, const int n, const uint32_t control,
    const uint32_t address)
{
    const uint32_t span = (address >> 5) & ~1u;
    const uint32_t low = M_RomByte(xp, control, span);
    const uint32_t high = M_RomByte(xp, control, span + 1);
    M_SetPage(xp, n, M_EXPONENTS, low | (high << 8));
}

static void M_Launch(MIDI_SC88_XP *const xp, const int n)
{
    M_VOICE *const v = &xp->voices[n];
    const uint32_t control = M_Page(xp, n, M_CONTROL);
    v->format = (uint8_t)((((control >> 9) & 1) << 1) | ((control >> 7) & 1));
    M_SetPage(xp, n, M_CONTROL, control | 0x80);
    M_LoadExponents(xp, n, control, M_Page(xp, n, M_ADDRESS) & 0xfffff);
}

static M_ADDRESS_STEP M_Advance(
    const MIDI_SC88_XP *const xp, const int n, const uint32_t control,
    const M_ADDRESS_STEP s)
{
    const uint32_t loop = M_Page(xp, n, M_LOOP) & 0xfffff;
    const uint32_t end = M_Page(xp, n, M_END) & 0xfffff;
    const bool looping = loop < end;
    const bool alternate = (control >> 12) & 1;

    if (!s.backward) {
        if (!looping) {
            const uint32_t next = s.address >= end ? s.address : s.address + 1;
            return (M_ADDRESS_STEP) { next, false };
        }
        if (s.address >= end) {
            if (alternate) {
                return (M_ADDRESS_STEP) { s.address, true };
            }
            return (M_ADDRESS_STEP) { loop, false };
        }
        return (M_ADDRESS_STEP) { s.address + 1, false };
    }
    if (s.address <= loop) {
        return (M_ADDRESS_STEP) { s.address, !(alternate && looping) };
    }
    return (M_ADDRESS_STEP) { s.address - 1, true };
}

static bool M_AtMarker(
    const MIDI_SC88_XP *const xp, const int n, const M_ADDRESS_STEP s)
{
    const uint32_t loop = M_Page(xp, n, M_LOOP) & 0xfffff;
    return s.backward ? s.address <= loop : s.address >= loop;
}

static void M_MarkerReached(MIDI_SC88_XP *const xp, const int n)
{
    const uint32_t control = M_Page(xp, n, M_CONTROL);
    if (M_Bit(control, 16)) {
        return;
    }
    const int reason =
        M_Bit(control, 14) ? M_IRQ_LOOP_ALTERNATE : M_IRQ_LOOP_REACHED;
    if (M_Bit(control, 15) && !M_OfferIrq(xp, n, reason)) {
        return;
    }
    const uint32_t stage = M_Bit(control, 17) ? 0x10000 : 0x20000;
    M_SetPage(xp, n, M_CONTROL, control | stage);
}

static void M_UpdateMute(MIDI_SC88_XP *const xp, const int n)
{
    const uint32_t control = M_Page(xp, n, M_CONTROL);
    if (M_Bit(control, 19) == M_Bit(control, 18)) {
        return;
    }
    if (M_Bit(control, 15) && !M_OfferIrq(xp, n, M_IRQ_MUTE_CHANGED)) {
        return;
    }
    M_SetPage(xp, n, M_CONTROL, control ^ 0x40000);
}

// Adds voice n's output at send bank's level into the mixer word it
// names; the first send to a word this frame clears it.
static void M_Deposit(MIDI_SC88_XP *const xp, const int n, const int bank)
{
    const uint16_t s = M_Send(xp, n, bank);
    const int word = s & 63;
    const int c = M_CellOf(0x40 + word, xp->parity ^ 1);

    if (!M_Bit(xp->bus_written, word)) {
        xp->bus_written |= (uint64_t)1 << word;
        xp->iram[c] = 0;
    }
    const int32_t output =
        M_Running(xp, n) ? M_Wrap24((int32_t)M_Page(xp, n, M_OUTPUT)) : 0;
    xp->iram[c] = M_Clamp24(xp->iram[c] + ((int64_t)output * (s >> 6)) / 512);
}

static void M_DecodePitchAndCutoff(MIDI_SC88_XP *const xp, const int n)
{
    const int32_t pitch = (int32_t)(M_Page(xp, n, M_PITCH_SEED) & 0x3ffff);
    const int32_t cutoff = (int32_t)(M_Page(xp, n, M_TVF_SEED) & 0x3ffff);
    M_SetPage(xp, n, M_INCREMENT, (uint32_t)M_ExpDecode(pitch) & 0x3ffff);
    M_SetPage(
        xp, n, M_CUTOFF, (uint32_t)M_Shl(M_ExpDecode(cutoff), 2) & 0xfffff);
}

// Reads the voice's next sample and moves its pointer on by the pitch.
static int32_t M_ReadWave(
    MIDI_SC88_XP *const xp, const int n, uint32_t control,
    const uint32_t service)
{
    const uint32_t packed = M_Page(xp, n, M_PHASE);
    uint32_t phase = (packed >> 4) & 0x3fff;
    const uint32_t address = M_Page(xp, n, M_ADDRESS) & 0xfffff;
    int32_t predictor = M_Wrap18((int32_t)M_Page(xp, n, M_PREDICTOR));
    const bool backward = ((control >> 11) ^ (control >> 13)) & 1;

    M_ADDRESS_STEP s = { address, backward };
    int32_t sum = 4 * predictor;
    for (int i = 0; i < 3; i++) {
        const M_WAVE_CELL cell = M_CellAt(xp, n, control, s.address);
        sum += M_Tap(m_InterpWeights[i][phase >> 7], cell);
        s = M_Advance(xp, n, control, s);
    }
    const int32_t sample = M_Wrap20(sum) >> (3 - ((service >> 3) & 3));

    const uint32_t increment = M_Page(xp, n, M_INCREMENT) & 0x3ffff;
    const uint32_t span = address >> 6;
    const uint32_t dither = m_PhaseDither[xp->frame_counter & 3];
    const uint32_t accumulated =
        phase + (increment >> 2) + ((increment & 3) > dither ? 1 : 0);
    phase = accumulated & 0x3fff;
    M_ADDRESS_STEP current = { address, backward };
    for (uint32_t carry = accumulated >> 14; carry; carry--) {
        const M_WAVE_CELL cell = M_CellAt(xp, n, control, current.address);
        predictor = M_Wrap18(predictor + M_DeltaOf(cell));
        if (M_AtMarker(xp, n, current)) {
            M_MarkerReached(xp, n);
        }
        const M_ADDRESS_STEP next = M_Advance(xp, n, control, current);
        if (next.backward != current.backward) {
            control ^= 0x2000;
            M_SetPage(xp, n, M_CONTROL, control);
        }
        current = next;
    }
    if ((current.address >> 6) != span) {
        M_LoadExponents(xp, n, control, current.address);
    }
    const uint32_t turns = (packed + (accumulated >> 14)) & 15;
    M_SetPage(xp, n, M_PHASE, (phase << 4) | turns);
    M_SetPage(xp, n, M_ADDRESS, current.address);
    M_SetPage(xp, n, M_PREDICTOR, (uint32_t)predictor & 0x3ffff);
    return sample;
}

// Steps one ramp, chosen by the service counter.
static void M_ServiceRamps(
    MIDI_SC88_XP *const xp, const int n, const int counter)
{
    if (counter & 1) {
        M_UpdateAmplitude(xp, n);
        M_ServiceRamp(xp, n, M_RAMP_TVA1, false);
        return;
    }
    switch (counter) {
    case 0:
        M_ServiceRamp(xp, n, M_RAMP_TVA2, false);
        break;
    case 2:
        M_ServiceRamp(xp, n, M_RAMP_RESO, false);
        break;
    case 4: {
        const uint32_t tpage = M_Page(xp, n, M_TVF_TARGET);
        const uint32_t cutoff = M_Page(xp, n, M_TVF_SEED) & 0x3ffff;
        if (!M_Bit(tpage, 0) || cutoff != (tpage & 0x3fffe)) {
            const int32_t decoded = M_ExpDecode((int32_t)cutoff);
            M_SetPage(xp, n, M_CUTOFF, (uint32_t)M_Shl(decoded, 2) & 0xfffff);
        }
        M_ServiceRamp(xp, n, M_RAMP_TVF, false);
        break;
    }
    default:
        M_ServiceRamp(xp, n, M_RAMP_PITCH, false);
        break;
    }
}

// Runs the state-variable filter on sample and returns the output the
// FILTER page selects.
static int32_t M_Filter(
    MIDI_SC88_XP *const xp, const int n, const int32_t sample)
{
    const int64_t f = M_Page(xp, n, M_CUTOFF) & 0xfffff;
    const int64_t q = M_Page(xp, n, M_RESO_SEED) & 0xfffff;
    int32_t low = M_Wrap24((int32_t)M_Page(xp, n, M_FILTER_LOW));
    int32_t band = M_Wrap24((int32_t)M_Page(xp, n, M_FILTER_BAND));
    low = M_Clamp24(low + (f * band) / (1 << 19));
    const int32_t damping = (int32_t)((q * band) / (1 << 19));
    const int32_t high = M_Clamp24((int64_t)sample - ((int64_t)damping + low));
    band = M_Clamp24(band + (f * high) / (1 << 19));
    M_SetPage(xp, n, M_FILTER_LOW, (uint32_t)low & 0xffffff);
    M_SetPage(xp, n, M_FILTER_BAND, (uint32_t)band & 0xffffff);
    switch ((M_Page(xp, n, M_FILTER) >> 10) & 3) {
    case 0:
        return low;
    case 1:
        return band;
    case 2:
        return high;
    default:
        return M_Clamp24((int64_t)high - low);
    }
}

static void M_RunVoice(MIDI_SC88_XP *const xp, const int n)
{
    M_VOICE *const v = &xp->voices[n];

    if (!M_Running(xp, n)) {
        const int32_t smooth = (int32_t)(M_Page(xp, n, M_SMOOTH) & 0xffff);
        if (smooth) {
            M_SetPage(xp, n, M_SMOOTH, (uint32_t)M_Max((smooth * 7) >> 3, 1));
        }
        M_SetPage(xp, n, M_FILTER_BAND, 0);
        M_SetPage(xp, n, M_FILTER_LOW, 0);
        M_SetPage(xp, n, M_OUTPUT, 0);
        return;
    }

    int32_t smooth = (int32_t)(M_Page(xp, n, M_SMOOTH) & 0xffff);
    if (v->phase == M_STARTING || v->phase == M_RUNNING) {
        const int32_t amplitude =
            (int32_t)((M_Page(xp, n, M_AMPLITUDE) & 0xfffff) >> 4);
        const int64_t next = (7 * smooth + amplitude + 3) >> 3;
        smooth = (int32_t)M_Clamp64(next, 0, 0xffff);
        M_SetPage(xp, n, M_SMOOTH, (uint32_t)smooth);
    }

    M_UpdateMute(xp, n);

    switch (v->phase) {
    case M_PRELOAD:
        M_Launch(xp, n);
        v->phase = M_INITIALIZE;
        return;
    case M_INITIALIZE:
        M_DecodePitchAndCutoff(xp, n);
        M_ServiceRamp(xp, n, M_RAMP_PITCH, true);
        M_SetPage(
            xp, n, M_SERVICE, (M_Page(xp, n, M_SERVICE) & 0x1f) | 0x10000);
        v->phase = M_STARTING;
        return;
    case M_STARTING:
        M_ServiceRamp(xp, n, M_RAMP_TVF, true);
        M_SetPage(
            xp, n, M_SERVICE, (M_Page(xp, n, M_SERVICE) & 0x1f) | 0x30000);
        v->phase = M_RUNNING;
        return;
    default:
        break;
    }

    const uint32_t service = M_Page(xp, n, M_SERVICE);
    const int counter = (int)((service + 1) & 7);
    M_SetPage(xp, n, M_SERVICE, (service & ~7u) | (uint32_t)counter);

    const uint32_t control = M_Page(xp, n, M_CONTROL);
    const bool halted = (control >> 10) & 1;
    int32_t sample = 0;
    if (!halted) {
        sample = M_ReadWave(xp, n, control, service);
    }
    if (counter == 6) {
        M_DecodePitchAndCutoff(xp, n);
    }
    M_ServiceRamps(xp, n, counter);
    if (halted) {
        return;
    }

    sample = M_Filter(xp, n, sample);
    const int64_t scaled = ((int64_t)sample * (smooth << 4)) / (1 << 19);
    M_SetPage(xp, n, M_OUTPUT, (uint32_t)M_Clamp24(scaled) & 0xffffff);
}

static int32_t M_GainCurrent(const int32_t cell)
{
    return (int16_t)(uint16_t)((uint32_t)cell >> 10);
}

static int32_t M_GainGoal(const int32_t cell)
{
    const int target = cell & 0x3ff;
    int32_t goal = (int16_t)(uint16_t)(target << 6);
    if (target > 0 && target < 0x1ff) {
        goal++;
    }
    return goal;
}

static int32_t M_Fold24(const int32_t value)
{
    uint32_t v = (uint32_t)value & 0xffffff;
    if (((v >> 23) & 1) != ((v >> 22) & 1)) {
        v ^= 0x7fffff;
    }
    return M_Wrap24((int32_t)v);
}

static int32_t M_WireWord(const MIDI_SC88_XP *const xp, const int32_t word)
{
    const bool narrow = (xp->regs[M_SERIAL_FORMAT >> 1] >> 5) & 1;
    return M_Clamp24(word) & (narrow ? ~0x3ff : ~0x3f);
}

// Moves each ramping gain register towards its target, on odd frames.
static void M_UpdateIramRamps(MIDI_SC88_XP *const xp)
{
    if (!(xp->frame_counter & 1)) {
        return;
    }
    const int threshold = M_BitReverse4((xp->frame_counter >> 1) & 15);
    for (int word = M_RampBase(xp); word < 256; word++) {
        const int c = M_Cell(xp, word);
        if (!xp->iram_ramping[c & 0x3f]) {
            continue;
        }
        const int32_t code = xp->iram[c] & 0x3ff;
        if (code == 0x200) {
            xp->iram_ramping[c & 0x3f] = 0;
            continue;
        }
        const int32_t goal = M_GainGoal(xp->iram[c]);
        int32_t current = M_GainCurrent(xp->iram[c]);
        const int32_t diff = goal - current;
        if (diff) {
            const uint16_t rate = xp->regs[(M_IRAM3_RATE >> 1) + (word & 3)];
            const int64_t product = (int64_t)abs(diff) * rate;
            int32_t step = (int32_t)(product >> 17);
            int fraction = (int)(((product & 0x1ffff) + 0x1000) >> 13);
            if (fraction >= 16) {
                step++;
                fraction -= 16;
            }
            if (diff > 0) {
                if (threshold < fraction) {
                    step++;
                }
                current = M_Min(current + step, goal);
            } else {
                if (threshold >= 16 - fraction) {
                    step++;
                }
                if (!step) {
                    step = 2;
                }
                current = M_Max(current - step, goal);
            }
            xp->iram[c] = (M_Shl(current, 10) | code) & 0x3ffffff;
        }
        if (current == goal) {
            xp->iram_ramping[c & 0x3f] = 0;
        }
    }
}

static uint32_t M_ProgramWord(const MIDI_SC88_XP *const xp, const int slot)
{
    const int word = (M_PRAM_BASE >> 1) + slot * 2;
    return ((uint32_t)xp->regs[word] << 16) | xp->regs[word + 1];
}

static void M_DecodeProgram(MIDI_SC88_XP *const xp)
{
    for (int i = 0; i < M_DSP_SLOTS; i++) {
        const uint32_t w = M_ProgramWord(xp, i);
        const uint16_t c = xp->regs[(M_CRAM_BASE >> 1) + i];
        const int32_t mantissa = (int32_t)(int16_t)(uint16_t)(c << 2) >> 2;
        M_SLOT *const s = &xp->program[i];
        s->st = (w >> 14) & 3;
        s->word = (w >> 6) & 0xff;
        s->input = (w >> 4) & 3;
        s->function = w & 0xf;
        s->ext = (w >> 25) & 7;
        s->eram_op = 0;
        s->eram_second = 0;
        s->eram_offset = 0;
        s->cram = c;
        s->coefficient = M_Shl(mantissa, m_ShiftSelect[c >> 14]);
        s->raw = (c & 0x8000) ? (int32_t)((c & 0x3fff) << 13) : mantissa;
    }
    for (int i = 0; i < M_DSP_SLOTS - 1;) {
        const uint32_t w = M_ProgramWord(xp, i);
        const uint32_t next = M_ProgramWord(xp, i + 1);
        const int op = (w >> 23) & 3;
        if (op) {
            xp->program[i].eram_op = (uint8_t)op;
            const uint32_t high = (w >> 16) & 0x7f;
            xp->program[i].eram_offset =
                (uint16_t)((high << 9) | ((next >> 16) & 0x1ff));
            xp->program[i + 1].eram_second = 1;
            i += 2;
        } else {
            i++;
        }
    }
    xp->program_dirty = false;
}

static bool M_IsSpecial(const M_SLOT *const s, const int which)
{
    return s->function == 0 && s->input == which;
}

static int32_t M_Operand(const MIDI_SC88_XP *const xp, const M_SLOT *const s)
{
    switch (s->input) {
    case M_INPUT_PREVIOUS:
        return xp->dsp.input;
    case M_INPUT_ACC:
        return M_Clamp24(xp->dsp.acc);
    case M_INPUT_R:
        return xp->dsp.r;
    default:
        return xp->dsp.latch;
    }
}

static int32_t M_Factor(
    const MIDI_SC88_XP *const xp, const int select, const bool complement)
{
    const int32_t acc = M_Clamp24(xp->dsp.acc);
    int32_t f;
    switch (select) {
    case 0:
        f = (acc & 0xfff) << 3;
        return complement ? 0x7fff - f : f;
    case 1:
        f = (acc & 0x7fffff) >> 8;
        return complement ? 0x7fff - f : f;
    case 2:
        f = acc >> 8;
        return complement ? ~f : f;
    default:
        f = xp->dsp.gain;
        return complement ? ~f : f;
    }
}

// Runs the ALU functions both encodings share.
static void M_Alu(
    MIDI_SC88_XP *const xp, const int function, const int mode,
    const int32_t immediate)
{
    M_DSP *const d = &xp->dsp;
    const int64_t p = d->product;
    const int64_t r = d->r;
    const int64_t acc = d->acc;
    int64_t result;

    switch (function) {
    case 0x2:
        result = acc + r;
        break;
    case 0x3:
        result = acc + p;
        break;
    case 0x4:
        result = r;
        break;
    case 0x5:
        result = p;
        break;
    case 0x6:
        result = -acc;
        break;
    case 0x7:
        result = r - acc;
        break;
    case 0x8:
        result = p - acc;
        break;
    case 0x9:
        result = r + p;
        break;
    case 0xa:
        result = acc < r ? acc : r;
        break;
    case 0xb:
        result = acc > r ? acc : r;
        break;
    case 0xc:
        if (mode == 2) {
            result = acc + (p >> 13);
        } else if (mode == 3) {
            result = p >> 13;
        } else {
            return;
        }
        break;
    case 0xd:
        if (mode == 0) {
            result = d->acc & immediate;
        } else if (mode == 1) {
            result = d->acc | immediate;
        } else if (mode == 2) {
            result = d->acc ^ immediate;
        } else {
            return;
        }
        break;
    case 0xe:
        if (mode == 0) {
            result = acc < immediate ? acc : immediate;
        } else if (mode == 1) {
            result = acc > immediate ? acc : immediate;
        } else {
            return;
        }
        break;
    case 0xf:
        if (mode == 0) {
            result = acc + immediate;
        } else if (mode == 1) {
            result = r + immediate;
        } else if (mode == 2) {
            result = p + immediate;
        } else {
            result = immediate - acc;
        }
        break;
    default:
        return;
    }
    d->acc = M_Wrap29(result);
}

// Runs the post-function of a parallel op on the accumulator.
static void M_PostFunction(M_DSP *const d, const int post)
{
    switch (post) {
    case 1:
        d->acc = abs(d->acc);
        break;
    case 2:
        d->acc = M_Wrap24(d->acc);
        break;
    case 3: {
        const uint32_t v = (uint32_t)d->acc & 0xffffff;
        const uint32_t feedback = ((v >> 23) ^ (v >> 6) ^ (v >> 1)) & 1;
        d->acc = M_Wrap24((int32_t)((v << 1) | feedback));
        break;
    }
    case 4:
        d->acc = M_Fold24(d->acc);
        break;
    case 5:
        d->acc = M_Wrap24(d->acc);
        if (d->acc < 0) {
            d->acc = ~d->acc;
        }
        break;
    default:
        break;
    }
}

static void M_ParallelOp(MIDI_SC88_XP *const xp, const M_SLOT *const s)
{
    M_DSP *const d = &xp->dsp;
    const uint16_t c = s->cram;
    const int function = c & 0xf;
    const int input_select = (c >> 4) & 3;
    const int factor_select = (c >> 6) & 3;
    const bool complement = (c >> 8) & 1;
    const bool multiply_issued = (c >> 9) & 1;
    const int post = (c >> 11) & 7;
    const int shift = m_ShiftSelect[c >> 14];
    const int64_t p = d->product;
    const int64_t r = d->r;
    const int64_t acc = d->acc;
    int32_t input;
    int32_t product;

    if (!multiply_issued) {
        input = d->now_valid ? d->now : 0;
        product = input;
    } else {
        switch (input_select) {
        case 0:
            input = d->input;
            break;
        case 1:
            input = M_Clamp24(d->acc);
            break;
        case 2:
            input = d->r;
            break;
        default:
            input = d->latch;
            break;
        }
        const int64_t f = M_Factor(xp, factor_select, complement);
        product = M_Clamp29((input * f * (1 << shift)) / 32768);
    }

    switch (function) {
    case 0x0:
        d->acc = M_Wrap29(acc + p + r);
        break;
    case 0xc:
        d->acc = M_Wrap29(r + p - acc);
        break;
    case 0xd:
        d->acc = M_Wrap29(acc + p - r);
        break;
    case 0xe:
        d->acc = M_Wrap29(p - r - acc);
        break;
    case 0xf:
        d->acc = M_Wrap29(p - r);
        break;
    default:
        M_Alu(xp, function, input_select, s->raw);
        break;
    }
    M_PostFunction(d, post);
    if ((c >> 10) & 1) {
        d->acc = M_Wrap24(d->acc);
    }
    d->input = input;
    d->product = product;
}

static bool M_BranchTaken(const int32_t acc, const int condition)
{
    switch (condition) {
    case 0:
        return acc == 0;
    case 1:
        return acc != 0;
    case 3:
    case 5:
    case 13:
    case 14:
        return true;
    case 6:
    case 8:
        return acc >= 0;
    case 7:
    case 9:
        return acc < 0;
    case 10:
        return acc > 0;
    case 11:
        return acc <= 0;
    default:
        return false;
    }
}

static void M_Execute(MIDI_SC88_XP *const xp, const M_SLOT *const s)
{
    M_DSP *const d = &xp->dsp;
    if (M_IsSpecial(s, M_SPECIAL_PARALLEL)) {
        M_ParallelOp(xp, s);
        return;
    }

    // Function 12 on the first two inputs multiplies a serial input.
    const bool multiply_issued = s->function >= 1 && s->function <= 0xc;
    int32_t input = 0;
    int32_t product = 0;
    if (multiply_issued) {
        if (s->function == 0xc && s->input == M_INPUT_PREVIOUS) {
            input = xp->port_a_in;
        } else if (s->function == 0xc && s->input == M_INPUT_ACC) {
            input = xp->port_b_in;
        } else {
            input = M_Operand(xp, s);
        }
        product = M_Clamp29(((int64_t)input * s->coefficient) / 8192);
    }

    M_Alu(xp, s->function, s->input, s->raw);

    if (M_IsSpecial(s, M_SPECIAL_BRANCH)
        && M_BranchTaken(d->acc, (s->cram >> 10) & 0xf)) {
        const bool relative = (s->cram >> 9) & 1;
        const int32_t target =
            relative ? xp->pc + 1 + (int8_t)s->cram : s->cram & 0xff;
        xp->pc = target - 1;
    }

    if (multiply_issued) {
        d->input = input;
        d->product = product;
    }
}

// Strobes the previous frame's word at the frame's word position out of a
// serial port; the port's input is taken after the slot has run.
static void M_Strobe(MIDI_SC88_XP *const xp, const M_SLOT *const s)
{
    if (s->ext != 1 && s->ext != 2) {
        return;
    }
    const int32_t word =
        M_Clamp24(xp->iram[M_CellOf(xp->position, xp->parity ^ 1)]);
    xp->position++;

    if (s->ext == 1) {
        int32_t in = 0;
        if (xp->port_in_enabled && xp->bus.port_a_in != nullptr) {
            const uint32_t raw =
                xp->bus.port_a_in(xp->bus.context, xp->strobe_a);
            in = M_Wrap24((int32_t)raw);
        }
        xp->port_a_in = in;
        xp->strobe_a++;
        return;
    }

    const int port = xp->strobe_bcd % 3;
    const int half = (xp->strobe_bcd / 3) & 1;
    xp->strobe_bcd++;

    const int descriptor = port == M_PORT_B
        ? xp->regs[M_SERIAL_CONFIG >> 1] >> 8
        : xp->regs[M_DSP_CONFIG >> 1] & 0xff;
    const bool enabled = descriptor & 0xc0;
    const int32_t out = enabled ? M_WireWord(xp, word) : 0;
    xp->port_word[port][half] = out;
    const bool serial_out = (xp->regs[M_DSP_MODE >> 1] & 3) == 3;
    if (enabled && serial_out && xp->bus.port_out != nullptr) {
        xp->bus.port_out(xp->bus.context, port * 2 + half, (uint32_t)out);
    }
    if (port == M_PORT_B) {
        // Port B's input is not connected on either board.
        xp->port_b_in = 0;
    }
}

static void M_DspFrameStart(MIDI_SC88_XP *const xp)
{
    xp->bus_written = 0;
    xp->irq_frame_used = false;
    xp->position = 0;
    xp->strobe_a = 0;
    xp->strobe_bcd = 0;
    xp->pc = 0;

    xp->dsp_enabled = (xp->regs[M_DSP_MODE >> 1] >> 2) & 1;
    xp->port_in_enabled = (xp->regs[M_DSP_MODE >> 1] >> 1) & 1;
    if (!xp->dsp_enabled) {
        memset(xp->port_word, 0, sizeof(xp->port_word));
        return;
    }
    if (xp->program_dirty) {
        M_DecodeProgram(xp);
    }
    M_UpdateIramRamps(xp);
    xp->dsp.product = 0;
}

// Runs one DSP slot; an ERAM read lands two slots after it starts.
static void M_DspStep(MIDI_SC88_XP *const xp)
{
    if (!xp->dsp_enabled || xp->pc < 0 || xp->pc >= M_DSP_SLOTS) {
        return;
    }
    const M_SLOT *const s = &xp->program[xp->pc];
    M_DSP *const d = &xp->dsp;

    if (xp->landing_valid & 1) {
        d->latch = xp->landing[0];
    }
    xp->landing[0] = xp->landing[1];
    xp->landing_valid >>= 1;

    if (s->eram_op == 1) {
        xp->landing[1] = xp->eram[(s->eram_offset + d->cursor) & 0xffff];
        xp->landing_valid |= 2;
    } else if (M_IsSpecial(s, M_SPECIAL_INDEXED_READ) && !s->eram_second) {
        xp->landing[1] = xp->eram[(d->cursor + (d->acc >> 12)) & 0xffff];
        xp->landing_valid |= 2;
    }

    d->now_valid = 0;
    int32_t gain_pending = 0;
    bool gain_arrives = false;
    if (s->st == 1) {
        const int32_t v = xp->iram[M_Cell(xp, s->word)];
        if (s->word >= M_RampBase(xp)) {
            gain_pending = M_GainCurrent(v);
            gain_arrives = true;
        } else {
            d->now = v;
            d->now_valid = 1;
        }
    }

    const int32_t acc_before = d->acc;
    const int32_t r_before = d->r;
    M_Execute(xp, s);

    if (gain_arrives) {
        d->gain = gain_pending;
    }
    if (d->now_valid) {
        d->r = d->now;
    }
    if (s->st == 2) {
        xp->iram[M_Cell(xp, s->word)] = d->latch;
    } else if (s->st == 3) {
        xp->iram[M_Cell(xp, s->word)] = M_Clamp24(acc_before);
    }

    const int eram = (s->eram_offset + d->cursor) & 0xffff;
    if (s->eram_op == 3) {
        xp->eram[eram] = M_Clamp24(acc_before);
    } else if (s->eram_op == 2) {
        xp->eram[eram] = M_Clamp24(r_before);
    }
    M_Strobe(xp, s);
    xp->pc++;
}

// Runs one cycle: voice n's four cycles carry its deposits and its run.
bool MidiSc88Xp_Step(MIDI_SC88_XP *const xp)
{
    if (!xp->cycle) {
        M_DspFrameStart(xp);
    }
    const int n = xp->cycle >> 2;
    if (n < M_VoiceCount(xp)) {
        switch (xp->cycle & 3) {
        case 0:
            M_Deposit(xp, n, 0);
            break;
        case 2:
            M_Deposit(xp, n, 1);
            M_Deposit(xp, n, 2);
            break;
        case 3:
            M_Deposit(xp, n, 3);
            M_RunVoice(xp, n);
            break;
        default:
            break;
        }
    }
    M_DspStep(xp);

    if (++xp->cycle < M_SlotCount(xp)) {
        return false;
    }
    xp->parity ^= 1;
    if (xp->dsp_enabled) {
        xp->dsp.cursor--;
    }
    xp->frame_counter++;
    xp->cycle = 0;
    return true;
}

uint32_t MidiSc88Xp_GetFrameCycles(const MIDI_SC88_XP *const xp)
{
    return (uint32_t)M_SlotCount(xp);
}

void MidiSc88Xp_GetOutputs(
    const MIDI_SC88_XP *const xp, int32_t out[MIDI_SC88_XP_OUTPUTS])
{
    for (int port = 0; port < M_PORT_COUNT; port++) {
        out[port * 2] = xp->port_word[port][0];
        out[port * 2 + 1] = xp->port_word[port][1];
    }
}

void MidiSc88Xp_Reset(MIDI_SC88_XP *const xp)
{
    const bool int_state = xp->int_state;
    const MIDI_SC88_XP_BUS bus = xp->bus;
    const ALLOCATOR *const allocator = xp->allocator;
    memset(xp, 0, sizeof(*xp));
    xp->allocator = allocator;
    xp->bus = bus;
    xp->int_state = int_state;
    xp->dsp.latch = -0x800000;
    xp->program_dirty = true;
    M_UpdateInt(xp);
}

RESULT MidiSc88Xp_Create(
    const MIDI_SC88_XP_BUS *const bus, const ALLOCATOR *const allocator,
    MIDI_SC88_XP **const out)
{
    MIDI_SC88_XP *const xp = Allocator_AllocZ(allocator, sizeof(*xp));
    xp->allocator = allocator;
    xp->bus = *bus;
    MidiSc88Xp_Reset(xp);
    *out = xp;
    return OK;
}

void MidiSc88Xp_Destroy(MIDI_SC88_XP *const xp)
{
    if (xp == nullptr) {
        return;
    }
    Allocator_Free(xp->allocator, xp, sizeof(*xp));
}

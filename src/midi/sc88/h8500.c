// license:BSD-3-Clause
// copyright-holders:R. Belmont, AJR, Olivier Galibert

// Ported from MAME at revision e1ff15862c475179f010c9b0581d7b399088c9d4:
// src/devices/cpu/h8500/h8500.cpp, h8500.h, h8500.lst, h8510.cpp and
// h8500_intc.cpp (R. Belmont, AJR, Olivier Galibert), h8500_frt.cpp
// (R. Belmont), and src/devices/cpu/h8/h8_timer16.cpp, h8_timer8.cpp,
// h8_watchdog.cpp, h8_adc.cpp and h8_port.cpp (Olivier Galibert).

#include "midi/sc88/h8500.h"

#include <string.h>

// Names the flag bits of SR.
#define M_SR_C 0x0001
#define M_SR_V 0x0002
#define M_SR_Z 0x0004
#define M_SR_N 0x0008
#define M_SR_I 0x0700
#define M_SR_T 0x8000
#define M_SR_MASK 0x870f

// Numbers the dispatch states as MAME does: the high half picks
// the table, the low byte the entry. An instruction with an effective
// address runs as two states: the prefix, then the operation.
#define M_STATE_RESET 0x10000
#define M_STATE_IRQ 0x10001
#define M_GROUP_EA 2
#define M_GROUP_01 3
#define M_GROUP_06 4
#define M_GROUP_07 5
#define M_GROUP_08 6
#define M_GROUP_11 7
#define M_GROUP_00 8

#define M_VECTOR_COUNT 80
#define M_NMI_VECTOR 11
#define M_FRT1_VECTOR 40
#define M_FRT2_VECTOR 44
#define M_TMR_CMIA_VECTOR 48
#define M_TMR_CMIB_VECTOR 49
#define M_TMR_OVI_VECTOR 50
#define M_WDT_VECTOR 33
#define M_ADC_VECTOR 60

// Names the free-running timer's flags, as bits of ier and isr.
#define M_FRT_A 0x01
#define M_FRT_B 0x02
#define M_FRT_C 0x04
#define M_FRT_V 0x10

#define M_TMR_OVIE 0x20
#define M_TMR_CMIEA 0x40
#define M_TMR_CMIEB 0x80
#define M_TMR_OVF 0x20
#define M_TMR_CMFA 0x40
#define M_TMR_CMFB 0x80

#define M_WDT_CKS 0x07
#define M_WDT_TME 0x20
#define M_WDT_WT 0x40
#define M_WDT_OVF 0x80

#define M_ADC_ADF 0x80
#define M_ADC_ADIE 0x40
#define M_ADC_ADST 0x20

// Gives the vector of each IRQ pin.
static const int m_IrqVectors[4] = { 32, 36, 37, 38 };

// Maps a vector to its priority slot: two slots per IPR register, the high
// nibble first. -1 is a vector without one.
static const int8_t m_VectorSlots[M_VECTOR_COUNT] = {
    -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
    -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
    0,  0,  -1, -1, 1,  1,  1,  -1, 2,  2,  2,  2,  3,  3,  3,  3,
    4,  4,  4,  -1, 5,  5,  5,  -1, 6,  6,  6,  -1, 7,  -1, -1, -1,
    -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
};

// Gives the watchdog's clock shift for each CKS value.
static const int m_WatchdogShifts[8] = { 1, 5, 6, 7, 8, 9, 11, 12 };

// Gives the 8-bit timer's clock divider for CKS 1 to 3.
static const int m_TimerDividers[3] = { 8, 64, 1024 };

// Is the state of the interrupt controller.
typedef struct {
    // Is one bit per vector that waits.
    uint32_t pending[3];
    uint8_t ipr[4];
    uint8_t dte[4];
    uint8_t nmicr;
    uint8_t irqcr;
    // Is one bit per IRQ pin whose request stands.
    uint8_t requests;
    // Is one bit per IRQ pin that is asserted.
    uint8_t inputs;
    bool nmi_input;
    // Is the level at or below which interrupts wait: the I bits of SR.
    int filter;
} M_INTC;

// Is the state of a free-running timer.
typedef struct {
    int vector_base;
    uint8_t tcr;
    uint8_t tcsr;
    uint16_t tcnt;
    // Holds OCRA, OCRB and ICR.
    uint16_t tgr[3];
    // Is true when FRC is cleared on a compare match A.
    bool clear_on_a;
    // Is true when the clock is the external pin, which is not emulated.
    bool external;
    int divider;
    uint32_t counter_cycle;
    uint8_t ier;
    uint8_t isr;
    uint64_t last_update;
    uint64_t event_time;
} M_FRT;

// Is the state of the 8-bit timer.
typedef struct {
    uint8_t tcr;
    uint8_t tcsr;
    uint8_t tcor[2];
    uint8_t tcnt;
    // Is the clock divider, or 0 when the timer does not count.
    int divider;
    // Is 1 to clear on compare match A, 2 on B, else 0.
    int clear;
    uint32_t counter_cycle;
    uint64_t last_update;
    uint64_t event_time;
} M_TMR;

// Is the state of the watchdog timer.
typedef struct {
    uint8_t tcsr;
    uint8_t tcnt;
    uint64_t base;
} M_WDT;

// Is the state of the A/D converter.
typedef struct {
    uint16_t addr[4];
    uint8_t adcsr;
    uint8_t adcr;
    bool active;
    bool scan;
    int start_channel;
    int end_channel;
    int channel;
    uint16_t sample;
    uint64_t next_event;
} M_ADC;

// Is the state of an I/O port.
typedef struct {
    uint8_t dr;
    uint8_t ddr;
    uint8_t mask;
    int last_output;
} M_PORT;

struct MIDI_SC88_H8500 {
    MIDI_SC88_H8500_BUS bus;
    const ALLOCATOR *allocator;
    uint64_t cycles;
    uint64_t next_event;

    uint16_t r[8];
    uint16_t pc;
    uint16_t ppc;
    uint16_t sr;
    uint8_t cp;
    uint8_t dp;
    uint8_t ep;
    uint8_t tp;
    uint8_t br;

    uint32_t state;
    uint32_t npc;
    uint8_t pir;
    uint8_t ir[8];
    int ea_bytes;
    uint32_t ea_cache;
    bool ea_cached;
    bool ea_committed;
    uint32_t tmp1;
    uint32_t tmp2;
    uint32_t tmp3;
    uint32_t tmp4;
    bool sleeping;
    bool halted;
    bool reset_requested;

    int irq_vector;
    int irq_level;
    int taken_vector;
    int taken_level;

    M_INTC intc;
    M_FRT frt[2];
    M_TMR tmr;
    M_WDT wdt;
    M_ADC adc;
    M_PORT ports[MIDI_SC88_H8500_PORT_COUNT];
    uint8_t sci[2][4];
};

static void M_InternalUpdate(MIDI_SC88_H8500 *cpu, uint64_t time);

// ---------------------------------------------------------------------------
// Interrupt controller

static int M_IntcPriority(const MIDI_SC88_H8500 *cpu, int vector)
{
    if (vector == M_NMI_VECTOR) {
        return 8;
    }
    const int slot = m_VectorSlots[vector];
    if (slot < 0) {
        return 0;
    }
    const int shift = (slot & 1) ? 0 : 4;
    return (cpu->intc.ipr[slot >> 1] >> shift) & 7;
}

// Presents the highest waiting interrupt above the filter to the CPU; on a
// tie the lowest vector wins.
static void M_IntcUpdate(MIDI_SC88_H8500 *cpu)
{
    int vector = 0;
    int level = -1;
    for (int v = 0; v < M_VECTOR_COUNT; v++) {
        if (!(cpu->intc.pending[v >> 5] & (1u << (v & 31)))) {
            continue;
        }
        const int priority = M_IntcPriority(cpu, v);
        if (priority > cpu->intc.filter && priority > level) {
            vector = v;
            level = priority;
        }
    }
    cpu->irq_vector = vector;
    cpu->irq_level = level;
}

static void M_IntcSetPending(MIDI_SC88_H8500 *cpu, int vector, bool pending)
{
    const uint32_t bit = 1u << (vector & 31);
    if (pending) {
        cpu->intc.pending[vector >> 5] |= bit;
    } else {
        cpu->intc.pending[vector >> 5] &= ~bit;
    }
}

static void M_IntcRaise(MIDI_SC88_H8500 *cpu, int vector)
{
    M_IntcSetPending(cpu, vector, true);
    M_IntcUpdate(cpu);
}

static void M_IntcSetRequest(MIDI_SC88_H8500 *cpu, int pin, bool state)
{
    const uint8_t bit = (uint8_t)(1 << pin);
    if (state == ((cpu->intc.requests & bit) != 0)) {
        return;
    }
    if (state) {
        cpu->intc.requests |= bit;
    } else {
        cpu->intc.requests &= (uint8_t)~bit;
    }
    M_IntcSetPending(cpu, m_IrqVectors[pin], state);
}

static void M_IntcCheckPins(MIDI_SC88_H8500 *cpu)
{
    const bool irq0 = (cpu->intc.inputs & 1) && (cpu->intc.irqcr & 1);
    M_IntcSetRequest(cpu, 0, irq0);
    for (int i = 1; i < 4; i++) {
        if (!(cpu->intc.irqcr & (1 << i))) {
            M_IntcSetRequest(cpu, i, false);
        }
    }
}

static void M_IntcSetFilter(MIDI_SC88_H8500 *cpu, int filter)
{
    if (cpu->intc.filter != filter) {
        cpu->intc.filter = filter;
        M_IntcUpdate(cpu);
    }
}

// Clears what the CPU takes: the vector, unless it is IRQ0's and the pin
// still requests.
static void M_IntcTaken(MIDI_SC88_H8500 *cpu, int vector)
{
    for (int i = 0; i < 4; i++) {
        if (vector != m_IrqVectors[i]) {
            continue;
        }
        if (i != 0) {
            cpu->intc.requests &= (uint8_t)~(1 << i);
        }
        if (!(cpu->intc.requests & (1 << i))) {
            M_IntcSetPending(cpu, vector, false);
        }
        M_IntcUpdate(cpu);
        return;
    }
    M_IntcSetPending(cpu, vector, false);
    M_IntcUpdate(cpu);
}

// ---------------------------------------------------------------------------
// Free-running timers

static void M_FrtCount(MIDI_SC88_H8500 *cpu, M_FRT *frt, uint64_t time)
{
    if (frt->external) {
        return;
    }
    uint64_t base = frt->last_update;
    frt->last_update = time;
    uint64_t now = time;
    if (frt->divider) {
        base >>= frt->divider;
        now >>= frt->divider;
    }
    if (now == base) {
        return;
    }
    const uint16_t prev = frt->tcnt;
    const uint32_t cycle = frt->counter_cycle;
    const uint64_t delta = now - base;
    const uint64_t tt = frt->tcnt + delta;
    if (prev >= cycle && tt >= 0x10000) {
        frt->tcnt = (uint16_t)((tt - 0x10000) % cycle);
    } else if (prev >= cycle) {
        frt->tcnt = (uint16_t)tt;
    } else {
        frt->tcnt = (uint16_t)(tt % cycle);
    }
    for (int i = 0; i < 2; i++) {
        const uint16_t cmp = (uint16_t)(frt->tgr[i] + 1);
        bool match = frt->tcnt == cmp || (tt == cmp && tt == cycle);
        if (!match && prev >= cycle) {
            // The subtraction wraps when delta is short, as in MAME.
            const uint64_t past = delta - (uint64_t)(0x10000 - prev);
            match = (cmp > prev && tt >= cmp)
                || (cmp <= cycle && frt->tcnt < cycle && past >= cmp);
        } else if (!match && cmp <= cycle) {
            match = delta >= cycle || (prev < cmp && tt >= cmp)
                || (frt->tcnt <= prev && frt->tcnt >= cmp);
        }
        if (match) {
            frt->isr |= (uint8_t)(1 << i);
            if (frt->ier & (1 << i)) {
                M_IntcRaise(cpu, frt->vector_base + 1 + i);
            }
        }
    }
    if (tt >= 0x10000 && (cycle == 0x10000 || prev >= cycle)) {
        frt->isr |= M_FRT_V;
        if (frt->ier & M_FRT_V) {
            M_IntcRaise(cpu, frt->vector_base + 3);
        }
    }
}

// Recomputes the time of the next compare match or overflow that raises an
// interrupt. Returns whether it changed.
static bool M_FrtRecalc(M_FRT *frt, uint64_t time)
{
    const uint64_t old = frt->event_time;
    if (frt->external) {
        frt->event_time = 0;
        return old != 0;
    }
    uint32_t delay = 0xffffffff;
    const uint32_t cycle = frt->clear_on_a ? frt->tgr[0] + 1u : 0x10000;
    frt->counter_cycle = cycle;
    const bool wraps = cycle == 0x10000 || frt->tcnt >= cycle;
    if ((frt->ier & M_FRT_V) && wraps) {
        delay = 0x10000u - frt->tcnt;
    }
    for (int i = 0; i < 2; i++) {
        if (!(frt->ier & (1 << i))) {
            continue;
        }
        uint32_t next = 0xffffffff;
        const uint16_t cmp = (uint16_t)(frt->tgr[i] + 1);
        if (cmp > frt->tcnt) {
            if (frt->tcnt >= cycle || cmp <= cycle) {
                next = (uint32_t)(cmp - frt->tcnt);
            }
        } else if (cmp <= cycle && frt->tcnt < cycle) {
            next = (cycle - frt->tcnt) + cmp;
        } else if (cmp <= cycle) {
            next = (0x10000u - frt->tcnt) + cmp;
        }
        if (delay > next) {
            delay = next;
        }
    }
    if (delay == 0xffffffff) {
        frt->event_time = 0;
        return old != 0;
    }
    const int shift = frt->divider;
    const uint64_t tick = (time + (1ull << shift)) >> shift;
    frt->event_time = (tick + delay - 1) << shift;
    return old != frt->event_time;
}

static uint64_t M_FrtUpdate(MIDI_SC88_H8500 *cpu, M_FRT *frt, uint64_t time)
{
    while (frt->event_time && time >= frt->event_time) {
        M_FrtCount(cpu, frt, frt->event_time);
        M_FrtRecalc(frt, frt->event_time);
    }
    return frt->event_time;
}

static void M_FrtSetTcr(M_FRT *frt)
{
    frt->ier = 0;
    frt->ier |= (frt->tcr & 0x10) ? M_FRT_V : 0;
    frt->ier |= (frt->tcr & 0x20) ? M_FRT_A : 0;
    frt->ier |= (frt->tcr & 0x40) ? M_FRT_B : 0;
    frt->ier |= (frt->tcr & 0x80) ? M_FRT_C : 0;
    static const int shifts[4] = { 2, 3, 5, 0 };
    frt->external = (frt->tcr & 3) == 3;
    if (!frt->external) {
        frt->divider = shifts[frt->tcr & 3];
    }
}

static void M_FrtSetTcsr(M_FRT *frt, uint8_t value)
{
    frt->tcsr = value;
    frt->clear_on_a = value & 0x01;
    static const uint8_t flags[4] = { M_FRT_V, M_FRT_A, M_FRT_B, M_FRT_C };
    for (int i = 0; i < 4; i++) {
        if (!(value & (0x10 << i))) {
            frt->isr &= (uint8_t)~flags[i];
        }
    }
}

static uint8_t M_FrtTcsr(const M_FRT *frt)
{
    uint8_t value = frt->tcsr & 0x0f;
    value |= (frt->isr & M_FRT_V) ? 0x10 : 0;
    value |= (frt->isr & M_FRT_A) ? 0x20 : 0;
    value |= (frt->isr & M_FRT_B) ? 0x40 : 0;
    value |= (frt->isr & M_FRT_C) ? 0x80 : 0;
    return value;
}

static void M_FrtReset(M_FRT *frt, int vector_base)
{
    *frt = (M_FRT) {
        .vector_base = vector_base,
        .tgr = { 0xffff, 0xffff, 0 },
        .divider = 2,
        .counter_cycle = 0x10000,
    };
}

// ---------------------------------------------------------------------------
// 8-bit timer

static void M_TmrCount(MIDI_SC88_H8500 *cpu, uint64_t time)
{
    M_TMR *const tmr = &cpu->tmr;
    if (!tmr->divider) {
        return;
    }
    const uint64_t half = (uint64_t)tmr->divider / 2;
    const uint64_t base = (tmr->last_update + half) / (uint64_t)tmr->divider;
    tmr->last_update = time;
    const uint64_t now = (time + half) / (uint64_t)tmr->divider;
    const uint64_t delta = now - base;
    if (!delta) {
        return;
    }
    const uint8_t prev = tmr->tcnt;
    const uint32_t cycle = tmr->counter_cycle;
    const uint64_t tt = tmr->tcnt + delta;
    if (prev >= cycle && tt >= 0x100) {
        tmr->tcnt = (uint8_t)((tt - 0x100) % cycle);
    } else if (prev >= cycle) {
        tmr->tcnt = (uint8_t)tt;
    } else {
        tmr->tcnt = (uint8_t)(tt % cycle);
    }
    static const uint8_t flags[2] = { M_TMR_CMFA, M_TMR_CMFB };
    static const uint8_t enables[2] = { M_TMR_CMIEA, M_TMR_CMIEB };
    for (int i = 0; i < 2; i++) {
        const uint8_t cmp = (uint8_t)(tmr->tcor[i] + 1);
        const bool match = tmr->tcnt == cmp || (tt == cmp && tt == cycle);
        if (match && !(tmr->tcsr & flags[i])) {
            tmr->tcsr |= flags[i];
            if (tmr->tcr & enables[i]) {
                M_IntcRaise(cpu, M_TMR_CMIA_VECTOR + i);
            }
        }
    }
    const bool overflow = tt >= 0x100 && (cycle == 0x100 || prev >= cycle);
    if (overflow && !(tmr->tcsr & M_TMR_OVF)) {
        tmr->tcsr |= M_TMR_OVF;
        if (tmr->tcr & M_TMR_OVIE) {
            M_IntcRaise(cpu, M_TMR_OVI_VECTOR);
        }
    }
}

static bool M_TmrRecalc(M_TMR *tmr, uint64_t time)
{
    const uint64_t old = tmr->event_time;
    if (!tmr->divider) {
        tmr->event_time = 0;
        return old != 0;
    }
    uint32_t delay = 0xffffffff;
    const bool clears = tmr->clear == 1 || tmr->clear == 2;
    const uint32_t cycle = clears ? tmr->tcor[tmr->clear - 1] + 1u : 0x100;
    tmr->counter_cycle = cycle;
    if (cycle == 0x100 || tmr->tcnt >= cycle) {
        delay = 0x100u - tmr->tcnt;
    }
    for (int i = 0; i < 2; i++) {
        uint32_t next = 0xffffffff;
        const uint8_t cmp = (uint8_t)(tmr->tcor[i] + 1);
        if (cmp > tmr->tcnt) {
            if (tmr->tcnt >= cycle || cmp <= cycle) {
                next = (uint32_t)(cmp - tmr->tcnt);
            }
        } else if (cmp <= cycle && tmr->tcnt < cycle) {
            next = (cycle - tmr->tcnt) + cmp;
        } else if (cmp <= cycle) {
            next = (0x100u - tmr->tcnt) + cmp;
        }
        if (delay > next) {
            delay = next;
        }
    }
    if (delay == 0xffffffff) {
        tmr->event_time = 0;
        return old != 0;
    }
    const uint64_t divider = (uint64_t)tmr->divider;
    const uint64_t tick = (time + divider / 2) / divider;
    tmr->event_time = (tick + delay - 1) * divider + divider / 2;
    return old != tmr->event_time;
}

static uint64_t M_TmrUpdate(MIDI_SC88_H8500 *cpu, uint64_t time)
{
    while (cpu->tmr.event_time && time >= cpu->tmr.event_time) {
        const uint64_t event = cpu->tmr.event_time;
        M_TmrCount(cpu, event);
        M_TmrRecalc(&cpu->tmr, event);
    }
    return cpu->tmr.event_time;
}

static void M_TmrSetTcr(MIDI_SC88_H8500 *cpu, uint8_t value)
{
    M_TMR *const tmr = &cpu->tmr;
    const uint8_t prev = tmr->tcr;
    tmr->tcr = value;
    const int cks = value & 7;
    tmr->divider = (cks >= 1 && cks <= 3) ? m_TimerDividers[cks - 1] : 0;
    tmr->clear = (value >> 3) & 3;
    static const uint8_t enables[3] = { M_TMR_CMIEA, M_TMR_CMIEB, M_TMR_OVIE };
    static const uint8_t flags[3] = { M_TMR_CMFA, M_TMR_CMFB, M_TMR_OVF };
    for (int i = 0; i < 3; i++) {
        const bool enabled = !(prev & enables[i]) && (value & enables[i]);
        if (enabled && (tmr->tcsr & flags[i])) {
            M_IntcRaise(cpu, M_TMR_CMIA_VECTOR + i);
        }
    }
}

// ---------------------------------------------------------------------------
// Watchdog timer

// Counts the watchdog up to time. Reports whether an overflow resets the
// CPU.
static bool M_WdtCount(MIDI_SC88_H8500 *cpu, uint64_t time)
{
    M_WDT *const wdt = &cpu->wdt;
    if (!(wdt->tcsr & M_WDT_TME)) {
        wdt->tcnt = 0;
        return false;
    }
    const int shift = m_WatchdogShifts[wdt->tcsr & M_WDT_CKS];
    const uint64_t next = wdt->tcnt + ((time >> shift) - (wdt->base >> shift));
    wdt->tcnt = (uint8_t)next;
    wdt->base = time;
    if (next < 0x100) {
        return false;
    }
    if (wdt->tcsr & M_WDT_WT) {
        return true;
    }
    if (!(wdt->tcsr & M_WDT_OVF)) {
        wdt->tcsr |= M_WDT_OVF;
        M_IntcRaise(cpu, M_WDT_VECTOR);
    }
    return false;
}

static uint64_t M_WdtUpdate(MIDI_SC88_H8500 *cpu, uint64_t time)
{
    if (M_WdtCount(cpu, time)) {
        cpu->reset_requested = true;
    }
    const M_WDT *const wdt = &cpu->wdt;
    if (!(wdt->tcsr & M_WDT_TME)) {
        return 0;
    }
    const int shift = m_WatchdogShifts[wdt->tcsr & M_WDT_CKS];
    return ((wdt->base >> shift) + 0x100 - wdt->tcnt) << shift;
}

static void M_WdtWrite(MIDI_SC88_H8500 *cpu, uint16_t value)
{
    M_WDT *const wdt = &cpu->wdt;
    if ((value & 0xff00) == 0xa500) {
        if (M_WdtCount(cpu, cpu->cycles)) {
            cpu->reset_requested = true;
        }
        if (!(wdt->tcsr & M_WDT_TME) && (value & M_WDT_TME)) {
            wdt->base = cpu->cycles;
        }
        wdt->tcsr = (uint8_t)((wdt->tcsr & value & M_WDT_OVF) | (value & 0x7f));
        M_InternalUpdate(cpu, cpu->cycles);
    }
    if ((value & 0xff00) == 0x5a00) {
        if (wdt->tcsr & M_WDT_TME) {
            wdt->tcnt = (uint8_t)value;
            wdt->base = cpu->cycles;
        }
        M_InternalUpdate(cpu, cpu->cycles);
    }
}

// ---------------------------------------------------------------------------
// A/D converter

// Sets what a start converts: one channel, or in scan mode the group of four
// up to the selected channel, over and over.
static void M_AdcSetMode(M_ADC *adc)
{
    adc->scan = adc->adcsr & 0x10;
    adc->start_channel = adc->scan ? (adc->adcsr & 4) : (adc->adcsr & 7);
    adc->end_channel = adc->adcsr & 7;
}

static void M_AdcSample(MIDI_SC88_H8500 *cpu)
{
    const MIDI_SC88_H8500_BUS *const bus = &cpu->bus;
    const int channel = cpu->adc.channel;
    cpu->adc.sample = bus->read_adc ? bus->read_adc(bus->context, channel) : 0;
}

static int M_AdcTime(const M_ADC *adc, bool first)
{
    const bool fast = adc->adcsr & 0x08;
    if (first) {
        return fast ? 134 : 266;
    }
    return fast ? 128 : 256;
}

static void M_AdcFinish(MIDI_SC88_H8500 *cpu, uint64_t time)
{
    M_ADC *const adc = &cpu->adc;
    adc->addr[adc->channel & 3] = adc->sample;
    if (adc->scan && adc->channel != adc->end_channel) {
        adc->channel = (adc->channel + 1) & 7;
        M_AdcSample(cpu);
        adc->next_event = time + (uint64_t)M_AdcTime(adc, false);
        return;
    }
    if (adc->scan) {
        adc->channel = adc->start_channel;
    }
    adc->adcsr |= M_ADC_ADF;
    if (adc->adcsr & M_ADC_ADIE) {
        M_IntcRaise(cpu, M_ADC_VECTOR);
    }
    if (adc->scan) {
        adc->channel = adc->start_channel;
        M_AdcSample(cpu);
        adc->next_event = time + (uint64_t)M_AdcTime(adc, false);
        return;
    }
    adc->active = false;
    adc->adcsr &= (uint8_t)~M_ADC_ADST;
}

static uint64_t M_AdcUpdate(MIDI_SC88_H8500 *cpu, uint64_t time)
{
    if (cpu->adc.next_event && cpu->adc.next_event <= time) {
        cpu->adc.next_event = 0;
        M_AdcFinish(cpu, time);
    }
    return cpu->adc.next_event;
}

static void M_AdcWriteCsr(MIDI_SC88_H8500 *cpu, uint8_t value)
{
    M_ADC *const adc = &cpu->adc;
    const uint8_t prev = adc->adcsr;
    adc->adcsr = (uint8_t)((value & 0x7f) | (adc->adcsr & value & M_ADC_ADF));
    M_AdcSetMode(adc);
    if (!(prev & M_ADC_ADST) && (adc->adcsr & M_ADC_ADST)) {
        adc->active = true;
        adc->channel = adc->start_channel;
        M_AdcSample(cpu);
        adc->next_event = cpu->cycles + (uint64_t)M_AdcTime(adc, true);
        M_InternalUpdate(cpu, cpu->cycles);
    }
}

// ---------------------------------------------------------------------------
// I/O ports

static void M_PortOutput(MIDI_SC88_H8500 *cpu, int index)
{
    M_PORT *const port = &cpu->ports[index];
    const uint8_t data = (uint8_t)((port->dr | ~port->ddr) & ~port->mask);
    const uint8_t ddr = port->ddr & (uint8_t)~port->mask;
    const int output = ddr << 8 | data;
    if (output == port->last_output) {
        return;
    }
    port->last_output = output;
    const MIDI_SC88_H8500_BUS *const bus = &cpu->bus;
    if (bus->write_port) {
        bus->write_port(bus->context, (MIDI_SC88_H8500_PORT)index, data, ddr);
    }
}

static uint8_t M_PortRead(MIDI_SC88_H8500 *cpu, int index)
{
    const M_PORT *const port = &cpu->ports[index];
    uint8_t value = port->mask | (port->dr & port->ddr);
    const uint8_t inputs = (uint8_t)~port->mask;
    const MIDI_SC88_H8500_BUS *const bus = &cpu->bus;
    if ((port->ddr & inputs) != inputs && bus->read_port) {
        const uint8_t pins =
            bus->read_port(bus->context, (MIDI_SC88_H8500_PORT)index);
        value |= pins & (uint8_t)~port->ddr;
    }
    return value;
}

// ---------------------------------------------------------------------------
// On-chip registers

// Runs the peripherals' events that are due by time and finds the next one.
static void M_InternalUpdate(MIDI_SC88_H8500 *cpu, uint64_t time)
{
    const uint64_t events[5] = {
        M_AdcUpdate(cpu, time),
        M_FrtUpdate(cpu, &cpu->frt[0], time),
        M_FrtUpdate(cpu, &cpu->frt[1], time),
        M_TmrUpdate(cpu, time),
        M_WdtUpdate(cpu, time),
    };
    uint64_t next = 0;
    for (int i = 0; i < 5; i++) {
        if (events[i] && (!next || events[i] < next)) {
            next = events[i];
        }
    }
    cpu->next_event = next;
}

static M_FRT *M_FrtAt(MIDI_SC88_H8500 *cpu, uint32_t address)
{
    if (address >= 0xfea0 && address < 0xfeaa) {
        return &cpu->frt[0];
    }
    if (address >= 0xfeb0 && address < 0xfeba) {
        return &cpu->frt[1];
    }
    return nullptr;
}

// Returns whether a word-wide register sits at the even address.
static bool M_IsWordRegister(uint32_t address)
{
    const uint32_t low = address & 0x0f;
    if (address == 0xff10) {
        return true;
    }
    return (address & 0xffe0) == 0xfea0 && low >= 2 && low < 10;
}

static uint16_t M_ReadWordRegister(MIDI_SC88_H8500 *cpu, uint32_t address)
{
    if (address == 0xff10) {
        if (M_WdtCount(cpu, cpu->cycles)) {
            cpu->reset_requested = true;
        }
        return (uint16_t)(((cpu->wdt.tcsr | 0x18) << 8) | cpu->wdt.tcnt);
    }
    M_FRT *const frt = M_FrtAt(cpu, address);
    switch (address & 0x0f) {
    case 2:
        M_FrtCount(cpu, frt, cpu->cycles);
        return frt->tcnt;
    case 4:
        return frt->tgr[0];
    case 6:
        return frt->tgr[1];
    default:
        return frt->tgr[2];
    }
}

// Writes the lanes of mask. Returns false where the register has no write.
static bool M_WriteWordRegister(
    MIDI_SC88_H8500 *cpu, uint32_t address, uint16_t value, uint16_t mask)
{
    if (address == 0xff10) {
        if (mask == 0xffff) {
            M_WdtWrite(cpu, value);
        }
        return true;
    }
    M_FRT *const frt = M_FrtAt(cpu, address);
    uint16_t *target = nullptr;
    switch (address & 0x0f) {
    case 2:
        target = &frt->tcnt;
        break;
    case 4:
        target = &frt->tgr[0];
        break;
    case 6:
        target = &frt->tgr[1];
        break;
    default:
        return false;
    }
    M_FrtCount(cpu, frt, cpu->cycles);
    *target = (uint16_t)((*target & ~mask) | (value & mask));
    if (M_FrtRecalc(frt, cpu->cycles)) {
        M_InternalUpdate(cpu, cpu->cycles);
    }
    return true;
}

static void M_FrtWriteByte(
    MIDI_SC88_H8500 *cpu, M_FRT *frt, bool csr, uint8_t value)
{
    M_FrtCount(cpu, frt, cpu->cycles);
    if (csr) {
        M_FrtSetTcsr(frt, value);
    } else {
        frt->tcr = value;
        M_FrtSetTcr(frt);
    }
    if (M_FrtRecalc(frt, cpu->cycles)) {
        M_InternalUpdate(cpu, cpu->cycles);
    }
}

static void M_TmrWrite(MIDI_SC88_H8500 *cpu, uint32_t address, uint8_t value)
{
    M_TMR *const tmr = &cpu->tmr;
    M_TmrCount(cpu, cpu->cycles);
    switch (address) {
    case 0xfec0:
        M_TmrSetTcr(cpu, value);
        break;
    case 0xfec1:
        tmr->tcsr = (uint8_t)((tmr->tcsr & ~0x0f) | (value & 0x0f));
        tmr->tcsr &= value | 0x1f;
        break;
    case 0xfec2:
    case 0xfec3:
        tmr->tcor[address - 0xfec2] = value;
        break;
    default:
        tmr->tcnt = value;
        break;
    }
    if (M_TmrRecalc(tmr, cpu->cycles)) {
        M_InternalUpdate(cpu, cpu->cycles);
    }
}

// Maps a port data or direction register to its port, or returns -1.
static int M_PortAt(uint32_t address, bool *ddr)
{
    static const int8_t ports[16] = {
        0, 1, 0, 1, 2, 3, 2, 3, 4, 5, 4, 5, -1, 7, 6, 7,
    };
    *ddr = address == 0xfe8d || (address < 0xfe8c && !(address & 2));
    return ports[address - 0xfe80];
}

// Reads a byte register. Returns -1 where the chip has none, so the bus
// answers.
static int M_ReadByteRegister(MIDI_SC88_H8500 *cpu, uint32_t address)
{
    if (address < 0xfe90) {
        bool ddr = false;
        const int port = M_PortAt(address, &ddr);
        if (port < 0) {
            return -1;
        }
        return ddr ? 0xff : M_PortRead(cpu, port);
    }
    if (address < 0xfe98) {
        const uint16_t value = cpu->adc.addr[(address - 0xfe90) >> 1];
        return (address & 1) ? (uint8_t)(value << 6) : (uint8_t)(value >> 2);
    }
    M_FRT *const frt = M_FrtAt(cpu, address);
    switch (address) {
    case 0xfe98:
        return cpu->adc.adcsr;
    case 0xfe99:
        return cpu->adc.adcr;
    case 0xfea0:
    case 0xfeb0:
        return frt->tcr;
    case 0xfea1:
    case 0xfeb1:
        M_FrtCount(cpu, frt, cpu->cycles);
        return M_FrtTcsr(frt);
    case 0xfec0:
        return cpu->tmr.tcr;
    case 0xfec1:
        return cpu->tmr.tcsr;
    case 0xfec2:
    case 0xfec3:
        return cpu->tmr.tcor[address - 0xfec2];
    case 0xfec4:
        M_TmrCount(cpu, cpu->cycles);
        if (M_TmrRecalc(&cpu->tmr, cpu->cycles)) {
            M_InternalUpdate(cpu, cpu->cycles);
        }
        return cpu->tmr.tcnt;
    case 0xff00:
    case 0xff01:
    case 0xff02:
    case 0xff03:
        return cpu->intc.ipr[address - 0xff00];
    case 0xff08:
    case 0xff09:
    case 0xff0a:
    case 0xff0b:
        return cpu->intc.dte[address - 0xff08];
    case 0xff1c:
        return 0xfe | cpu->intc.nmicr;
    case 0xff1d:
        return 0xf0 | cpu->intc.irqcr;
    default:
        break;
    }
    // The serial ports are unused by the SC-88: they read as idle.
    if ((address >= 0xfec8 && address < 0xfece)
        || (address >= 0xfed0 && address < 0xfed6)) {
        const int reg = address & 7;
        if (reg == 4) {
            return 0x84;
        }
        return reg == 5 ? 0 : cpu->sci[(address >> 3) & 1][reg];
    }
    return -1;
}

// Writes a byte register. Returns false where the chip has none.
static bool M_WriteByteRegister(
    MIDI_SC88_H8500 *cpu, uint32_t address, uint8_t value)
{
    if (address < 0xfe90) {
        bool ddr = false;
        const int port = M_PortAt(address, &ddr);
        if (port < 0) {
            return false;
        }
        if (ddr) {
            cpu->ports[port].ddr = value;
        } else {
            cpu->ports[port].dr = value;
        }
        M_PortOutput(cpu, port);
        return true;
    }
    if (address < 0xfe98) {
        return false;
    }
    M_FRT *const frt = M_FrtAt(cpu, address);
    switch (address) {
    case 0xfe98:
        M_AdcWriteCsr(cpu, value);
        return true;
    case 0xfe99:
        cpu->adc.adcr = value;
        M_AdcSetMode(&cpu->adc);
        return true;
    case 0xfea0:
    case 0xfeb0:
    case 0xfea1:
    case 0xfeb1:
        M_FrtWriteByte(cpu, frt, address & 1, value);
        return true;
    case 0xfec0:
    case 0xfec1:
    case 0xfec2:
    case 0xfec3:
    case 0xfec4:
        M_TmrWrite(cpu, address, value);
        return true;
    case 0xff00:
    case 0xff01:
    case 0xff02:
    case 0xff03:
        cpu->intc.ipr[address - 0xff00] = value & 0x77;
        M_IntcUpdate(cpu);
        return true;
    case 0xff08:
    case 0xff09:
    case 0xff0a:
    case 0xff0b:
        cpu->intc.dte[address - 0xff08] = value;
        return true;
    case 0xff1c:
        cpu->intc.nmicr = value & 1;
        return true;
    case 0xff1d:
        cpu->intc.irqcr = value & 0x0f;
        M_IntcCheckPins(cpu);
        M_IntcUpdate(cpu);
        return true;
    default:
        break;
    }
    if ((address >= 0xfec8 && address < 0xfecd)
        || (address >= 0xfed0 && address < 0xfed5)) {
        const int reg = address & 7;
        if (reg < 4) {
            cpu->sci[(address >> 3) & 1][reg] = value;
        }
        return true;
    }
    return false;
}

static bool M_IsOnChip(uint32_t address)
{
    return address >= 0xfe80 && address <= 0xffff;
}

// ---------------------------------------------------------------------------
// Bus

static uint8_t M_Peek8(MIDI_SC88_H8500 *cpu, uint32_t address)
{
    address &= 0xffffff;
    if (M_IsWordRegister(address & ~1u)) {
        const uint16_t value = M_ReadWordRegister(cpu, address & ~1u);
        return (address & 1) ? (uint8_t)value : (uint8_t)(value >> 8);
    }
    if (M_IsOnChip(address)) {
        const int value = M_ReadByteRegister(cpu, address);
        if (value >= 0) {
            return (uint8_t)value;
        }
    }
    return cpu->bus.read8(cpu->bus.context, address);
}

static void M_Poke8(MIDI_SC88_H8500 *cpu, uint32_t address, uint8_t value)
{
    address &= 0xffffff;
    if (M_IsWordRegister(address & ~1u)) {
        const bool odd = address & 1;
        const uint16_t word = odd ? value : (uint16_t)(value << 8);
        const uint16_t mask = odd ? 0x00ff : 0xff00;
        if (M_WriteWordRegister(cpu, address & ~1u, word, mask)) {
            return;
        }
    } else if (
        M_IsOnChip(address) && M_WriteByteRegister(cpu, address, value)) {
        return;
    }
    cpu->bus.write8(cpu->bus.context, address, value);
}

static uint16_t M_Peek16(MIDI_SC88_H8500 *cpu, uint32_t address)
{
    address &= 0xffffff;
    if (address & 1) {
        const uint8_t high = M_Peek8(cpu, address);
        return (uint16_t)(high << 8 | M_Peek8(cpu, address + 1));
    }
    if (M_IsWordRegister(address)) {
        return M_ReadWordRegister(cpu, address);
    }
    if (M_IsOnChip(address)) {
        const uint8_t high = M_Peek8(cpu, address);
        return (uint16_t)(high << 8 | M_Peek8(cpu, address + 1));
    }
    return cpu->bus.read16(cpu->bus.context, address);
}

static void M_Poke16(MIDI_SC88_H8500 *cpu, uint32_t address, uint16_t value)
{
    address &= 0xffffff;
    const bool word_register = M_IsWordRegister(address);
    if (word_register && M_WriteWordRegister(cpu, address, value, 0xffff)) {
        return;
    }
    if ((address & 1) || word_register || M_IsOnChip(address)) {
        M_Poke8(cpu, address, (uint8_t)(value >> 8));
        M_Poke8(cpu, address + 1, (uint8_t)value);
        return;
    }
    cpu->bus.write16(cpu->bus.context, address, value);
}

// Runs the events that came due during an access. MAME leaves an
// instruction for them after any access that reaches their time.
static void M_CheckEvents(MIDI_SC88_H8500 *cpu)
{
    while (cpu->next_event && cpu->cycles >= cpu->next_event) {
        M_InternalUpdate(cpu, cpu->next_event);
    }
}

static void M_Internal(MIDI_SC88_H8500 *cpu, int cycles)
{
    cpu->cycles += (uint64_t)cycles;
}

static uint8_t M_Read8(MIDI_SC88_H8500 *cpu, uint32_t address)
{
    M_Internal(cpu, 1);
    const uint8_t value = M_Peek8(cpu, address);
    M_CheckEvents(cpu);
    return value;
}

static uint16_t M_Read16(MIDI_SC88_H8500 *cpu, uint32_t address)
{
    M_Internal(cpu, 1);
    const uint16_t value = M_Peek16(cpu, address);
    M_CheckEvents(cpu);
    return value;
}

static void M_Write8(MIDI_SC88_H8500 *cpu, uint32_t address, uint8_t value)
{
    M_Internal(cpu, 1);
    M_Poke8(cpu, address, value);
    M_CheckEvents(cpu);
}

static void M_Write16(MIDI_SC88_H8500 *cpu, uint32_t address, uint16_t value)
{
    M_Internal(cpu, 1);
    M_Poke16(cpu, address, value);
    M_CheckEvents(cpu);
}

// ---------------------------------------------------------------------------
// Instruction helpers

static uint32_t M_Pc24(const MIDI_SC88_H8500 *cpu)
{
    return (uint32_t)cpu->cp << 16 | cpu->pc;
}

static uint8_t M_Fetch(MIDI_SC88_H8500 *cpu)
{
    const uint8_t value = M_Read8(cpu, M_Pc24(cpu));
    cpu->pc++;
    return value;
}

static uint8_t M_Imm8(MIDI_SC88_H8500 *cpu)
{
    return M_Fetch(cpu);
}

static uint16_t M_Imm16(MIDI_SC88_H8500 *cpu)
{
    const uint16_t value = M_Read16(cpu, M_Pc24(cpu));
    cpu->pc += 2;
    M_Internal(cpu, 1);
    return value;
}

static void M_PrefetchStart(MIDI_SC88_H8500 *cpu)
{
    cpu->npc = M_Pc24(cpu);
    cpu->pir = M_Fetch(cpu);
}

// Ends an instruction: the prefetched byte starts the next one, unless an
// interrupt waits.
static void M_PrefetchDone(MIDI_SC88_H8500 *cpu, bool irq)
{
    cpu->ea_cached = false;
    cpu->ea_committed = false;
    if (irq && cpu->irq_vector) {
        cpu->state = M_STATE_IRQ;
        cpu->taken_vector = cpu->irq_vector;
        cpu->taken_level = cpu->irq_level;
        return;
    }
    cpu->state = cpu->ir[0] = cpu->pir;
}

static void M_Prefetch(MIDI_SC88_H8500 *cpu)
{
    M_PrefetchStart(cpu);
    M_PrefetchDone(cpu, true);
}

static void M_PrefetchNoIrq(MIDI_SC88_H8500 *cpu)
{
    M_PrefetchStart(cpu);
    M_PrefetchDone(cpu, false);
}

static void M_PrefetchTarget(MIDI_SC88_H8500 *cpu, bool irq)
{
    M_Internal(cpu, cpu->pc & 1);
    M_PrefetchStart(cpu);
    M_PrefetchDone(cpu, irq);
}

static void M_Push(MIDI_SC88_H8500 *cpu, uint16_t value)
{
    const uint16_t sp = (uint16_t)(cpu->r[7] - 2);
    M_Write16(cpu, (uint32_t)cpu->tp << 16 | sp, value);
    cpu->r[7] = sp;
}

static uint16_t M_Pop(MIDI_SC88_H8500 *cpu)
{
    const uint16_t sp = cpu->r[7];
    const uint16_t value = M_Read16(cpu, (uint32_t)cpu->tp << 16 | sp);
    cpu->r[7] = (uint16_t)(sp + 2);
    return value;
}

// Branches to tmp1 when taken. The byte after the branch is fetched
// either way, and the target's first byte is read without a cycle.
static void M_Branch(MIDI_SC88_H8500 *cpu, bool taken)
{
    M_PrefetchStart(cpu);
    const uint32_t target = (cpu->tmp1 & 0xffff) | (uint32_t)cpu->cp << 16;
    const uint8_t first = M_Peek8(cpu, target);
    if (taken) {
        M_Internal(cpu, 4 + (int)(cpu->tmp1 & 1));
        cpu->npc = target;
        cpu->pc = (uint16_t)(target + 1);
        cpu->pir = first;
    }
    M_PrefetchDone(cpu, true);
}

static void M_Branch8(MIDI_SC88_H8500 *cpu, bool taken)
{
    cpu->tmp1 = (uint32_t)(int8_t)M_Imm8(cpu);
    M_Internal(cpu, 1);
    cpu->tmp1 = (cpu->pc + cpu->tmp1) & 0xffff;
    M_Branch(cpu, taken);
}

static void M_Branch16(MIDI_SC88_H8500 *cpu, bool taken)
{
    cpu->tmp1 = (uint32_t)(int16_t)M_Imm16(cpu);
    cpu->tmp1 = (cpu->pc + cpu->tmp1) & 0xffff;
    M_Branch(cpu, taken);
}

static void M_Jsr(MIDI_SC88_H8500 *cpu)
{
    M_Push(cpu, cpu->pc);
    M_Branch(cpu, true);
}

static void M_PushFrame(MIDI_SC88_H8500 *cpu)
{
    M_Push(cpu, cpu->pc);
    M_Push(cpu, cpu->cp);
    M_Push(cpu, cpu->sr);
}

static void M_SetExceptionPc(MIDI_SC88_H8500 *cpu)
{
    const uint32_t vector = (uint32_t)cpu->taken_vector * 4;
    cpu->cp = (uint8_t)M_Read16(cpu, vector);
    cpu->pc = M_Read16(cpu, vector + 2);
}

// Enters the handler of a CPU exception, with extra cycles before its first
// fetch.
static void M_Exception(
    MIDI_SC88_H8500 *cpu, int vector, int cycles, bool target)
{
    M_Internal(cpu, 2);
    cpu->taken_vector = vector;
    M_PushFrame(cpu);
    cpu->sr &= (uint16_t)~M_SR_T;
    M_SetExceptionPc(cpu);
    M_Internal(cpu, cycles);
    if (target) {
        M_PrefetchTarget(cpu, false);
    } else {
        M_PrefetchNoIrq(cpu);
    }
}

static bool M_Condition(const MIDI_SC88_H8500 *cpu, int condition)
{
    const uint16_t sr = cpu->sr;
    const uint16_t nv = sr & (M_SR_N | M_SR_V);
    const bool lt = nv == M_SR_N || nv == M_SR_V;
    bool result = false;
    switch (condition >> 1) {
    case 0:
        result = true;
        break;
    case 1:
        result = !(sr & (M_SR_C | M_SR_Z));
        break;
    case 2:
        result = !(sr & M_SR_C);
        break;
    case 3:
        result = !(sr & M_SR_Z);
        break;
    case 4:
        result = !(sr & M_SR_V);
        break;
    case 5:
        result = !(sr & M_SR_N);
        break;
    case 6:
        result = !lt;
        break;
    default:
        result = !((sr & M_SR_Z) || lt);
        break;
    }
    return (condition & 1) ? !result : result;
}

// ---------------------------------------------------------------------------
// Flags

static uint16_t M_Nz8(uint8_t value)
{
    uint16_t flags = (value & 0x80) ? M_SR_N : 0;
    return value ? flags : flags | M_SR_Z;
}

static uint16_t M_Nz16(uint16_t value)
{
    uint16_t flags = (value & 0x8000) ? M_SR_N : 0;
    return value ? flags : flags | M_SR_Z;
}

static uint16_t M_Nz32(uint32_t value)
{
    uint16_t flags = (value & 0x80000000u) ? M_SR_N : 0;
    return value ? flags : flags | M_SR_Z;
}

static void M_SetNzv8(MIDI_SC88_H8500 *cpu, uint8_t value)
{
    cpu->sr &= (uint16_t)~(M_SR_N | M_SR_Z | M_SR_V);
    cpu->sr |= M_Nz8(value);
}

static void M_SetNzv16(MIDI_SC88_H8500 *cpu, uint16_t value)
{
    cpu->sr &= (uint16_t)~(M_SR_N | M_SR_Z | M_SR_V);
    cpu->sr |= M_Nz16(value);
}

// Sets N, Z, V and C from an addition or subtraction of width bits. C is
// bit width of result.
static void M_SetArith(
    MIDI_SC88_H8500 *cpu, uint32_t a, uint32_t b, uint32_t result, int width,
    bool sub)
{
    const uint32_t top = 1u << (width - 1);
    const uint32_t mask = (top << 1) - 1;
    cpu->sr &= (uint16_t)~(M_SR_N | M_SR_V | M_SR_Z | M_SR_C);
    if (!(result & mask)) {
        cpu->sr |= M_SR_Z;
    } else if (result & top) {
        cpu->sr |= M_SR_N;
    }
    const uint32_t same = sub ? (a ^ b) : ~(a ^ b);
    if (same & (a ^ result) & top) {
        cpu->sr |= M_SR_V;
    }
    if (result & (top << 1)) {
        cpu->sr |= M_SR_C;
    }
}

static uint32_t M_Add(MIDI_SC88_H8500 *cpu, uint32_t a, uint32_t b, int width)
{
    const uint32_t mask = width == 8 ? 0xff : 0xffff;
    a &= mask;
    b &= mask;
    const uint32_t result = (a + b) & (mask << 1 | 1);
    M_SetArith(cpu, a, b, result, width, false);
    return result & mask;
}

static uint32_t M_Sub(MIDI_SC88_H8500 *cpu, uint32_t a, uint32_t b, int width)
{
    const uint32_t mask = width == 8 ? 0xff : 0xffff;
    a &= mask;
    b &= mask;
    const uint32_t result = (a - b) & (mask << 1 | 1);
    M_SetArith(cpu, a, b, result, width, true);
    return result & mask;
}

// Adds or subtracts with the carry. Z only clears, so it spans the words of
// a longer number.
static uint32_t M_AddX(
    MIDI_SC88_H8500 *cpu, uint32_t a, uint32_t b, int width, bool sub)
{
    const uint32_t mask = width == 8 ? 0xff : 0xffff;
    const uint32_t top = width == 8 ? 0x80 : 0x8000;
    const uint32_t carry = (cpu->sr & M_SR_C) ? 1 : 0;
    a &= mask;
    b &= mask;
    const uint32_t result = sub ? a - b - carry : a + b + carry;
    cpu->sr &= (uint16_t)~(M_SR_N | M_SR_V | M_SR_C);
    if (result & mask) {
        cpu->sr &= (uint16_t)~M_SR_Z;
    }
    if (result & top) {
        cpu->sr |= M_SR_N;
    }
    const uint32_t same = sub ? (a ^ b) : ~(a ^ b);
    if (same & (a ^ result) & top) {
        cpu->sr |= M_SR_V;
    }
    if (result & (mask + 1)) {
        cpu->sr |= M_SR_C;
    }
    return result & mask;
}

static uint8_t M_Dadd(MIDI_SC88_H8500 *cpu, uint8_t a, uint8_t b)
{
    const uint32_t carry = (cpu->sr & M_SR_C) ? 1 : 0;
    uint32_t result = (a & 0x0fu) + (b & 0x0fu) + carry;
    if (result >= 0x0a) {
        result += 0x06;
    }
    result += (a & 0xf0u) + (b & 0xf0u);
    if (result >= 0xa0) {
        result += 0x60;
    }
    cpu->sr &= (uint16_t)~M_SR_C;
    if (result & 0xff) {
        cpu->sr &= (uint16_t)~M_SR_Z;
    }
    if (result & 0x100) {
        cpu->sr |= M_SR_C;
    }
    return (uint8_t)result;
}

// Runs a shift or rotate of op 0x18 to 0x1F on width bits.
static uint32_t M_Shift(MIDI_SC88_H8500 *cpu, int op, uint32_t value, int width)
{
    const uint32_t top = 1u << (width - 1);
    const uint32_t mask = (top << 1) - 1;
    const uint32_t carry = (cpu->sr & M_SR_C) ? 1 : 0;
    cpu->sr &= (uint16_t)~(M_SR_N | M_SR_V | M_SR_Z | M_SR_C);
    const bool out_left = value & top;
    const bool out_right = value & 1;
    bool left = true;
    uint32_t result = 0;
    switch (op & 7) {
    case 0: {
        const uint32_t high = value & (top | top >> 1);
        if (high == top || high == top >> 1) {
            cpu->sr |= M_SR_V;
        }
        result = value << 1;
        break;
    }
    case 1:
        // MAME tests the sign after the shift, against bit width - 2.
        left = false;
        result = value >> 1;
        if (result && (result & (top >> 1))) {
            result |= top;
        }
        break;
    case 2:
        result = value << 1;
        break;
    case 3:
        left = false;
        result = value >> 1;
        break;
    case 4:
        result = value << 1 | (out_left ? 1 : 0);
        break;
    case 5:
        left = false;
        result = value >> 1 | (out_right ? top : 0);
        break;
    case 6:
        result = value << 1 | carry;
        break;
    default:
        left = false;
        result = value >> 1 | (carry ? top : 0);
        break;
    }
    result &= mask;
    if (left ? out_left : out_right) {
        cpu->sr |= M_SR_C;
    }
    if (!result) {
        cpu->sr |= M_SR_Z;
    } else if ((result & top) && (op & 7) != 3) {
        cpu->sr |= M_SR_N;
    }
    return result;
}

// ---------------------------------------------------------------------------
// Effective addresses

static bool M_IsWord(const MIDI_SC88_H8500 *cpu)
{
    return cpu->ir[0] & 0x08;
}

static uint8_t M_OpByte(const MIDI_SC88_H8500 *cpu)
{
    return (uint8_t)cpu->state;
}

// Returns the cycles that depend on whether the instruction starts at an
// odd address.
static int M_EaAlign(const MIDI_SC88_H8500 *cpu)
{
    const uint8_t ea = cpu->ir[0];
    const bool odd = cpu->ppc & 1;
    switch (ea & 0xf0) {
    case 0xb0:
    case 0xc0:
    case 0xd0:
    case 0xf0:
        return odd ? 0 : 1;
    case 0xe0:
        return odd ? 1 : 0;
    default:
        break;
    }
    if (ea == 0x15 || ea == 0x1d) {
        return odd ? 0 : 1;
    }
    if (ea == 0x05 || ea == 0x0d) {
        return odd ? 1 : 0;
    }
    return 0;
}

static int M_EaOverhead(const MIDI_SC88_H8500 *cpu)
{
    const uint8_t mode = cpu->ir[0] & 0xf0;
    int cycles = 1;
    if (mode == 0xb0 || mode == 0xd0) {
        cycles = 2;
    } else if (mode == 0xc0) {
        cycles = 3;
    }
    return cycles + M_EaAlign(cpu);
}

// Returns the memory operand's address. The first call of an instruction
// charges the mode's cycles; @-Rn and @Rn+ move the register only in
// M_EaCommit.
static uint32_t M_EaAddress(MIDI_SC88_H8500 *cpu)
{
    if (cpu->ea_cached) {
        return cpu->ea_cache;
    }
    const uint8_t ea = cpu->ir[0];
    const int n = ea & 7;
    uint32_t page = (uint32_t)cpu->tp << 16;
    if (n < 4) {
        page = (uint32_t)cpu->dp << 16;
    } else if (n < 6) {
        page = (uint32_t)cpu->ep << 16;
    }
    const uint16_t reg = cpu->r[n];
    const uint16_t step = M_IsWord(cpu) ? 2 : 1;
    const uint16_t d16 = (uint16_t)(cpu->ir[1] << 8 | cpu->ir[2]);
    uint32_t address = 0;
    switch (ea & 0xf0) {
    case 0xb0:
        address = (uint16_t)(reg - step) | page;
        break;
    case 0xc0:
    case 0xd0:
        address = reg | page;
        break;
    case 0xe0:
        address = (uint16_t)(reg + (int8_t)cpu->ir[1]) | page;
        break;
    case 0xf0:
        address = (uint16_t)(reg + d16) | page;
        break;
    default:
        if (ea == 0x05 || ea == 0x0d) {
            address = (uint32_t)cpu->br << 8 | cpu->ir[1];
        } else if (ea == 0x15 || ea == 0x1d) {
            address = d16 | (uint32_t)cpu->dp << 16;
        }
        break;
    }
    cpu->ea_cache = address;
    cpu->ea_cached = true;
    M_Internal(cpu, M_EaOverhead(cpu));
    return address;
}

static void M_EaCommit(MIDI_SC88_H8500 *cpu)
{
    if (cpu->ea_committed) {
        return;
    }
    cpu->ea_committed = true;
    const uint8_t ea = cpu->ir[0];
    const uint16_t step = M_IsWord(cpu) ? 2 : 1;
    if ((ea & 0xf0) == 0xb0) {
        cpu->r[ea & 7] -= step;
    } else if ((ea & 0xf0) == 0xc0) {
        cpu->r[ea & 7] += step;
    }
}

static bool M_IsStackByte(uint8_t ea)
{
    return ea == 0xb7 || ea == 0xc7;
}

static uint16_t M_ReadEa16(MIDI_SC88_H8500 *cpu)
{
    const uint8_t ea = cpu->ir[0];
    if (ea == 0x0c) {
        return (uint16_t)(cpu->ir[1] << 8 | cpu->ir[2]);
    }
    if ((ea & 0xf8) == 0xa8) {
        return cpu->r[ea & 7];
    }
    const uint16_t value = M_Read16(cpu, M_EaAddress(cpu));
    M_EaCommit(cpu);
    return value;
}

static void M_WriteEa16(MIDI_SC88_H8500 *cpu, uint16_t value)
{
    const uint8_t ea = cpu->ir[0];
    if ((ea & 0xf8) == 0xa8) {
        cpu->r[ea & 7] = value;
        return;
    }
    M_Write16(cpu, M_EaAddress(cpu), value);
    M_EaCommit(cpu);
}

// Reads a byte operand. Byte pushes and pops through R7 move a whole word,
// whose low byte is the operand.
static uint8_t M_ReadEa8(MIDI_SC88_H8500 *cpu)
{
    const uint8_t ea = cpu->ir[0];
    if (ea == 0x04) {
        return cpu->ir[1];
    }
    if ((ea & 0xf8) == 0xa0) {
        return (uint8_t)cpu->r[ea & 7];
    }
    if (M_IsStackByte(ea)) {
        cpu->ir[0] = ea | 0x08;
        const uint16_t value = M_ReadEa16(cpu);
        cpu->ir[0] = ea;
        return (uint8_t)value;
    }
    const uint8_t value = M_Read8(cpu, M_EaAddress(cpu));
    M_EaCommit(cpu);
    return value;
}

static void M_WriteEa8(MIDI_SC88_H8500 *cpu, uint8_t value)
{
    const uint8_t ea = cpu->ir[0];
    if ((ea & 0xf8) == 0xa0) {
        cpu->r[ea & 7] = (uint16_t)((cpu->r[ea & 7] & 0xff00) | value);
        return;
    }
    if (M_IsStackByte(ea)) {
        cpu->ir[0] = ea | 0x08;
        M_WriteEa16(cpu, value);
        cpu->ir[0] = ea;
        return;
    }
    M_Write8(cpu, M_EaAddress(cpu), value);
    M_EaCommit(cpu);
}

static uint32_t M_ReadEa(MIDI_SC88_H8500 *cpu)
{
    return M_IsWord(cpu) ? M_ReadEa16(cpu) : M_ReadEa8(cpu);
}

static void M_WriteEa(MIDI_SC88_H8500 *cpu, uint32_t value)
{
    if (M_IsWord(cpu)) {
        M_WriteEa16(cpu, (uint16_t)value);
    } else {
        M_WriteEa8(cpu, (uint8_t)value);
    }
}

// Charges an operation's own cycles by the class of its operand.
static void M_EaTime(MIDI_SC88_H8500 *cpu, int reg, int mem, int imm)
{
    const uint8_t ea = cpu->ir[0];
    if ((ea & 0xf0) == 0xa0) {
        M_Internal(cpu, reg);
    } else if (ea == 0x04 || ea == 0x0c) {
        M_Internal(cpu, imm);
    } else {
        M_Internal(cpu, mem);
    }
}

static uint32_t M_Reg(const MIDI_SC88_H8500 *cpu, int n)
{
    const uint16_t value = cpu->r[n & 7];
    return M_IsWord(cpu) ? value : (value & 0xffu);
}

static void M_SetReg(MIDI_SC88_H8500 *cpu, int n, uint32_t value)
{
    uint16_t *const reg = &cpu->r[n & 7];
    if (M_IsWord(cpu)) {
        *reg = (uint16_t)value;
    } else {
        *reg = (uint16_t)((*reg & 0xff00) | (value & 0xff));
    }
}

static void M_SetNzv(MIDI_SC88_H8500 *cpu, uint32_t value)
{
    if (M_IsWord(cpu)) {
        M_SetNzv16(cpu, (uint16_t)value);
    } else {
        M_SetNzv8(cpu, (uint8_t)value);
    }
}

static int M_Width(const MIDI_SC88_H8500 *cpu)
{
    return M_IsWord(cpu) ? 16 : 8;
}

// ---------------------------------------------------------------------------
// Operations after an effective address

static void M_BitTest(MIDI_SC88_H8500 *cpu, uint32_t bit)
{
    if (cpu->tmp1 & (1u << (bit & 0xf))) {
        cpu->sr &= (uint16_t)~M_SR_Z;
    } else {
        cpu->sr |= M_SR_Z;
    }
}

// Runs BSET, BCLR or BNOT (kind 1 to 3) on the operand, with the old bit in
// Z.
static void M_BitChange(MIDI_SC88_H8500 *cpu, int kind, uint32_t bit)
{
    cpu->tmp1 = M_ReadEa(cpu);
    M_BitTest(cpu, bit);
    const uint32_t mask = 1u << (bit & 0xf);
    if (kind == 1) {
        cpu->tmp1 |= mask;
    } else if (kind == 2) {
        cpu->tmp1 &= ~mask;
    } else {
        cpu->tmp1 ^= mask;
    }
    M_WriteEa(cpu, cpu->tmp1);
    M_EaTime(cpu, 2, 1, 0);
    M_Prefetch(cpu);
}

// Runs ORC, ANDC or XORC (kind 1 to 3) on a control register.
static void M_ControlLogic(MIDI_SC88_H8500 *cpu, int kind)
{
    const int reg = M_OpByte(cpu) & 7;
    if (M_IsWord(cpu) && reg == 0) {
        const uint16_t value = M_ReadEa16(cpu);
        if (kind == 1) {
            cpu->sr = (cpu->sr | value) & M_SR_MASK;
        } else if (kind == 2) {
            cpu->sr &= value & M_SR_MASK;
        } else {
            cpu->sr = (cpu->sr ^ value) & M_SR_MASK;
        }
        M_IntcSetFilter(cpu, (cpu->sr & M_SR_I) >> 8);
    } else if (!M_IsWord(cpu)) {
        const uint8_t value = M_ReadEa8(cpu);
        uint8_t *page = nullptr;
        switch (reg) {
        case 1:
            if (kind == 1) {
                cpu->sr |= value & 0x0f;
            } else if (kind == 2) {
                cpu->sr &= 0xff00 | (value & 0x0f);
            } else {
                cpu->sr ^= value & 0x0f;
            }
            break;
        case 3:
            page = &cpu->br;
            break;
        case 4:
            page = &cpu->ep;
            break;
        case 5:
            page = &cpu->dp;
            break;
        case 7:
            page = &cpu->tp;
            break;
        default:
            break;
        }
        if (page && kind == 1) {
            *page |= value;
        } else if (page && kind == 2) {
            *page &= value;
        } else if (page) {
            *page ^= value;
        }
        if (page) {
            M_SetNzv8(cpu, *page);
        }
    }
    M_Internal(cpu, M_IsWord(cpu) ? 5 : 2);
    M_PrefetchNoIrq(cpu);
}

static void M_Ldc(MIDI_SC88_H8500 *cpu)
{
    const int reg = M_OpByte(cpu) & 7;
    if (M_IsWord(cpu)) {
        // The page registers take the low byte, and EP takes EP:DP.
        if (reg == 0) {
            cpu->sr = M_ReadEa16(cpu) & M_SR_MASK;
            M_IntcSetFilter(cpu, (cpu->sr & M_SR_I) >> 8);
        } else if (reg == 3) {
            cpu->br = (uint8_t)M_ReadEa16(cpu);
        } else if (reg == 4) {
            const uint16_t value = M_ReadEa16(cpu);
            cpu->ep = (uint8_t)(value >> 8);
            cpu->dp = (uint8_t)value;
        } else if (reg == 5) {
            cpu->dp = (uint8_t)M_ReadEa16(cpu);
        }
    } else if (reg == 4 && M_IsStackByte(cpu->ir[0])) {
        cpu->ir[0] |= 0x08;
        const uint16_t value = M_ReadEa16(cpu);
        cpu->ir[0] &= (uint8_t)~0x08;
        cpu->ep = (uint8_t)(value >> 8);
        cpu->dp = (uint8_t)value;
    } else {
        const uint8_t value = M_ReadEa8(cpu);
        switch (reg) {
        case 1:
            cpu->sr = (uint16_t)((cpu->sr & 0xff00) | (value & 0x0f));
            break;
        case 3:
            cpu->br = value;
            break;
        case 4:
            cpu->ep = value;
            break;
        case 5:
            cpu->dp = value;
            break;
        case 7:
            cpu->tp = value;
            break;
        default:
            break;
        }
    }
    M_Internal(cpu, M_IsWord(cpu) ? 2 : 1);
    M_PrefetchNoIrq(cpu);
}

static RESULT M_Stc(MIDI_SC88_H8500 *cpu)
{
    const int reg = M_OpByte(cpu) & 7;
    if (M_IsWord(cpu)) {
        // The page registers store doubled, and EP stores EP:DP.
        if (reg == 0) {
            M_WriteEa16(cpu, cpu->sr);
        } else if (reg == 3) {
            M_WriteEa16(cpu, (uint16_t)(cpu->br << 8 | cpu->br));
        } else if (reg == 4) {
            M_WriteEa16(cpu, (uint16_t)(cpu->ep << 8 | cpu->dp));
        } else if (reg == 5) {
            M_WriteEa16(cpu, (uint16_t)(cpu->dp << 8 | cpu->dp));
        }
    } else if (reg == 4 && M_IsStackByte(cpu->ir[0])) {
        const uint16_t value = (uint16_t)(cpu->ep << 8 | cpu->dp);
        cpu->ir[0] |= 0x08;
        M_WriteEa16(cpu, value);
        cpu->ir[0] &= (uint8_t)~0x08;
    } else {
        uint8_t value = 0;
        switch (reg) {
        case 1:
            value = (uint8_t)cpu->sr;
            break;
        case 3:
            value = cpu->br;
            break;
        case 4:
            value = cpu->ep;
            break;
        case 5:
            value = cpu->dp;
            break;
        case 7:
            value = cpu->tp;
            break;
        default:
            cpu->halted = true;
            return FAIL("STC from control register %d", reg);
        }
        M_WriteEa8(cpu, value);
    }
    M_Internal(cpu, 2);
    M_Prefetch(cpu);
    return OK;
}

static void M_Mulxu(MIDI_SC88_H8500 *cpu)
{
    const int rd = M_OpByte(cpu);
    cpu->sr &= (uint16_t)~(M_SR_C | M_SR_N | M_SR_V | M_SR_Z);
    if (M_IsWord(cpu)) {
        cpu->tmp1 = M_ReadEa16(cpu);
        cpu->tmp2 = cpu->r[rd & 7] * cpu->tmp1;
        cpu->r[rd & 7] = (uint16_t)(cpu->tmp2 >> 16);
        cpu->r[(rd + 1) & 7] = (uint16_t)cpu->tmp2;
        cpu->sr &= (uint16_t)~(M_SR_C | M_SR_N | M_SR_V | M_SR_Z);
        cpu->sr |= M_Nz32(cpu->tmp2);
        M_EaTime(cpu, 21, 20, 21);
    } else {
        cpu->tmp1 = M_ReadEa8(cpu);
        cpu->tmp2 = (cpu->r[rd & 7] & 0xffu) * cpu->tmp1;
        cpu->r[rd & 7] = (uint16_t)cpu->tmp2;
        cpu->sr &= (uint16_t)~(M_SR_C | M_SR_N | M_SR_V | M_SR_Z);
        cpu->sr |= M_Nz16((uint16_t)cpu->tmp2);
        M_EaTime(cpu, 14, 14, 15);
    }
    M_Prefetch(cpu);
}

static void M_Divxu(MIDI_SC88_H8500 *cpu)
{
    const int rd = M_OpByte(cpu);
    const bool word = M_IsWord(cpu);
    if (word) {
        cpu->tmp1 = (uint32_t)cpu->r[rd & 7] << 16 | cpu->r[(rd + 1) & 7];
        cpu->tmp2 = M_ReadEa16(cpu);
    } else {
        cpu->tmp1 = cpu->r[rd & 7];
        cpu->tmp2 = M_ReadEa8(cpu);
    }
    if (cpu->tmp2 == 0) {
        cpu->sr = (uint16_t)((cpu->sr & ~(M_SR_N | M_SR_V | M_SR_C)) | M_SR_Z);
        M_Internal(cpu, 13);
        M_Exception(cpu, 3, 2, false);
        return;
    }
    if ((cpu->tmp1 >> (word ? 16 : 8)) >= cpu->tmp2) {
        cpu->sr = (uint16_t)((cpu->sr & ~(M_SR_N | M_SR_Z | M_SR_C)) | M_SR_V);
        M_Internal(cpu, 6);
        M_Prefetch(cpu);
        return;
    }
    cpu->tmp3 = cpu->tmp1 / cpu->tmp2;
    cpu->tmp4 = cpu->tmp1 % cpu->tmp2;
    cpu->sr &= (uint16_t)~(M_SR_C | M_SR_N | M_SR_V | M_SR_Z);
    if (word) {
        cpu->r[rd & 7] = (uint16_t)cpu->tmp4;
        cpu->r[(rd + 1) & 7] = (uint16_t)cpu->tmp3;
        M_SetNzv16(cpu, (uint16_t)cpu->tmp3);
        M_Internal(cpu, 24);
    } else {
        cpu->r[rd & 7] = (uint16_t)(cpu->tmp4 << 8 | (cpu->tmp3 & 0xff));
        M_SetNzv8(cpu, (uint8_t)cpu->tmp3);
        M_Internal(cpu, 18);
    }
    M_Prefetch(cpu);
}

static RESULT M_Illegal(MIDI_SC88_H8500 *cpu)
{
    cpu->halted = true;
    const uint32_t start = (uint32_t)cpu->cp << 16 | cpu->ppc;
    return FAIL(
        "illegal instruction at %06X (%02X %02X %02X)", start, cpu->ir[0],
        cpu->ir[1], cpu->ir[2]);
}

// Runs the operation that follows an effective address prefix.
static RESULT M_ExecEa(MIDI_SC88_H8500 *cpu)
{
    const uint8_t op = M_OpByte(cpu);
    const uint8_t ea = cpu->ir[0];
    const int width = M_Width(cpu);
    const bool imm = ea == 0x04 || ea == 0x0c;
    if (op >= 0xc0) {
        const int kind = (op >> 4) & 3;
        if (kind == 3) {
            cpu->tmp1 = M_ReadEa(cpu);
            M_BitTest(cpu, op & 0xf);
            M_EaTime(cpu, 1, 0, 0);
            M_Prefetch(cpu);
        } else {
            M_BitChange(cpu, kind + 1, op & 0xf);
        }
        return OK;
    }
    if (op >= 0x18 && op < 0x20) {
        cpu->tmp1 = M_ReadEa(cpu);
        cpu->tmp1 = M_Shift(cpu, op, cpu->tmp1, width);
        M_WriteEa(cpu, cpu->tmp1);
        M_EaTime(cpu, 0, 1, 0);
        M_Prefetch(cpu);
        return OK;
    }
    switch (op & 0xf8) {
    case 0x00:
        switch (op) {
        case 0x00:
            cpu->ir[1] = M_Fetch(cpu);
            cpu->state = (uint32_t)M_GROUP_00 << 16 | cpu->ir[1];
            return OK;
        case 0x04:
            if (width == 16) {
                cpu->tmp1 = (uint32_t)(int8_t)M_Imm8(cpu) & 0xffff;
            } else {
                cpu->tmp1 = M_Imm8(cpu);
            }
            cpu->tmp2 = M_ReadEa(cpu);
            M_Sub(cpu, cpu->tmp2, cpu->tmp1, width);
            M_Prefetch(cpu);
            return OK;
        case 0x05:
            cpu->tmp1 = M_Imm16(cpu);
            cpu->tmp2 = M_ReadEa(cpu);
            M_Sub(cpu, cpu->tmp2, cpu->tmp1, width);
            M_Prefetch(cpu);
            return OK;
        case 0x06:
            if (width == 16) {
                cpu->tmp1 = (uint32_t)(int8_t)M_Imm8(cpu) & 0xffff;
            } else {
                cpu->tmp1 = M_Imm8(cpu);
            }
            M_WriteEa(cpu, cpu->tmp1);
            M_SetNzv(cpu, cpu->tmp1);
            M_Internal(cpu, 2 - M_EaAlign(cpu));
            M_Prefetch(cpu);
            return OK;
        case 0x07:
            cpu->tmp1 = M_Imm16(cpu);
            if (width == 8) {
                cpu->tmp1 &= 0xff;
            }
            M_WriteEa(cpu, cpu->tmp1);
            M_SetNzv(cpu, cpu->tmp1);
            M_Internal(cpu, 1 + M_EaAlign(cpu));
            M_Prefetch(cpu);
            return OK;
        default:
            return M_Illegal(cpu);
        }
    case 0x08: {
        cpu->tmp1 = M_ReadEa(cpu);
        int amount = (op & 1) + 1;
        if (op & 4) {
            amount = (op & 1) ? -2 : -1;
        }
        cpu->tmp2 = M_Add(cpu, cpu->tmp1, (uint32_t)amount, width);
        M_WriteEa(cpu, cpu->tmp2);
        M_EaTime(cpu, 0, 1, 0);
        M_Prefetch(cpu);
        return OK;
    }
    case 0x10:
        break;
    case 0x20:
    case 0x30:
    case 0x40:
    case 0x50:
    case 0x60:
    case 0x70:
    case 0xa0:
        cpu->tmp1 = M_ReadEa(cpu);
        cpu->tmp2 = M_Reg(cpu, op);
        switch (op & 0xf8) {
        case 0x20:
            M_SetReg(cpu, op, M_Add(cpu, cpu->tmp2, cpu->tmp1, width));
            break;
        case 0x30:
            M_SetReg(cpu, op, M_Sub(cpu, cpu->tmp2, cpu->tmp1, width));
            break;
        case 0x40:
            M_SetReg(cpu, op, cpu->tmp1 | cpu->tmp2);
            M_SetNzv(cpu, cpu->tmp1 | cpu->tmp2);
            break;
        case 0x50:
            M_SetReg(cpu, op, cpu->tmp1 & cpu->tmp2);
            M_SetNzv(cpu, cpu->tmp1 & cpu->tmp2);
            break;
        case 0x60:
            M_SetReg(cpu, op, cpu->tmp1 ^ cpu->tmp2);
            M_SetNzv(cpu, cpu->tmp1 ^ cpu->tmp2);
            break;
        case 0x70:
            M_Sub(cpu, cpu->tmp2, cpu->tmp1, width);
            break;
        default:
            M_SetReg(cpu, op, M_AddX(cpu, cpu->tmp2, cpu->tmp1, width, false));
            break;
        }
        M_Prefetch(cpu);
        return OK;
    case 0x28:
    case 0x38: {
        // A byte source is sign-extended, and Rd is a word either way.
        cpu->tmp1 = M_ReadEa(cpu);
        if (width == 8) {
            cpu->tmp1 = (uint32_t)(int8_t)cpu->tmp1 & 0xffff;
        }
        const uint16_t rd = cpu->r[op & 7];
        const bool sub = (op & 0xf8) == 0x38;
        cpu->r[op & 7] = (uint16_t)(sub ? rd - cpu->tmp1 : rd + cpu->tmp1);
        M_EaTime(cpu, 1, 0, 0);
        M_Prefetch(cpu);
        return OK;
    }
    case 0x48:
        if (imm) {
            M_ControlLogic(cpu, 1);
        } else {
            M_BitChange(cpu, 1, cpu->r[op & 7]);
        }
        return OK;
    case 0x58:
        if (imm) {
            M_ControlLogic(cpu, 2);
        } else {
            M_BitChange(cpu, 2, cpu->r[op & 7]);
        }
        return OK;
    case 0x68:
        if (imm) {
            M_ControlLogic(cpu, 3);
        } else {
            M_BitChange(cpu, 3, cpu->r[op & 7]);
        }
        return OK;
    case 0x78:
        cpu->tmp1 = M_ReadEa(cpu);
        cpu->tmp2 = M_Reg(cpu, op);
        M_BitTest(cpu, cpu->tmp2);
        M_EaTime(cpu, 1, 0, 0);
        M_Prefetch(cpu);
        return OK;
    case 0x80:
        cpu->tmp1 = M_ReadEa(cpu);
        M_SetReg(cpu, op, cpu->tmp1);
        M_SetNzv(cpu, cpu->tmp1);
        M_Prefetch(cpu);
        return OK;
    case 0x88:
        M_Ldc(cpu);
        return OK;
    case 0x90:
        if ((ea & 0xf8) == 0xa8) {
            cpu->tmp1 = cpu->r[ea & 7];
            cpu->tmp2 = cpu->r[cpu->ir[1] & 7];
            cpu->r[ea & 7] = (uint16_t)cpu->tmp2;
            cpu->r[cpu->ir[1] & 7] = (uint16_t)cpu->tmp1;
            M_Internal(cpu, 2);
            M_Prefetch(cpu);
            return OK;
        }
        // A pushed R7 is stored as it will be after the push.
        cpu->tmp1 = M_Reg(cpu, op);
        if (width == 16 && (ea & 0xf0) == 0xb0 && !((ea ^ op) & 7)) {
            cpu->tmp1 = (cpu->tmp1 - 2) & 0xffff;
        }
        M_WriteEa(cpu, cpu->tmp1);
        M_SetNzv(cpu, cpu->tmp1);
        M_Prefetch(cpu);
        return OK;
    case 0x98:
        return M_Stc(cpu);
    case 0xa8:
        M_Mulxu(cpu);
        return OK;
    case 0xb0:
        cpu->tmp1 = M_ReadEa(cpu);
        M_SetReg(cpu, op, M_AddX(cpu, M_Reg(cpu, op), cpu->tmp1, width, true));
        M_Prefetch(cpu);
        return OK;
    case 0xb8:
        M_Divxu(cpu);
        return OK;
    default:
        return M_Illegal(cpu);
    }

    // 0x10 to 0x17: operations on the operand alone.
    switch (op) {
    case 0x10:
        cpu->tmp1 = cpu->r[ea & 7];
        cpu->tmp2 = (cpu->tmp1 & 0xff) << 8 | ((cpu->tmp1 >> 8) & 0xff);
        cpu->r[ea & 7] = (uint16_t)cpu->tmp2;
        M_SetNzv16(cpu, (uint16_t)cpu->tmp2);
        M_Internal(cpu, 1);
        break;
    case 0x11:
    case 0x12: {
        const uint8_t low = (uint8_t)cpu->r[ea & 7];
        const bool sign = op == 0x11 && (low & 0x80);
        cpu->tmp1 = sign ? 0xff00u | low : low;
        cpu->r[ea & 7] = (uint16_t)cpu->tmp1;
        M_SetNzv16(cpu, (uint16_t)cpu->tmp1);
        cpu->sr &= (uint16_t)~M_SR_C;
        M_Internal(cpu, 1);
        break;
    }
    case 0x13:
        M_WriteEa(cpu, 0);
        cpu->sr = (uint16_t)((cpu->sr & ~(M_SR_N | M_SR_V | M_SR_C)) | M_SR_Z);
        break;
    case 0x14:
        cpu->tmp1 = M_ReadEa(cpu);
        cpu->tmp1 = M_Sub(cpu, 0, cpu->tmp1, width);
        M_WriteEa(cpu, cpu->tmp1);
        M_EaTime(cpu, 0, 1, 0);
        break;
    case 0x15:
        cpu->tmp1 = M_ReadEa(cpu);
        cpu->tmp1 ^= width == 16 ? 0xffff : 0xff;
        M_WriteEa(cpu, cpu->tmp1);
        M_SetNzv(cpu, cpu->tmp1);
        M_EaTime(cpu, 0, 1, 0);
        break;
    case 0x16:
        cpu->tmp1 = M_ReadEa(cpu);
        M_Sub(cpu, cpu->tmp1, 0, width);
        cpu->sr &= (uint16_t)~(M_SR_V | M_SR_C);
        break;
    default:
        cpu->tmp1 = M_ReadEa8(cpu);
        M_Sub(cpu, cpu->tmp1, 0, 8);
        cpu->sr &= (uint16_t)~(M_SR_V | M_SR_C);
        M_WriteEa8(cpu, (uint8_t)(cpu->tmp1 | 0x80));
        M_EaTime(cpu, 2, 1, 0);
        break;
    }
    M_Prefetch(cpu);
    return OK;
}

// ---------------------------------------------------------------------------
// Instructions without an effective address

// Reads the operand bytes of an effective address prefix, then its
// operation byte.
static void M_EaPrefix(MIDI_SC88_H8500 *cpu, int bytes)
{
    for (int i = 1; i <= bytes; i++) {
        cpu->ir[i] = M_Fetch(cpu);
    }
    cpu->ir[bytes + 1] = M_Fetch(cpu);
    cpu->ea_bytes = bytes;
    cpu->state = (uint32_t)M_GROUP_EA << 16 | cpu->ir[bytes + 1];
}

static int M_EaBytes(uint8_t ea)
{
    switch (ea) {
    case 0x04:
    case 0x05:
    case 0x0d:
        return 1;
    case 0x0c:
    case 0x15:
    case 0x1d:
        return 2;
    default:
        break;
    }
    if ((ea & 0xf0) == 0xe0) {
        return 1;
    }
    return (ea & 0xf0) == 0xf0 ? 2 : 0;
}

static void M_Ldm(MIDI_SC88_H8500 *cpu)
{
    cpu->tmp1 = M_Imm8(cpu);
    for (int i = 0; i < 8; i++) {
        if (!(cpu->tmp1 & (1u << i))) {
            continue;
        }
        M_Internal(cpu, 3);
        const uint16_t value = M_Pop(cpu);
        if (i != 7) {
            cpu->r[i] = value;
        }
    }
    M_Internal(cpu, 4);
    M_Prefetch(cpu);
}

static void M_Stm(MIDI_SC88_H8500 *cpu)
{
    M_Internal(cpu, 4);
    cpu->tmp1 = M_Imm8(cpu);
    for (int i = 7; i >= 0; i--) {
        if (!(cpu->tmp1 & (1u << i))) {
            continue;
        }
        // A stored R7 is the value before the instruction, less 2.
        uint16_t value = cpu->r[i];
        if (i == 7) {
            value -= 2;
        }
        M_Push(cpu, value);
        M_Internal(cpu, 2);
    }
    M_Prefetch(cpu);
}

static void M_Rte(MIDI_SC88_H8500 *cpu)
{
    cpu->sr = M_Pop(cpu) & M_SR_MASK;
    M_IntcSetFilter(cpu, (cpu->sr & M_SR_I) >> 8);
    cpu->cp = (uint8_t)M_Pop(cpu);
    M_Internal(cpu, 1);
    cpu->pc = M_Pop(cpu);
    M_Internal(cpu, 10);
    M_PrefetchTarget(cpu, false);
}

static void M_Link(MIDI_SC88_H8500 *cpu, int32_t offset)
{
    M_Push(cpu, cpu->r[6]);
    cpu->r[6] = cpu->r[7];
    cpu->r[7] = (uint16_t)(cpu->r[7] + offset);
    M_Internal(cpu, 3);
    M_Prefetch(cpu);
}

static void M_Rtd(MIDI_SC88_H8500 *cpu, int32_t offset, int cycles)
{
    cpu->pc = M_Pop(cpu);
    cpu->r[7] = (uint16_t)(cpu->r[7] + offset);
    M_Internal(cpu, cycles);
    M_PrefetchTarget(cpu, true);
}

static void M_Prtd(MIDI_SC88_H8500 *cpu, int32_t offset, int cycles)
{
    cpu->cp = (uint8_t)M_Pop(cpu);
    cpu->pc = M_Pop(cpu);
    cpu->r[7] = (uint16_t)(cpu->r[7] + offset);
    M_Internal(cpu, cycles);
    M_PrefetchTarget(cpu, true);
}

static void M_Pjsr(MIDI_SC88_H8500 *cpu, uint8_t cp, uint16_t pc)
{
    M_Push(cpu, cpu->pc);
    M_Push(cpu, cpu->cp);
    cpu->cp = cp;
    cpu->pc = pc;
    M_Internal(cpu, 9);
    M_PrefetchTarget(cpu, true);
}

static void M_Jump(MIDI_SC88_H8500 *cpu, uint16_t pc, int cycles)
{
    cpu->pc = pc;
    M_Internal(cpu, cycles);
    M_PrefetchTarget(cpu, true);
}

static void M_Sleep(MIDI_SC88_H8500 *cpu)
{
    M_PrefetchStart(cpu);
    cpu->sleeping = true;
}

// Runs a short-branch-on-count: SCB/F always, SCB/NE while Z is set and
// SCB/EQ while it is clear, when the count is done.
static void M_Scb(MIDI_SC88_H8500 *cpu, bool count)
{
    if (!count) {
        M_Imm8(cpu);
        M_Prefetch(cpu);
        return;
    }
    const int n = cpu->ir[1] & 7;
    cpu->r[n]--;
    M_Branch8(cpu, cpu->r[n] != 0xffff);
}

static RESULT M_Exec11(MIDI_SC88_H8500 *cpu)
{
    const uint8_t op = M_OpByte(cpu);
    const int n = op & 7;
    switch (op) {
    case 0x14: {
        const int32_t offset = (int8_t)M_Imm8(cpu);
        M_Prtd(cpu, offset, 8);
        return OK;
    }
    case 0x19:
        M_Prtd(cpu, 0, 8);
        return OK;
    case 0x1c: {
        const int32_t offset = (int16_t)M_Imm16(cpu);
        M_Prtd(cpu, offset, 7);
        return OK;
    }
    default:
        break;
    }
    switch (op & 0xf8) {
    case 0xc0:
        cpu->cp = (uint8_t)cpu->r[n];
        M_Jump(cpu, cpu->r[(n + 1) & 7], 6);
        return OK;
    case 0xc8:
        M_Pjsr(cpu, (uint8_t)cpu->r[n], cpu->r[(n + 1) & 7]);
        return OK;
    case 0xd0:
        M_Jump(cpu, cpu->r[n], 4);
        return OK;
    case 0xd8:
        cpu->tmp1 = cpu->r[n];
        M_Internal(cpu, 2);
        M_Jsr(cpu);
        return OK;
    case 0xe0: {
        const int32_t offset = (int8_t)M_Imm8(cpu);
        M_Jump(cpu, (uint16_t)(cpu->r[n] + offset), 4);
        return OK;
    }
    case 0xe8: {
        const int32_t offset = (int8_t)M_Imm8(cpu);
        cpu->tmp1 = (uint16_t)(cpu->r[n] + offset);
        M_Internal(cpu, 1);
        M_Jsr(cpu);
        return OK;
    }
    case 0xf0: {
        const uint16_t offset = M_Imm16(cpu);
        M_Jump(cpu, (uint16_t)(cpu->r[n] + offset), 4);
        return OK;
    }
    case 0xf8: {
        const uint16_t offset = M_Imm16(cpu);
        cpu->tmp1 = (uint16_t)(cpu->r[n] + offset);
        M_Internal(cpu, 1);
        M_Jsr(cpu);
        return OK;
    }
    default:
        return M_Illegal(cpu);
    }
}

// Moves between a register and memory at @aa:8 (BR) or @(d:8,R6) (TP).
static void M_MoveShort(MIDI_SC88_H8500 *cpu, bool frame, bool store)
{
    const uint8_t op = cpu->ir[0];
    const int n = op & 7;
    uint32_t address = 0;
    if (frame) {
        const int32_t offset = (int8_t)M_Imm8(cpu);
        address = (uint16_t)(cpu->r[6] + offset) | (uint32_t)cpu->tp << 16;
    } else {
        address = M_Imm8(cpu) | (uint32_t)cpu->br << 8;
    }
    if ((op & 0x08) && store) {
        M_Write16(cpu, address, cpu->r[n]);
        M_SetNzv16(cpu, cpu->r[n]);
    } else if (op & 0x08) {
        cpu->r[n] = M_Read16(cpu, address);
        M_SetNzv16(cpu, cpu->r[n]);
    } else if (store) {
        M_Write8(cpu, address, (uint8_t)cpu->r[n]);
        M_SetNzv8(cpu, (uint8_t)cpu->r[n]);
    } else {
        const uint8_t value = M_Read8(cpu, address);
        cpu->r[n] = (uint16_t)((cpu->r[n] & 0xff00) | value);
        M_SetNzv8(cpu, value);
    }
    M_Internal(cpu, 2 + (cpu->ppc & 1));
    M_Prefetch(cpu);
}

static RESULT M_ExecFirst(MIDI_SC88_H8500 *cpu)
{
    const uint8_t op = cpu->ir[0];
    if (op >= 0xa0 || op == 0x04 || op == 0x05 || op == 0x0c || op == 0x0d
        || op == 0x15 || op == 0x1d) {
        M_EaPrefix(cpu, M_EaBytes(op));
        return OK;
    }
    if (op >= 0x60) {
        M_MoveShort(cpu, op >= 0x80, (op & 0x10) != 0);
        return OK;
    }
    if (op >= 0x40) {
        const int n = op & 7;
        switch (op & 0xf8) {
        case 0x40:
            cpu->tmp1 = M_Imm8(cpu);
            M_Sub(cpu, cpu->r[n], cpu->tmp1, 8);
            break;
        case 0x48:
            cpu->tmp1 = M_Imm16(cpu);
            M_Sub(cpu, cpu->r[n], cpu->tmp1, 16);
            break;
        case 0x50:
            cpu->tmp1 = M_Imm8(cpu);
            cpu->r[n] = (uint16_t)((cpu->r[n] & 0xff00) | cpu->tmp1);
            M_SetNzv8(cpu, (uint8_t)cpu->tmp1);
            break;
        default:
            cpu->tmp1 = M_Imm16(cpu);
            cpu->r[n] = (uint16_t)cpu->tmp1;
            M_SetNzv16(cpu, (uint16_t)cpu->tmp1);
            break;
        }
        M_Prefetch(cpu);
        return OK;
    }
    if (op >= 0x20) {
        const bool taken = M_Condition(cpu, op & 0x0f);
        if (op < 0x30) {
            M_Branch8(cpu, taken);
        } else {
            M_Branch16(cpu, taken);
        }
        return OK;
    }
    switch (op) {
    case 0x00:
        M_Internal(cpu, 1);
        M_Prefetch(cpu);
        return OK;
    case 0x01:
    case 0x06:
    case 0x07:
    case 0x08:
    case 0x11: {
        static const uint8_t groups[0x12] = {
            [0x01] = M_GROUP_01, [0x06] = M_GROUP_06, [0x07] = M_GROUP_07,
            [0x08] = M_GROUP_08, [0x11] = M_GROUP_11,
        };
        cpu->ir[1] = M_Fetch(cpu);
        cpu->state = (uint32_t)groups[op] << 16 | cpu->ir[1];
        return OK;
    }
    case 0x02:
        M_Ldm(cpu);
        return OK;
    case 0x03: {
        const uint8_t cp = M_Imm8(cpu);
        const uint16_t pc = M_Imm16(cpu);
        M_Pjsr(cpu, cp, pc);
        return OK;
    }
    case 0x09:
        if (cpu->sr & M_SR_V) {
            M_Exception(cpu, 4, 15, true);
        } else {
            M_Internal(cpu, 2);
            M_Prefetch(cpu);
        }
        return OK;
    case 0x0a:
        M_Rte(cpu);
        return OK;
    case 0x0e:
        cpu->tmp1 = (uint32_t)(int8_t)M_Imm8(cpu);
        cpu->tmp1 = (cpu->pc + cpu->tmp1) & 0xffff;
        M_Internal(cpu, 2);
        M_Jsr(cpu);
        return OK;
    case 0x0f:
        cpu->r[7] = cpu->r[6];
        cpu->r[6] = M_Pop(cpu);
        M_Internal(cpu, 3);
        M_Prefetch(cpu);
        return OK;
    case 0x10:
        M_Jump(cpu, M_Imm16(cpu), 4);
        return OK;
    case 0x12:
        M_Stm(cpu);
        return OK;
    case 0x13: {
        const uint8_t cp = M_Imm8(cpu);
        const uint16_t pc = M_Imm16(cpu);
        cpu->cp = cp;
        M_Jump(cpu, pc, 5);
        return OK;
    }
    case 0x14: {
        const int32_t offset = (int8_t)M_Imm8(cpu);
        M_Rtd(cpu, offset, 6);
        return OK;
    }
    case 0x17: {
        const int32_t offset = (int8_t)M_Imm8(cpu);
        M_Link(cpu, offset);
        return OK;
    }
    case 0x18:
        cpu->tmp1 = M_Imm16(cpu);
        M_Internal(cpu, 1);
        M_Jsr(cpu);
        return OK;
    case 0x19:
        M_Rtd(cpu, 0, 6);
        return OK;
    case 0x1a:
        M_Sleep(cpu);
        return OK;
    case 0x1c: {
        const int32_t offset = (int16_t)M_Imm16(cpu);
        M_Rtd(cpu, offset, 5);
        return OK;
    }
    case 0x1e:
        cpu->tmp1 = (uint32_t)(int16_t)M_Imm16(cpu);
        cpu->tmp1 = (cpu->pc + cpu->tmp1) & 0xffff;
        M_Push(cpu, cpu->pc);
        M_Internal(cpu, 1);
        M_Branch(cpu, true);
        return OK;
    case 0x1f: {
        const int32_t offset = (int16_t)M_Imm16(cpu);
        M_Link(cpu, offset);
        return OK;
    }
    default:
        return M_Illegal(cpu);
    }
}

static void M_ExecReset(MIDI_SC88_H8500 *cpu)
{
    cpu->cp = 0;
    cpu->dp = 0;
    cpu->ep = 0;
    cpu->tp = 0;
    cpu->br = 0;
    cpu->sr = M_SR_I;
    cpu->cp = (uint8_t)M_Read16(cpu, 0);
    cpu->pc = M_Read16(cpu, 2);
    M_IntcSetFilter(cpu, 7);
    M_PrefetchNoIrq(cpu);
}

// Enters an interrupt handler. The prefetched byte is fetched again on
// return.
static void M_ExecIrq(MIDI_SC88_H8500 *cpu)
{
    M_Internal(cpu, 2);
    cpu->pc = (uint16_t)cpu->npc;
    M_PushFrame(cpu);
    M_SetExceptionPc(cpu);
    M_Internal(cpu, 2);
    const int level = cpu->taken_level < 7 ? cpu->taken_level : 7;
    cpu->sr &= (uint16_t)~(M_SR_T | M_SR_I);
    cpu->sr |= (uint16_t)(level << 8);
    M_IntcSetFilter(cpu, (cpu->sr & M_SR_I) >> 8);
    M_IntcTaken(cpu, cpu->taken_vector);
    M_PrefetchNoIrq(cpu);
}

// Runs one state of the dispatch.
static RESULT M_Exec(MIDI_SC88_H8500 *cpu)
{
    const uint32_t group = cpu->state >> 16;
    const uint8_t low = (uint8_t)cpu->state;
    switch (group) {
    case 0:
        cpu->ppc = (uint16_t)cpu->npc;
        return M_ExecFirst(cpu);
    case 1:
        if (cpu->state == M_STATE_RESET) {
            M_ExecReset(cpu);
        } else {
            M_ExecIrq(cpu);
        }
        return OK;
    case M_GROUP_EA:
        return M_ExecEa(cpu);
    case M_GROUP_01:
    case M_GROUP_06:
    case M_GROUP_07: {
        if ((low & 0xf8) != 0xb8) {
            return M_Illegal(cpu);
        }
        const bool z = cpu->sr & M_SR_Z;
        M_Scb(cpu, group == M_GROUP_01 || z == (group == M_GROUP_06));
        return OK;
    }
    case M_GROUP_08:
        if ((low & 0xf0) != 0x10) {
            return M_Illegal(cpu);
        }
        M_Exception(cpu, 16 + (low & 0xf), 13, true);
        return OK;
    case M_GROUP_11:
        return M_Exec11(cpu);
    case M_GROUP_00: {
        if ((low & 0xf8) != 0xa0) {
            return M_Illegal(cpu);
        }
        uint16_t *const rd = &cpu->r[low & 7];
        const uint8_t sum =
            M_Dadd(cpu, (uint8_t)*rd, (uint8_t)cpu->r[cpu->ir[0] & 7]);
        *rd = (uint16_t)((*rd & 0xff00) | sum);
        M_Internal(cpu, 1);
        M_Prefetch(cpu);
        return OK;
    }
    }
    return M_Illegal(cpu);
}

// ---------------------------------------------------------------------------
// Public interface

static void M_ResetPeripherals(MIDI_SC88_H8500 *cpu)
{
    cpu->intc = (M_INTC) { .filter = 7 };
    M_FrtReset(&cpu->frt[0], M_FRT1_VECTOR);
    M_FrtReset(&cpu->frt[1], M_FRT2_VECTOR);
    cpu->tmr = (M_TMR) {
        .tcsr = 0x10,
        .tcor = { 0xff, 0xff },
        .counter_cycle = 0x100,
    };
    cpu->wdt = (M_WDT) { .base = cpu->cycles };
    cpu->adc = (M_ADC) {};
    M_AdcSetMode(&cpu->adc);
    memset(cpu->sci, 0, sizeof(cpu->sci));
    for (int i = 0; i < MIDI_SC88_H8500_PORT_COUNT; i++) {
        M_PortOutput(cpu, i);
    }
    cpu->next_event = 0;
}

void MidiSc88H8500_Reset(MIDI_SC88_H8500 *cpu)
{
    cpu->sr = (uint16_t)(M_SR_I | (cpu->sr & 0x0f));
    cpu->state = M_STATE_RESET;
    cpu->sleeping = false;
    cpu->halted = false;
    cpu->reset_requested = false;
    cpu->irq_vector = 0;
    cpu->irq_level = -1;
    cpu->taken_vector = 0;
    cpu->taken_level = -1;
    M_ResetPeripherals(cpu);
}

RESULT MidiSc88H8500_Create(
    const MIDI_SC88_H8500_BUS *bus, const ALLOCATOR *allocator,
    MIDI_SC88_H8500 **out)
{
    FAIL_IF(!bus->read8 || !bus->read16, "the bus needs its read functions");
    FAIL_IF(!bus->write8 || !bus->write16, "the bus needs its write functions");
    MIDI_SC88_H8500 *const cpu = Allocator_AllocZ(allocator, sizeof(*cpu));
    cpu->bus = *bus;
    cpu->allocator = allocator;
    for (int i = 0; i < MIDI_SC88_H8500_PORT_COUNT; i++) {
        const bool input = i == MIDI_SC88_H8500_PORT_8;
        cpu->ports[i] = (M_PORT) {
            .ddr = input ? 0x00 : 0xff,
            .mask = i == MIDI_SC88_H8500_PORT_7 ? 0xf0 : 0x00,
            .last_output = -1,
        };
    }
    MidiSc88H8500_Reset(cpu);
    *out = cpu;
    return OK;
}

// Runs one state, or sleeps to the next event.
static RESULT M_StepState(MIDI_SC88_H8500 *cpu, uint64_t limit, bool *ran)
{
    *ran = false;
    FAIL_IF(cpu->halted, "the CPU stopped on an illegal instruction");
    M_CheckEvents(cpu);
    if (cpu->sleeping && !cpu->irq_vector) {
        uint64_t wake = cpu->next_event ? cpu->next_event : limit;
        if (limit && wake > limit) {
            wake = limit;
        }
        if (wake > cpu->cycles) {
            cpu->cycles = wake;
        }
        M_CheckEvents(cpu);
        return OK;
    }
    if (cpu->sleeping) {
        cpu->sleeping = false;
        M_PrefetchDone(cpu, true);
    } else {
        MUST(M_Exec(cpu));
    }
    if (cpu->reset_requested) {
        MidiSc88H8500_Reset(cpu);
    }
    *ran = true;
    return OK;
}

RESULT MidiSc88H8500_Step(MIDI_SC88_H8500 *cpu, bool *ran)
{
    MUST(M_StepState(cpu, 0, ran));
    while (*ran && !cpu->sleeping && (cpu->state >> 16) >= M_GROUP_EA) {
        MUST(M_StepState(cpu, 0, ran));
    }
    return OK;
}

RESULT MidiSc88H8500_Run(MIDI_SC88_H8500 *cpu, uint64_t cycles)
{
    while (cpu->cycles < cycles) {
        bool ran = false;
        MUST(M_StepState(cpu, cycles, &ran));
    }
    return OK;
}

uint64_t MidiSc88H8500_GetCycles(const MIDI_SC88_H8500 *cpu)
{
    return cpu->cycles;
}

void MidiSc88H8500_SetInput(
    MIDI_SC88_H8500 *cpu, MIDI_SC88_H8500_INPUT input, bool asserted)
{
    M_INTC *const intc = &cpu->intc;
    if (input == MIDI_SC88_H8500_INPUT_NMI) {
        // NMICR picks the falling edge instead of the rising one.
        bool trigger = asserted && !intc->nmi_input;
        if (intc->nmicr & 1) {
            trigger = !asserted && intc->nmi_input;
        }
        intc->nmi_input = asserted;
        if (trigger) {
            M_IntcRaise(cpu, M_NMI_VECTOR);
        }
        return;
    }
    // IRQ0 follows its level; IRQ1 to IRQ3 latch a rising edge.
    const int pin = (int)input;
    const uint8_t bit = (uint8_t)(1 << pin);
    const bool was = intc->inputs & bit;
    if (asserted) {
        intc->inputs |= bit;
    } else {
        intc->inputs &= (uint8_t)~bit;
    }
    if (pin == 0) {
        M_IntcSetRequest(cpu, 0, asserted && (intc->irqcr & 1));
        M_IntcUpdate(cpu);
    } else if (asserted && !was && (intc->irqcr & bit)) {
        M_IntcSetRequest(cpu, pin, true);
        M_IntcUpdate(cpu);
    }
}

MIDI_SC88_H8500_REGISTERS MidiSc88H8500_GetRegisters(const MIDI_SC88_H8500 *cpu)
{
    MIDI_SC88_H8500_REGISTERS registers = {
        .pc = cpu->npc,
        .sr = cpu->sr,
        .cp = cpu->cp,
        .dp = cpu->dp,
        .ep = cpu->ep,
        .tp = cpu->tp,
        .br = cpu->br,
    };
    memcpy(registers.r, cpu->r, sizeof(registers.r));
    return registers;
}

void MidiSc88H8500_Destroy(MIDI_SC88_H8500 *cpu)
{
    if (cpu) {
        Allocator_Free(cpu->allocator, cpu, sizeof(*cpu));
    }
}

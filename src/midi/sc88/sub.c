// license:BSD-3-Clause
// copyright-holders:superctr

// Ported from MAME's src/mame/roland/sc88_sub.cpp and sc88_sub.h
// (superctr). The comment at the top of sc88_sub.cpp gives the message
// protocol and the window layout.

#include "midi/sc88/sub.h"

#include <string.h>

#define M_USEC (MIDI_SC88_TICK_RATE / 1000000)
#define M_SOURCES 3
#define M_BLOCK_SIZE 0x24
#define M_MAX_EXCLUSIVE 0x8a
#define M_SYSEX_SIZE (M_MAX_EXCLUSIVE + 9)
#define M_TX_RING_START 0x24
#define M_TX_RING_END 0xc0
#define M_TX_WRITE_PTR 0xd5
#define M_TX_READ_PTR 0xd4
#define M_QUEUE_SIZE 1024

static const uint8_t m_SourceFlags[M_SOURCES] = { 0x00, 0x10, 0x20 };

typedef struct {
    uint8_t model;
    uint8_t address;
    uint8_t code;
    bool paged;
} M_EXCLUSIVE_BLOCK;

static const M_EXCLUSIVE_BLOCK m_Blocks[] = {
    { 0x42, 0x00, 0x20, true },  { 0x42, 0x08, 0x28, true },
    { 0x42, 0x20, 0x40, true },  { 0x42, 0x28, 0x48, true },
    { 0x42, 0x21, 0x50, true },  { 0x42, 0x29, 0x58, true },
    { 0x42, 0x40, 0x60, true },  { 0x42, 0x48, 0x68, true },
    { 0x42, 0x50, 0x70, true },  { 0x42, 0x58, 0x78, true },
    { 0x42, 0x41, 0x80, true },  { 0x42, 0x49, 0x88, true },
    { 0x42, 0x51, 0x90, true },  { 0x42, 0x59, 0x98, true },
    { 0x42, 0x22, 0xa0, true },  { 0x42, 0x2a, 0xa8, true },
    { 0x42, 0x23, 0xb0, false }, { 0x42, 0x24, 0xb1, false },
    { 0x42, 0x25, 0xb2, false }, { 0x42, 0x26, 0xb3, false },
    { 0x42, 0x27, 0xb4, false }, { 0x42, 0x2b, 0xb8, true },
    { 0x45, 0x10, 0x10, true },
};

typedef struct {
    uint8_t code;
    uint8_t flags;
    uint8_t d1;
    uint8_t d2;
    uint8_t block_size;
    uint8_t block[M_BLOCK_SIZE];
} M_MESSAGE;

typedef struct {
    uint8_t status;
    uint8_t data[2];
    uint8_t count;
    bool in_sysex;
    uint32_t sysex_size;
    uint8_t sysex[M_SYSEX_SIZE];
} M_SOURCE;

struct MIDI_SC88_SUB {
    const ALLOCATOR *allocator;
    MIDI_SC88_SUB_BUS bus;
    uint8_t dpram[0xd8];
    uint8_t ipcm[4];
    uint8_t ipcer[4];
    uint8_t flags[0x1b];
    uint8_t sem;
    uint8_t spcon;
    uint8_t pa;
    uint8_t pa_dir;
    uint8_t pb;
    uint8_t pb_dir;
    bool int_state;
    bool in_reset;
    M_SOURCE sources[M_SOURCES];
    M_MESSAGE queue[M_QUEUE_SIZE];
    uint32_t queue_head;
    uint32_t queue_count;
    bool busy;
    uint64_t deliver_time;
    // Is the source of the block in the dual port RAM, or -1.
    int block_src;
    uint8_t block_size;
    // Is set once the main CPU has read from the block.
    bool block_read;
    // Is when the main CPU took the message announcing the block.
    uint64_t block_taken;
    uint8_t tx_rd;
    uint8_t tx_left;
    uint8_t tx_end;
    uint64_t tx_time;
    uint16_t tx_shift;
    int tx_bits;
};

static void M_SetInt(MIDI_SC88_SUB *const sub, const bool state)
{
    sub->int_state = state;
    sub->bus.irq(sub->bus.context, state);
}

static void M_Deliver(MIDI_SC88_SUB *const sub, const uint64_t now)
{
    if (sub->busy || !sub->queue_count) {
        return;
    }
    const M_MESSAGE *const m = &sub->queue[sub->queue_head];
    const int src = (m->flags >> 4) & 3;
    if (m->block_size) {
        // A block the main CPU took but never read was dropped.
        const bool taken = sub->block_taken != MIDI_SC88_NEVER;
        const bool stale = taken && now - sub->block_taken >= 1000 * M_USEC;
        if (sub->block_src >= 0 && !sub->block_read && stale) {
            sub->sem &= (uint8_t)~(1 << sub->block_src);
            sub->block_src = -1;
        }
        // The previous block of this source must have been consumed.
        if ((sub->sem >> src) & 1) {
            sub->deliver_time = now + 100 * M_USEC;
            return;
        }
        memcpy(sub->dpram, m->block, m->block_size);
        sub->sem |= (uint8_t)(1 << src);
        sub->block_src = src;
        sub->block_size = m->block_size;
        sub->block_read = false;
        sub->block_taken = MIDI_SC88_NEVER;
    }
    sub->ipcer[0] = m->code;
    sub->ipcer[1] = m->flags;
    sub->ipcer[2] = m->d1;
    sub->ipcer[3] = m->d2;
    sub->queue_head = (sub->queue_head + 1) % M_QUEUE_SIZE;
    sub->queue_count--;
    sub->busy = true;
    M_SetInt(sub, true);
}

// Queues a message; a full queue drops it.
static void M_Queue(
    MIDI_SC88_SUB *const sub, const M_MESSAGE *const m, const uint64_t now)
{
    if (sub->queue_count == M_QUEUE_SIZE) {
        return;
    }
    const uint32_t tail = (sub->queue_head + sub->queue_count) % M_QUEUE_SIZE;
    sub->queue[tail] = *m;
    sub->queue_count++;
    if (!sub->busy) {
        M_Deliver(sub, now);
    }
}

static const M_EXCLUSIVE_BLOCK *M_FindBlock(const uint8_t *const x)
{
    const M_EXCLUSIVE_BLOCK *found = nullptr;
    for (size_t i = 0; i < sizeof(m_Blocks) / sizeof(m_Blocks[0]); i++) {
        const M_EXCLUSIVE_BLOCK *const b = &m_Blocks[i];
        const bool page_ok = b->paged || (x[5] & 0xf0) == 0;
        if (b->model == x[2] && b->address == x[4] && page_ok) {
            found = b;
        }
    }
    return found;
}

// Splits an exclusive message (the bytes after F0, ending with F7) into
// blocks the main CPU reassembles.
static void M_SendSysex(
    MIDI_SC88_SUB *const sub, const int src, const M_SOURCE *const s,
    const uint64_t now)
{
    const uint8_t *const x = s->sysex;
    const uint32_t size = s->sysex_size;
    uint8_t code;
    uint8_t chan = 0;
    uint8_t request = 0;

    const bool roland = size >= 8 && x[0] == 0x41
        && (x[2] == 0x42 || x[2] == 0x45) && (x[3] == 0x12 || x[3] == 0x11);
    if (roland) {
        const M_EXCLUSIVE_BLOCK *const block = M_FindBlock(x);
        if (block == nullptr) {
            return;
        }
        code = (uint8_t)(block->code + (block->paged ? x[5] >> 4 : 0));
        chan = x[5] & 0x0f;
        request = x[3] == 0x11 ? 0x80 : 0x00;
    } else if (size >= 5 && x[0] == 0x7e) {
        code = 0xee;
    } else if (size >= 5 && x[0] == 0x7f) {
        code = 0xef;
    } else {
        return;
    }
    if (size > M_MAX_EXCLUSIVE) {
        return;
    }

    // The length counts the bytes up to the checksum, not the F7.
    const uint32_t total = size - 1;
    for (uint32_t pos = 0; pos < total; pos += M_BLOCK_SIZE) {
        const uint32_t left = total - pos;
        const uint32_t len = left < M_BLOCK_SIZE ? left : M_BLOCK_SIZE;
        const bool more = pos + len < total;
        M_MESSAGE m = {
            .code = pos ? 0xe7 : code,
            .flags =
                (uint8_t)(m_SourceFlags[src] | 0x80 | (more ? 0x40 : 0) | chan),
            .d1 = (uint8_t)(len | (pos ? 0 : request)),
            .block_size = (uint8_t)len,
        };
        memcpy(m.block, x + pos, len);
        M_Queue(sub, &m, now);
    }
}

void MidiSc88Sub_Receive(
    MIDI_SC88_SUB *const sub, const int src, const uint8_t data,
    const uint64_t now)
{
    M_SOURCE *const s = &sub->sources[src];
    if (data >= 0xf8) {
        return;
    }
    if (data >= 0x80) {
        if (s->in_sysex) {
            if (data == 0xf7) {
                s->sysex[s->sysex_size++] = data;
                M_SendSysex(sub, src, s, now);
            }
            s->in_sysex = false;
            s->sysex_size = 0;
        }
        if (data == 0xf0) {
            s->in_sysex = true;
            s->status = 0;
        } else if (data < 0xf0) {
            s->status = data;
            s->count = 0;
        } else {
            // Other system common messages cancel running status.
            s->status = 0;
        }
        return;
    }
    if (s->in_sysex) {
        if (s->sysex_size < M_MAX_EXCLUSIVE + 8) {
            s->sysex[s->sysex_size++] = data;
        }
        return;
    }
    if (!s->status) {
        return;
    }
    s->data[s->count++] = data;
    const int type = s->status >> 4;
    const int length = (type == 0xc || type == 0xd) ? 1 : 2;
    if (s->count < length) {
        return;
    }
    s->count = 0;
    const M_MESSAGE m = {
        .code = (uint8_t)(type - 7),
        .flags = (uint8_t)((s->status & 0x0f) | m_SourceFlags[src]),
        .d1 = s->data[0],
        .d2 = length == 2 ? s->data[1] : 0,
    };
    M_Queue(sub, &m, now);
}

static uint8_t M_PortRead(const MIDI_SC88_SUB *const sub)
{
    switch ((sub->spcon >> 2) & 7) {
    case 0:
        return sub->pa;
    case 1:
        return sub->pa_dir;
    case 2:
        return sub->pb;
    case 3:
        return sub->pb_dir;
    default:
        // No front panel key is ever down.
        return 0xff;
    }
}

static void M_PortWrite(MIDI_SC88_SUB *const sub, const uint8_t data)
{
    switch ((sub->spcon >> 2) & 7) {
    case 0:
        sub->pa = data;
        break;
    case 1:
        sub->pa_dir = data;
        break;
    case 2:
        sub->pb = data;
        break;
    case 3:
        sub->pb_dir = data;
        break;
    default:
        break;
    }
}

uint8_t MidiSc88Sub_Read(
    MIDI_SC88_SUB *const sub, const uint32_t offset, const uint64_t now)
{
    if (offset < 0xd8) {
        sub->flags[offset >> 3] &= (uint8_t)~(1 << (offset & 7));
        if (offset < sub->block_size) {
            sub->block_read = true;
        }
        return sub->dpram[offset];
    }
    if (offset < 0xdc) {
        return sub->ipcm[offset & 3];
    }
    if (offset < 0xe0) {
        const uint8_t data = sub->ipcer[offset & 3];
        sub->ipcer[offset & 3] = 0;
        if (offset == 0xdc && sub->int_state) {
            if (sub->block_src >= 0 && sub->block_taken == MIDI_SC88_NEVER) {
                sub->block_taken = now;
            }
            // The message has been taken; the next one may follow.
            M_SetInt(sub, false);
            sub->deliver_time = now + 20 * M_USEC;
        }
        return data;
    }
    if (offset < 0xfb) {
        return sub->flags[offset - 0xe0];
    }
    switch (offset) {
    case 0xfd:
        return sub->sem;
    case 0xfe:
        return M_PortRead(sub);
    case 0xff:
        return sub->spcon;
    default:
        return 0xff;
    }
}

void MidiSc88Sub_Write(
    MIDI_SC88_SUB *const sub, const uint32_t offset, const uint8_t data,
    const uint64_t now)
{
    if (offset < 0xd8) {
        sub->dpram[offset] = data;
        sub->flags[offset >> 3] |= (uint8_t)(1 << (offset & 7));
        if (offset == M_TX_WRITE_PTR && sub->tx_time == MIDI_SC88_NEVER) {
            sub->tx_time = now;
        }
        return;
    }
    if (offset < 0xdc) {
        sub->ipcm[offset & 3] = data;
        if (offset == 0xd8) {
            sub->sem &= 0x7f;
        }
    } else if (offset == 0xfd) {
        const uint8_t bit = (uint8_t)(1 << (data & 7));
        if (data & 0x80) {
            sub->sem |= bit;
        } else {
            sub->sem &= (uint8_t)~bit;
            if ((data & 7) == sub->block_src) {
                sub->block_src = -1;
            }
        }
        if (!sub->busy && sub->queue_count) {
            sub->deliver_time = now + 20 * M_USEC;
        }
    } else if (offset == 0xfe) {
        M_PortWrite(sub, data);
    } else if (offset == 0xff) {
        sub->spcon = data;
    }
}

static uint8_t M_RingAdvance(const uint8_t offset, const uint8_t count)
{
    int next = offset + count;
    if (next >= M_TX_RING_END) {
        next -= M_TX_RING_END - M_TX_RING_START;
    }
    return (uint8_t)next;
}

// Shifts MIDI OUT out of the ring at 31250 baud. Nothing listens to the
// line, but the read pointer moves as the main CPU expects.
static void M_TxTimer(MIDI_SC88_SUB *const sub, const uint64_t now)
{
    sub->tx_time = MIDI_SC88_NEVER;
    if (sub->tx_bits) {
        sub->tx_shift >>= 1;
        sub->tx_bits--;
        sub->tx_time = now + MIDI_SC88_TICK_RATE / 31250;
        return;
    }
    while (!sub->tx_left) {
        if (sub->tx_rd == sub->dpram[M_TX_WRITE_PTR]) {
            return;
        }
        sub->tx_left = sub->dpram[sub->tx_rd];
        const uint8_t span = (uint8_t)((sub->tx_left + 4) & ~3);
        sub->tx_end = M_RingAdvance(sub->tx_rd, span);
        sub->tx_rd = M_RingAdvance(sub->tx_rd, 1);
        if (!sub->tx_left) {
            sub->tx_rd = sub->tx_end;
            sub->dpram[M_TX_READ_PTR] = sub->tx_rd;
        }
    }
    const uint8_t data = sub->dpram[sub->tx_rd];
    sub->tx_rd = M_RingAdvance(sub->tx_rd, 1);
    if (!--sub->tx_left) {
        sub->tx_rd = sub->tx_end;
        sub->dpram[M_TX_READ_PTR] = sub->tx_rd;
    }
    sub->tx_shift = (uint16_t)((data << 1) | 0x200);
    sub->tx_bits = 10;
    sub->tx_time = now;
}

uint64_t MidiSc88Sub_GetNextEvent(const MIDI_SC88_SUB *const sub)
{
    return sub->deliver_time < sub->tx_time ? sub->deliver_time : sub->tx_time;
}

void MidiSc88Sub_RunEvents(MIDI_SC88_SUB *const sub, const uint64_t now)
{
    while (true) {
        const uint64_t next = MidiSc88Sub_GetNextEvent(sub);
        if (next > now) {
            return;
        }
        if (next == sub->deliver_time) {
            sub->deliver_time = MIDI_SC88_NEVER;
            sub->busy = false;
            M_Deliver(sub, next);
        } else {
            M_TxTimer(sub, next);
        }
    }
}

void MidiSc88Sub_Reset(MIDI_SC88_SUB *const sub)
{
    const ALLOCATOR *const allocator = sub->allocator;
    const MIDI_SC88_SUB_BUS bus = sub->bus;
    const bool in_reset = sub->in_reset;
    memset(sub, 0, sizeof(*sub));
    sub->allocator = allocator;
    sub->bus = bus;
    sub->in_reset = in_reset;
    // The sub CPU has finished its own initialisation.
    sub->sem = 0x80;
    M_SetInt(sub, false);
    sub->deliver_time = MIDI_SC88_NEVER;
    sub->block_src = -1;
    sub->block_taken = MIDI_SC88_NEVER;
    sub->dpram[M_TX_READ_PTR] = M_TX_RING_START;
    sub->dpram[M_TX_WRITE_PTR] = M_TX_RING_START;
    sub->tx_rd = M_TX_RING_START;
    sub->tx_end = M_TX_RING_START;
    sub->tx_time = MIDI_SC88_NEVER;
}

void MidiSc88Sub_SetResetPin(MIDI_SC88_SUB *const sub, const bool state)
{
    if (sub->in_reset == !state) {
        return;
    }
    sub->in_reset = !state;
    if (sub->in_reset) {
        MidiSc88Sub_Reset(sub);
    }
}

RESULT MidiSc88Sub_Create(
    const MIDI_SC88_SUB_BUS *const bus, const ALLOCATOR *const allocator,
    MIDI_SC88_SUB **const out)
{
    MIDI_SC88_SUB *const sub = Allocator_AllocZ(allocator, sizeof(*sub));
    sub->allocator = allocator;
    sub->bus = *bus;
    MidiSc88Sub_Reset(sub);
    *out = sub;
    return OK;
}

void MidiSc88Sub_Destroy(MIDI_SC88_SUB *const sub)
{
    if (sub == nullptr) {
        return;
    }
    Allocator_Free(sub->allocator, sub, sizeof(*sub));
}

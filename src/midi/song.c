#include "midi/song.h"

#include "core/base/array.h"
#include "core/base/assert.h"
#include "core/base/utils.h"

#include <stdlib.h>
#include <string.h>

// Is an event while the song is built: its bytes are at offset in the
// song's data, which may still move, and order breaks ties in the sort.
typedef struct {
    uint32_t tick;
    uint32_t size;
    uint32_t offset;
    uint32_t order;
} M_ENTRY;

typedef ARRAY(M_ENTRY) M_ENTRY_ARRAY;
typedef ARRAY(uint8_t) M_BYTE_ARRAY;
typedef ARRAY(MIDI_TEMPO) M_TEMPO_ARRAY;

struct MIDI_SONG {
    const ALLOCATOR *allocator;
    uint16_t ticks_per_quarter;
    M_ENTRY_ARRAY entries;
    M_BYTE_ARRAY data;
    M_TEMPO_ARRAY tempos;
    MIDI_EVENT *events;
    size_t event_count;
    bool finished;
    bool loops;
    // Places the loop by its ticks instead of its events.
    bool loops_by_tick;
    // Is the loop start as MidiSong_SetLoop numbers it.
    uint32_t start_order;
    // Is the loop end as MidiSong_SetLoop numbers it, or MIDI_SONG_NO_EVENT
    // for MidiSong_SetRepeat.
    uint32_t end_order;
    MIDI_LOOP loop;
};

RESULT MidiSong_Create(
    const uint16_t ticks_per_quarter, const ALLOCATOR *const allocator,
    MIDI_SONG **const out)
{
    *out = nullptr;
    FAIL_IF(ticks_per_quarter == 0, "MIDI song has no ticks per quarter");
    MIDI_SONG *const song = Allocator_AllocZ(allocator, sizeof(*song));
    song->allocator = allocator;
    song->ticks_per_quarter = ticks_per_quarter;
    Array_Create(&song->entries, allocator);
    Array_Create(&song->data, allocator);
    Array_Create(&song->tempos, allocator);
    *out = song;
    return OK;
}

RESULT MidiSong_AddEvent(
    MIDI_SONG *const song, const uint32_t tick, const uint8_t *const data,
    const uint32_t size)
{
    ASSERT(!song->finished);
    FAIL_IF(size == 0, "MIDI event at tick %u is empty", tick);
    FAIL_IF(
        song->entries.count == INT32_MAX
            || (size_t)song->data.count + size > INT32_MAX,
        "MIDI song is too large");
    const M_ENTRY entry = {
        .tick = tick,
        .size = size,
        .offset = (uint32_t)song->data.count,
        .order = (uint32_t)song->entries.count,
    };
    Array_Append(&song->entries, entry);
    Array_AppendSlice(&song->data, data, (int32_t)size);
    return OK;
}

RESULT MidiSong_AddTempo(
    MIDI_SONG *const song, const uint32_t tick,
    const uint32_t microseconds_per_quarter)
{
    ASSERT(!song->finished);
    FAIL_IF(microseconds_per_quarter == 0, "MIDI tempo at tick %u is 0", tick);
    FAIL_IF(song->tempos.count == INT32_MAX, "MIDI song is too large");
    const MIDI_TEMPO tempo = {
        .tick = tick,
        .microseconds_per_quarter = microseconds_per_quarter,
    };
    Array_Append(&song->tempos, tempo);
    return OK;
}

void MidiSong_SetLoop(
    MIDI_SONG *const song, const uint32_t start_event, const uint32_t end_event)
{
    ASSERT(!song->finished);
    const uint32_t count = (uint32_t)song->entries.count;
    ASSERT(start_event == MIDI_SONG_NO_EVENT || start_event < count);
    ASSERT(end_event < count);
    song->loops = true;
    song->loops_by_tick = false;
    song->start_order = start_event;
    song->end_order = end_event;
    song->loop = (MIDI_LOOP) {};
}

void MidiSong_SetRepeat(MIDI_SONG *const song, const uint32_t end_tick)
{
    ASSERT(!song->finished);
    song->loops = true;
    song->loops_by_tick = false;
    song->start_order = MIDI_SONG_NO_EVENT;
    song->end_order = MIDI_SONG_NO_EVENT;
    song->loop = (MIDI_LOOP) { .end_tick = end_tick, .restarts = true };
}

void MidiSong_SetLoopTicks(
    MIDI_SONG *const song, const uint32_t start_tick, const uint32_t end_tick)
{
    ASSERT(!song->finished);
    song->loops = true;
    song->loops_by_tick = true;
    song->loop = (MIDI_LOOP) { .start_tick = start_tick, .end_tick = end_tick };
}

static int M_CompareEntries(const void *const a, const void *const b)
{
    const M_ENTRY *const left = a;
    const M_ENTRY *const right = b;
    if (left->tick != right->tick) {
        return left->tick < right->tick ? -1 : 1;
    }
    return left->order < right->order ? -1 : left->order > right->order;
}

static void M_SortTempos(M_TEMPO_ARRAY *const tempos)
{
    // An insertion sort keeps equal ticks in order; tempo maps are short.
    for (int32_t i = 1; i < tempos->count; i++) {
        const MIDI_TEMPO tempo = tempos->items[i];
        int32_t j = i;
        while (j > 0 && tempos->items[j - 1].tick > tempo.tick) {
            tempos->items[j] = tempos->items[j - 1];
            j--;
        }
        tempos->items[j] = tempo;
    }
}

// Turns the loop's event numbers into positions in the sorted events.
static void M_SetLoopPositions(MIDI_SONG *const song)
{
    if (!song->loops) {
        return;
    }
    const size_t count = song->event_count;
    if (song->loops_by_tick) {
        for (size_t i = 0; i < count; i++) {
            const uint32_t tick = song->events[i].tick;
            song->loop.start_event += tick < song->loop.start_tick;
            song->loop.end_event += tick < song->loop.end_tick;
        }
        return;
    }
    if (song->end_order == MIDI_SONG_NO_EVENT) {
        song->loop.end_event = count;
        if (count > 0) {
            const uint32_t last = song->events[count - 1].tick;
            song->loop.end_tick = MAX(song->loop.end_tick, last);
        }
    }
    for (size_t i = 0; i < count; i++) {
        const M_ENTRY *const entry = &song->entries.items[i];
        if (entry->order == song->start_order) {
            song->loop.start_tick = entry->tick;
            song->loop.start_event = i + 1;
        }
        if (entry->order == song->end_order) {
            song->loop.end_tick = entry->tick;
            song->loop.end_event = i + 1;
        }
    }
}

RESULT MidiSong_Finish(MIDI_SONG *const song)
{
    ASSERT(!song->finished);
    const size_t count = (size_t)song->entries.count;
    if (count > 0) {
        qsort(song->entries.items, count, sizeof(M_ENTRY), M_CompareEntries);
        song->events =
            Allocator_Alloc(song->allocator, count * sizeof(MIDI_EVENT));
    }
    for (size_t i = 0; i < count; i++) {
        const M_ENTRY *const entry = &song->entries.items[i];
        song->events[i] = (MIDI_EVENT) {
            .tick = entry->tick,
            .size = entry->size,
            .data = &song->data.items[entry->offset],
        };
    }
    song->event_count = count;
    M_SetLoopPositions(song);
    Array_Free(&song->entries);
    M_SortTempos(&song->tempos);
    song->finished = true;
    FAIL_IF(
        song->loops && song->loop.start_tick >= song->loop.end_tick,
        "MIDI loop starts at tick %u, not before its end at %u",
        song->loop.start_tick, song->loop.end_tick);
    return OK;
}

void MidiSong_Free(MIDI_SONG *const song)
{
    if (song == nullptr) {
        return;
    }
    if (song->events != nullptr) {
        Allocator_Free(
            song->allocator, song->events,
            song->event_count * sizeof(MIDI_EVENT));
    }
    Array_Free(&song->entries);
    Array_Free(&song->data);
    Array_Free(&song->tempos);
    Allocator_Free(song->allocator, song, sizeof(*song));
}

const MIDI_EVENT *MidiSong_GetEvents(
    const MIDI_SONG *const song, size_t *const count)
{
    ASSERT(song->finished);
    *count = song->event_count;
    return song->events;
}

const MIDI_TEMPO *MidiSong_GetTempos(
    const MIDI_SONG *const song, size_t *const count)
{
    ASSERT(song->finished);
    *count = (size_t)song->tempos.count;
    return song->tempos.items;
}

uint32_t MidiSong_GetTempoAt(const MIDI_SONG *const song, const uint32_t tick)
{
    ASSERT(song->finished);
    uint32_t tempo = MIDI_DEFAULT_TEMPO;
    for (int32_t i = 0; i < song->tempos.count; i++) {
        if (song->tempos.items[i].tick > tick) {
            break;
        }
        tempo = song->tempos.items[i].microseconds_per_quarter;
    }
    return tempo;
}

uint16_t MidiSong_GetTicksPerQuarter(const MIDI_SONG *const song)
{
    return song->ticks_per_quarter;
}

bool MidiSong_GetLoop(const MIDI_SONG *const song, MIDI_LOOP *const loop)
{
    ASSERT(song->finished);
    if (song->loops) {
        *loop = song->loop;
    }
    return song->loops;
}

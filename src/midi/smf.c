#include "midi/smf.h"

#include "core/base/array.h"
#include "core/io/reader.h"
#include "core/vfs.h"

// An SMF file is a chain of chunks: a four-letter type and a big-endian
// 32-bit size. MThd holds the format, the track count and the division;
// each MTrk holds events, each after a variable-length tick delta.

typedef ARRAY(uint8_t) M_BYTE_ARRAY;

// Is a loop marker: a controller change that the options name.
typedef struct {
    uint32_t tick;
    // Is the marker's number among the song's events.
    uint32_t event;
    bool is_end;
} M_MARKER;

typedef ARRAY(M_MARKER) M_MARKER_ARRAY;

typedef struct {
    const MIDI_SMF_OPTIONS *options;
    MIDI_SONG *song;
    M_BYTE_ARRAY sysex;
    M_MARKER_ARRAY markers;
    // Counts the events added to the song.
    uint32_t event_count;
    uint32_t end_tick;
} M_LOAD;

static uint32_t M_ReadBig(READER *const reader, const int bytes)
{
    uint32_t value = 0;
    for (int i = 0; i < bytes; i++) {
        value = value << 8 | Reader_ReadU8(reader);
    }
    return value;
}

static RESULT M_ReadVariable(READER *const reader, uint32_t *const value)
{
    // Seven bits per byte, most significant first; the top bit marks that
    // more bytes follow. The standard allows at most four bytes.
    *value = 0;
    for (int i = 0; i < 4; i++) {
        const uint8_t byte = Reader_ReadU8(reader);
        *value = *value << 7 | (byte & 0x7f);
        if ((byte & 0x80) == 0) {
            return Reader_Result(reader);
        }
    }
    MUST(Reader_Result(reader));
    return FAIL("SMF number at %zu is too long", Reader_Tell(reader));
}

static uint32_t M_ReadTempo(READER *const reader, const bool base_257)
{
    // Base 257 adds each byte as tempo += (tempo << 8) + byte.
    const uint32_t base = base_257 ? 257 : 256;
    uint32_t tempo = 0;
    for (int i = 0; i < 3; i++) {
        tempo = tempo * base + Reader_ReadU8(reader);
    }
    return tempo;
}

static RESULT M_AddEvent(
    M_LOAD *const load, const uint32_t tick, const uint8_t *const data,
    const uint32_t size)
{
    MUST(MidiSong_AddEvent(load->song, tick, data, size));
    load->event_count++;
    return OK;
}

static RESULT M_AddMessage(
    M_LOAD *const load, const uint32_t tick, const uint8_t *const data,
    const uint32_t size)
{
    const MIDI_SMF_OPTIONS *const options = load->options;
    const bool is_controller = size == 3 && (data[0] & 0xf0) == 0xb0;
    const uint32_t event = load->event_count;
    if (is_controller && options->loop_start_controller != 0
        && data[1] == options->loop_start_controller) {
        Array_Append(&load->markers, ((M_MARKER) { tick, event, false }));
    }
    if (is_controller && options->loop_end_controller != 0
        && data[1] == options->loop_end_controller) {
        Array_Append(&load->markers, ((M_MARKER) { tick, event, true }));
    }
    return M_AddEvent(load, tick, data, size);
}

static RESULT M_ReadMeta(
    M_LOAD *const load, READER *const track, const uint32_t tick,
    bool *const ended)
{
    const uint8_t type = Reader_ReadU8(track);
    uint32_t length;
    MUST(M_ReadVariable(track, &length));
    READER meta = Reader_Slice(track, length);
    if (type == 0x51 && length == 3) {
        const uint32_t tempo =
            M_ReadTempo(&meta, load->options->tempo_in_base_257);
        MUST(Reader_Result(&meta));
        MUST(MidiSong_AddTempo(load->song, tick, tempo));
    }
    *ended = type == 0x2f;
    return Reader_Result(track);
}

static RESULT M_ReadSysex(
    M_LOAD *const load, READER *const track, const uint32_t tick,
    const uint8_t status)
{
    // An F0 message is sent with its F0; an F7 escape sends its bytes raw.
    uint32_t length;
    MUST(M_ReadVariable(track, &length));
    const uint8_t *const bytes = Reader_Borrow(track, length);
    MUST(Reader_Result(track));
    Array_Clear(&load->sysex);
    if (status == 0xf0) {
        Array_Append(&load->sysex, status);
    }
    if (length > 0) {
        Array_AppendSlice(&load->sysex, bytes, (int32_t)length);
    }
    if (load->sysex.count == 0) {
        return OK;
    }
    return M_AddEvent(
        load, tick, load->sysex.items, (uint32_t)load->sysex.count);
}

static RESULT M_ReadTrack(M_LOAD *const load, READER *const track)
{
    uint32_t tick = 0;
    uint8_t running = 0;
    bool ended = false;
    while (!ended && Reader_Remaining(track) > 0) {
        uint32_t delta;
        MUST(M_ReadVariable(track, &delta));
        FAIL_IF(delta > UINT32_MAX - tick, "SMF track is too long");
        tick += delta;
        uint8_t status = Reader_ReadU8(track);
        MUST(Reader_Result(track));
        if (status == 0xff) {
            MUST(M_ReadMeta(load, track, tick, &ended));
            continue;
        }
        if (status == 0xf0 || status == 0xf7) {
            running = 0;
            MUST(M_ReadSysex(load, track, tick, status));
            continue;
        }
        uint8_t message[3];
        uint32_t size = 1;
        if (status < 0x80) {
            // Running status: the byte read is the first data byte.
            FAIL_IF(running == 0, "SMF data byte 0x%02x has no status", status);
            message[size++] = status;
            status = running;
        }
        FAIL_IF(status >= 0xf0, "SMF has a system message 0x%02x", status);
        running = status;
        message[0] = status;
        const uint8_t kind = status & 0xf0;
        const uint32_t message_size = kind == 0xc0 || kind == 0xd0 ? 2 : 3;
        while (size < message_size) {
            message[size++] = Reader_ReadU8(track);
        }
        MUST(Reader_Result(track));
        MUST(M_AddMessage(load, tick, message, size));
    }
    if (tick > load->end_tick) {
        load->end_tick = tick;
    }
    return Reader_Result(track);
}

// Returns whether marker a plays before marker b: the tracks play in order
// within a tick, as the song sorts them.
static bool M_IsBefore(const M_MARKER *const a, const M_MARKER *const b)
{
    return a->tick != b->tick ? a->tick < b->tick : a->event < b->event;
}

// Sets the loop that the markers make: the loop start saves every track's
// position and the first loop end restores them. The last start
// at a tick before the end wins.
static void M_SetLoop(M_LOAD *const load)
{
    const MIDI_SMF_OPTIONS *const options = load->options;
    if (options->loop_start_controller == 0
        && options->loop_end_controller == 0) {
        return;
    }
    const M_MARKER *end = nullptr;
    for (int32_t i = 0; i < load->markers.count; i++) {
        const M_MARKER *const marker = &load->markers.items[i];
        if (marker->is_end && (end == nullptr || M_IsBefore(marker, end))) {
            end = marker;
        }
    }
    // Without an end marker, the song restarts from tick 0 at its end.
    if (end == nullptr) {
        if (load->end_tick > 0) {
            MidiSong_SetRepeat(load->song, load->end_tick);
        }
        return;
    }
    const M_MARKER *start = nullptr;
    for (int32_t i = 0; i < load->markers.count; i++) {
        const M_MARKER *const marker = &load->markers.items[i];
        if (!marker->is_end && marker->tick < end->tick
            && (start == nullptr || M_IsBefore(start, marker))) {
            start = marker;
        }
    }
    if (start != nullptr || end->tick > 0) {
        const uint32_t start_event =
            start == nullptr ? MIDI_SONG_NO_EVENT : start->event;
        MidiSong_SetLoop(load->song, start_event, end->event);
    }
}

static RESULT M_ReadChunks(
    M_LOAD *const load, READER *const reader, const ALLOCATOR *const allocator)
{
    FAIL_IF(M_ReadBig(reader, 4) != 0x4d546864, "SMF has no MThd chunk");
    const uint32_t header_size = M_ReadBig(reader, 4);
    READER header = Reader_Slice(reader, header_size);
    const uint32_t format = M_ReadBig(&header, 2);
    const uint32_t track_count = M_ReadBig(&header, 2);
    const uint32_t division = M_ReadBig(&header, 2);
    MUST(Reader_Result(&header));
    FAIL_IF(format > 1, "SMF format %u is not supported", format);
    FAIL_IF(
        division == 0 || division >= 0x8000,
        "SMF division 0x%04x is not supported", division);
    MUST(MidiSong_Create((uint16_t)division, allocator, &load->song));
    uint32_t tracks = 0;
    while (tracks < track_count && Reader_Remaining(reader) > 0) {
        const uint32_t type = M_ReadBig(reader, 4);
        const uint32_t size = M_ReadBig(reader, 4);
        READER chunk = Reader_Slice(reader, size);
        MUST(Reader_Result(reader));
        if (type == 0x4d54726b) {
            MUST(M_ReadTrack(load, &chunk), "SMF track %u", tracks);
            tracks++;
        }
    }
    FAIL_IF(
        tracks < track_count, "SMF has %u of %u tracks", tracks, track_count);
    M_SetLoop(load);
    return MidiSong_Finish(load->song);
}

RESULT MidiSmf_Load(
    const uint8_t *const data, const size_t size,
    const MIDI_SMF_OPTIONS *const options, const ALLOCATOR *const allocator,
    MIDI_SONG **const out)
{
    *out = nullptr;
    const MIDI_SMF_OPTIONS standard = {};
    M_LOAD load = {
        .options = options != nullptr ? options : &standard,
    };
    Array_Create(&load.sysex, allocator);
    Array_Create(&load.markers, allocator);
    READER reader;
    Reader_OpenBuffer(&reader, data, size, "SMF");
    const RESULT result = M_ReadChunks(&load, &reader, allocator);
    Reader_Close(&reader);
    Array_Free(&load.sysex);
    Array_Free(&load.markers);
    if (!IS_OK(result)) {
        MidiSong_Free(load.song);
        return result;
    }
    *out = load.song;
    return OK;
}

RESULT MidiSmf_Read(
    VFS *const files, const char *const path,
    const MIDI_SMF_OPTIONS *const options, const ALLOCATOR *const allocator,
    MIDI_SONG **const out)
{
    *out = nullptr;
    READER reader;
    MUST(Vfs_Open(files, path, VFS_IN_MEMORY, &reader));
    const size_t size = Reader_Remaining(&reader);
    uint8_t *const data = Reader_ReadAlloc(&reader, size, allocator);
    RESULT result = Reader_Result(&reader);
    Reader_Close(&reader);
    if (IS_OK(result)) {
        result = MidiSmf_Load(data, size, options, allocator, out);
    }
    if (data != nullptr) {
        Allocator_Free(allocator, data, size);
    }
    MUST(result, "%s", path);
    return OK;
}

#include "midi/mmd.h"

#include "core/base/utils.h"

#include <string.h>

// An MMD song, as MMD.COM 2.2f plays it (addresses are offsets in the
// .COM, which loads at 0x100):
//
// - Byte 0 is the tempo in beats per minute.
// - Byte 1 is a transpose added to every melodic track.
// - 18 track entries of 4 bytes follow from byte 2: the LE16 offset of the
//   track's data, its transpose and its channel (low nibble).
// - The LE16 at 0x4A is the offset of a table of LE16 offsets, one per
//   user SysEx message.
//
// A transpose with bit 7 set marks a rhythm track, which ignores both
// transposes. Otherwise bit 6 is the sign (0x297).
//
// A track is a list of 4-byte commands: command, delay, gate and velocity.
// A first byte from 0x80 to 0x8F instead compresses a command (0x56e). Its
// bits 3 to 0 flag which of the 4 bytes follow, and the others repeat the
// track's previous command. A raw 0xFE ends the track. Commands below 0x80
// are notes; the commands above are in M_Run, with their addresses.
//
// Every MPU-401 clock, at 48 clocks a quarter, MMD steps tracks 0 to 17 in
// order (0x3d3). A track counts its delay down; at 0 it runs commands until
// one has a nonzero delay. Then it counts down its sounding notes, which
// end after exactly gate ticks (0x62b).

// Is the number of tracks in a song.
#define M_TRACK_COUNT 18
// Is the number of notes a track sounds at once.
#define M_SLOT_COUNT 16
// Is the number of loops a track nests.
#define M_LOOP_DEPTH 8
// Is the size of the header: the tempo, the transpose, the tracks and the
// user SysEx table.
#define M_HEADER_SIZE 0x4c
// Is the offset of the user SysEx table's offset.
#define M_SYSEX_TABLE 0x4a
// Is the longest SysEx message a song sends.
#define M_SYSEX_LIMIT 256
// Caps the ticks before a song's loop closes: 6 hours at 120 BPM.
#define M_TICK_LIMIT (1u << 21)
// Caps the commands a track runs in one tick, so that a loop with no delay
// fails instead of hanging.
#define M_COMMAND_LIMIT 0x10000
// Are the tempo limits of the MPU-401 at a timebase of 48.
#define M_MIN_BPM 32
#define M_MAX_BPM 240
// Is the relative tempo of 1:1.
#define M_RELATIVE_ONE 0x40

// Names the bytes of a command.
enum {
    M_COMMAND,
    M_DELAY,
    M_GATE,
    M_VELOCITY,
    M_COMMAND_SIZE,
};

// Says how a track goes on after a command.
typedef enum {
    // Waits for the command's delay.
    M_FLOW_DELAY,
    // Runs the next command at once.
    M_FLOW_NEXT,
    // Stops the track.
    M_FLOW_STOP,
} M_FLOW;

typedef struct {
    // Is the offset of the track's next byte.
    uint32_t position;
    // Counts down the ticks to the next command.
    uint8_t wait;
    // Holds the last command, which compressed commands repeat.
    uint8_t memory[M_COMMAND_SIZE];
    // Is the channel, 16 and above once the track has ended.
    uint8_t channel;
    uint8_t transpose;
    // Holds the Roland address bytes of commands 0xDD to 0xDF.
    uint8_t roland[4];
    uint8_t depth;
    // Holds where each open loop starts, or 0 for none.
    uint32_t loop_positions[M_LOOP_DEPTH];
    // Counts down the passes left in each open loop.
    uint8_t loop_counts[M_LOOP_DEPTH];
    // Holds the command memory at each loop start.
    uint8_t loop_memory[M_LOOP_DEPTH][M_COMMAND_SIZE];
    // Holds the sounding notes, 0 for a free slot.
    uint8_t notes[M_SLOT_COUNT];
    // Counts down the ticks each note has left.
    uint8_t remaining[M_SLOT_COUNT];
    // Counts the jumps of a loop without end.
    uint32_t jumps;
    // Holds the ticks of the first two of those jumps.
    uint32_t jump_ticks[2];
    // Is the tick at which the track ended.
    uint32_t end_tick;
} M_TRACK;

typedef struct {
    const uint8_t *data;
    size_t size;
    // Receives the messages, or nullptr to only time the tracks.
    MIDI_SONG *song;
    uint32_t tick;
    // Drops the messages from this tick on.
    uint32_t limit;
    M_TRACK tracks[M_TRACK_COUNT];
} M_PLAYER;

static uint16_t M_Le16(const uint8_t *const bytes)
{
    return (uint16_t)(bytes[0] | bytes[1] << 8);
}

static RESULT M_Send(
    M_PLAYER *const player, const uint8_t *const bytes, const uint32_t size)
{
    if (player->song == nullptr || player->tick >= player->limit) {
        return OK;
    }
    return MidiSong_AddEvent(player->song, player->tick, bytes, size);
}

static RESULT M_Send3(
    M_PLAYER *const player, const uint8_t status, const uint8_t data1,
    const uint8_t data2)
{
    const uint8_t message[] = { status, data1, data2 };
    return M_Send(player, message, sizeof(message));
}

static RESULT M_Send2(
    M_PLAYER *const player, const uint8_t status, const uint8_t data1)
{
    const uint8_t message[] = { status, data1 };
    return M_Send(player, message, sizeof(message));
}

// Returns the microseconds in a quarter at the tempo and the relative tempo
// of MPU-401 commands 0xE0 and 0xE1, within the MPU-401's limits.
static uint32_t M_Tempo(const uint8_t bpm, const uint8_t relative)
{
    const uint32_t scaled = (uint32_t)bpm * relative;
    const uint32_t fastest = 60000000 / M_MAX_BPM;
    const uint32_t slowest = 60000000 / M_MIN_BPM;
    if (scaled == 0) {
        return slowest;
    }
    const uint64_t tempo = (uint64_t)60000000 * M_RELATIVE_ONE / scaled;
    return (uint32_t)CLAMP(tempo, fastest, slowest);
}

static RESULT M_Fetch(
    const M_PLAYER *const player, M_TRACK *const track, uint8_t *const out)
{
    FAIL_IF(
        track->position >= player->size, "MMD track runs past the end at %u",
        track->position);
    *out = player->data[track->position++];
    return OK;
}

// Ends every sounding note of the track (0xb1d).
static RESULT M_Silence(M_PLAYER *const player, M_TRACK *const track)
{
    if (track->channel >= 16) {
        return OK;
    }
    for (int i = 0; i < M_SLOT_COUNT; i++) {
        if (track->notes[i] == 0) {
            continue;
        }
        const uint8_t status = 0x90 | track->channel;
        MUST(M_Send3(player, status, track->notes[i] & 0x7f, 0));
        track->notes[i] = 0;
        track->remaining[i] = 0;
    }
    return OK;
}

static RESULT M_Stop(M_PLAYER *const player, M_TRACK *const track)
{
    MUST(M_Silence(player, track));
    track->channel = 0xff;
    track->end_tick = player->tick;
    return OK;
}

// Plays a note (0x5a1). A note that is already sounding is only held
// longer, unless it ends on this tick, when it strikes again.
static RESULT M_PlayNote(M_PLAYER *const player, M_TRACK *const track)
{
    const uint8_t note = track->memory[M_COMMAND] + track->transpose;
    const uint8_t gate = track->memory[M_GATE];
    const uint8_t velocity = track->memory[M_VELOCITY];
    if (gate == 0 || velocity == 0) {
        return OK;
    }
    const uint8_t status = 0x90 | track->channel;
    int slot = -1;
    for (int i = 0; i < M_SLOT_COUNT; i++) {
        if (track->notes[i] == 0) {
            slot = i;
            continue;
        }
        if (track->notes[i] != note) {
            continue;
        }
        if (track->remaining[i] != 1) {
            track->remaining[i] = gate + 1;
            return OK;
        }
        MUST(M_Send3(player, status, note & 0x7f, 0));
        slot = i;
        break;
    }
    // MMD writes a 17th note over the track's own pointer; this drops it.
    if (slot < 0) {
        return OK;
    }
    track->notes[slot] = note;
    track->remaining[slot] = gate + 1;
    return M_Send3(player, status, note & 0x7f, velocity);
}

// Sends the SysEx message at *position, or skips a lone 0xF7 (0x726). Bytes
// from 0x80 to 0x82 stand for the gate, the velocity and the channel. 0x83
// clears the checksum, and 0x84 sends it.
static RESULT M_SendSysex(
    M_PLAYER *const player, const M_TRACK *const track,
    uint32_t *const position)
{
    FAIL_IF(*position >= player->size, "MMD SysEx is past the end");
    if (player->data[*position] == 0xf7) {
        (*position)++;
        return OK;
    }
    uint8_t message[M_SYSEX_LIMIT];
    uint32_t size = 0;
    uint8_t sum = 0;
    message[size++] = 0xf0;
    while (true) {
        FAIL_IF(*position >= player->size, "MMD SysEx has no end");
        FAIL_IF(size == M_SYSEX_LIMIT, "MMD SysEx is too long");
        const uint8_t byte = player->data[(*position)++];
        if (byte == 0xf7) {
            message[size++] = byte;
            break;
        }
        uint8_t value = byte;
        if (byte == 0x80) {
            value = track->memory[M_GATE];
        } else if (byte == 0x81) {
            value = track->memory[M_VELOCITY];
        } else if (byte == 0x82) {
            value = track->channel;
        } else if (byte == 0x83) {
            sum = 0;
            continue;
        } else if (byte == 0x84) {
            value = sum & 0x7f;
        } else if (byte > 0x84) {
            // MMD sends the byte less 0x84 (0x75f).
            value = byte - 0x84;
        }
        sum -= value;
        message[size++] = value;
    }
    return M_Send(player, message, size);
}

// Sends user SysEx message n of the song's table (0x702).
static RESULT M_SendUserSysex(
    M_PLAYER *const player, const M_TRACK *const track, const uint8_t n)
{
    const uint32_t table = M_Le16(&player->data[M_SYSEX_TABLE]);
    const uint32_t entry = table + 2u * n;
    FAIL_IF(entry + 2 > player->size, "MMD user SysEx %u is past the end", n);
    uint32_t position = M_Le16(&player->data[entry]);
    return M_SendSysex(player, track, &position);
}

// Sends a Roland DT1 message from the address bytes and the command's two
// bytes (0x94b).
static RESULT M_SendRoland(M_PLAYER *const player, const M_TRACK *const track)
{
    const uint8_t address = track->roland[2];
    const uint8_t middle = track->roland[3];
    const uint8_t low = track->memory[M_GATE];
    const uint8_t value = track->memory[M_VELOCITY];
    const uint8_t sum = (uint8_t)-(address + middle + low + value) & 0x7f;
    const uint8_t message[] = {
        0xf0,
        0x41,
        track->roland[0],
        track->roland[1],
        0x12,
        address,
        middle,
        low,
        value,
        sum,
        0xf7,
    };
    return M_Send(player, message, sizeof(message));
}

// Opens a loop (0x9a9).
static RESULT M_OpenLoop(M_TRACK *const track)
{
    FAIL_IF(track->depth == M_LOOP_DEPTH, "MMD loops nest too deep");
    track->loop_positions[track->depth] = track->position;
    memcpy(track->loop_memory[track->depth], track->memory, M_COMMAND_SIZE);
    track->depth++;
    return OK;
}

// Closes a loop after the delay byte's passes, or never for 0 (0x9c7).
static void M_CloseLoop(const M_PLAYER *const player, M_TRACK *const track)
{
    // With no loop open MMD reads the bytes before the table; this skips.
    if (track->depth == 0) {
        return;
    }
    const int level = track->depth - 1;
    const uint8_t passes = track->memory[M_DELAY];
    if (passes == 0) {
        if (track->jumps < 2) {
            track->jump_ticks[track->jumps] = player->tick;
        }
        track->jumps++;
    } else {
        if (track->loop_counts[level] == 0) {
            track->loop_counts[level] = passes;
        }
        if (--track->loop_counts[level] == 0) {
            track->loop_positions[level] = 0;
            track->depth--;
            return;
        }
    }
    track->position = track->loop_positions[level];
    memcpy(track->memory, track->loop_memory[level], M_COMMAND_SIZE);
}

// Runs a command from 0xC0 on through the table at 0x67c. MMD's Yamaha
// commands 0xC0 to 0xCF and its MKS-7 command 0xDC only wait here; th02
// uses none of them.
static RESULT M_RunControl(
    M_PLAYER *const player, M_TRACK *const track, M_FLOW *const flow)
{
    const uint8_t channel = track->channel;
    const uint8_t gate = track->memory[M_GATE];
    const uint8_t velocity = track->memory[M_VELOCITY];
    *flow = M_FLOW_DELAY;
    switch (track->memory[M_COMMAND]) {
    case 0xfe:
        *flow = M_FLOW_STOP;
        return M_Stop(player, track);
    case 0xfd:
        *flow = M_FLOW_NEXT;
        return OK;
    case 0xf9:
        *flow = M_FLOW_NEXT;
        return M_OpenLoop(track);
    case 0xf8:
        *flow = M_FLOW_NEXT;
        M_CloseLoop(player, track);
        return OK;
    case 0xee:
        return M_Send3(player, 0xe0 | channel, gate, velocity);
    case 0xed:
        return M_Send3(player, 0xa0 | channel, gate, velocity);
    case 0xec:
        return M_Send2(player, 0xc0 | channel, gate);
    case 0xeb:
        // MMD subtracts its fade from volume changes; a song starts unfaded.
        return M_Send3(player, 0xb0 | channel, gate, velocity);
    case 0xea:
        return M_Send2(player, 0xd0 | channel, gate);
    case 0xe7: {
        // MMD sets the MPU-401's relative tempo and its rate of change
        // (0xae9). The change is taken as immediate.
        const uint32_t tick = player->tick;
        const uint32_t tempo = M_Tempo(player->data[0], gate);
        if (player->song == nullptr || tick >= player->limit) {
            return OK;
        }
        return MidiSong_AddTempo(player->song, tick, tempo);
    }
    case 0xe6:
        MUST(M_Silence(player, track));
        track->channel = (gate - 1) & 0x0f;
        return OK;
    case 0xe2:
        MUST(M_Send3(player, 0xb0 | channel, 0x00, velocity));
        MUST(M_Send3(player, 0xb0 | channel, 0x20, 0x00));
        return M_Send2(player, 0xc0 | channel, gate);
    case 0xdf:
        track->roland[0] = gate;
        track->roland[1] = velocity;
        return OK;
    case 0xde:
        return M_SendRoland(player, track);
    case 0xdd:
        track->roland[2] = gate;
        track->roland[3] = velocity;
        return OK;
    default:
        return OK;
    }
}

// Runs the command in the track's memory (0x597).
static RESULT M_Run(
    M_PLAYER *const player, M_TRACK *const track, M_FLOW *const flow)
{
    const uint8_t command = track->memory[M_COMMAND];
    *flow = M_FLOW_DELAY;
    if (command < 0x80) {
        return M_PlayNote(player, track);
    }
    if (command >= 0x90 && command < 0x98) {
        return M_SendUserSysex(player, track, command - 0x90);
    }
    if (command == 0x98) {
        // The message follows the command in the track.
        return M_SendSysex(player, track, &track->position);
    }
    if (command >= 0xc0) {
        return M_RunControl(player, track, flow);
    }
    return OK;
}

static RESULT M_ReadCommand(const M_PLAYER *const player, M_TRACK *const track)
{
    uint8_t first;
    MUST(M_Fetch(player, track, &first));
    if (first < 0x80 || first >= 0x90) {
        track->memory[M_COMMAND] = first;
        for (int i = 1; i < M_COMMAND_SIZE; i++) {
            MUST(M_Fetch(player, track, &track->memory[i]));
        }
        return OK;
    }
    for (int i = 0; i < M_COMMAND_SIZE; i++) {
        if (first & (8 >> i)) {
            MUST(M_Fetch(player, track, &track->memory[i]));
        }
    }
    return OK;
}

// Runs the track's commands up to the next delay, or to its end.
static RESULT M_RunCommands(
    M_PLAYER *const player, M_TRACK *const track, bool *const stopped)
{
    for (int count = 0; count < M_COMMAND_LIMIT; count++) {
        FAIL_IF(
            track->position >= player->size,
            "MMD track runs past the end at %u", track->position);
        if (player->data[track->position] == 0xfe) {
            track->position++;
            *stopped = true;
            return M_Stop(player, track);
        }
        MUST(M_ReadCommand(player, track));
        M_FLOW flow;
        MUST(M_Run(player, track, &flow));
        if (flow == M_FLOW_STOP) {
            *stopped = true;
            return OK;
        }
        if (flow == M_FLOW_NEXT || track->memory[M_DELAY] == 0) {
            continue;
        }
        track->wait = track->memory[M_DELAY];
        return OK;
    }
    return FAIL("MMD track loops without a delay at tick %u", player->tick);
}

// Steps a track by one tick (0x54b).
static RESULT M_Step(M_PLAYER *const player, M_TRACK *const track)
{
    if (track->channel >= 16) {
        return OK;
    }
    if (--track->wait == 0) {
        bool stopped = false;
        MUST(M_RunCommands(player, track, &stopped));
        if (stopped) {
            return OK;
        }
    }
    for (int i = 0; i < M_SLOT_COUNT; i++) {
        if (track->remaining[i] == 0 || --track->remaining[i] != 0) {
            continue;
        }
        const uint8_t status = 0x90 | track->channel;
        MUST(M_Send3(player, status, track->notes[i] & 0x7f, 0));
        track->notes[i] = 0;
    }
    return OK;
}

// Sets up the tracks and sends MMD's reset of every channel (0x24a, 0xba7).
static RESULT M_Start(M_PLAYER *const player)
{
    const uint8_t *const data = player->data;
    player->tick = 0;
    memset(player->tracks, 0, sizeof(player->tracks));
    for (int i = 0; i < M_TRACK_COUNT; i++) {
        const uint8_t *const entry = &data[2 + 4 * i];
        M_TRACK *const track = &player->tracks[i];
        track->position = M_Le16(entry);
        track->wait = 1;
        track->channel = entry[3] & 0x0f;
        track->roland[0] = 0x10;
        track->roland[1] = 0x16;
        track->roland[2] = 0x10;
        if (!(entry[2] & 0x80)) {
            const uint8_t sign = (uint8_t)(entry[2] << 1) & 0x80;
            track->transpose = (sign | entry[2]) + data[1];
        }
    }
    for (uint8_t channel = 0; channel < 16; channel++) {
        MUST(M_Send3(player, 0xe0 | channel, 0x00, 0x40));
        MUST(M_Send3(player, 0xb0 | channel, 0x40, 0x00));
        MUST(M_Send3(player, 0xb0 | channel, 0x01, 0x00));
        MUST(M_Send3(player, 0xb0 | channel, 0x07, 0x7f));
        MUST(M_Send3(player, 0xb0 | channel, 0x0a, 0x40));
    }
    if (player->song == nullptr) {
        return OK;
    }
    return MidiSong_AddTempo(player->song, 0, M_Tempo(data[0], M_RELATIVE_ONE));
}

static bool M_Settled(const M_PLAYER *const player)
{
    for (int i = 0; i < M_TRACK_COUNT; i++) {
        const M_TRACK *const track = &player->tracks[i];
        if (track->channel < 16 && track->jumps < 2) {
            return false;
        }
    }
    return true;
}

static uint64_t M_Gcd(uint64_t a, uint64_t b)
{
    while (b != 0) {
        const uint64_t rest = a % b;
        a = b;
        b = rest;
    }
    return a;
}

// Finds the loop [*start, *start + *length) after which every track
// repeats, or a length of 0 for a song that ends. A track repeats from its
// first jump back, or from the tick after its end.
static RESULT M_FindLoop(
    const M_PLAYER *const player, uint32_t *const start, uint32_t *const length)
{
    uint64_t begin = 0;
    uint64_t period = 0;
    for (int i = 0; i < M_TRACK_COUNT; i++) {
        const M_TRACK *const track = &player->tracks[i];
        if (track->channel >= 16) {
            begin = MAX(begin, (uint64_t)track->end_tick + 1);
            continue;
        }
        const uint64_t own = track->jump_ticks[1] - track->jump_ticks[0];
        begin = MAX(begin, track->jump_ticks[0]);
        period = period == 0 ? own : period / M_Gcd(period, own) * own;
        FAIL_IF(period > M_TICK_LIMIT, "MMD loop is too long");
    }
    FAIL_IF(begin + period > M_TICK_LIMIT, "MMD loop is too long");
    *start = (uint32_t)begin;
    *length = (uint32_t)period;
    return OK;
}

// Plays the song up to player->limit.
static RESULT M_Play(M_PLAYER *const player, const bool until_settled)
{
    MUST(M_Start(player));
    while (!(until_settled && M_Settled(player))) {
        if (player->tick + 1 >= player->limit) {
            FAIL_IF(until_settled, "MMD song does not settle into a loop");
            break;
        }
        player->tick++;
        for (int i = 0; i < M_TRACK_COUNT; i++) {
            MUST(M_Step(player, &player->tracks[i]), "MMD track %d", i);
        }
    }
    return OK;
}

static RESULT M_Load(M_PLAYER *const player, const ALLOCATOR *const allocator)
{
    FAIL_IF(player->size < M_HEADER_SIZE, "MMD song has no header");
    player->limit = M_TICK_LIMIT;
    MUST(M_Play(player, true));
    uint32_t start = 0;
    uint32_t length = 0;
    MUST(M_FindLoop(player, &start, &length));
    const uint32_t end = length > 0 ? start + length : start;
    MUST(MidiSong_Create(MIDI_MMD_TICKS_PER_QUARTER, allocator, &player->song));
    player->limit = end;
    MUST(M_Play(player, false));
    if (length > 0) {
        MidiSong_SetLoopTicks(player->song, start, end);
    }
    return MidiSong_Finish(player->song);
}

RESULT MidiMmd_Load(
    const uint8_t *const data, const size_t size,
    const ALLOCATOR *const allocator, MIDI_SONG **const out)
{
    *out = nullptr;
    M_PLAYER *const player = Allocator_AllocZ(allocator, sizeof(*player));
    player->data = data;
    player->size = size;
    const RESULT result = M_Load(player, allocator);
    MIDI_SONG *const song = player->song;
    Allocator_Free(allocator, player, sizeof(*player));
    if (!IS_OK(result)) {
        MidiSong_Free(song);
        return result;
    }
    *out = song;
    return OK;
}

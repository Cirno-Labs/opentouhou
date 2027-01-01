#include "midi/player.h"

#include "core/audio/live.h"
#include "core/base/utils.h"

#define M_SAMPLE_RATE 48000
#define M_NANOSECONDS 1000000000
#define M_BLOCK_FRAMES 800
#define M_PRIME_FRAMES (M_BLOCK_FRAMES * 2)
#define M_CHANNELS 16
#define M_DEFAULT_CHANNEL_VOLUME 100

// Is how often a fade sets the volume: each millisecond.
#define M_FADE_STEP_FRAMES 48

// Marks a channel whose volume controller has not been sent since the
// start.
#define M_UNSENT 0xff

struct MIDI_PLAYER {
    const ALLOCATOR *allocator;
    MIDI_SYNTH *synth;
    AUDIO_LIVE *live;
    const MIDI_SONG *song;
    uint16_t ticks_per_quarter;
    bool playing;
    // Is set once a song without a loop has played its last event.
    bool finished;
    // Is set once a fade ends at volume 0, which halts the song until the
    // next start.
    bool halted;
    uint64_t elapsed_nanoseconds;
    uint64_t rendered_frames;
    size_t next_event;
    size_t next_tempo;
    // Is the tick where the current tempo took effect, or the loop start.
    uint32_t segment_tick;
    // Counts the frames played since segment_tick.
    uint64_t segment_frames;
    uint32_t tempo;
    // Counts the ticks of the loop passes before the current one.
    uint64_t looped_ticks;
    float volume;
    // Is subtracted from every volume controller value after the volume.
    uint8_t attenuation;
    bool fading;
    float fade_from;
    uint64_t fade_frames;
    uint64_t fade_done;
    // Holds the last volume controller value of each channel in the song.
    uint8_t channel_volumes[M_CHANNELS];
    // Holds the last volume controller value sent to each channel.
    uint8_t sent_volumes[M_CHANNELS];
    float buffer[M_BLOCK_FRAMES * 2];
};

// A tick lasts tempo / ticks_per_quarter microseconds, which is
// 6 * tempo / (125 * ticks_per_quarter) frames at 48000 Hz.

static uint32_t M_GetTick(const MIDI_PLAYER *const player)
{
    const uint64_t ticks = player->segment_frames * 125
        * player->ticks_per_quarter / (6 * (uint64_t)player->tempo);
    return (uint32_t)MIN(player->segment_tick + ticks, UINT32_MAX);
}

// Returns the frames from segment_tick until tick starts.
static uint64_t M_GetFramesTo(const MIDI_PLAYER *const player, uint32_t tick)
{
    const uint64_t units =
        (uint64_t)(tick - player->segment_tick) * 6 * player->tempo;
    const uint64_t frames_per_unit = 125 * (uint64_t)player->ticks_per_quarter;
    return (units + frames_per_unit - 1) / frames_per_unit;
}

static void M_SendVolume(MIDI_PLAYER *const player, const int channel)
{
    const uint8_t scaled =
        (uint8_t)(player->channel_volumes[channel] * player->volume);
    const uint8_t value =
        scaled > player->attenuation ? scaled - player->attenuation : 0;
    if (value == player->sent_volumes[channel]) {
        return;
    }
    player->sent_volumes[channel] = value;
    const uint8_t message[] = { (uint8_t)(0xb0 | channel), 7, value };
    MidiSynth_Send(player->synth, message, sizeof(message));
}

static void M_SetVolume(MIDI_PLAYER *const player, const float volume)
{
    player->volume = volume;
    for (int channel = 0; player->playing && channel < M_CHANNELS; channel++) {
        M_SendVolume(player, channel);
    }
}

static void M_Send(MIDI_PLAYER *const player, const MIDI_EVENT *const event)
{
    const uint8_t *const data = event->data;
    if (event->size == 3 && (data[0] & 0xf0) == 0xb0 && data[1] == 7) {
        const int channel = data[0] & 0x0f;
        player->channel_volumes[channel] = data[2];
        player->sent_volumes[channel] = M_UNSENT;
        M_SendVolume(player, channel);
        return;
    }
    MidiSynth_Send(player->synth, data, event->size);
}

static void M_SetSegment(MIDI_PLAYER *const player, const uint32_t tick)
{
    player->segment_frames -= M_GetFramesTo(player, tick);
    player->segment_tick = tick;
}

static void M_Loop(MIDI_PLAYER *const player, const MIDI_LOOP *const loop)
{
    // The frames played past the end carry over into the next pass.
    M_SetSegment(player, loop->end_tick);
    player->segment_tick = loop->start_tick;
    player->looped_ticks += loop->end_tick - loop->start_tick;
    player->tempo = MidiSong_GetTempoAt(player->song, loop->start_tick);
    size_t count = 0;
    const MIDI_TEMPO *const tempos = MidiSong_GetTempos(player->song, &count);
    player->next_tempo = 0;
    while (player->next_tempo < count
           && tempos[player->next_tempo].tick <= loop->start_tick) {
        player->next_tempo++;
    }
    player->next_event = loop->start_event;
    // A restart resets the fade, but sends no volume until the song's own
    // controllers.
    if (loop->restarts) {
        player->volume = 1.0f;
        player->fading = false;
    }
}

// Plays everything due at the current frame, in tick order: tempo changes,
// then events, then the jump back at the end of the loop.
static void M_Dispatch(MIDI_PLAYER *const player)
{
    size_t event_count = 0;
    const MIDI_EVENT *const events =
        MidiSong_GetEvents(player->song, &event_count);
    size_t tempo_count = 0;
    const MIDI_TEMPO *const tempos =
        MidiSong_GetTempos(player->song, &tempo_count);
    MIDI_LOOP loop = {};
    const bool loops = MidiSong_GetLoop(player->song, &loop);
    const uint32_t last_tick = loops ? loop.end_tick : UINT32_MAX;
    const size_t last_event = loops ? loop.end_event : event_count;
    while (true) {
        const uint32_t tick = MIN(M_GetTick(player), last_tick);
        if (player->next_tempo < tempo_count
            && tempos[player->next_tempo].tick <= tick) {
            const MIDI_TEMPO *const tempo = &tempos[player->next_tempo++];
            M_SetSegment(player, tempo->tick);
            player->tempo = tempo->microseconds_per_quarter;
            continue;
        }
        if (player->next_event < last_event
            && events[player->next_event].tick <= tick) {
            M_Send(player, &events[player->next_event++]);
            continue;
        }
        if (loops && M_GetTick(player) >= loop.end_tick) {
            M_Loop(player, &loop);
            continue;
        }
        if (!loops && player->next_event == event_count) {
            player->finished = true;
        }
        return;
    }
}

// Returns the frames until the next tempo change, event or loop end.
static uint64_t M_GetFramesToNext(const MIDI_PLAYER *const player)
{
    size_t count = 0;
    uint64_t next = UINT64_MAX;
    const MIDI_EVENT *const events = MidiSong_GetEvents(player->song, &count);
    if (player->next_event < count) {
        next = events[player->next_event].tick;
    }
    const MIDI_TEMPO *const tempos = MidiSong_GetTempos(player->song, &count);
    if (player->next_tempo < count) {
        next = MIN(next, tempos[player->next_tempo].tick);
    }
    MIDI_LOOP loop = {};
    if (MidiSong_GetLoop(player->song, &loop)) {
        next = MIN(next, loop.end_tick);
    }
    if (next == UINT64_MAX) {
        return UINT64_MAX;
    }
    return M_GetFramesTo(player, (uint32_t)next) - player->segment_frames;
}

static void M_StepFade(MIDI_PLAYER *const player, const uint64_t frames)
{
    player->fade_done += frames;
    if (player->fade_done >= player->fade_frames) {
        player->fading = false;
        M_SetVolume(player, 0.0f);
        player->halted = true;
        return;
    }
    const float progress =
        (float)player->fade_done / (float)player->fade_frames;
    M_SetVolume(player, player->fade_from * (1.0f - progress));
}

static bool M_IsAdvancing(const MIDI_PLAYER *const player)
{
    return player->playing && !player->finished && !player->halted;
}

static void M_Render(MIDI_PLAYER *const player, const size_t frames)
{
    size_t done = 0;
    while (done < frames) {
        if (M_IsAdvancing(player)) {
            M_Dispatch(player);
        }
        uint64_t step = frames - done;
        const bool advancing = M_IsAdvancing(player);
        if (advancing) {
            step = MIN(step, M_GetFramesToNext(player));
        }
        if (player->fading) {
            step = MIN(step, M_FADE_STEP_FRAMES);
        }
        MidiSynth_Render(player->synth, &player->buffer[done * 2], step);
        done += step;
        if (advancing) {
            player->segment_frames += step;
        }
        if (player->fading) {
            M_StepFade(player, step);
        }
    }
}

RESULT MidiPlayer_Create(
    MIDI_SYNTH *const synth, const AUDIO_GROUP *const group,
    const ALLOCATOR *const allocator, MIDI_PLAYER **const out)
{
    *out = nullptr;
    AUDIO_LIVE *live = nullptr;
    MUST(AudioLive_Create(
        group, 1, AUDIO_LIVE_CAPACITY_FRAMES, M_PRIME_FRAMES, &live));
    MIDI_PLAYER *const player = Allocator_AllocZ(allocator, sizeof(*player));
    player->allocator = allocator;
    player->synth = synth;
    player->live = live;
    player->ticks_per_quarter = 1;
    player->tempo = MIDI_DEFAULT_TEMPO;
    player->volume = 1.0f;
    *out = player;
    return OK;
}

void MidiPlayer_SetSong(MIDI_PLAYER *const player, const MIDI_SONG *const song)
{
    MidiPlayer_Stop(player);
    player->song = song;
}

void MidiPlayer_Play(MIDI_PLAYER *const player)
{
    if (player->song == nullptr) {
        return;
    }
    if (player->playing) {
        MidiPlayer_Stop(player);
    }
    player->ticks_per_quarter = MidiSong_GetTicksPerQuarter(player->song);
    player->playing = true;
    player->finished = false;
    player->halted = false;
    player->next_event = 0;
    player->next_tempo = 0;
    player->segment_tick = 0;
    player->segment_frames = 0;
    player->tempo = MIDI_DEFAULT_TEMPO;
    player->looped_ticks = 0;
    player->volume = 1.0f;
    player->attenuation = 0;
    player->fading = false;
    for (int channel = 0; channel < M_CHANNELS; channel++) {
        player->channel_volumes[channel] = M_DEFAULT_CHANNEL_VOLUME;
        player->sent_volumes[channel] = M_UNSENT;
    }
}

void MidiPlayer_Stop(MIDI_PLAYER *const player)
{
    if (!player->playing) {
        return;
    }
    player->playing = false;
    MidiSynth_Reset(player->synth);
}

void MidiPlayer_FadeOut(MIDI_PLAYER *const player, const uint64_t nanoseconds)
{
    const uint64_t frames = nanoseconds / M_NANOSECONDS * M_SAMPLE_RATE
        + nanoseconds % M_NANOSECONDS * M_SAMPLE_RATE / M_NANOSECONDS;
    if (frames == 0) {
        player->fading = false;
        M_SetVolume(player, 0.0f);
        player->halted = true;
        return;
    }
    player->fading = true;
    player->fade_from = player->volume;
    player->fade_frames = frames;
    player->fade_done = 0;
}

void MidiPlayer_Attenuate(MIDI_PLAYER *const player, const uint8_t amount)
{
    player->attenuation = amount;
    M_SetVolume(player, player->volume);
}

float MidiPlayer_GetVolume(const MIDI_PLAYER *const player)
{
    return player->volume;
}

uint64_t MidiPlayer_GetTicks(const MIDI_PLAYER *const player)
{
    return player->looped_ticks + M_GetTick(player);
}

RESULT MidiPlayer_Advance(
    MIDI_PLAYER *const player, const uint64_t elapsed_nanoseconds)
{
    FAIL_IF(
        elapsed_nanoseconds < player->elapsed_nanoseconds,
        "MIDI player time moved backward");
    player->elapsed_nanoseconds = elapsed_nanoseconds;
    const uint64_t target = elapsed_nanoseconds / M_NANOSECONDS * M_SAMPLE_RATE
        + elapsed_nanoseconds % M_NANOSECONDS * M_SAMPLE_RATE / M_NANOSECONDS;
    while (player->rendered_frames < target) {
        const uint64_t remaining = target - player->rendered_frames;
        const size_t frames =
            remaining < M_BLOCK_FRAMES ? (size_t)remaining : M_BLOCK_FRAMES;
        player->rendered_frames += frames;
        M_Render(player, frames);
        const float *const buses[] = { player->buffer };
        MUST(AudioLive_Submit(player->live, buses, (uint32_t)frames));
    }
    return OK;
}

void MidiPlayer_Destroy(MIDI_PLAYER *const player)
{
    if (player == nullptr) {
        return;
    }
    MidiPlayer_Stop(player);
    AudioLive_Destroy(player->live);
    Allocator_Free(player->allocator, player, sizeof(*player));
}

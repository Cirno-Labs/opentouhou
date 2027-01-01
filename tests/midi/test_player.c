#include "tests/midi/fakes/synth.h"
#include "tests/test.h"

#include "core/audio.h"
#include "midi/player.h"
#include "midi/song.h"

// At 480 ticks per quarter and the default tempo, a tick lasts 50 frames.
#define M_FRAMES_PER_TICK 50
#define M_SECOND 1000000000ull

typedef struct {
    MIDI_SYNTH *synth;
    MIDI_PLAYER *player;
    MIDI_SONG *song;
} M_FIXTURE;

static void M_Check(const RESULT result)
{
    CHECK(Result_Log(result, LOG_LEVEL_ERROR));
}

static void M_Open(M_FIXTURE *const fixture)
{
    const AUDIO_GROUP group = AUDIO_GROUP_MUSIC;
    *fixture = (M_FIXTURE) {};
    M_Check(Audio_Init());
    M_Check(
        MidiSynth_Create(nullptr, nullptr, &g_HeapAllocator, &fixture->synth));
    M_Check(MidiPlayer_Create(
        fixture->synth, &group, &g_HeapAllocator, &fixture->player));
    M_Check(MidiSong_Create(480, &g_HeapAllocator, &fixture->song));
}

static void M_Close(M_FIXTURE *const fixture)
{
    MidiPlayer_Destroy(fixture->player);
    MidiSynth_Destroy(fixture->synth);
    MidiSong_Free(fixture->song);
    Audio_Shutdown();
}

static void M_AddNote(
    M_FIXTURE *const fixture, const uint32_t tick, const uint8_t note)
{
    const uint8_t data[] = { 0x90, note, 0x64 };
    M_Check(MidiSong_AddEvent(fixture->song, tick, data, sizeof(data)));
}

static void M_AddController(
    M_FIXTURE *const fixture, const uint32_t tick, const uint8_t controller)
{
    const uint8_t data[] = { 0xb0, controller, 0 };
    M_Check(MidiSong_AddEvent(fixture->song, tick, data, sizeof(data)));
}

static void M_Play(M_FIXTURE *const fixture)
{
    M_Check(MidiSong_Finish(fixture->song));
    MidiPlayer_SetSong(fixture->player, fixture->song);
    MidiPlayer_Play(fixture->player);
}

static void M_CheckMessage(
    const int32_t index, const uint8_t status, const uint8_t value,
    const uint64_t frame)
{
    const FAKE_SYNTH_MESSAGE *const message = &fake_Synth.messages[index];
    CHECK_EQ_INT(message->data[0], status);
    CHECK_EQ_INT(message->data[1], value);
    CHECK_EQ_INT(message->frame, frame);
}

static void M_CheckNote(
    const int32_t index, const uint8_t note, const uint64_t frame)
{
    M_CheckMessage(index, 0x90, note, frame);
}

static int32_t M_CountNotes(void)
{
    int32_t count = 0;
    for (int32_t i = 0; i < fake_Synth.message_count; i++) {
        count += fake_Synth.messages[i].data[0] == 0x90;
    }
    return count;
}

TEST(plays_events_on_time_across_tempo_changes)
{
    M_FIXTURE fixture;
    M_Open(&fixture);
    M_AddNote(&fixture, 0, 1);
    M_AddNote(&fixture, 480, 2);
    M_AddNote(&fixture, 960, 3);
    M_AddNote(&fixture, 1920, 4);
    M_Check(MidiSong_AddTempo(fixture.song, 480, MIDI_DEFAULT_TEMPO / 2));
    M_Play(&fixture);
    M_Check(MidiPlayer_Advance(fixture.player, M_SECOND));

    CHECK_EQ_INT(fake_Synth.rendered_frames, 48000);
    CHECK_EQ_INT(fake_Synth.message_count, 3);
    M_CheckNote(0, 1, 0);
    M_CheckNote(1, 2, 480 * M_FRAMES_PER_TICK);
    M_CheckNote(2, 3, 480 * M_FRAMES_PER_TICK + 480 * M_FRAMES_PER_TICK / 2);
    CHECK_EQ_INT(MidiPlayer_GetTicks(fixture.player), 1440);
    M_Close(&fixture);
}

TEST(jumps_back_between_the_events_of_a_tick)
{
    M_FIXTURE fixture;
    M_Open(&fixture);
    M_AddNote(&fixture, 0, 1);
    M_AddNote(&fixture, 480, 2);
    M_AddController(&fixture, 480, 2);
    M_AddNote(&fixture, 480, 3);
    M_AddController(&fixture, 960, 4);
    M_AddNote(&fixture, 960, 4);
    M_AddNote(&fixture, 1200, 5);
    MidiSong_SetLoop(fixture.song, 2, 4);
    M_Play(&fixture);
    M_Check(MidiPlayer_Advance(fixture.player, M_SECOND * 3 / 2));
    // The note before the loop start plays once, and the notes after the
    // loop end never play.
    CHECK_EQ_INT(fake_Synth.message_count, 6);
    M_CheckNote(0, 1, 0);
    M_CheckNote(1, 2, 480 * M_FRAMES_PER_TICK);
    M_CheckMessage(2, 0xb0, 2, 480 * M_FRAMES_PER_TICK);
    M_CheckNote(3, 3, 480 * M_FRAMES_PER_TICK);
    M_CheckMessage(4, 0xb0, 4, 960 * M_FRAMES_PER_TICK);
    M_CheckNote(5, 3, 960 * M_FRAMES_PER_TICK);
    CHECK_EQ_INT(MidiPlayer_GetTicks(fixture.player), 1440);
    M_Close(&fixture);
}

TEST(stops_after_the_last_event_without_a_loop)
{
    M_FIXTURE fixture;
    M_Open(&fixture);
    M_AddNote(&fixture, 0, 1);
    M_AddNote(&fixture, 240, 2);
    M_Play(&fixture);
    M_Check(MidiPlayer_Advance(fixture.player, M_SECOND));
    CHECK_EQ_INT(fake_Synth.message_count, 2);
    CHECK_EQ_INT(MidiPlayer_GetTicks(fixture.player), 240);
    M_Close(&fixture);
}

TEST(fades_through_the_volume_controllers)
{
    M_FIXTURE fixture;
    M_Open(&fixture);
    const uint8_t volume[] = { 0xb0, 7, 80 };
    M_Check(MidiSong_AddEvent(fixture.song, 0, volume, sizeof(volume)));
    M_Play(&fixture);
    MidiPlayer_FadeOut(fixture.player, M_SECOND / 2);
    M_Check(MidiPlayer_Advance(fixture.player, M_SECOND / 4));
    const float half = MidiPlayer_GetVolume(fixture.player);
    CHECK(half > 0.45f && half < 0.55f);
    M_Check(MidiPlayer_Advance(fixture.player, M_SECOND));
    CHECK(MidiPlayer_GetVolume(fixture.player) == 0.0f);

    // Each channel's volume only falls, from its song value to 0.
    uint8_t last[16];
    for (int channel = 0; channel < 16; channel++) {
        last[channel] = channel == 0 ? 80 : 100;
    }
    CHECK_EQ_INT(fake_Synth.messages[0].data[2], 80);
    for (int32_t i = 1; i < fake_Synth.message_count; i++) {
        const FAKE_SYNTH_MESSAGE *const message = &fake_Synth.messages[i];
        const int channel = message->data[0] & 0x0f;
        CHECK_EQ_INT(message->data[0] & 0xf0, 0xb0);
        CHECK_EQ_INT(message->data[1], 7);
        CHECK(message->data[2] < last[channel]);
        last[channel] = message->data[2];
    }
    for (int channel = 0; channel < 16; channel++) {
        CHECK_EQ_INT(last[channel], 0);
    }
    M_Close(&fixture);
}

TEST(halts_after_a_fade_to_silence)
{
    M_FIXTURE fixture;
    M_Open(&fixture);
    M_AddNote(&fixture, 0, 1);
    M_AddNote(&fixture, 480, 2);
    M_AddNote(&fixture, 960, 3);
    M_Play(&fixture);
    MidiPlayer_FadeOut(fixture.player, M_SECOND / 4);
    M_Check(MidiPlayer_Advance(fixture.player, M_SECOND));
    CHECK_EQ_INT(M_CountNotes(), 1);
    CHECK_EQ_INT(MidiPlayer_GetTicks(fixture.player), 240);
    CHECK_EQ_INT(fake_Synth.rendered_frames, 48000);

    // The song stays halted until it plays again.
    M_Check(MidiPlayer_Advance(fixture.player, M_SECOND * 3 / 2));
    CHECK_EQ_INT(M_CountNotes(), 1);
    MidiPlayer_Play(fixture.player);
    M_Check(MidiPlayer_Advance(fixture.player, M_SECOND * 5 / 2));
    CHECK_EQ_INT(M_CountNotes(), 3);
    CHECK_EQ_INT(MidiPlayer_GetTicks(fixture.player), 960);
    M_Close(&fixture);
}

TEST(stops_and_restarts)
{
    M_FIXTURE fixture;
    M_Open(&fixture);
    MidiPlayer_Play(fixture.player);
    MidiPlayer_Stop(fixture.player);
    CHECK_EQ_INT(fake_Synth.resets, 0);

    M_AddNote(&fixture, 0, 1);
    M_AddNote(&fixture, 480, 2);
    M_Play(&fixture);
    M_Check(MidiPlayer_Advance(fixture.player, M_SECOND / 4));
    MidiPlayer_Stop(fixture.player);
    CHECK_EQ_INT(fake_Synth.resets, 1);
    M_Check(MidiPlayer_Advance(fixture.player, M_SECOND));
    CHECK_EQ_INT(fake_Synth.message_count, 1);

    MidiPlayer_Play(fixture.player);
    M_Check(MidiPlayer_Advance(fixture.player, M_SECOND * 2));
    CHECK_EQ_INT(fake_Synth.message_count, 3);
    M_CheckNote(1, 1, 48000);
    M_CheckNote(2, 2, 48000 + 480 * M_FRAMES_PER_TICK);
    CHECK(!Result_Ignore(MidiPlayer_Advance(fixture.player, M_SECOND)));
    M_Close(&fixture);
    MidiPlayer_Destroy(nullptr);
}

TEST(attenuates_the_volume_controllers)
{
    M_FIXTURE fixture;
    M_Open(&fixture);
    const uint8_t volume[] = { 0xb1, 7, 80 };
    M_Check(MidiSong_AddEvent(fixture.song, 0, volume, sizeof(volume)));
    M_Play(&fixture);
    M_Check(MidiPlayer_Advance(fixture.player, M_SECOND / 100));
    fake_Synth.message_count = 0;

    MidiPlayer_Attenuate(fixture.player, 90);
    CHECK_EQ_INT(fake_Synth.message_count, 16);
    CHECK_EQ_INT(fake_Synth.messages[0].data[2], 10);
    CHECK_EQ_INT(fake_Synth.messages[1].data[2], 0);
    M_Close(&fixture);
}

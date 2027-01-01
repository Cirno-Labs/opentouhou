#include "tests/midi/fakes/synth.h"
#include "tests/test.h"
#include "tests/test_dir.h"

#include "core/audio.h"
#include "core/base/memory.h"
#include "core/vfs/mount.h"
#include "midi/session.h"
#include "pc98/midi_override.h"

#define M_SECOND 1000000000ull

// Is a format 0 song without a loop at 480 ticks per quarter and 120 beats
// a minute: one note from tick 0 to tick 480.
static const uint8_t m_Plain[] = {
    'M',  'T',  'h',  'd',  0,    0,    0,    6,    0,    0,  0,
    1,    0x01, 0xe0, 'M',  'T',  'r',  'k',  0,    0,    0,  20,
    0x00, 0xff, 0x51, 0x03, 0x07, 0xa1, 0x20, 0x00, 0x90, 60, 100,
    0x83, 0x60, 0x80, 60,   0,    0x00, 0xff, 0x2f, 0x00,
};

static const MIDI_SETTINGS m_Settings = {};

typedef struct {
    char *directory;
    VFS *files;
    MIDI_SESSION *session;
} M_FIXTURE;

static void M_Open(M_FIXTURE *const fixture, const char *const name)
{
    fixture->directory = TestDir_Prepare(name);
    char *const path = TestDir_Join(fixture->directory, "st00.mid");
    TestDir_Write(path, m_Plain, sizeof(m_Plain));
    Mem_Free(path);
    fixture->files = Vfs_Create(&g_HeapAllocator);
    const RESULT mounted =
        Vfs_MountDir(fixture->files, "midi", fixture->directory, 0, false);
    CHECK(Result_Log(mounted, LOG_LEVEL_ERROR));
    CHECK(Result_Log(Audio_Init(), LOG_LEVEL_ERROR));
    fixture->session =
        MidiOverride_Create(&m_Settings, fixture->files, &g_HeapAllocator);
}

static void M_Close(M_FIXTURE *const fixture)
{
    MidiSession_Destroy(fixture->session);
    Audio_Shutdown();
    Vfs_Destroy(fixture->files);
    Mem_Free(fixture->directory);
}

// Loads name's song into the fixture's session.
static void M_Load(M_FIXTURE *const fixture, const char *const name)
{
    const RESULT loaded = MidiOverride_Load(fixture->session, name);
    CHECK(Result_Log(loaded, LOG_LEVEL_ERROR));
}

// Returns the number of note-ons the synth played.
static int32_t M_CountNotes(void)
{
    int32_t found = 0;
    for (int32_t i = 0; i < fake_Synth.message_count; i++) {
        const FAKE_SYNTH_MESSAGE *const message = &fake_Synth.messages[i];
        if (message->data[0] == 0x90 && message->data[2] != 0) {
            found++;
        }
    }
    return found;
}

TEST(plays_only_the_songs_that_the_mod_holds)
{
    M_FIXTURE fixture;
    M_Open(&fixture, "pc98_midi_override_songs");
    M_Load(&fixture, "st01");
    CHECK(MidiSession_GetSong(fixture.session) == nullptr);
    M_Load(&fixture, "st00");
    CHECK(MidiSession_GetSong(fixture.session) != nullptr);
    MidiSession_Play(fixture.session);
    MidiSession_Advance(fixture.session, M_SECOND * 21 / 10);
    // The song starts over each quarter note: five notes in 2.1 seconds.
    CHECK_EQ_INT(M_CountNotes(), 5);
    CHECK_EQ_INT(MidiOverride_GetMeasure(fixture.session), 1);
    MidiSession_Stop(fixture.session);
    MidiSession_Advance(fixture.session, M_SECOND * 3);
    CHECK_EQ_INT(M_CountNotes(), 5);
    M_Close(&fixture);
}

TEST(a_pmd_fade_takes_as_long_as_pmd_s)
{
    M_FIXTURE fixture;
    M_Open(&fixture, "pc98_midi_override_fade");
    M_Load(&fixture, "st00");
    MidiSession_Play(fixture.session);
    // Speed 64 takes 4 steps of eight Timer A ticks, 0.295 seconds, within
    // the song's first 0.5-second pass.
    MidiOverride_FadePmd(fixture.session, 64);
    MidiSession_Advance(fixture.session, M_SECOND / 4);
    CHECK(MidiSession_GetVolume(fixture.session) > 0.0f);
    MidiSession_Advance(fixture.session, M_SECOND * 35 / 100);
    CHECK(MidiSession_GetVolume(fixture.session) <= 0.0f);
    MidiSession_Play(fixture.session);
    CHECK(MidiSession_GetVolume(fixture.session) > 0.0f);
    M_Close(&fixture);
}

TEST(a_song_is_found_by_its_fm_file_name)
{
    M_FIXTURE fixture;
    M_Open(&fixture, "pc98_midi_override_name");
    MIDI_SONG *song = nullptr;
    const RESULT found = MidiOverride_LoadSong(
        fixture.files, "ST00.MDT", &g_HeapAllocator, &song);
    CHECK(Result_Log(found, LOG_LEVEL_ERROR));
    CHECK(song != nullptr);
    MidiSong_Free(song);
    const RESULT missing =
        MidiOverride_LoadSong(fixture.files, "st01.m", &g_HeapAllocator, &song);
    CHECK(Result_Log(missing, LOG_LEVEL_ERROR));
    CHECK(song == nullptr);
    M_Close(&fixture);
}

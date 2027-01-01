#include "tests/midi/fakes/synth.h"
#include "tests/test.h"
#include "tests/test_dir.h"

#include "core/audio.h"
#include "core/base/memory.h"
#include "core/vfs/mount.h"
#include "midi/session.h"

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
    fake_SynthFails = false;
    fixture->directory = TestDir_Prepare(name);
    char *const path = TestDir_Join(fixture->directory, "song.mid");
    TestDir_Write(path, m_Plain, sizeof(m_Plain));
    Mem_Free(path);
    fixture->files = Vfs_Create(&g_HeapAllocator);
    const RESULT mounted =
        Vfs_MountDir(fixture->files, "bgm", fixture->directory, 0, false);
    CHECK(Result_Log(mounted, LOG_LEVEL_ERROR));
    CHECK(Result_Log(Audio_Init(), LOG_LEVEL_ERROR));
    // The loop options make a song without markers start over at its end.
    const MIDI_SMF_OPTIONS options = MidiSession_GetLoopOptions();
    fixture->session = MidiSession_Create(
        &m_Settings, fixture->files, &options, "MIDI plays nothing",
        &g_HeapAllocator);
}

static void M_Close(M_FIXTURE *const fixture)
{
    MidiSession_Destroy(fixture->session);
    Audio_Shutdown();
    Vfs_Destroy(fixture->files);
    Mem_Free(fixture->directory);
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

TEST(time_starts_at_the_open)
{
    M_FIXTURE fixture;
    M_Open(&fixture, "midi_session_open");
    MidiSession_Advance(fixture.session, M_SECOND * 5);
    CHECK(Result_Log(
        MidiSession_Load(fixture.session, "bgm/song.mid"), LOG_LEVEL_ERROR));
    CHECK(MidiSession_GetTicks(fixture.session) == 0);
    CHECK(Result_Log(MidiSession_Open(fixture.session), LOG_LEVEL_ERROR));
    MidiSession_Play(fixture.session);
    MidiSession_Advance(fixture.session, M_SECOND * 5 + M_SECOND * 21 / 10);
    // The song starts over each quarter note: five notes in 2.1 seconds.
    CHECK_EQ_INT(M_CountNotes(), 5);
    MidiSession_Stop(fixture.session);
    MidiSession_Advance(fixture.session, M_SECOND * 9);
    CHECK_EQ_INT(M_CountNotes(), 5);
    M_Close(&fixture);
}

TEST(a_fade_ends_in_silence)
{
    M_FIXTURE fixture;
    M_Open(&fixture, "midi_session_fade");
    CHECK(Result_Log(MidiSession_Open(fixture.session), LOG_LEVEL_ERROR));
    CHECK(Result_Log(
        MidiSession_Load(fixture.session, "bgm/song.mid"), LOG_LEVEL_ERROR));
    MidiSession_Play(fixture.session);
    MidiSession_FadeOut(fixture.session, 0.5f);
    MidiSession_Advance(fixture.session, M_SECOND / 4);
    CHECK(MidiSession_GetVolume(fixture.session) > 0.0f);
    MidiSession_Advance(fixture.session, M_SECOND * 6 / 10);
    CHECK(MidiSession_GetVolume(fixture.session) <= 0.0f);
    MidiSession_Play(fixture.session);
    CHECK(MidiSession_GetVolume(fixture.session) == 1.0f);
    M_Close(&fixture);
}

TEST(a_failed_open_drops_the_song_and_stays_failed)
{
    M_FIXTURE fixture;
    M_Open(&fixture, "midi_session_fail");
    fake_SynthFails = true;
    CHECK(Result_Log(
        MidiSession_Load(fixture.session, "bgm/song.mid"), LOG_LEVEL_ERROR));
    CHECK(!Result_Ignore(MidiSession_Open(fixture.session)));
    CHECK(MidiSession_HasFailed(fixture.session));
    CHECK(MidiSession_GetSong(fixture.session) == nullptr);
    fake_SynthFails = false;
    CHECK(!Result_Ignore(MidiSession_Open(fixture.session)));
    M_Close(&fixture);
}

TEST(a_missing_file_leaves_no_song)
{
    M_FIXTURE fixture;
    M_Open(&fixture, "midi_session_missing");
    CHECK(Result_Log(
        MidiSession_Load(fixture.session, "bgm/song.mid"), LOG_LEVEL_ERROR));
    CHECK(!Result_Ignore(MidiSession_Load(fixture.session, "bgm/other.mid")));
    CHECK(MidiSession_GetSong(fixture.session) == nullptr);
    M_Close(&fixture);
}

TEST(a_mod_song_is_found_by_its_stem)
{
    M_FIXTURE fixture;
    M_Open(&fixture, "midi_session_mod");
    VFS *const files = MidiSession_GetFiles(fixture.session);
    const RESULT mounted =
        Vfs_MountDir(files, "midi", fixture.directory, 0, false);
    CHECK(Result_Log(mounted, LOG_LEVEL_ERROR));
    char path[MIDI_SESSION_PATH_SIZE];
    CHECK(MidiSession_FindMod(files, "bgm/song.wav", path));
    CHECK(strcmp(path, "midi/song.mid") == 0);
    CHECK(MidiSession_FindMod(files, "song", path));
    CHECK(!MidiSession_FindMod(files, "bgm/other.wav", path));
    M_Close(&fixture);
}

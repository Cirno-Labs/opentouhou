#include "tests/midi/fakes/synth.h"
#include "tests/test.h"
#include "tests/test_dir.h"

#include "core/audio.h"
#include "core/base/memory.h"
#include "core/vfs/mount.h"
#include "midi/session.h"
#include "stg/midi_music.h"

// Is the frame of the songs' loop end, tick 480: a quarter note at 500000
// microseconds read in base 257 lasts 503752 microseconds, 24180.1 frames,
// which each pass rounds up.
#define M_LOOP_FRAME 24181

// Is a format 0 song at 480 ticks per quarter. It sets the tempo, marks the
// loop start and plays a note at tick 0, and ends the loop at tick 480.
static const uint8_t m_Song[] = {
    'M',  'T',  'h',  'd',  0,    0,    0,    6,    0,    0,    0,    1,
    0x01, 0xe0, 'M',  'T',  'r',  'k',  0,    0,    0,    24,   0x00, 0xff,
    0x51, 0x03, 0x07, 0xa1, 0x20, 0x00, 0xb0, 0x02, 0x00, 0x00, 0x90, 60,
    100,  0x83, 0x60, 0xb0, 0x04, 0x00, 0x00, 0xff, 0x2f, 0x00,
};

// Is a format 0 song without a loop: one note from tick 0 to tick 480.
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
    // Counts the ticks played since the session was created.
    uint64_t ticks;
} M_FIXTURE;

static void M_Open(M_FIXTURE *const fixture, const char *const name)
{
    fixture->directory = TestDir_Prepare(name);
    char *const path = TestDir_Join(fixture->directory, "song.mid");
    TestDir_Write(path, m_Song, sizeof(m_Song));
    Mem_Free(path);
    char *const plain = TestDir_Join(fixture->directory, "plain.mid");
    TestDir_Write(plain, m_Plain, sizeof(m_Plain));
    Mem_Free(plain);
    fixture->files = Vfs_Create(&g_HeapAllocator);
    const RESULT mounted =
        Vfs_MountDir(fixture->files, "bgm", fixture->directory, 0, false);
    CHECK(Result_Log(mounted, LOG_LEVEL_ERROR));
    CHECK(Result_Log(Audio_Init(), LOG_LEVEL_ERROR));
    fixture->session =
        MidiMusic_Create(&m_Settings, fixture->files, &g_HeapAllocator);
    fixture->ticks = 0;
}

static void M_Close(M_FIXTURE *const fixture)
{
    MidiSession_Destroy(fixture->session);
    Audio_Shutdown();
    Vfs_Destroy(fixture->files);
    Mem_Free(fixture->directory);
}

// Plays path's song, which must open.
static void M_Play(M_FIXTURE *const fixture, const char *const path)
{
    const RESULT played = MidiMusic_Play(fixture->session, path);
    CHECK(Result_Log(played, LOG_LEVEL_ERROR));
}

static void M_Tick(M_FIXTURE *const fixture, const int32_t ticks)
{
    for (int32_t i = 0; i < ticks; i++) {
        fixture->ticks++;
        MidiMusic_Advance(fixture->session, fixture->ticks);
    }
}

// Returns the frame of note-on number index, or UINT64_MAX without one.
static uint64_t M_NoteFrame(const int32_t index)
{
    int32_t found = 0;
    for (int32_t i = 0; i < fake_Synth.message_count; i++) {
        const FAKE_SYNTH_MESSAGE *const message = &fake_Synth.messages[i];
        if (message->data[0] != 0x90 || message->data[2] == 0) {
            continue;
        }
        if (found == index) {
            return message->frame;
        }
        found++;
    }
    return UINT64_MAX;
}

TEST(plays_the_mid_file_named_like_the_path_and_loops_on_controller_4)
{
    M_FIXTURE fixture;
    M_Open(&fixture, "stg_midi_music_loop");
    M_Play(&fixture, "bgm/song.wav");
    M_Tick(&fixture, 90);
    CHECK_EQ_INT(M_NoteFrame(0), 0);
    CHECK_EQ_INT(M_NoteFrame(1), M_LOOP_FRAME);
    CHECK_EQ_INT(M_NoteFrame(2), 2 * M_LOOP_FRAME);
    M_Close(&fixture);
}

TEST(a_song_without_a_loop_starts_over)
{
    M_FIXTURE fixture;
    M_Open(&fixture, "stg_midi_music_restart");
    M_Play(&fixture, "bgm/plain.wav");
    M_Tick(&fixture, 60);
    CHECK_EQ_INT(M_NoteFrame(0), 0);
    CHECK_EQ_INT(M_NoteFrame(1), M_LOOP_FRAME);
    M_Close(&fixture);
}

TEST(a_restart_cancels_the_fade)
{
    M_FIXTURE fixture;
    M_Open(&fixture, "stg_midi_music_restart_fade");
    M_Play(&fixture, "bgm/plain.wav");
    M_Tick(&fixture, 1);
    // Without the reset, this fade would halt the song at frame 34400.
    MidiSession_FadeOut(fixture.session, 0.7f);
    M_Tick(&fixture, 120);
    CHECK(M_NoteFrame(2) != UINT64_MAX);
    M_Close(&fixture);
}

TEST(a_mod_midi_file_overrides_the_song)
{
    M_FIXTURE fixture;
    M_Open(&fixture, "stg_midi_music_mod");
    char *const mod = TestDir_Prepare("stg_midi_music_mod_files");
    char *const path = TestDir_Join(mod, "other.mid");
    TestDir_Write(path, m_Plain, sizeof(m_Plain));
    const RESULT mounted = Vfs_MountDir(fixture.files, "midi", mod, 0, false);
    CHECK(Result_Log(mounted, LOG_LEVEL_ERROR));
    M_Play(&fixture, "bgm/other.wav");
    M_Tick(&fixture, 1);
    CHECK_EQ_INT(M_NoteFrame(0), 0);
    M_Close(&fixture);
    Mem_Free(path);
    Mem_Free(mod);
}

TEST(a_missing_file_plays_silence)
{
    M_FIXTURE fixture;
    M_Open(&fixture, "stg_midi_music_missing");
    M_Play(&fixture, "bgm/other.wav");
    M_Tick(&fixture, 60);
    CHECK(M_NoteFrame(0) == UINT64_MAX);
    M_Close(&fixture);
}

TEST(a_fade_out_halts_the_song)
{
    M_FIXTURE fixture;
    M_Open(&fixture, "stg_midi_music_fade");
    M_Play(&fixture, "bgm/song.mid");
    M_Tick(&fixture, 1);
    MidiSession_FadeOut(fixture.session, 0.1f);
    M_Tick(&fixture, 60);
    CHECK(M_NoteFrame(0) == 0);
    CHECK(M_NoteFrame(1) == UINT64_MAX);
    M_Close(&fixture);
}

TEST(stop_turns_off_the_song)
{
    M_FIXTURE fixture;
    M_Open(&fixture, "stg_midi_music_stop");
    M_Play(&fixture, "bgm/song.mid");
    M_Tick(&fixture, 1);
    MidiSession_Stop(fixture.session);
    M_Tick(&fixture, 60);
    CHECK(M_NoteFrame(1) == UINT64_MAX);
    M_Close(&fixture);
}

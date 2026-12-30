#include "replay/harness/audio_events.h"
#include "tests/test.h"

#include "core/base/memory.h"
#include "core/base/utils.h"
#include "core/io/reader.h"
#include "core/io/writer.h"

#include <string.h>

#define M_ARENA_SIZE (64 * 1024)

static RESULT M_Read(
    const char *const text, ARENA *const arena, AUDIO_EVENT **const events,
    size_t *const count)
{
    READER reader;
    Reader_OpenBuffer(&reader, text, strlen(text), "audio.txt");
    const RESULT result = AudioEvents_Read(&reader, arena, events, count);
    Reader_Close(&reader);
    return result;
}

TEST(a_track_name_drops_the_folder_and_the_extension)
{
    char name[AUDIO_TRACK_SIZE];
    AudioEvents_TrackName("bgm/th07_13b.mid", name);
    CHECK_EQ_STR(name, "th07_13b");
    AudioEvents_TrackName("BGM\\TH07_01.WAV", name);
    CHECK_EQ_STR(name, "th07_01");
    AudioEvents_TrackName("plain", name);
    CHECK_EQ_STR(name, "plain");
    AudioEvents_TrackName("", name);
    CHECK_EQ_STR(name, "");
    AudioEvents_TrackName("a_track_name_that_is_far_too_long_to_fit.wav", name);
    CHECK_EQ_INT(strlen(name), AUDIO_TRACK_SIZE - 1);
}

TEST(events_round_trip_as_text)
{
    const AUDIO_EVENT events[] = {
        { .frame = 3, .kind = AUDIO_EVENT_MUSIC_PLAY, .track = "th07_01" },
        { .frame = 3, .kind = AUDIO_EVENT_EFFECT, .arg = 10 },
        { .frame = 4, .kind = AUDIO_EVENT_EFFECT_STOP, .arg = 10 },
        { .frame = 40, .kind = AUDIO_EVENT_MUSIC_FADE, .arg = 180 },
        { .frame = 41, .kind = AUDIO_EVENT_MUSIC_PAUSE },
        { .frame = 42, .kind = AUDIO_EVENT_MUSIC_RESUME },
        { .frame = 43, .kind = AUDIO_EVENT_MUSIC_FADE_IN, .arg = 120 },
        { .frame = 44, .kind = AUDIO_EVENT_MUSIC_FADE_DOWN, .arg = 60 },
        { .frame = 45, .kind = AUDIO_EVENT_MUSIC_FADE_UP, .arg = 60 },
        { .frame = 50, .kind = AUDIO_EVENT_MUSIC_STOP },
        { .frame = 51, .kind = AUDIO_EVENT_MUSIC_PLAY },
    };
    WRITER writer;
    Writer_OpenBuffer(&writer, &g_HeapAllocator, nullptr);
    AudioEvents_Write(&writer, events, ARRAY_SIZE(events));
    Writer_WriteU8(&writer, 0);
    size_t size;
    char *const text = (char *)Writer_TakeBuffer(&writer, &size);
    Result_Ignore(Writer_Close(&writer));
    CHECK_EQ_STR(
        text,
        "3 play th07_01\n"
        "3 effect 10\n"
        "4 effect_stop 10\n"
        "40 fade 180\n"
        "41 pause\n"
        "42 resume\n"
        "43 fade_in 120\n"
        "44 fade_down 60\n"
        "45 fade_up 60\n"
        "50 stop\n"
        "51 play\n");
    ARENA arena;
    Arena_Create(&arena, "test", M_ARENA_SIZE);
    AUDIO_EVENT *read;
    size_t count;
    CHECK(Result_Ignore(M_Read(text, &arena, &read, &count)));
    CHECK_EQ_INT(count, ARRAY_SIZE(events));
    CHECK(memcmp(read, events, sizeof(events)) == 0);
    Allocator_Free(&g_HeapAllocator, text, size);
    Arena_Free(&arena);
}

TEST(an_empty_file_holds_no_events)
{
    ARENA arena;
    Arena_Create(&arena, "test", M_ARENA_SIZE);
    AUDIO_EVENT *read;
    size_t count = 1;
    CHECK(Result_Ignore(M_Read("", &arena, &read, &count)));
    CHECK_EQ_INT(count, 0);
    CHECK(Result_Ignore(M_Read("# none\n\n", &arena, &read, &count)));
    CHECK_EQ_INT(count, 0);
    Arena_Free(&arena);
}

TEST(a_bad_line_fails)
{
    static const char *const bad[] = {
        "3\n",
        "x effect 1\n",
        "3 boom\n",
        "3 effect\n",
        "3 effect x\n",
        "3 fade 1 2\n",
        "3 stop now\n",
        "3 play a b\n",
        "3 play a_track_name_that_is_far_too_long_to_fit\n",
        "5 stop\n4 stop\n",
    };
    ARENA arena;
    Arena_Create(&arena, "test", M_ARENA_SIZE);
    for (size_t i = 0; i < ARRAY_SIZE(bad); i++) {
        AUDIO_EVENT *read;
        size_t count;
        CHECK(!Result_Ignore(M_Read(bad[i], &arena, &read, &count)));
    }
    Arena_Free(&arena);
}

TEST(an_event_formats_as_its_line)
{
    const AUDIO_EVENT play = {
        .frame = 7,
        .kind = AUDIO_EVENT_MUSIC_PLAY,
        .track = "th07_13b",
    };
    char line[AUDIO_EVENT_LINE_SIZE];
    CHECK_EQ_INT(AudioEvents_Format(&play, line, sizeof(line)), 15);
    CHECK_EQ_STR(line, "7 play th07_13b");
    char short_line[5];
    CHECK_EQ_INT(AudioEvents_Format(&play, short_line, sizeof(short_line)), 4);
    CHECK_EQ_STR(short_line, "7 pl");
}

TEST(a_queue_gives_its_events_in_order_and_drops_those_past_its_size)
{
    static AUDIO_QUEUE queue;
    for (int32_t i = 0; i <= AUDIO_QUEUE_SIZE; i++) {
        AudioQueue_Add(&queue, AUDIO_EVENT_EFFECT, i, nullptr);
    }
    AudioQueue_Add(&queue, AUDIO_EVENT_MUSIC_PLAY, 0, "th07_01");
    CHECK_EQ_INT(queue.count, AUDIO_QUEUE_SIZE);
    AUDIO_EVENT out[3];
    CHECK_EQ_INT(AudioQueue_Take(&queue, out, 3), 3);
    CHECK_EQ_INT(out[0].arg, 0);
    CHECK_EQ_INT(out[2].arg, 2);
    CHECK_EQ_INT(queue.count, AUDIO_QUEUE_SIZE - 3);
    CHECK_EQ_INT(queue.events[0].arg, 3);
    AudioQueue_Add(&queue, AUDIO_EVENT_MUSIC_PLAY, 0, "th07_01");
    CHECK_EQ_STR(queue.events[queue.count - 1].track, "th07_01");
}

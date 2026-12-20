#include "replay/harness/frame_ring.h"
#include "tests/test.h"
#include "tests/test_dir.h"

#include "core/base/memory.h"

// Waits a little for the other side in every test, which runs both sides
// in one thread.
static const FRAME_RING_LIMITS m_Limits = { .start_ms = 50, .stall_ms = 50 };

// Opens both sides of the file name in a directory of its own.
static void M_OpenBoth(
    const char *const name, FRAME_RING **const writer,
    FRAME_RING **const reader)
{
    char *const dir = TestDir_Prepare(name);
    char *const path = TestDir_Join(dir, "ring.bin");
    CHECK(Result_Ignore(
        FrameRing_Open(path, FRAME_RING_WRITER, 2, 1, m_Limits, writer)));
    CHECK(Result_Ignore(
        FrameRing_Open(path, FRAME_RING_READER, 2, 1, m_Limits, reader)));
    Mem_Free(path);
    Mem_Free(dir);
}

static bool M_Publish(
    FRAME_RING *const ring, IMAGE *const screen, const uint8_t mark)
{
    screen->pixels[0] = mark;
    bool ended = true;
    const RESULT published = FrameRing_Publish(ring, screen, mark, &ended);
    return Result_Ignore(published) && !ended;
}

// Returns the mark of the next frame, or -1 when none comes or the
// skipped calcs that came with it are not its mark.
static int32_t M_Receive(FRAME_RING *const ring)
{
    IMAGE frame;
    uint32_t skipped_calcs = 0;
    bool ended = true;
    const RESULT received =
        FrameRing_Receive(ring, &frame, &skipped_calcs, &ended);
    if (!Result_Ignore(received) || ended) {
        return -1;
    }
    const int32_t mark = frame.pixels[0];
    if (skipped_calcs != (uint32_t)mark) {
        return -1;
    }
    FrameRing_Release(ring);
    return mark;
}

TEST(frames_go_round_the_ring_in_order)
{
    FRAME_RING *writer;
    FRAME_RING *reader;
    M_OpenBoth("frame_ring_order", &writer, &reader);
    IMAGE screen = Image_Create(2, 1, &g_HeapAllocator);
    uint8_t sent = 0;
    uint8_t taken = 0;
    // Fills the ring and empties it three times, then goes one by one.
    for (int32_t round = 0; round < 3; round++) {
        for (int32_t i = 0; i < 4; i++) {
            CHECK(M_Publish(writer, &screen, sent++));
        }
        for (int32_t i = 0; i < 4; i++) {
            CHECK_EQ_INT(M_Receive(reader), taken++);
        }
    }
    for (int32_t i = 0; i < 5; i++) {
        CHECK(M_Publish(writer, &screen, sent++));
        CHECK_EQ_INT(M_Receive(reader), taken++);
    }
    Image_Free(&screen);
    FrameRing_Close(writer, true);
    FrameRing_Close(reader, true);
}

TEST(reserved_slots_go_round_the_ring_in_order)
{
    FRAME_RING *writer;
    FRAME_RING *reader;
    M_OpenBoth("frame_ring_reserve", &writer, &reader);
    uint8_t sent = 0;
    uint8_t taken = 0;
    for (int32_t round = 0; round < 3; round++) {
        for (int32_t i = 0; i < 4; i++) {
            IMAGE slot = {};
            bool ended = true;
            CHECK(Result_Ignore(FrameRing_Reserve(writer, &slot, &ended)));
            CHECK(!ended);
            CHECK_EQ_INT(slot.width, 2);
            CHECK_EQ_INT(slot.height, 1);
            CHECK(M_Publish(writer, &slot, sent++));
        }
        for (int32_t i = 0; i < 4; i++) {
            CHECK_EQ_INT(M_Receive(reader), taken++);
        }
    }
    FrameRing_Close(writer, true);
    FrameRing_Close(reader, true);
}

TEST(a_full_ring_fails_once_the_comparer_failed)
{
    FRAME_RING *writer;
    FRAME_RING *reader;
    M_OpenBoth("frame_ring_failed", &writer, &reader);
    IMAGE screen = Image_Create(2, 1, &g_HeapAllocator);
    for (uint8_t i = 0; i < 16; i++) {
        CHECK(M_Publish(writer, &screen, i));
    }
    FrameRing_Close(reader, false);
    bool ended = false;
    CHECK(!Result_Ignore(FrameRing_Publish(writer, &screen, 0, &ended)));
    Image_Free(&screen);
    FrameRing_Close(writer, false);
}

TEST(a_full_ring_fails_when_the_comparer_stalls)
{
    FRAME_RING *writer;
    FRAME_RING *reader;
    M_OpenBoth("frame_ring_stalled", &writer, &reader);
    IMAGE screen = Image_Create(2, 1, &g_HeapAllocator);
    for (uint8_t i = 0; i < 16; i++) {
        CHECK(M_Publish(writer, &screen, i));
    }
    bool ended = false;
    CHECK(!Result_Ignore(FrameRing_Publish(writer, &screen, 0, &ended)));
    Image_Free(&screen);
    FrameRing_Close(writer, false);
    FrameRing_Close(reader, false);
}

TEST(a_comparer_without_a_publisher_times_out)
{
    char *const dir = TestDir_Prepare("frame_ring_alone");
    char *const path = TestDir_Join(dir, "ring.bin");
    FRAME_RING *reader;
    CHECK(Result_Ignore(
        FrameRing_Open(path, FRAME_RING_READER, 2, 1, m_Limits, &reader)));
    CHECK_EQ_INT(M_Receive(reader), -1);
    FrameRing_Close(reader, false);
    Mem_Free(path);
    Mem_Free(dir);
}

TEST(a_finished_publisher_ends_the_comparer_after_its_frames)
{
    FRAME_RING *writer;
    FRAME_RING *reader;
    M_OpenBoth("frame_ring_finished", &writer, &reader);
    IMAGE screen = Image_Create(2, 1, &g_HeapAllocator);
    CHECK(M_Publish(writer, &screen, 7));
    Image_Free(&screen);
    FrameRing_Close(writer, true);
    CHECK_EQ_INT(M_Receive(reader), 7);
    IMAGE frame;
    uint32_t skipped_calcs = 0;
    bool ended = false;
    const RESULT received =
        FrameRing_Receive(reader, &frame, &skipped_calcs, &ended);
    CHECK(Result_Ignore(received));
    CHECK(ended);
    FrameRing_Close(reader, true);
}

TEST(a_finished_comparer_ends_the_publisher)
{
    FRAME_RING *writer;
    FRAME_RING *reader;
    M_OpenBoth("frame_ring_stopped", &writer, &reader);
    IMAGE screen = Image_Create(2, 1, &g_HeapAllocator);
    for (uint8_t i = 0; i < 16; i++) {
        CHECK(M_Publish(writer, &screen, i));
    }
    FrameRing_Close(reader, true);
    bool ended = false;
    CHECK(Result_Ignore(FrameRing_Publish(writer, &screen, 0, &ended)));
    CHECK(ended);
    IMAGE slot = {};
    ended = false;
    CHECK(Result_Ignore(FrameRing_Reserve(writer, &slot, &ended)));
    CHECK(ended);
    CHECK(slot.pixels == nullptr);
    Image_Free(&screen);
    FrameRing_Close(writer, true);
}

TEST(both_sides_need_the_same_frame_size)
{
    char *const dir = TestDir_Prepare("frame_ring_size");
    char *const path = TestDir_Join(dir, "ring.bin");
    FRAME_RING *writer;
    FRAME_RING *reader = nullptr;
    CHECK(Result_Ignore(
        FrameRing_Open(path, FRAME_RING_WRITER, 2, 1, m_Limits, &writer)));
    CHECK(!Result_Ignore(
        FrameRing_Open(path, FRAME_RING_READER, 4, 1, m_Limits, &reader)));
    FrameRing_Close(writer, false);
    Mem_Free(path);
    Mem_Free(dir);
}

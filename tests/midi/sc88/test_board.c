#include "tests/test.h"
#include "tests/test_allocator.h"

#include "core/vfs/mount.h"
#include "midi/sc88/board.h"
#include "midi/sc88/xp.h"

#include <string.h>

TEST(names_the_missing_roms)
{
    VFS *const files = Vfs_Create(&g_HeapAllocator);
    TEST_ALLOCATOR allocator;
    TestAllocator_Init(&allocator);
    MIDI_SC88 *sc88 = nullptr;
    RESULT result = MidiSc88_Create(
        MIDI_SC88_MODEL_SC88, files, "roms", &allocator.allocator, &sc88);
    CHECK(!IS_OK(result));
    CHECK(sc88 == nullptr);
    CHECK(strstr(result.message, "SC-88 ROMs in \"roms\"") != nullptr);
    CHECK(strstr(result.message, "control ROM") != nullptr);
    CHECK(strstr(result.message, "sc88-pcm-ic-328.ic6") != nullptr);
    CHECK(!Result_Ignore(result));

    result = MidiSc88_Create(
        MIDI_SC88_MODEL_SC88PRO, files, "", &allocator.allocator, &sc88);
    CHECK(!IS_OK(result));
    CHECK(strstr(result.message, "SC-88Pro") != nullptr);
    CHECK(!Result_Ignore(result));
    CHECK_EQ_INT(allocator.live_blocks, 0);
    Vfs_Destroy(files);
}

static void M_NoIrq(void *, bool)
{
}

TEST(xp_is_silent_after_reset)
{
    static const uint8_t wave[16] = {};
    const MIDI_SC88_XP_BUS bus = {
        .wave = wave,
        .chip_size = sizeof(wave),
        .chips = 1,
        .irq = M_NoIrq,
    };
    TEST_ALLOCATOR allocator;
    TestAllocator_Init(&allocator);
    MIDI_SC88_XP *xp = nullptr;
    CHECK(Result_Ignore(MidiSc88Xp_Create(&bus, &allocator.allocator, &xp)));
    uint32_t frames = 0;
    for (uint32_t i = 0; i < 100000; i++) {
        if (!MidiSc88Xp_Step(xp)) {
            continue;
        }
        frames++;
        int32_t outputs[MIDI_SC88_XP_OUTPUTS];
        MidiSc88Xp_GetOutputs(xp, outputs);
        for (int k = 0; k < MIDI_SC88_XP_OUTPUTS; k++) {
            CHECK_EQ_INT(outputs[k], 0);
        }
    }
    CHECK(frames > 0);
    MidiSc88Xp_Destroy(xp);
    CHECK_EQ_INT(allocator.live_blocks, 0);
}

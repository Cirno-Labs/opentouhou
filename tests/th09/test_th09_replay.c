#include "tests/test.h"
#include "th09/buttons.h"
#include "th09/gui.h"
#include "th09/replay.h"
#include "th09/saves.h"
#include "th09/session.h"
#include "th09/settings.h"

#include "core/base/memory.h"
#include "core/io/reader.h"
#include "core/io/writer.h"
#include "stg/chain.h"
#include "stg/random.h"
#include "stg/replay_files.h"

#include <string.h>

#define M_KEY_OFFSET 0x15
#define M_CIPHER_START 0x18

static void M_FillStream(
    REPLAY_STREAM *const stream, const int32_t count, const uint32_t seed)
{
    stream->score = seed * 1000;
    stream->rng_seed = (uint16_t)(seed + 0x1234);
    stream->character = (uint8_t)(seed % 16);
    stream->cpu = (uint8_t)(seed & 1);
    stream->lives = 5;
    stream->stage_choice = -2;
    stream->cpu_level = 0x0302;
    stream->stage = 3;
    stream->reserved_d[1] = 0xdd;
    stream->extends_given = 2;
    stream->reserved_14[11] = 0x14;
    stream->frame_count = count;
    stream->frames = Mem_AllocArr((size_t)count, sizeof(REPLAY_FRAME));
    for (int32_t i = 0; i < count; i++) {
        stream->frames[i].buttons = (uint16_t)(seed + (uint32_t)i * 3);
    }
}

static REPLAY_ROUND *M_MakeRound(
    const int32_t frames, const int32_t fps, const uint32_t seed)
{
    REPLAY_ROUND *const round = Mem_AllocZ(sizeof(REPLAY_ROUND));
    for (int32_t side = 0; side < SIDE_COUNT; side++) {
        M_FillStream(&round->streams[side], frames, seed + (uint32_t)side);
    }
    round->fps_count = fps;
    round->fps = Mem_Alloc((size_t)fps + 1);
    for (int32_t i = 0; i < fps; i++) {
        round->fps[i] = (uint8_t)(0x3c | (i == 1 ? 0x80 : 0));
    }
    return round;
}

// Makes a match replay of rounds 0 and 3, with a round 5 whose frame rates
// are empty, and a user section.
static REPLAY_FILE *M_MakeFile(void)
{
    REPLAY_FILE *const file = Mem_AllocZ(sizeof(REPLAY_FILE));
    file->saved = 1;
    file->difficulty = 3;
    file->mode = 2;
    file->match = 1;
    file->initial_lives[0] = 8;
    file->initial_lives[1] = 10;
    file->variants[1] = 1;
    memcpy(file->date, "12/13", 6);
    memcpy(file->name, "Kuu", 4);
    uint8_t *const config = (uint8_t *)&file->config;
    for (int32_t i = 0; i < REPLAY_CONFIG_SIZE; i++) {
        config[i] = (uint8_t)i;
    }
    file->exe_size = EXE_SIZE;
    file->exe_checksum = EXE_CHECKSUM;
    memcpy(file->exe_version, "0150a", 6);
    file->random[0] = 0x55;
    file->random[1] = 0x66;
    file->random[2] = 0x77;
    file->version_letter = 'a';
    file->sub_version = 0x150;
    file->format_version = 30;
    file->unknown.after_flags[2] = 0xf1;
    file->unknown.after_key[1] = 0xf2;
    file->unknown.after_difficulty[3] = 0xf3;
    file->unknown.after_config[0x27] = 0xf4;
    file->unknown.after_variants[0] = 0xf5;
    file->rounds[0] = M_MakeRound(61, 3, 10);
    file->rounds[3] = M_MakeRound(90, 3, 20);
    file->rounds[5] = M_MakeRound(7, 0, 30);
    file->user_size = 16;
    file->user = Mem_Alloc(16);
    memcpy(file->user, "USER\x10\0\0\0\0hello!\r\n", 16);
    return file;
}

static uint8_t *M_Encode(const REPLAY_FILE *const file, size_t *const size)
{
    WRITER writer;
    Writer_OpenBuffer(&writer, &g_HeapAllocator, nullptr);
    CHECK(Result_Log(Replay_Write(&writer, file), LOG_LEVEL_ERROR));
    uint8_t *const bytes = Writer_TakeBuffer(&writer, size);
    Result_Ignore(Writer_Close(&writer));
    return bytes;
}

static RESULT M_Decode(
    const uint8_t *const bytes, const size_t size, REPLAY_FILE **const out)
{
    READER reader;
    Reader_OpenBuffer(&reader, bytes, size, nullptr);
    const RESULT result = Replay_Load(&reader, out);
    Reader_Close(&reader);
    return result;
}

static bool M_DecodeFails(const uint8_t *const bytes, const size_t size)
{
    REPLAY_FILE *file = nullptr;
    const RESULT result = M_Decode(bytes, size, &file);
    const bool failed = !IS_OK(result);
    Result_Ignore(result);
    CHECK(file == nullptr);
    Replay_Free(file);
    return failed;
}

static uint32_t M_Get32(const uint8_t *const bytes, const size_t at)
{
    return (uint32_t)bytes[at] | (uint32_t)bytes[at + 1] << 8
        | (uint32_t)bytes[at + 2] << 16 | (uint32_t)bytes[at + 3] << 24;
}

static void M_Put32(uint8_t *const bytes, const size_t at, const uint32_t value)
{
    for (size_t i = 0; i < 4; i++) {
        bytes[at + i] = (uint8_t)(value >> (8 * i));
    }
}

// Adds key to the bytes from compressedSize on, rising by 7 a byte, or
// takes it away.
static void M_Cipher(uint8_t *const bytes, const size_t size, const int sign)
{
    const size_t end = M_Get32(bytes, 0xc);
    CHECK(end <= size);
    uint8_t key = bytes[M_KEY_OFFSET];
    for (size_t i = M_CIPHER_START; i < end; i++) {
        bytes[i] = (uint8_t)(bytes[i] + sign * key);
        key = (uint8_t)(key + 7);
    }
}

// Sets the 32-bit field of the plain header at at to value, as if the
// file had been written so: recomputes the checksum and encrypts again.
static void M_Patch(
    uint8_t *const bytes, const size_t size, const size_t at,
    const uint32_t value)
{
    M_Cipher(bytes, size, -1);
    M_Put32(bytes, at, value);
    uint32_t checksum = 0x3f000318u;
    for (size_t i = M_KEY_OFFSET; i < M_Get32(bytes, 0xc); i++) {
        checksum += bytes[i];
    }
    M_Put32(bytes, 0x10, checksum);
    M_Cipher(bytes, size, 1);
}

static void M_CheckStreamsEqual(
    const REPLAY_STREAM *const a, const REPLAY_STREAM *const b)
{
    CHECK_EQ_INT(a->score, b->score);
    CHECK_EQ_INT(a->rng_seed, b->rng_seed);
    CHECK_EQ_INT(a->character, b->character);
    CHECK_EQ_INT(a->cpu, b->cpu);
    CHECK_EQ_INT(a->stage_choice, b->stage_choice);
    CHECK_EQ_INT(a->cpu_level, b->cpu_level);
    CHECK_EQ_INT(a->stage, b->stage);
    CHECK(memcmp(a->reserved_d, b->reserved_d, sizeof(a->reserved_d)) == 0);
    CHECK_EQ_INT(a->extends_given, b->extends_given);
    CHECK(memcmp(a->reserved_14, b->reserved_14, sizeof(a->reserved_14)) == 0);
    CHECK_EQ_INT(a->frame_count, b->frame_count);
    const size_t frames = (size_t)a->frame_count * sizeof(REPLAY_FRAME);
    CHECK(memcmp(a->frames, b->frames, frames) == 0);
}

TEST(write_then_read_round_trips_every_field)
{
    REPLAY_FILE *const file = M_MakeFile();
    size_t size = 0;
    uint8_t *const bytes = M_Encode(file, &size);
    CHECK(memcmp(bytes, "T9RP\2\0\0\1", 8) == 0);
    CHECK_EQ_INT(bytes[0x14], 0x77);
    CHECK_EQ_INT(bytes[M_KEY_OFFSET], 0x55);
    REPLAY_FILE *read = nullptr;
    CHECK(Result_Log(M_Decode(bytes, size, &read), LOG_LEVEL_ERROR));
    CHECK_EQ_INT(read->saved, 1);
    CHECK_EQ_INT(read->difficulty, 3);
    CHECK_EQ_INT(read->mode, 2);
    CHECK_EQ_INT(read->match, 1);
    CHECK_EQ_INT(read->initial_lives[1], 10);
    CHECK_EQ_INT(read->variants[1], 1);
    CHECK_EQ_STR(read->date, "12/13");
    CHECK_EQ_STR(read->name, "Kuu");
    CHECK(memcmp(&read->config, &file->config, sizeof(file->config)) == 0);
    CHECK_EQ_INT(read->exe_size, EXE_SIZE);
    CHECK_EQ_INT(read->exe_checksum, EXE_CHECKSUM);
    CHECK_EQ_STR(read->exe_version, "0150a");
    CHECK(memcmp(read->random, file->random, sizeof(file->random)) == 0);
    CHECK_EQ_INT(read->version_letter, 'a');
    CHECK_EQ_INT(read->sub_version, 0x150);
    CHECK_EQ_INT(read->format_version, 30);
    CHECK(memcmp(&read->unknown, &file->unknown, sizeof(file->unknown)) == 0);
    for (int32_t i = 0; i < REPLAY_ROUND_COUNT; i++) {
        CHECK((read->rounds[i] == nullptr) == (file->rounds[i] == nullptr));
        if (read->rounds[i] == nullptr) {
            continue;
        }
        for (int32_t side = 0; side < SIDE_COUNT; side++) {
            M_CheckStreamsEqual(
                &read->rounds[i]->streams[side],
                &file->rounds[i]->streams[side]);
        }
        CHECK_EQ_INT(read->rounds[i]->fps_count, file->rounds[i]->fps_count);
        const size_t fps = (size_t)file->rounds[i]->fps_count;
        CHECK(memcmp(read->rounds[i]->fps, file->rounds[i]->fps, fps) == 0);
    }
    CHECK_EQ_INT(read->user_size, 16);
    CHECK(memcmp(read->user, file->user, 16) == 0);
    Replay_Free(read);
    Mem_Free(bytes);
    Replay_Free(file);
}

TEST(a_file_read_and_written_again_is_byte_identical)
{
    REPLAY_FILE *const file = M_MakeFile();
    size_t size = 0;
    uint8_t *const bytes = M_Encode(file, &size);
    REPLAY_FILE *read = nullptr;
    CHECK(Result_Log(M_Decode(bytes, size, &read), LOG_LEVEL_ERROR));
    size_t again_size = 0;
    uint8_t *const again = M_Encode(read, &again_size);
    CHECK_EQ_INT(again_size, size);
    CHECK(memcmp(again, bytes, size) == 0);
    Mem_Free(again);
    Replay_Free(read);
    Mem_Free(bytes);
    Replay_Free(file);
}

TEST(the_streams_lie_by_side_then_round_before_the_frame_rates)
{
    REPLAY_FILE *const file = M_MakeFile();
    size_t size = 0;
    uint8_t *const bytes = M_Encode(file, &size);
    M_Cipher(bytes, size, -1);
    CHECK_EQ_INT(M_Get32(bytes, 0x20), 0x1ec);
    CHECK_EQ_INT(M_Get32(bytes, 0x20 + 3 * 4), 0x1ec + 0x20 + 61 * 2);
    CHECK_EQ_INT(
        M_Get32(bytes, 0x20 + 10 * 4), 0x1ec + 3 * 0x20 + (61 + 90 + 7) * 2);
    const uint32_t streams = 0x1ec + 9 * 0x20 + 3 * (61 + 90 + 7) * 2;
    CHECK_EQ_INT(M_Get32(bytes, 0x98), streams);
    CHECK_EQ_INT(M_Get32(bytes, 0x98 + 3 * 4), streams + 3);
    CHECK_EQ_INT(M_Get32(bytes, 0x98 + 5 * 4), streams + 6);
    CHECK_EQ_INT(M_Get32(bytes, 0x98 + 1 * 4), 0);
    CHECK_EQ_INT(M_Get32(bytes, 0x1c), streams + 6 - 0xc0);
    Mem_Free(bytes);
    Replay_Free(file);
}

TEST(read_rejects_a_damaged_header)
{
    REPLAY_FILE *const file = M_MakeFile();
    size_t size = 0;
    uint8_t *const bytes = M_Encode(file, &size);
    uint8_t *const damaged = Mem_Alloc(size);
    const size_t changes[] = { 0, 4, 6, 0x20, size - 17 };
    for (size_t i = 0; i < sizeof(changes) / sizeof(changes[0]); i++) {
        memcpy(damaged, bytes, size);
        damaged[changes[i]] ^= 1;
        CHECK(M_DecodeFails(damaged, size));
    }
    CHECK(M_DecodeFails(bytes, 0xbf));
    Mem_Free(damaged);
    Mem_Free(bytes);
    Replay_Free(file);
}

TEST(read_rejects_a_round_without_one_of_its_parts)
{
    REPLAY_FILE *const file = M_MakeFile();
    size_t size = 0;
    uint8_t *const bytes = M_Encode(file, &size);
    const size_t fields[] = { 0x20 + 10 * 4 + 3 * 4, 0x98 + 3 * 4 };
    for (size_t i = 0; i < sizeof(fields) / sizeof(fields[0]); i++) {
        uint8_t *const damaged = Mem_Dup(bytes, size);
        M_Patch(damaged, size, fields[i], 0);
        CHECK(M_DecodeFails(damaged, size));
        Mem_Free(damaged);
    }
    Mem_Free(bytes);
    Replay_Free(file);
}

TEST(read_rejects_a_region_outside_the_data)
{
    REPLAY_FILE *const file = M_MakeFile();
    size_t size = 0;
    uint8_t *const bytes = M_Encode(file, &size);
    uint8_t *const damaged = Mem_Dup(bytes, size);
    M_Patch(damaged, size, 0x20, 0x100);
    CHECK(M_DecodeFails(damaged, size));
    Mem_Free(damaged);
    Mem_Free(bytes);
    Replay_Free(file);
}

TEST(write_rejects_a_name_longer_than_eight_bytes)
{
    REPLAY_FILE *const file = M_MakeFile();
    memcpy(file->name, "NINECHARS", 10);
    WRITER writer;
    Writer_OpenBuffer(&writer, &g_HeapAllocator, nullptr);
    const RESULT result = Replay_Write(&writer, file);
    CHECK(!IS_OK(result));
    Result_Ignore(result);
    Result_Ignore(Writer_Close(&writer));
    Replay_Free(file);
}

TEST(a_short_name_keeps_the_rest_of_no_name)
{
    REPLAY_FILE *const file = M_MakeFile();
    memcpy(file->name, "A", 2);
    size_t size = 0;
    uint8_t *const bytes = M_Encode(file, &size);
    REPLAY_FILE *read = nullptr;
    CHECK(Result_Log(M_Decode(bytes, size, &read), LOG_LEVEL_ERROR));
    CHECK_EQ_STR(read->name, "A");
    size_t again_size = 0;
    uint8_t *const again = M_Encode(read, &again_size);
    CHECK(again_size == size && memcmp(again, bytes, size) == 0);
    Mem_Free(again);
    Replay_Free(read);
    Mem_Free(bytes);
    Replay_Free(file);
}

TEST(summary_lists_the_rounds_and_their_characters)
{
    REPLAY_FILE *const file = M_MakeFile();
    REPLAY_SUMMARY summary;
    Replay_Summarize(file, &summary);
    CHECK_EQ_INT(summary.difficulty, 3);
    CHECK_EQ_INT(summary.mode, 2);
    CHECK_EQ_INT(summary.match, 1);
    CHECK_EQ_STR(summary.date, "12/13");
    CHECK_EQ_STR(summary.name, "Kuu");
    CHECK(summary.rounds[0] && summary.rounds[3] && summary.rounds[5]);
    CHECK(!summary.rounds[1]);
    CHECK_EQ_INT(summary.characters[3][0], 4);
    CHECK_EQ_INT(summary.characters[3][1], 5);
    Replay_Free(file);
}

TEST(playback_restores_the_round_and_plays_its_streams)
{
    REPLAY_FILE *const file = M_MakeFile();
    file->config.charges[SIDE_P1] = SETTINGS_CHARGE_CHARGE;
    file->config.charges[SIDE_P2] = SETTINGS_CHARGE_CHARGE;
    size_t size = 0;
    uint8_t *const bytes = M_Encode(file, &size);
    ReplayFiles_Add("demo/test.rpy", bytes, size);
    Session_Reset();
    Session_SetMode(SESSION_MODE_MATCH);
    Session_SetRound(3);
    CHECK(Result_Log(
        Replay_Register(REPLAY_PLAY, "demo/test.rpy"), LOG_LEVEL_ERROR));
    CHECK_EQ_INT(g_Session->run.characters[SIDE_P1], 4);
    CHECK_EQ_INT(g_Session->run.characters[SIDE_P2], 5);
    CHECK(!g_Session->run.cpu[SIDE_P1] && g_Session->run.cpu[SIDE_P2]);
    CHECK_EQ_INT(g_Session->run.difficulty, 3);
    CHECK_EQ_INT(g_Session->run.lives[SIDE_P1], 8);
    CHECK_EQ_INT(g_Session->run.variants[SIDE_P2], 1);
    CHECK_EQ_INT(g_Session->run.stage_choice, -2);
    CHECK_EQ_INT(g_Session->match.stage, 3);
    CHECK_EQ_INT(g_Session->sides[SIDE_P2].score.value, 21000);
    CHECK_EQ_INT(g_Session->sides[SIDE_P1].extends, 2);
    CHECK_EQ_INT(g_Random->seed, 20 + 0x1234);
    CHECK_EQ_INT(g_Session->run.charges[SIDE_P1], SETTINGS_CHARGE_CHARGE);
    CHECK_EQ_INT(g_Session->run.charges[SIDE_P2], SETTINGS_CHARGE_SLOW);
    Gui_FreeMsg();
    Session_SetPlaying(true);
    for (int32_t calc = 0; calc < 2; calc++) {
        Chain_RunCalc();
        CHECK_EQ_INT(g_Buttons[SIDE_P1].word, 20 + calc * 3);
        CHECK_EQ_INT(g_Buttons[SIDE_P2].word, 21 + calc * 3);
    }
    Replay_Discard();
    Chain_Shutdown();
    Session_Reset();
    ReplayFiles_Clear();
    Replay_Free(file);
}

TEST(playback_moves_slowly_with_a_charge_byte_other_than_1)
{
    REPLAY_FILE *const file = M_MakeFile();
    file->config.charges[SIDE_P1] = 2;
    size_t size = 0;
    uint8_t *const bytes = M_Encode(file, &size);
    ReplayFiles_Add("demo/test.rpy", bytes, size);
    Session_Reset();
    Session_SetMode(SESSION_MODE_MATCH);
    Session_SetRound(3);
    CHECK(Result_Log(
        Replay_Register(REPLAY_PLAY, "demo/test.rpy"), LOG_LEVEL_ERROR));
    CHECK_EQ_INT(g_Session->run.charges[SIDE_P1], SETTINGS_CHARGE_SLOW);
    Replay_Discard();
    Chain_Shutdown();
    Session_Reset();
    ReplayFiles_Clear();
    Replay_Free(file);
}

TEST(playback_fails_without_the_round)
{
    REPLAY_FILE *const file = M_MakeFile();
    size_t size = 0;
    uint8_t *const bytes = M_Encode(file, &size);
    ReplayFiles_Add("demo/test.rpy", bytes, size);
    Session_Reset();
    Session_SetRound(1);
    CHECK(!IS_OK(Replay_Register(REPLAY_PLAY, "demo/test.rpy")));
    Replay_Discard();
    Chain_Shutdown();
    Session_Reset();
    ReplayFiles_Clear();
    Replay_Free(file);
}

static CHAIN_STATUS M_ClearCpuButtons(void *const arg)
{
    Buttons_Clear(SIDE_P2);
    return CHAIN_CONTINUE;
}

static REPLAY_FILE *M_ReadRecording(const char *const path)
{
    size_t size;
    const uint8_t *const bytes = ReplayFiles_Find(path, &size);
    CHECK(bytes != nullptr);
    REPLAY_FILE *file = nullptr;
    if (bytes != nullptr) {
        CHECK(Result_Log(M_Decode(bytes, size, &file), LOG_LEVEL_ERROR));
    }
    return file;
}

TEST(recording_latches_human_inputs_before_the_cpu_and_keeps_each_round)
{
    Chain_Init();
    Session_Reset();
    Settings_Reset();
    Saves_SetDate("26/12/19");
    Session_SetCpu(SIDE_P2, true);
    Session_StartStage(true);
    Session_StartGame(3);
    Session_PickOpponent();
    Session_SetRngSeed(0x4567);
    Session_SetPlaying(true);
    CHECK(Result_Log(Replay_Register(REPLAY_RECORD, nullptr), LOG_LEVEL_ERROR));
    CHAIN_ELEM cpu;
    Chain_InitElem(&cpu, M_ClearCpuButtons, nullptr);
    CHECK(Result_Log(Chain_AddCalc(&cpu, 10), LOG_LEVEL_ERROR));
    for (int32_t i = 0; i < 3605; i++) {
        const BUTTONS_SAMPLE samples[2] = {
            { .shoot = i % 2 == 0, .left = i % 2 != 0 },
            { .right = true },
        };
        Buttons_Latch(samples);
        for (SIDE_ID side = SIDE_P1; side < SIDE_COUNT; side++) {
            Buttons_Update(side);
        }
        Chain_RunCalc();
    }
    Session_SetPaused(true);
    Chain_RunCalc();
    Session_SetPaused(false);
    CHECK(
        Result_Log(Replay_Save("replay/th9_01.rpy", "Koko"), LOG_LEVEL_ERROR));
    REPLAY_FILE *file = M_ReadRecording("replay/th9_01.rpy");
    CHECK(file != nullptr);
    if (file != nullptr) {
        const REPLAY_ROUND *const round = file->rounds[0];
        CHECK_EQ_INT(round->streams[SIDE_P1].rng_seed, 0x4567);
        CHECK_EQ_INT(round->streams[SIDE_P1].frame_count, 3605);
        CHECK_EQ_INT(
            round->streams[SIDE_P1].frames[0].buttons, BUTTONS_MASK_shoot);
        CHECK_EQ_INT(
            round->streams[SIDE_P1].frames[1].buttons, BUTTONS_MASK_left);
        CHECK_EQ_INT(round->streams[SIDE_P2].frames[0].buttons, 0);
        CHECK_EQ_INT(
            round->streams[SIDE_SHARED].frames[0].buttons,
            BUTTONS_MASK_shoot | BUTTONS_MASK_right);
        CHECK_EQ_INT(round->fps_count, 119);
        CHECK_EQ_STR(file->date, "26/12/19");
        CHECK_EQ_STR(file->name, "Koko");
        Replay_Free(file);
    }
    Session_SetRound(1);
    CHECK(Result_Log(Replay_Register(REPLAY_RECORD, nullptr), LOG_LEVEL_ERROR));
    Chain_RunCalc();
    CHECK(
        Result_Log(Replay_Save("replay/th9_01.rpy", "Koko"), LOG_LEVEL_ERROR));
    file = M_ReadRecording("replay/th9_01.rpy");
    if (file != nullptr) {
        CHECK_EQ_INT(file->rounds[0]->streams[0].frame_count, 3605);
        CHECK_EQ_INT(file->rounds[1]->streams[0].frame_count, 1);
        Replay_Free(file);
    }
    Replay_Discard();
    CHECK(!Result_Ignore(Replay_Save("replay/th9_02.rpy", "Koko")));
    Chain_Shutdown();
    Saves_Free();
    ReplayFiles_Clear();
}

TEST(recording_rejects_an_invalid_round_and_invalid_save_requests)
{
    Chain_Init();
    Session_Reset();
    Session_SetRound(10);
    CHECK(!Result_Ignore(Replay_Register(REPLAY_RECORD, nullptr)));
    Replay_Discard();
    Session_SetRound(0);
    Session_SetPlaying(true);
    CHECK(Result_Log(Replay_Register(REPLAY_RECORD, nullptr), LOG_LEVEL_ERROR));
    Chain_RunCalc();
    CHECK(!Result_Ignore(Replay_Save("score.dat", "Koko")));
    CHECK(!Result_Ignore(Replay_Save("replay/../score.dat", "Koko")));
    CHECK(!Result_Ignore(Replay_Save("replay/th9_01.rpy", "NineChars")));
    Replay_Discard();
    Chain_Shutdown();
    Saves_Free();
}

static CHAIN_STATUS M_PauseAfterLatch(void *const arg)
{
    Session_SetPaused(true);
    return CHAIN_CONTINUE;
}

TEST(recording_keeps_the_frame_that_opens_a_menu_after_the_latch)
{
    Chain_Init();
    Session_Reset();
    Session_SetPlaying(true);
    CHECK(Result_Log(Replay_Register(REPLAY_RECORD, nullptr), LOG_LEVEL_ERROR));
    CHAIN_ELEM pause;
    Chain_InitElem(&pause, M_PauseAfterLatch, nullptr);
    CHECK(Result_Log(Chain_AddCalc(&pause, 20), LOG_LEVEL_ERROR));
    Chain_RunCalc();
    Chain_RunCalc();
    CHECK(
        Result_Log(Replay_Save("replay/th9_01.rpy", "Koko"), LOG_LEVEL_ERROR));
    REPLAY_FILE *const file = M_ReadRecording("replay/th9_01.rpy");
    if (file != nullptr) {
        CHECK_EQ_INT(file->rounds[0]->streams[0].frame_count, 1);
        Replay_Free(file);
    }
    Replay_Discard();
    Chain_Shutdown();
    Saves_Free();
    ReplayFiles_Clear();
}

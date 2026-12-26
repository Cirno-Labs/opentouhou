#pragma once

#include "th09/side.h"

#include "core/base/result.h"
#include "core/io/reader.h"
#include "core/io/writer.h"

#include <stddef.h>
#include <stdint.h>

// Reads and writes original-format replays ("T9RP" version 2). A replay
// keeps up to ten rounds, and each round keeps three input streams, one
// for each SIDE_ID: P1, P2 and the system input in SIDE_SHARED.

// Identify retail th09.exe 1.50a, so its replays carry the size and
// checksum that ZUN's exe checks before accepting them.
#define EXE_SIZE ((uint32_t)685056)
#define EXE_CHECKSUM ((uint32_t)0xabee4c8f)

#define REPLAY_ROUND_COUNT 10
#define REPLAY_CONFIG_SIZE 0xcc

// The original's th09.cfg as a replay records it.
typedef struct {
    uint8_t reserved_00[0xb4];
    uint8_t charges[2]; // by side: 1 charges, any other value moves slowly
    uint8_t reserved_b6[REPLAY_CONFIG_SIZE - 0xb6];
} REPLAY_CONFIG;
static_assert(sizeof(REPLAY_CONFIG) == REPLAY_CONFIG_SIZE);

// Holds what one calc of a recording stores: the buttons held.
typedef struct {
    uint16_t buttons;
} REPLAY_FRAME;

// Holds the state of one side at the start of a round, then the frames of
// its input.
typedef struct {
    uint32_t score;
    uint16_t rng_seed;
    uint8_t character;
    // Is nonzero for a side that the CPU plays.
    uint8_t cpu;
    uint8_t lives;
    int8_t stage_choice; // a character, or a SESSION_STAGE_* choice
    uint16_t cpu_level; // the CPU's level of the side
    uint8_t stage;
    uint8_t reserved_d[3];
    int32_t extends_given;
    uint8_t reserved_14[12];
    REPLAY_FRAME *frames;
    int32_t frame_count;
} REPLAY_STREAM;

// Holds one round: the streams by SIDE_ID, then the frame rates, one byte
// for every 30 calcs (0x80 set while the clock ran fast).
typedef struct {
    REPLAY_STREAM streams[SIDE_COUNT];
    uint8_t *fps;
    int32_t fps_count;
} REPLAY_ROUND;

// Holds a replay file.
typedef struct {
    // Holds 1 once SaveReplay wrote the replay.
    uint8_t saved;
    uint8_t difficulty;
    // Holds the game mode: 0 for the story, 1 for the Extra story, 2 for a
    // match, whose kind match holds.
    uint8_t mode;
    uint8_t match;
    uint8_t initial_lives[2]; // by side, in half lives
    uint8_t variants[2]; // by side: 1 for a character's other faces
    char date[10]; // MM/DD and what the bytes held after it
    char name[25]; // UTF-8, decoded from up to eight CP932 bytes
    REPLAY_CONFIG config; // the original's th09.cfg
    // Hold the identity of the executable that recorded the replay.
    uint32_t exe_size;
    uint32_t exe_checksum;
    char exe_version[8];
    // Hold the encryption key, the random byte of the compressed header
    // and the fill before the key.
    uint8_t random[3];
    // Hold the format's version numbers as read; SaveReplay stores 'a',
    // 0x150 and 30.
    char version_letter;
    uint16_t sub_version;
    uint32_t format_version;
    // Hold the bytes of unknown meaning, as read.
    struct {
        uint8_t after_flags[4];
        uint8_t after_key[2];
        uint8_t after_difficulty[4];
        uint8_t after_config[0x28];
        uint8_t after_variants[2];
    } unknown;
    REPLAY_ROUND *rounds[REPLAY_ROUND_COUNT];
    // Holds the "USER" text section as read.
    uint8_t *user;
    int32_t user_size;
} REPLAY_FILE;

// Holds what the replay menu shows of a replay.
typedef struct {
    uint8_t difficulty;
    uint8_t mode;
    uint8_t match;
    char date[10];
    char name[25]; // UTF-8
    bool rounds[REPLAY_ROUND_COUNT]; // whether each round is present
    // Hold the characters of P1 and P2 in each present round.
    uint8_t characters[REPLAY_ROUND_COUNT][2];
} REPLAY_SUMMARY;

// Names whether a replay session records or plays a run.
typedef enum {
    REPLAY_RECORD = 0,
    REPLAY_PLAY = 1,
} REPLAY_MODE;

// Reads, decrypts, decompresses and validates an original-format replay.
// Allocates *out on success; leaves it nullptr on failure. Rejects a
// round that lacks one of its streams or its frame rates, which
// SaveReplay never writes. Keeps the executable identity without checking
// it.
RESULT Replay_Load(READER *reader, REPLAY_FILE **out);

// Writes file as an original-format replay, compressed and encrypted with
// the key in file->random. Reports failure when the name is longer than
// eight CP932 bytes.
RESULT Replay_Write(WRITER *writer, const REPLAY_FILE *file);

// Releases a file returned by Replay_Load. Accepts nullptr.
void Replay_Free(REPLAY_FILE *file);

// Fills out from file.
void Replay_Summarize(const REPLAY_FILE *file, REPLAY_SUMMARY *out);

// Starts playback, or moves it on to the session's next round. Fails
// without the file or the round. REPLAY_RECORD latches inputs at priority
// 7, records at 0x1a and ignores path.
RESULT Replay_Register(REPLAY_MODE mode, const char *path);

// Ends recording or playback and frees its file. Does nothing without a
// session.
void Replay_Discard(void);

// Saves a recorded run to a replay/ path with a UTF-8 name that fits eight
// CP932 bytes. Queues the bytes for Saves_Write. Fails without a recording,
// for an invalid path or name, or when serialization fails.
RESULT Replay_Save(const char *path, const char *name);

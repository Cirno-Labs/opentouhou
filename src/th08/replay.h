#pragma once

#include "core/base/result.h"
#include "core/io/reader.h"
#include "core/io/writer.h"

#include <stddef.h>
#include <stdint.h>

// Reads, writes, records and plays original-format replays ("T8RP"
// version 6). Recording and playback keep one frame of buttons per calc of
// a stage, and each stage's state at its start.

// Identify retail th08.exe 1.00d, so its replays carry the size and
// checksum (unsorted4418c0.cpp) that ZUN's exe checks before accepting
// them. Never checked on read.
#define EXE_SIZE ((uint32_t)840704)
#define EXE_CHECKSUM ((uint32_t)0xa26861b9)

typedef enum {
    REPLAY_RECORD = 0,
    REPLAY_PLAY = 1,
} REPLAY_MODE;

// Holds what one calc of a recording stores: the buttons held.
typedef struct {
    uint16_t buttons;
} REPLAY_FRAME;

// Holds the game's state at the start of a stage, then the stage's frames.
typedef struct {
    // Holds the score at the end of this stage, in units of ten points.
    // The next stage restores it.
    int32_t score;
    int32_t point_items_total;
    int32_t graze_total;
    // Hold the extends won by point items and the point items total that
    // wins the next one.
    int32_t point_extends;
    int32_t next_extend_points;
    int32_t max_point_value;
    int16_t gauge;
    uint16_t rng_seed;
    uint8_t power;
    uint8_t lives;
    uint8_t bombs;
    uint8_t rank;
    uint8_t power_item_combo;
    uint8_t spell_cards; // the spell cards captured
    int8_t clock;
    uint8_t unknown; // kept as read
    // Holds every physical entry: the initial empty frame, the recorded
    // frames and the empty frames that end the stage.
    REPLAY_FRAME *frames;
    int32_t frame_count;
} REPLAY_STAGE;

// Holds a replay file: a plain header, the rest of the header with each
// stage's state, frames and frame rates compressed with LZSS, then the
// "USER" text section. A file that Replay_Load reads, Replay_Write writes
// back byte for byte: the bytes of unknown meaning and the user section
// are kept as read.
typedef struct {
    // Holds 1 once SaveReplay wrote the replay. Some retail replays hold 2.
    uint8_t saved;
    uint8_t shot; // a SHOT_TYPE_ID
    uint8_t difficulty;
    char date[6]; // MM/DD
    char name[25]; // UTF-8, decoded from up to eight CP932 bytes
    bool in_practice;
    int16_t spell_card; // the spell card practised, or -1
    uint8_t spell_card_name[0x30]; // CP932, zeros outside spell practice
    uint32_t score; // in units of ten points
    float slowdown; // percent
    float slowdown_plus; // as read; SaveReplay stores slowdown + 1.12
    // Holds 2 once the shot type cleared 6B or for a character alone, 1
    // once it cleared 6A, else 0.
    uint8_t clear_level;
    uint8_t config[0x3c]; // the original's th08.cfg as recorded
    // Hold the identity of the executable that recorded the replay.
    uint32_t exe_size;
    uint32_t exe_checksum;
    char exe_version[6];
    // Hold the encryption key, the random byte of the compressed header
    // and the fill before the key.
    uint8_t random[3];
    // Hold the format's version numbers as read; SaveReplay stores 100,
    // 0x100 and 30.
    uint8_t version_byte;
    uint16_t sub_version;
    uint32_t format_version;
    // Hold the bytes of unknown meaning, as read.
    struct {
        uint8_t after_flags[4];
        uint8_t after_key[2];
        uint8_t after_config[0x24];
        uint8_t after_clear_level[3];
        uint8_t after_exe_version[2];
    } unknown;
    // Hold the stages by STAGE_NUMBER.
    REPLAY_STAGE *stages[9];
    // Hold each stage's frame rates, one byte for every 30 calcs (0x80 set
    // while the clock ran fast), and one more byte.
    uint8_t *fps[9];
    int32_t fps_counts[9];
    // Holds the "USER" text section as read.
    uint8_t *user;
    int32_t user_size;
} REPLAY_FILE;

// Holds what the replay menu shows of a replay.
typedef struct {
    uint8_t shot; // a SHOT_TYPE_ID
    uint8_t difficulty;
    char date[6]; // MM/DD
    char name[25]; // UTF-8
    int16_t spell_card; // the spell card practised, or -1
    char spell_card_name[0x50]; // UTF-8, empty outside spell practice
    uint32_t score; // in units of ten points
    float slowdown;
    bool stages[9]; // whether each STAGE_NUMBER is present
    // Hold the score at the end of each present stage, in units of ten
    // points.
    int32_t stage_scores[9];
} REPLAY_SUMMARY;

// Holds what SaveReplay stores in a replay that it writes.
typedef struct {
    const char *name; // UTF-8, at most eight CP932 bytes
    const char *date; // MM/DD
    float slowdown; // percent
} REPLAY_SAVE_INFO;

// Names the playback choices of the replay menu.
typedef enum {
    REPLAY_SPEED_NORMAL,
    REPLAY_SPEED_SLOW,
    REPLAY_SPEED_FAST,
} REPLAY_SPEED;

// Holds how a replay plays back. Slow playback drops calcs to follow the
// frame rate that the replay was recorded at.
typedef struct {
    REPLAY_SPEED speed;
    int16_t fps; // the recorded frame rate, kept from replay to replay
    bool fps_warning; // the recorded frame rate is marked as too low
} REPLAY_PLAYBACK;

extern const REPLAY_PLAYBACK *const g_ReplayPlayback;

// Reads, decrypts, decompresses and validates an original-format replay.
// Allocates *out on success; leaves it nullptr on failure. Rejects a replay
// recorded with scores disabled, as the original does, and one in the
// format with a random seed per frame, which no saved replay uses. Keeps
// the executable identity without checking it.
RESULT Replay_Load(READER *reader, REPLAY_FILE **out);

// Writes file as an original-format replay: lays out its stages and frame
// rates, compresses them with Lzss_Encode, then stores the checksum and
// encrypts the body with the key in file->random. Reports failure when the
// name is longer than eight CP932 bytes.
RESULT Replay_Write(WRITER *writer, const REPLAY_FILE *file);

// Releases a file returned by Replay_Load. Accepts nullptr.
void Replay_Free(REPLAY_FILE *file);

// Fills out from file.
void Replay_Summarize(const REPLAY_FILE *file, REPLAY_SUMMARY *out);

// Starts recording or playback, or sets up the next stage of the active
// session. Playback sets the buttons that gameplay acts on at priority 6,
// with key repeat stepped on them, and restarts the calc chain at 18 on 2
// calcs of 3 during skippable dialogue and 4 of 5 during fast playback
// without a boss. Recording restarts the count of random numbers at 7 and
// keeps the buttons at 17, which also makes them the buttons that gameplay
// acts on. Neither plays or records once the stage clear starts, but
// recording keeps three more frames. On registration, recording keeps the score
// in the last stage recorded before, then the game's state in a new stage;
// playback puts the stage's state back into the game, with the score of the
// stage before. Playback loads path on the first registration and fails without
// the stage.
RESULT Replay_Register(REPLAY_MODE mode, const char *path);

// Appends the empty frame that ends a recorded stage, and two words, when
// the session is still on the stage being recorded. Does nothing during
// playback.
void Replay_EndStage(void);

// Ends the stage being recorded and writes the recording to writer, with
// the score and info, and without a user section. Draws three values from
// the gameplay RNG when it writes. Writes nothing for a recording in slow
// mode, or for one made with another config than the current one outside
// practice and Extra. Then releases the session, also a playback session,
// also when the write fails. Leaves writer open.
RESULT Replay_Save(WRITER *writer, const REPLAY_SAVE_INFO *info);

// Releases the session without saving.
void Replay_Discard(void);

// Sets playback to normal speed at 60 fps, as the game starts.
void Replay_Reset(void);

// Sets the speed of the next playback.
void Replay_SetSpeed(REPLAY_SPEED speed);

// Returns whether the replay being played holds stage, a STAGE_NUMBER;
// false without playback.
bool Replay_HasStage(int32_t stage);

// Returns whether the replay being played was recorded in practice; false
// without playback.
bool Replay_IsPractice(void);

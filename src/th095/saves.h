#pragma once

#include "th095/replay.h"

#include "core/base/result.h"
#include "core/io/reader.h"
#include "core/io/writer.h"

#include <stdint.h>

// Keeps scoreth095.dat and the best shots in memory, so a tick never opens
// a file, and reads and writes their formats.

// Counts the levels: 1 to 10, Extra, then the last level.
#define SCORE_LEVEL_COUNT 12
#define SCORE_LEVEL_EXTRA 10

// Counts the records of scoreth095.dat: one per scene, level *
// SCORE_SCENE_STRIDE + scene, each from 0. A level holds at most
// SCORE_SCENE_STRIDE scenes.
#define SCORE_SCENE_STRIDE 10
#define SCORE_SCENE_SLOT_COUNT (SCORE_LEVEL_COUNT * SCORE_SCENE_STRIDE)

#define SCORE_REPLAY_NAME_BYTES 9
#define SCORE_LABEL_CURSOR_BYTES 8

// Counts the random words of the settings record, which the original
// draws from the gameplay RNG and never reads.
#define SCORE_RANDOM_COUNT 512

// Counts the bytes of a photo's comment, the photo card text that a best
// shot keeps.
#define PHOTO_COMMENT_BYTES 0x50

// Flags of SCORE_RECORD. The other bits stay as the file holds them.
#define SCORE_RECORD_CAPTURED 0x1u
// A better photo no longer replaces the best shot.
#define SCORE_RECORD_BEST_SHOT_LOCKED 0x2u

// Caps SCORE_RECORD.attempts.
#define SCORE_ATTEMPT_COUNT_MAX 999999

// Holds the score of a photo and what made it, as photo/score adds it up.
typedef struct {
    int32_t score;
    int32_t base_score;
    int32_t bullet_count;
    int32_t nearby_count;
    int32_t nearby_bonus;
    float distance_rate;
    float boss_rate;
    uint32_t flags; // the named shots and the result board's labels
} SCORE_BEST_SHOT;

// Holds the "SC" record of one scene. Only a saved record is written;
// a record becomes saved as it is read or as its best shot is written.
typedef struct {
    bool saved;
    int32_t high_score;
    uint8_t reserved_14[4];
    SCORE_BEST_SHOT best_shot;
    uint8_t reserved_38[4];
    // Holds when the best shot was taken, as a time_t of 32 bits, or 0
    // when the scene has none.
    int32_t best_shot_time;
    // Holds Saves_ChecksumBestShot of the best shot file.
    int32_t best_shot_checksum;
    // Counts the photos taken in recorded runs, up to
    // SCORE_ATTEMPT_COUNT_MAX.
    uint32_t attempts;
    float high_score_slowdown;
    float best_shot_slowdown;
    uint32_t flags; // SCORE_RECORD_*
    uint8_t reserved_54[12];
} SCORE_RECORD;

// Holds the "ST" record: the replay name entered last, the scene picked
// last, the cursors of the replay name entry and the random words.
typedef struct {
    uint8_t replay_name[SCORE_REPLAY_NAME_BYTES]; // eight bytes and a NUL
    uint8_t reserved_15;
    int16_t last_level; // from 0
    int16_t last_scene; // from 0
    uint8_t label_cursors[SCORE_LABEL_CURSOR_BYTES];
    uint16_t random[SCORE_RANDOM_COUNT];
    uint8_t reserved_422[0x36];
} SCORE_SETTINGS;

// Holds what scoreth095.dat holds.
typedef struct {
    // Holds the flags of the file header, which a save keeps.
    uint32_t flags;
    SCORE_RECORD records[SCORE_SCENE_SLOT_COUNT];
    SCORE_SETTINGS settings;
} SCORE_FILE;

// Names the layout of a best shot file.
typedef enum : uint8_t {
    BEST_SHOT_FORMAT_PIXELS = 1,
    BEST_SHOT_FORMAT_COMMENT_PIXELS = 2,
} BEST_SHOT_FORMAT;

// Holds a best shot file, bestshot/bs_LL_S.dat: the photo of a scene with
// its score. A write always writes the comment, whatever format says.
typedef struct {
    BEST_SHOT_FORMAT format;
    uint8_t bytes_per_pixel; // 2 for A4R4G4B4, 3 for BGR24
    uint16_t level; // from 1
    uint16_t scene; // from 1
    uint16_t version;
    uint16_t width;
    uint16_t height;
    int32_t score;
    float slowdown;
    uint8_t comment[PHOTO_COMMENT_BYTES]; // zero in a BEST_SHOT_FORMAT_PIXELS
    // Holds width * height * bytes_per_pixel bytes, rows top first, from
    // Mem_Alloc.
    uint8_t *pixels;
} BEST_SHOT;

// Counts the numbered replays that the replay menus show,
// replay/th95_01.rpy to replay/th95_20.rpy, and the user replays after
// them, replay/th95_ud????.rpy in byte order of their names.
#define SAVED_REPLAY_SLOT_COUNT 20
#define SAVED_REPLAY_USER_COUNT 60
#define SAVED_REPLAY_COUNT (SAVED_REPLAY_SLOT_COUNT + SAVED_REPLAY_USER_COUNT)
#define SAVED_REPLAY_PATH_SIZE 0x200

// Holds a replay as the replay menus show it. valid is false for a
// missing or invalid file.
typedef struct {
    bool valid;
    // Holds the replay's path in Host_GetUserFiles, which Replay_Select
    // takes.
    char path[SAVED_REPLAY_PATH_SIZE];
    REPLAY_SUMMARY summary;
} SAVED_REPLAY;

// Reads scoreth095.dat, the best shots, the numbered replays and the user
// replays into memory, and keeps each valid replay in ReplayFiles.
void Saves_Load(void);

// Writes the files that the simulation saved since the last call. Reports
// the first failure. A file that fails to write is dropped, so a later
// call never writes it.
RESULT Saves_Write(void);

// Releases the files in memory and drops the saves not written.
void Saves_Free(void);

// Returns replay slot slot, from 0: the numbered replays, then the user
// replays. A user slot past the files found is not valid.
const SAVED_REPLAY *Saves_GetSlot(int32_t slot);

// Returns the path of numbered replay slot slot, from 0. Mem_Free
// releases it.
char *Saves_GetSlotPath(int32_t slot);

// Replaces the replay at path, a numbered slot's, with the size bytes of
// data, which the next Saves_Write writes, and takes data, a block from
// g_HeapAllocator.
void Saves_PutReplayFile(const char *path, uint8_t *data, size_t size);

// Fills records and settings with the defaults of a new file, with random
// words from the gameplay RNG, then reads scoreth095.dat over them as
// Saves_ReadScoreFile does. Keeps the flags of its header for
// Saves_PutScoreRecords. Logs a failure to read.
void Saves_LoadScoreRecords(
    SCORE_RECORD records[SCORE_SCENE_SLOT_COUNT], SCORE_SETTINGS *settings);

// Replaces scoreth095.dat with the file that Saves_WriteScoreFile writes
// from records and settings, under the flags that Saves_LoadScoreRecords
// kept.
void Saves_PutScoreRecords(
    const SCORE_RECORD records[SCORE_SCENE_SLOT_COUNT],
    const SCORE_SETTINGS *settings);

// Fills file with the defaults of a new file: no saved record, a blank
// replay name and random words of 0.
void Saves_ResetScoreFile(SCORE_FILE *file);

// Returns the number of scenes of level, from 0.
int32_t Saves_CountScenes(int32_t level);

// Reads a score file into file, over the records it already holds.
// Reports failure, and sets the flags to those of a new file, when the
// magic or the version does not match, when a record has an unknown tag
// or when one reaches past the data. A record with a bad checksum, an
// unknown version or a scene out of range is skipped. The records copied
// before the failure stay.
RESULT Saves_ReadScoreFile(READER *reader, SCORE_FILE *file);

// Writes file as the original saves it: the header, then each saved
// record and the settings with their checksums, packed with LZSS and
// encrypted.
void Saves_WriteScoreFile(WRITER *writer, const SCORE_FILE *file);

// Returns the checksum of shot that its scene's record keeps.
int32_t Saves_ChecksumBestShot(const BEST_SHOT *shot);

// Reads the best shot of scene of level, both from 0, into shot, with
// pixels that Saves_FreeBestShot releases. Fails when the scene has no
// best shot file or when the file is cut off. The select checks the
// checksum against the scene's record.
RESULT Saves_GetBestShot(int32_t level, int32_t scene, BEST_SHOT *shot);

// Replaces the best shot file of shot's level and scene, which the next
// Saves_Write writes. Copies the pixels.
void Saves_PutBestShot(const BEST_SHOT *shot);

// Releases the pixels of shot.
void Saves_FreeBestShot(BEST_SHOT *shot);

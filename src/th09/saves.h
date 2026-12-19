#pragma once

#include "th09/replay.h"

#include "core/base/result.h"
#include "core/io/reader.h"
#include "core/io/writer.h"

#include <stddef.h>
#include <stdint.h>

// Keeps score.dat and the replays of the replay directory in memory, so a
// tick never opens a file. Every file is read and written through
// Host_GetUserFiles, in the original format, after the tick that saved it.

#define SAVED_REPLAY_SLOT_COUNT 25
#define SAVED_REPLAY_USER_COUNT 25
#define SAVED_REPLAY_COUNT (SAVED_REPLAY_SLOT_COUNT + SAVED_REPLAY_USER_COUNT)
#define SAVED_REPLAY_PATH_SIZE 0x200

#define SCORE_CHARACTER_COUNT 16
#define SCORE_DIFFICULTY_COUNT 5
#define HIGH_SCORE_LIST_SIZE 5
#define SCORE_DEFAULT_HIGH_SCORE 100000
#define HIGH_SCORE_MAGIC 0x52435348 // "HSCR"
#define PLAY_STATS_BGM_COUNT 0x20
// The slots of the clears of a character: one by difficulty, then the
// story matches against the character.
#define PLAY_STATS_CLEAR_SLOT_COUNT 6
#define PLAY_STATS_MATCHES_MET 5

// Holds a replay of the replay directory as the menus show it.
typedef struct {
    bool valid;
    // Holds the path of the file in Host_GetUserFiles, as playback opens
    // it.
    char path[SAVED_REPLAY_PATH_SIZE];
    // Holds "No.01" to "No.25", or the four characters that follow
    // "th9_ud" in the file's name.
    char label[8];
    REPLAY_SUMMARY summary;
} SAVED_REPLAY;

// Holds a score-file chunk header. Serialization reads and writes each
// field separately.
typedef struct {
    uint32_t magic;
    uint16_t size;
    uint16_t size2;
    uint8_t version;
    uint8_t reserved[3];
} CHUNK_HEADER;

// Holds one entry of a high score list, with the chunk header that it is
// saved with. name holds eight CP932 bytes and a NUL.
typedef struct {
    uint32_t magic;
    uint16_t size;
    uint16_t size2;
    uint8_t version;
    // Marks the entry that the player is naming.
    uint8_t is_new;
    uint8_t reserved[2];
    uint32_t score;
    float slowdown; // percent
    uint8_t character;
    uint8_t difficulty;
    uint8_t rank; // the place in its list, from 0
    uint8_t reserved_17;
    uint8_t name[9];
    char date[9]; // yy/mm/dd
    uint8_t reserved_2a;
    uint8_t continues_used;
} HIGH_SCORE;

static_assert(sizeof(HIGH_SCORE) == 0x2c);

// Holds the five entries of the high score list of one character and
// difficulty, best first. The list is always full: defaults fill it.
typedef struct {
    HIGH_SCORE entries[HIGH_SCORE_LIST_SIZE];
} HIGH_SCORE_LIST;

// Holds the name entered last, eight CP932 bytes and a NUL in twelve.
typedef struct {
    CHUNK_HEADER header;
    uint8_t name[12];
} LAST_NAME;

// Holds the play statistics: how long the game has run and been played,
// the music heard, the characters open and the clears by character.
typedef struct {
    CHUNK_HEADER header;
    uint32_t run_hours;
    uint32_t run_minutes;
    uint32_t run_seconds;
    uint32_t run_milliseconds;
    uint32_t play_hours;
    uint32_t play_minutes;
    uint32_t play_seconds;
    uint32_t play_milliseconds;
    // Holds a nonzero byte for each piece of music played, for the music
    // room.
    uint8_t bgm_heard[PLAY_STATS_BGM_COUNT];
    // Hold a nonzero byte for each character open: to play against in a
    // match, in the story and in the Extra story.
    uint8_t versus_open[SCORE_CHARACTER_COUNT];
    uint8_t story_open[SCORE_CHARACTER_COUNT];
    uint8_t extra_open[SCORE_CHARACTER_COUNT];
    // Counts the story clears of each character by difficulty, then in
    // PLAY_STATS_MATCHES_MET the story matches against it.
    int32_t clears[SCORE_CHARACTER_COUNT][PLAY_STATS_CLEAR_SLOT_COUNT];
} PLAY_STATS;

// Holds the header and the unpacked chunks of a score file. A zeroed
// SCORE_FILE is the empty file that the original makes when score.dat is
// missing or invalid.
typedef struct {
    uint8_t *data;
    int32_t size;
} SCORE_FILE;

// Holds what Saves_WriteScoreFile saves besides the high score lists.
typedef struct {
    const LAST_NAME *last_name;
    const PLAY_STATS *play_stats;
} SAVES_PROGRESS;

// Names the chunks that the original saves in a random order.
typedef enum {
    SAVES_CHUNK_HIGH_SCORES,
    SAVES_CHUNK_LAST_NAME,
    SAVES_CHUNK_PLAY_STATS,
    SAVES_CHUNK_COUNT,
} SAVES_CHUNK;

// Reads score.dat and replay/th9_01.rpy to replay/th9_25.rpy. A missing or
// invalid file counts as empty. Also reads the first 25 files of replay/
// whose names match th9_ud????.rpy, in byte order, as the original reads
// the first 25 that Windows lists. A replay's path is its path in
// Host_GetUserFiles, spelled as listed.
void Saves_Load(void);

// Writes the files that the simulation saved since the last call. Reports
// the first failure. A file that fails to write is dropped, so a later
// call never writes it.
RESULT Saves_Write(void);

// Releases the files in memory and drops the saves not written.
void Saves_Free(void);

// Replaces the replay at path, as playback opens it, with the size bytes of
// data, and takes data, a block from g_HeapAllocator. Playback and the replay
// menu read the new bytes at once, also in a numbered slot that was empty. Only
// a path in replay/ is written to Host_GetUserFiles.
void Saves_PutReplayFile(const char *path, uint8_t *data, size_t size);

// Asks for a scan of the replay directory after the tick, as the replay
// menu does when it opens.
void Saves_RequestReplayScan(void);

// Scans the replay directory again when a tick asked for it: forgets the
// replays read before and reads them as Saves_Load does.
void Saves_ScanReplays(void);

// Returns a number that changes with each scan of the replay directory.
int32_t Saves_GetReplayScan(void);

// Copies the valid replays into out in the replay menu's order: the
// numbered slots, then the th9_ud files. Returns their number.
int32_t Saves_ListReplays(SAVED_REPLAY out[SAVED_REPLAY_COUNT]);

// Sets the cached date, yy/mm/dd, outside the simulation ticks.
void Saves_SetDate(const char *date);

// Returns the cached date.
const char *Saves_GetDate(void);

// Returns the path of numbered replay slot slot, from 0, as playback opens
// it. Mem_Free releases it.
char *Saves_GetSlotPath(int32_t slot);

// Reads a score file: removes the block cipher of stg/crypt, then the
// running XOR key, checks the header and unpacks the chunks with LZSS.
// Reports failure when the file is shorter than its header, when its
// checksum, header size or version does not match, when it does not
// unpack, when a chunk header reaches past the data or has size 0, or
// when no TH9K chunk of version 1 is found. *out is then empty.
// Saves_FreeScoreFile releases *out in both cases. The game version chunk
// is kept without the check of the executable that the original makes.
//
// Each Load function below scans the chunks as the original does,
// separately and in file order, and stops where the original stops. It
// also stops at an index out of range for its array and at a chunk that
// reaches past the data, where the original writes or reads out of
// bounds.
RESULT Saves_LoadScoreFile(READER *reader, SCORE_FILE *out);

// Releases the bytes of file and leaves it empty.
void Saves_FreeScoreFile(SCORE_FILE *file);

// Fills list with the five defaults of character and difficulty: "No Name
// ", "--/--", from 100,000 down to 20,000.
void Saves_ResetHighScores(
    HIGH_SCORE_LIST *list, int32_t character, int32_t difficulty);

// Inserts entry before the first entry whose score is not higher, so that
// a tie places entry first, and drops the last entry. Sets the rank of
// every entry that moved. Returns the place of entry, from 0. A place of
// HIGH_SCORE_LIST_SIZE leaves list unchanged.
int32_t Saves_InsertHighScore(HIGH_SCORE_LIST *list, const HIGH_SCORE *entry);

// Fills lists with the defaults, then copies each high score of version 2
// of file over the entry of its character, difficulty and rank. The last
// copy of a place wins.
void Saves_LoadHighScoreLists(
    const SCORE_FILE *file,
    HIGH_SCORE_LIST lists[SCORE_DIFFICULTY_COUNT][SCORE_CHARACTER_COUNT]);

// Sets name to a blank last name, then copies the first one of
// file over it. Returns whether file has one.
bool Saves_LoadLastName(const SCORE_FILE *file, LAST_NAME *name);

// Copies the last play stats of version 3 of file to stats, or leaves
// stats unchanged when file has none.
void Saves_LoadPlayStats(const SCORE_FILE *file, PLAY_STATS *stats);

// Writes a packed and encrypted score file: the header, a TH9K chunk, the
// three chunks of order, and a game version chunk. The high scores are
// every entry of every list, by character, difficulty and rank. Keeps
// the header bytes that the original copies from previous, the score file
// loaded before. key and random are the original's two draws from the
// gameplay RNG. The game version chunk holds the size and checksum of
// the 1.50a executable.
void Saves_WriteScoreFile(
    WRITER *writer, const SCORE_FILE *previous,
    const HIGH_SCORE_LIST lists[SCORE_DIFFICULTY_COUNT][SCORE_CHARACTER_COUNT],
    const SAVES_PROGRESS *progress, const SAVES_CHUNK order[SAVES_CHUNK_COUNT],
    uint8_t key, uint8_t random);

// Returns score.dat as the simulation last saved it, or as it was read.
const SCORE_FILE *Saves_GetScoreFile(void);

// Replaces score.dat with the size encrypted bytes of data, and takes
// data, a block from g_HeapAllocator.
void Saves_PutScoreFile(uint8_t *data, size_t size);

// Returns numbered replay slot slot, from 0.
const SAVED_REPLAY *Saves_GetSlot(int32_t slot);

// Returns the replay of the index-th th9_ud file the scan found, from 0,
// which the replay menu lists after the slots.
const SAVED_REPLAY *Saves_GetUserReplay(int32_t index);

// Replaces score.dat with one written from lists and progress. Draws the
// order of the chunks from the gameplay RNG as the original does, one
// draw of three until each chunk has come, then the file's key and random
// byte.
void Saves_PutHighScoreLists(
    const HIGH_SCORE_LIST lists[SCORE_DIFFICULTY_COUNT][SCORE_CHARACTER_COUNT],
    const SAVES_PROGRESS *progress);

#pragma once

#include "th06/replay.h"

#include "core/base/result.h"
#include "core/io/reader.h"
#include "core/io/writer.h"

#include <stddef.h>
#include <stdint.h>

// Keeps score.dat and the replays of the replay directory in memory, so
// that the simulation reads and saves them without the file system: a
// tick never opens a file. The whole replay files go to th06/replay's
// store, which playback reads. Every file is read and written through
// Shell_GetUserFiles, in the original format, after the tick that saved
// it.
//
// The replay menu asks for a scan of the replay directory when it opens,
// as the original reads the directory then. th06/main.c runs the scan
// after that tick, so the menu sees the new list from the next tick on.

// Reads and writes score.dat, the original's score file: a 20-byte header,
// then chunks of high scores, clears, spell card histories and
// practice scores. Every byte from the third on is stored XORed with a key
// that runs over the bytes before it.
//
// Each Load function scans the chunks as the original does, separately
// and in file order, and stops where the original stops: at an index out
// of range for its array. A chunk of size 0, or one that reaches past
// the data, also ends a scan, where the original reads out of bounds or
// never ends.

#define SAVED_REPLAY_SLOT_COUNT 15
#define SAVED_REPLAY_USER_COUNT 45
#define SAVED_REPLAY_COUNT (SAVED_REPLAY_SLOT_COUNT + SAVED_REPLAY_USER_COUNT)
#define SAVED_REPLAY_PATH_SIZE 0x200
#define SPELL_CARD_COUNT 64
#define SPELL_CARD_NAME_BYTES 36
#define HIGH_SCORE_LIST_SIZE 10
#define SCORE_DIFFICULTY_COUNT 5
#define SCORE_SHOT_COUNT 4
#define SCORE_STAGE_COUNT 6
#define SCORE_PRACTICE_DIFFICULTY_COUNT 4
#define SCORE_DEFAULT_HIGH_SCORE 1000000
#define HIGH_SCORE_MAGIC 0x52435348 // "HSCR"
#define HIGH_SCORE_DEFAULT_MAGIC 0x53594d44 // "DMYS"

// Holds the values that the result screen takes from outside the
// simulation.
typedef struct {
    char date[9]; // the local date, as MM/DD/YY
    // Count the frames that ran and the frames that were due during play,
    // as Saves_CountFrames adds them. The slowdown that the result
    // screen shows and replays store comes from them.
    float achieved_frames;
    float expected_frames;
} SAVES_CLOCK;

// Holds a replay of the replay directory as the menus show it.
typedef struct {
    bool valid;
    // Holds the path of the file in Shell_GetUserFiles, as
    // the replay path of SCENE_EVENT_START_ARGS takes it.
    char path[SAVED_REPLAY_PATH_SIZE];
    char label[8]; // "No.01" to "No.15", or "User "
    uint8_t name[9]; // CP932, as the ASCII font draws it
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

// Holds the spell card history of one spell card. name_bytes holds the 36 bytes
// that the file stores: the CP932 name and its NUL, followed by what the bytes
// held before, which are random for a card never met. name is the same name in
// UTF-8.
typedef struct {
    CHUNK_HEADER header;
    int32_t bonus;
    uint16_t index;
    uint8_t checksum;
    uint8_t history[5];
    uint8_t name_bytes[SPELL_CARD_NAME_BYTES];
    char name[SPELL_CARD_NAME_BYTES * 3 + 1];
    uint16_t attempts;
    uint16_t captures;
} SPELL_CARD_HISTORY;

// Holds the stages cleared by one shot, by difficulty. A value of 99
// means the game was cleared.
typedef struct {
    CHUNK_HEADER header;
    uint8_t without_continues[5];
    uint8_t with_continues[5];
    uint8_t shot;
    uint8_t reserved;
} CLEARS;

// Holds the practice score of one shot, stage and difficulty.
typedef struct {
    CHUNK_HEADER header;
    uint32_t score;
    uint8_t shot;
    uint8_t difficulty;
    uint8_t stage;
    uint8_t reserved;
} PRACTICE_SCORE;

// Holds one entry of a high score list. name holds eight CP932 bytes and a
// NUL. The ASCII font draws text byte by byte, so these bytes are also the
// glyphs that the result screen shows. stage is 99 for a cleared game.
typedef struct {
    // Is HIGH_SCORE_MAGIC for a saved score, or HIGH_SCORE_DEFAULT_MAGIC
    // for the defaults that fill a list and that are never saved.
    uint32_t magic;
    // Marks the entry that the player is naming.
    bool is_new;
    uint8_t reserved[2];
    uint32_t score;
    uint8_t shot;
    uint8_t difficulty;
    uint8_t stage;
    uint8_t name[9];
} HIGH_SCORE;

// Holds the decrypted bytes of a score file. A zeroed SCORE_FILE is the
// empty file that the original makes when score.dat is missing or invalid.
typedef struct {
    uint8_t *data;
    int32_t size;
} SCORE_FILE;

// Holds the first ten entries of a high score list, best first. The
// original's lists grow without end, but no entry after the tenth is ever
// shown, saved or moved up.
typedef struct {
    HIGH_SCORE entries[HIGH_SCORE_LIST_SIZE];
    int32_t count;
} HIGH_SCORE_LIST;

// Holds what Saves_WriteScoreFile saves besides the high score lists.
typedef struct {
    const SPELL_CARD_HISTORY *spell_cards; // SPELL_CARD_COUNT cards
    const CLEARS *clears; // SCORE_SHOT_COUNT shots
    // By shot, stage and difficulty.
    const PRACTICE_SCORE (
        *practice)[SCORE_STAGE_COUNT][SCORE_PRACTICE_DIFFICULTY_COUNT];
} SAVES_PROGRESS;

// Reads score.dat and replay/th6_01.rpy to replay/th6_15.rpy. A missing or
// invalid file counts as empty. Also reads the first 45 files of replay/
// whose names match th6_ud????.rpy, in byte order, as the original reads
// the first 45 that Windows lists. A replay's path is its path in
// Shell_GetUserFiles, spelled as listed.
void Saves_Load(void);

// Writes the files that the simulation saved since the last call. Reports
// the first failure. A file that fails to write is dropped, so a later
// call never writes it.
RESULT Saves_Write(void);

// Releases the files in memory and drops the saves not written.
void Saves_Free(void);

// Asks for a scan of the replay directory after the tick.
void Saves_RequestReplayScan(void);

// Scans the replay directory again when a tick asked for it: forgets the
// replays read before and reads the slots and the user replays, as
// Saves_Load does.
void Saves_ScanReplays(void);

// Returns a number that changes with each scan of the replay directory.
int32_t Saves_GetReplayScan(void);

// Copies the valid replays into out in the replay menu's order: the
// numbered slots, as the simulation last saved them, then the th6_ud files.
// Returns their number.
int32_t Saves_ListReplays(SAVED_REPLAY out[SAVED_REPLAY_COUNT]);

// Sets the date that the next ticks read, as MM/DD/YY.
void Saves_SetDate(const char *date);

// Adds one measurement of the tick rate, in ticks per second, to the frame
// counts while g_Session->run.playing is set, as the original's frame
// rate display does every half second. The frames due grow by 60. The
// frames that ran grow by 60 above 54 ticks per second, by 48 above 42, by
// 36 above 30 and by 30 below.
void Saves_CountFrames(float tick_rate);

// Sets the frame counts to 0, as a new game starts.
void Saves_ResetFrames(void);

// Makes the replay save menu refuse every game, as it refuses a game with
// a continue, or accept games again. th06 refuses them while patches
// change gameplay, because such a replay would not play back in the
// original.
void Saves_RefuseReplays(bool refuse);

// Reads and decrypts a score file. Reports failure when the file is
// shorter than its header, when its checksum does not match, when its
// offsets reach past the data, or when the original's scan finds no TH6K
// chunk. *out is then empty. Saves_FreeScoreFile releases *out in both cases.
RESULT Saves_ReadScoreFile(READER *reader, SCORE_FILE *out);

// Releases the bytes of file and leaves it empty.
void Saves_FreeScoreFile(SCORE_FILE *file);

// Fills list with the ten defaults of difficulty: "Nanashi ", stage 1,
// from 1,000,000 down to 100,000.
void Saves_InitHighScoreList(HIGH_SCORE_LIST *list, int32_t difficulty);

// Inserts entry before the first entry whose score is not higher, so that
// a tie places entry first. Returns the place of entry, from 0. A place of
// HIGH_SCORE_LIST_SIZE leaves list unchanged.
int32_t Saves_InsertHighScore(HIGH_SCORE_LIST *list, const HIGH_SCORE *entry);

// Inserts the high scores of shot and difficulty from file into list, in
// file order.
void Saves_LoadHighScores(
    const SCORE_FILE *file, HIGH_SCORE_LIST *list, int32_t shot,
    int32_t difficulty);

// Returns the best high score of shot and difficulty in file, but at least
// SCORE_DEFAULT_HIGH_SCORE.
uint32_t Saves_GetHighScore(
    const SCORE_FILE *file, int32_t shot, int32_t difficulty);

// Copies the spell card histories of file over cards, by their index,
// and leaves the cards that file does not have unchanged.
void Saves_LoadSpellCards(
    const SCORE_FILE *file, SPELL_CARD_HISTORY cards[SPELL_CARD_COUNT]);

// Sets the clears of every shot to stage 1, then copies the clears of
// file over them, by shot.
void Saves_LoadClears(const SCORE_FILE *file, CLEARS clears[SCORE_SHOT_COUNT]);

// Sets every practice score to 0, then copies the practice scores of file
// over them. The original indexes its array by shot * 24 + stage * 4 +
// difficulty and admits difficulty 4 and stage 6, so such a practice score
// lands in a neighboring entry. A practice score whose index is past the array
// is skipped.
void Saves_LoadPractice(
    const SCORE_FILE *file,
    PRACTICE_SCORE practice[SCORE_SHOT_COUNT][SCORE_STAGE_COUNT]
                           [SCORE_PRACTICE_DIFFICULTY_COUNT]);

// Writes an encrypted score file: the header, a TH6K chunk, the saved
// entries among the first ten of each list by difficulty and shot, the
// clears, the spell card histories with the CATK magic and the
// practice scores that are not 0. Sets the sizes, versions and indices of
// the chunks as the original does. Keeps the two header bytes that the
// original copies from previous, the score file loaded before. key and
// random are the original's two draws from the gameplay RNG.
void Saves_WriteScoreFile(
    WRITER *writer, const SCORE_FILE *previous,
    const HIGH_SCORE_LIST lists[SCORE_DIFFICULTY_COUNT][SCORE_SHOT_COUNT],
    const SAVES_PROGRESS *progress, uint8_t key, uint8_t random);

// Returns score.dat as the simulation last saved it, or as it was read.
const SCORE_FILE *Saves_GetScoreFile(void);

// Replaces score.dat with the size encrypted bytes of data, and takes
// data, a block from g_HeapAllocator.
void Saves_PutScoreFile(uint8_t *data, size_t size);

// Returns numbered replay slot slot, from 0.
const SAVED_REPLAY *Saves_GetSlot(int32_t slot);

// Replaces the replay at path, the path of a numbered slot, with the size
// bytes of data, and takes data, a block from g_HeapAllocator.
void Saves_PutReplayFile(const char *path, uint8_t *data, size_t size);

// Returns the path of numbered replay slot slot, from 0. Mem_Free
// releases it.
char *Saves_GetSlotPath(int32_t slot);

// Returns the date and the frame counts.
const SAVES_CLOCK *Saves_GetClock(void);

// Returns whether Saves_RefuseReplays refuses replays.
bool Saves_RefusesReplays(void);

// Fills lists with the defaults, then inserts the high scores of file.
void Saves_LoadHighScoreLists(
    const SCORE_FILE *file,
    HIGH_SCORE_LIST lists[SCORE_DIFFICULTY_COUNT][SCORE_SHOT_COUNT]);

// Replaces score.dat with one written from lists and progress. Draws the
// file's key and random byte from the gameplay RNG.
void Saves_PutHighScoreLists(
    const HIGH_SCORE_LIST lists[SCORE_DIFFICULTY_COUNT][SCORE_SHOT_COUNT],
    const SAVES_PROGRESS *progress);

#pragma once

#include "th07/replay.h"

#include "core/base/result.h"
#include "core/io/reader.h"
#include "core/io/writer.h"

#include <stddef.h>
#include <stdint.h>

// Keeps score.dat and the replays of the replay directory in memory, so
// that the simulation reads and saves them without the file system: a
// tick never opens a file. The whole replay files go to th07/replay's
// store, which playback reads. Every file is read and written through
// Shell_GetUserFiles, in the original format, after the tick that saved
// it.
//
// The replay menu asks for a scan of the replay directory when it opens,
// as the original reads the directory then. th07/main.c runs the scan
// after that tick, so the menu sees the new list from the next tick on.

// Reads and writes score.dat, the original's score file: a 28-byte header,
// then chunks packed with LZSS: TH7K, high scores, clear records,
// spell-card records, practice scores, the last name, the play statistics
// and the game version. Every byte from the third on is stored XORed with
// a key that runs over the bytes before it.
//
// Each Load function scans the chunks as the original does, separately
// and in file order, and stops where the original stops: at an index out
// of range for its records. A record that reaches past the data also ends
// a scan, where the original reads out of bounds.

// Updates, loads and saves the score records that g_GameManager.records
// keeps during a game.

#define SAVED_REPLAY_SLOT_COUNT 15
#define SAVED_REPLAY_USER_COUNT 45
#define SAVED_REPLAY_COUNT (SAVED_REPLAY_SLOT_COUNT + SAVED_REPLAY_USER_COUNT)
#define SAVED_REPLAY_PATH_SIZE 0x200

#define SPELL_CARD_COUNT 0x8d
#define SPELL_CARD_NAME_BYTES 0x31
#define SCORE_SHOT_COUNT 6
#define SCORE_DIFFICULTY_COUNT 6
#define SCORE_STAGE_COUNT 6
#define SCORE_PRACTICE_DIFFICULTY_COUNT 4
// The shot_index slot of the counts by shot that holds every shot's total.
#define SCORE_ALL_SHOTS 6
#define PLAY_STATS_DIFFICULTY_COUNT 7 // the difficulties, then the totals

#define SCORE_LIST_SIZE 10
#define SCORE_DEFAULT_HIGH_SCORE 100000
#define HIGH_SCORE_MAGIC 0x52435348 // "HSCR"
#define HIGH_SCORE_DEFAULT_MAGIC 0x53594d44 // "DMYS"
#define SPELL_CARD_MAGIC 0x4b544143 // "CATK"

// Identify retail th07.exe 1.00b, so its saves and score file carry the
// size and checksum (unsorted433e90.cpp, ChecksumExecutable) ZUN's exe
// checks before accepting them. Never checked on read.
#define TH07_EXE_SIZE ((uint32_t)650752)
#define TH07_EXE_CHECKSUM ((uint32_t)0xaec5445c)

// Holds the values that the result screen takes from outside the
// simulation.
typedef struct {
    char date[6]; // the local date, as MM/DD
    // Count the frames that ran and the frames that were due during play,
    // as Saves_CountFrames adds them. The slowdown that the result
    // screen shows and stores comes from them.
    float achieved_frames;
    float expected_frames;
} SAVES_CLOCK;

// Holds a replay of the replay directory as the menus show it.
typedef struct {
    bool valid;
    // Holds the path of the file in Shell_GetUserFiles, as
    // g_GameManager.mode.replay_path takes it.
    char path[SAVED_REPLAY_PATH_SIZE];
    char label[8]; // "No.01" to "No.15", or "User "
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
} SCORE_RECORD_HEADER;

// Holds the record of one spell card, by shot_index and then for every
// shot: the best bonus, the attempts and the captures. checksum is the low
// byte of the sum of the name bytes and the counts.
typedef struct {
    SCORE_RECORD_HEADER header;
    uint32_t max_bonus[7];
    uint16_t index;
    uint8_t checksum;
    // Holds the CP932 name and its NUL, followed by what the bytes held
    // before.
    uint8_t name[SPELL_CARD_NAME_BYTES];
    uint16_t attempts[7];
    uint16_t captures[7];
} SPELL_CARD_RECORD;

// Holds the stages cleared by one shot, by difficulty, 99 for the whole
// game: without continues and with.
typedef struct {
    SCORE_RECORD_HEADER header;
    uint8_t no_continues[6];
    uint8_t with_continues[6];
    uint8_t shot;
    uint8_t reserved[3];
} CLEAR_RECORD;

// Holds the practice score of one shot, stage and difficulty.
typedef struct {
    SCORE_RECORD_HEADER header;
    uint32_t play_count;
    uint32_t score; // in units of ten points
    uint8_t shot;
    uint8_t difficulty;
    uint8_t stage;
    uint8_t reserved;
} PRACTICE_RECORD;

// Holds the play counts of one difficulty, or their totals.
typedef struct {
    int32_t plays[7]; // with every shot, then by shot_index + 1
    int32_t retries;
    int32_t clears;
    int32_t continues;
    int32_t practices;
} PLAY_COUNTS;

// Holds the play statistics: how long the game has run, how long it has
// been played, and the play counts by difficulty.
typedef struct {
    SCORE_RECORD_HEADER header;
    uint32_t run_hours;
    uint32_t run_minutes;
    uint32_t run_seconds;
    uint32_t run_milliseconds;
    uint32_t play_hours;
    uint32_t play_minutes;
    uint32_t play_seconds;
    uint32_t play_milliseconds;
    PLAY_COUNTS counts[PLAY_STATS_DIFFICULTY_COUNT];
} PLAY_STATS_RECORD;

// Holds the name entered last, eight CP932 bytes and a NUL in twelve.
typedef struct {
    SCORE_RECORD_HEADER header;
    uint8_t name[12];
} LAST_NAME_RECORD;

// Holds one entry of a high score list. name holds eight CP932 bytes and a
// NUL; stage is 99 for a cleared game.
typedef struct {
    // Is HIGH_SCORE_MAGIC for a saved score, or HIGH_SCORE_DEFAULT_MAGIC
    // for the defaults that fill a list and that are never saved.
    uint32_t magic;
    // Marks the entry that the player is naming.
    bool is_new;
    uint8_t reserved[2];
    uint32_t score; // in units of ten points
    float slowdown; // percent
    uint8_t shot;
    uint8_t difficulty;
    uint8_t stage;
    uint8_t name[9];
    char date[6]; // MM/DD
    uint8_t continues_used;
    uint8_t reserved_end;
} HIGH_SCORE;

// Holds the header and the unpacked chunks of a score file. A zeroed
// SCORE_FILE is the empty file that the original makes when score.dat is
// missing or invalid.
typedef struct {
    uint8_t *data;
    int32_t size;
} SCORE_FILE;

// Holds the first ten entries of a high score list, best first. The
// original's lists grow without end, but no entry after the tenth is ever
// shown or saved.
typedef struct {
    HIGH_SCORE entries[SCORE_LIST_SIZE];
    int32_t count;
} SCORE_LIST;

// Holds what Saves_WriteScoreFile saves besides the high score lists.
typedef struct {
    const SPELL_CARD_RECORD *spell_cards; // SPELL_CARD_COUNT records
    const CLEAR_RECORD *clears; // SCORE_SHOT_COUNT records
    // By shot, stage and difficulty.
    const PRACTICE_RECORD (
        *practice)[SCORE_STAGE_COUNT][SCORE_PRACTICE_DIFFICULTY_COUNT];
    const LAST_NAME_RECORD *last_name;
    const PLAY_STATS_RECORD *play_stats;
} SCORE_RECORDS;

// Reads score.dat and replay/th7_01.rpy to replay/th7_15.rpy. A missing or
// invalid file counts as empty. Also reads the first 45 files of replay/
// whose names match th7_ud????.rpy, in byte order, as the original reads
// the first 45 that Windows lists. A replay's path is its path in
// Shell_GetUserFiles, spelled as listed.
void Saves_Load(void);

// Writes the files that the simulation saved since the last call. Reports
// the first failure. A file that fails to write is dropped, so a later
// call never writes it.
RESULT Saves_Write(void);

// Releases the files in memory and drops the saves not written.
void Saves_Free(void);

// Replaces the replay at path, as g_GameManager.mode.replay_path names it,
// with the size bytes of data, and takes data, a block from
// g_HeapAllocator. Playback and the replay menu read the new bytes at
// once, also in a numbered slot that was empty. Only a path in replay/ is
// written to Shell_GetUserFiles.
void Saves_PutReplayFile(const char *path, uint8_t *data, size_t size);

// Asks for a scan of the replay directory after the tick.
void Saves_RequestReplayScan(void);

// Scans the replay directory again when a tick asked for it: forgets the
// replays read before and reads them as Saves_Load does.
void Saves_ScanReplays(void);

// Returns a number that changes with each scan of the replay directory.
int32_t Saves_GetReplayScan(void);

// Copies the valid replays into out in the replay menu's order: the
// numbered slots, then the th7_ud files. Returns their number.
int32_t Saves_ListReplays(SAVED_REPLAY out[SAVED_REPLAY_COUNT]);

// Returns the path of numbered replay slot slot, from 0, as
// g_GameManager.mode.replay_path takes it. Mem_Free releases it.
char *Saves_GetSlotPath(int32_t slot);

// Sets the date that the next ticks read, as MM/DD.
void Saves_SetDate(const char *date);

// Adds one measurement of the tick rate, in ticks per second, to the frame
// counts while g_GameManager.mode.playing is set, as the original's frame
// rate display does every half second. The frames due grow by 60. The
// frames that ran grow by 60 above 54 ticks per second, by 48 above 42, by
// 36 above 30 and by 30 below.
void Saves_CountFrames(float tick_rate);

// Sets the frame counts to 0, as a new game starts.
void Saves_ResetFrames(void);

// Makes the replay save menu refuse every game, as it refuses a continued
// game, or accept games again. th07 refuses them while patches
// change gameplay, because such a replay would not play back in the
// original.
void Saves_RefuseReplays(bool refuse);

// Reads, decrypts and unpacks a score file. Reports failure when the file
// is shorter than its header, when its checksum, header size or version
// does not match, when it does not unpack, when a chunk header reaches
// past the data or has size 0, or when no TH7K chunk of version 1 is
// found. *out is then empty. Saves_FreeScoreFile releases *out in both cases.
// The game version chunks are kept without the check of the executable
// that the original makes.
RESULT Saves_ReadScoreFile(READER *reader, SCORE_FILE *out);

// Releases the bytes of file and leaves it empty.
void Saves_FreeScoreFile(SCORE_FILE *file);

// Fills list with the ten defaults of difficulty: "--------", stage 1,
// from 100,000 down to 10,000.
void Saves_InitScoreList(SCORE_LIST *list, int32_t difficulty);

// Inserts entry before the first entry whose score is not higher, so that
// a tie places entry first. Returns the rank of entry, from 0. A rank of
// SCORE_LIST_SIZE leaves list unchanged.
int32_t Saves_InsertScore(SCORE_LIST *list, const HIGH_SCORE *entry);

// Inserts the high scores of shot and difficulty from file into list, in
// file order.
void Saves_LoadHighScores(
    const SCORE_FILE *file, SCORE_LIST *list, int32_t shot, int32_t difficulty);

// Returns the best high score of shot and difficulty in file, but at least
// SCORE_DEFAULT_HIGH_SCORE, and sets *continues to the continues of the
// best entry, or to 0 without one.
uint32_t Saves_GetHighScore(
    const SCORE_FILE *file, int32_t shot, int32_t difficulty,
    uint8_t *continues);

// Copies the spell-card records of file over cards, by their index, and
// leaves the records that file does not have unchanged.
void Saves_LoadSpellCards(
    const SCORE_FILE *file, SPELL_CARD_RECORD cards[SPELL_CARD_COUNT]);

// Sets every clear record to stage 1, then copies the clear records of
// file over them, by shot.
void Saves_LoadClears(
    const SCORE_FILE *file, CLEAR_RECORD clears[SCORE_SHOT_COUNT]);

// Sets every practice score to 0, then copies the practice records of file
// over them. The original indexes its array by shot * 24 + stage * 4 +
// difficulty and admits difficulty 4 and stage 6, so such a record lands
// in a neighboring entry. A record whose index is past the array is
// skipped.
void Saves_LoadPractice(
    const SCORE_FILE *file,
    PRACTICE_RECORD practice[SCORE_SHOT_COUNT][SCORE_STAGE_COUNT]
                            [SCORE_PRACTICE_DIFFICULTY_COUNT]);

// Copies the first last-name record of file to name. Returns false, and
// leaves name unchanged, when file has none.
bool Saves_CopyLastName(const SCORE_FILE *file, LAST_NAME_RECORD *name);

// Copies the last play-statistics record of file to stats, or leaves stats
// unchanged when file has none.
void Saves_CopyPlayStats(const SCORE_FILE *file, PLAY_STATS_RECORD *stats);

// Writes a packed and encrypted score file: the header, a TH7K chunk, the
// saved entries among the first ten of each list by difficulty and shot,
// the clear records, the spell-card records with the CATK magic, the
// practice scores that are not 0, the last name, the play statistics and
// a game version chunk. Sets the sizes, versions and indices of the
// records as the original does. Keeps the header bytes that the original
// copies from previous, the score file loaded before. key and random are
// the original's two draws from the gameplay RNG. The game version chunk
// holds 0 as the size and checksum of the executable.
void Saves_WriteScoreFile(
    WRITER *writer, const SCORE_FILE *previous,
    const SCORE_LIST lists[SCORE_DIFFICULTY_COUNT][SCORE_SHOT_COUNT],
    const SCORE_RECORDS *records, uint8_t key, uint8_t random);

// Starts an attempt at spell card index by g_GameManager.run.shot_index,
// outside replays: stores the CP932 name as the original's strcpy does,
// and resets the counts when the record's checksum does not match. Then
// counts the attempt for the shot and for every shot, up to 9999. A name
// that does not fit the record is cut at 48 bytes, where the original
// overflows.
void Saves_AddSpellCardAttempt(int32_t index, const char *name);

// Counts a capture of spell card index with bonus by
// g_GameManager.run.shot_index, outside replays, for the shot and for every
// shot: the best bonus and the captures, up to 9999.
void Saves_AddSpellCardCapture(int32_t index, int32_t bonus);

// Returns the captures and the attempts of spell card index by
// g_GameManager.run.shot_index.
void Saves_GetSpellCardRecord(
    int32_t index, int32_t *captures, int32_t *attempts);

// Loads the records of score.dat as a new game starts: empties the spell
// cards, then loads the high score of the shot and difficulty and its
// continues, the spell cards that the file has, the clears and the
// practice scores. Keeps a copy of the spell cards in saved_spell_cards.
void Saves_LoadGameRecords(void);

// Loads the clears, the practice scores and the spell cards of score.dat,
// as the title does when it starts.
void Saves_LoadTitleRecords(void);

// Loads the play statistics of score.dat, or empty ones, as the game does
// when it starts.
void Saves_LoadPlayStats(void);

// Saves score.dat as the result screen does when a game starts and when
// the game ends: loads the clears, the practice scores and the spell cards
// from it again, then writes them back with its high scores, its last name
// and the play statistics. Draws the file's key and random byte from the
// gameplay RNG.
void Saves_SaveScore(void);

// Returns score.dat as the simulation last saved it, or as it was read.
const SCORE_FILE *Saves_GetScoreFile(void);

// Replaces score.dat with the size encrypted bytes of data, and takes
// data, a block from g_HeapAllocator.
void Saves_PutScoreFile(uint8_t *data, size_t size);

// Returns numbered replay slot slot, from 0.
const SAVED_REPLAY *Saves_GetSlot(int32_t slot);

// Returns the date and the frame counts.
const SAVES_CLOCK *Saves_GetClock(void);

// Returns whether Saves_RefuseReplays refuses every game.
bool Saves_RefusesReplays(void);

// Fills lists with the defaults, then inserts the high scores of score.dat.
void Saves_LoadScoreLists(
    SCORE_LIST lists[SCORE_DIFFICULTY_COUNT][SCORE_SHOT_COUNT]);

// Sets name to a blank last-name record, then copies the one of score.dat
// over it. Returns whether score.dat has one.
bool Saves_LoadLastName(LAST_NAME_RECORD *name);

// Saves score.dat from lists, last_name and the records of g_GameManager.
// Draws the file's key and random byte from the gameplay RNG.
void Saves_SaveScoreLists(
    const SCORE_LIST lists[SCORE_DIFFICULTY_COUNT][SCORE_SHOT_COUNT],
    const LAST_NAME_RECORD *last_name);

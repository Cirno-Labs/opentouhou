#pragma once

#include "th08/replay.h"

#include "core/base/result.h"
#include "core/io/reader.h"
#include "core/io/writer.h"

#include <stddef.h>
#include <stdint.h>

// Keeps score.dat and the replays of the replay directory in memory, so
// that the simulation reads and saves them without the file system: a
// tick never opens a file. The whole replay files go to th08/replay's
// store, which playback reads. Every file is read and written through
// Host_GetUserFiles, in the original format, after the tick that saved
// it. The replay menu asks for a scan of the replay directory when it
// opens; th08/main.c runs the scan after that tick.
//
// th08/progress keeps the progress of score.dat during a game.

#define SAVED_REPLAY_SLOT_COUNT 15
#define SAVED_REPLAY_USER_COUNT 45
#define SAVED_REPLAY_COUNT (SAVED_REPLAY_SLOT_COUNT + SAVED_REPLAY_USER_COUNT)
#define SAVED_REPLAY_PATH_SIZE 0x200

#define SPELL_CARD_COUNT 0xde
// The first Last Word; the Last Words run to the last card, 0xdd.
#define SPELL_CARD_FIRST_LAST_WORD 0xcd
// The slots of the FLSP chunk, which is 0x20 bytes on disk: room for 20
// Last Words, of which the game has 17 and leaves the last three slots 0.
#define LAST_WORD_SLOT_COUNT 0x14
#define SPELL_CARD_NAME_BYTES 0x30
#define SPELL_CARD_NOTE_BYTES 0x40
#define SCORE_SHOT_COUNT 12
// The slot of the counts by shot that holds every shot's total.
#define SCORE_ALL_SHOTS 12
// The slots of the counts by shot: each shot, then the total.
#define SCORE_SHOT_SLOT_COUNT 13
#define SCORE_DIFFICULTY_COUNT 5
#define SCORE_STAGE_COUNT 9
#define PLAY_STATS_DIFFICULTY_COUNT 7 // the difficulties, a gap, the totals
#define PLAY_STATS_BGM_COUNT 0x20

#define HIGH_SCORE_LIST_SIZE 10
#define HIGH_SCORE_CONFIG_SIZE 0x3c
#define SCORE_DEFAULT_HIGH_SCORE 100000
#define HIGH_SCORE_MAGIC 0x52435348 // "HSCR"
#define HIGH_SCORE_DEFAULT_MAGIC 0x53594d44 // "DMYS"
#define SPELL_CARD_MAGIC 0x4b544143 // "CATK"

// Mark a clear of the game in CLEARS: by Final A on stage 6A and by
// Final B on stage 6B. The bits below them mark each STAGE_NUMBER cleared.
#define CLEAR_FINAL_A 0x8000
#define CLEAR_FINAL_B 0x4000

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
    // Holds the path of the file in Host_GetUserFiles, as
    // the replay path of SCENE_EVENT_START_ARGS takes it.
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
} CHUNK_HEADER;

// Holds the record of one spell card: by shot and then for every shot,
// the best bonus, the attempts and the captures, in games and in spell
// card practice. checksum is the low byte of the sum of the name bytes
// and the counts.
typedef struct {
    CHUNK_HEADER header;
    uint16_t index;
    uint8_t checksum;
    uint8_t difficulty; // the difficulty of the last attempt or capture
    // Hold CP932 text and its NUL, followed by what the bytes held before.
    uint8_t name[SPELL_CARD_NAME_BYTES];
    uint8_t comment[SPELL_CARD_NAME_BYTES];
    // Hold the two lines of CP932 text that a capture in practice stores.
    uint8_t note[SPELL_CARD_NOTE_BYTES];
    uint8_t note2[SPELL_CARD_NOTE_BYTES];
    uint32_t max_bonus[SCORE_SHOT_SLOT_COUNT];
    uint32_t attempts[SCORE_SHOT_SLOT_COUNT];
    uint32_t captures[SCORE_SHOT_SLOT_COUNT];
    uint32_t practice_max_bonus[SCORE_SHOT_SLOT_COUNT];
    uint32_t practice_attempts[SCORE_SHOT_SLOT_COUNT];
    uint32_t practice_captures[SCORE_SHOT_SLOT_COUNT];
    uint8_t reserved[4];
} SPELL_CARD_HISTORY;

// Holds the clears of one shot, or of every shot, by difficulty: a bit
// for each stage cleared and for each final, as CLEAR_FINAL_A tells,
// without continues and with.
typedef struct {
    CHUNK_HEADER header;
    uint16_t no_continues[SCORE_DIFFICULTY_COUNT];
    uint16_t with_continues[SCORE_DIFFICULTY_COUNT];
    uint8_t can_skip_ending;
    uint8_t shot;
    uint8_t reserved[2];
} CLEARS;

// Holds the practice scores of one shot, by STAGE_NUMBER and difficulty.
typedef struct {
    CHUNK_HEADER header;
    uint32_t play_count[SCORE_STAGE_COUNT][SCORE_DIFFICULTY_COUNT];
    uint32_t scores[SCORE_STAGE_COUNT][SCORE_DIFFICULTY_COUNT]; // tens
    uint8_t shot;
    // Is set once the shot has a practice score. Saves_WriteScoreFile
    // skips the shot while it is 0.
    uint8_t practised;
    uint8_t reserved[2];
} PRACTICE_SCORES;

// Holds the play counts of one difficulty, or their totals.
typedef struct {
    int32_t plays[SCORE_SHOT_SLOT_COUNT]; // with every shot, then by shot + 1
    int32_t retries;
    int32_t clears;
    int32_t continues;
    int32_t practices;
} PLAY_COUNTS;

// Holds the play statistics: how long the game has run, how long it has
// been played, the play counts by difficulty and the music heard.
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
    PLAY_COUNTS counts[PLAY_STATS_DIFFICULTY_COUNT];
    // Holds a nonzero byte for each piece of music played, for the music
    // room.
    uint8_t bgm_heard[PLAY_STATS_BGM_COUNT];
} PLAY_STATS;

// Holds the name entered last, eight CP932 bytes and a NUL in twelve.
typedef struct {
    CHUNK_HEADER header;
    uint8_t name[12];
} LAST_NAME;

// Holds the Last Words opened. Slot i holds SPELL_CARD_FIRST_LAST_WORD
// + i once that Last Word is open.
typedef struct {
    CHUNK_HEADER header;
    uint8_t open[LAST_WORD_SLOT_COUNT];
} LAST_WORDS;

// Holds one entry of a high score list. name holds eight CP932 bytes and a
// NUL; stage is a STAGE_NUMBER, or 99 for a cleared game.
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
    uint8_t reserved_27;
    // Holds the original's th08.cfg as the game started. Byte 0x1c is the
    // lives that the game started with, less one.
    uint8_t config[HIGH_SCORE_CONFIG_SIZE];
    int32_t play_frames;
    int32_t point_items;
    uint8_t reserved_6c[4];
    int32_t misses;
    int32_t bombs;
    int32_t last_spells;
    int32_t pauses;
    int32_t time_orbs;
    int32_t human_rate; // hundredths of a percent
    uint8_t spell_cards[SPELL_CARD_COUNT]; // the captures, by spell card
    uint8_t is_default; // 1 in the defaults
    uint8_t reserved_167;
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
    HIGH_SCORE entries[HIGH_SCORE_LIST_SIZE];
    int32_t count;
} HIGH_SCORE_LIST;

// Holds what Saves_WriteScoreFile saves besides the high score lists.
typedef struct {
    const SPELL_CARD_HISTORY *spell_cards; // SPELL_CARD_COUNT cards
    const CLEARS *clears; // SCORE_SHOT_SLOT_COUNT entries
    const PRACTICE_SCORES *practice; // SCORE_SHOT_COUNT shots
    const LAST_NAME *last_name;
    const LAST_WORDS *last_words;
    const PLAY_STATS *play_stats;
} SAVES_PROGRESS;

// Reads score.dat and replay/th8_01.rpy to replay/th8_15.rpy. A missing or
// invalid file counts as empty. Also reads the first 45 files of replay/
// whose names match th8_ud????.rpy, in byte order, as the original reads
// the first 45 that Windows lists. A replay's path is its path in
// Host_GetUserFiles, spelled as listed.
void Saves_Load(void);

// Writes the files that the simulation saved since the last call. Reports
// the first failure. A file that fails to write is dropped, so a later
// call never writes it.
RESULT Saves_Write(void);

// Releases the files in memory and drops the saves not written.
void Saves_Free(void);

// Replaces the replay at path, as the replay path of SCENE_EVENT_START_ARGS
// names it, with the size bytes of data, and takes data, a block from
// g_HeapAllocator. Playback and the replay menu read the new bytes at
// once, also in a numbered slot that was empty. Only a path in replay/ is
// written to Host_GetUserFiles.
void Saves_PutReplayFile(const char *path, uint8_t *data, size_t size);

// Asks for a scan of the replay directory after the tick.
void Saves_RequestReplayScan(void);

// Scans the replay directory again when a tick asked for it: forgets the
// replays read before and reads them as Saves_Load does.
void Saves_ScanReplays(void);

// Returns a number that changes with each scan of the replay directory.
int32_t Saves_GetReplayScan(void);

// Copies the valid replays into out in the replay menu's order: the
// numbered slots, then the th8_ud files. Returns their number.
int32_t Saves_ListReplays(SAVED_REPLAY out[SAVED_REPLAY_COUNT]);

// Returns the path of numbered replay slot slot, from 0, as
// the replay path of SCENE_EVENT_START_ARGS takes it. Mem_Free releases it.
char *Saves_GetSlotPath(int32_t slot);

// Sets the date that the next ticks read, as MM/DD.
void Saves_SetDate(const char *date);

// Adds one measurement of the tick rate, in ticks per second, to the frame
// counts while g_Session->run.playing is set, as the original's frame
// rate display does every half second. The frames due grow by 60. The
// frames that ran grow by 60 above 54 ticks per second, by 48 above 42, by
// 36 above 30 and by 30 below.
void Saves_CountFrames(float tick_rate);

// Sets the frame counts to 0, as a new game starts.
void Saves_ResetFrames(void);

// Makes the replay save menu refuse every game, as it refuses a continued
// game, or accept games again. th08 refuses them while patches
// change gameplay, because such a replay would not play back in the
// original.
void Saves_RefuseReplays(bool refuse);

// Reads a score file: removes the block cipher of stg/crypt, then the
// running XOR key, checks the header and unpacks the chunks with LZSS.
// Reports failure when the file is shorter than its header, when its
// checksum, header size or version does not match, when it does not
// unpack, when a chunk header reaches past the data or has size 0, or
// when no TH8K chunk of version 1 is found. *out is then empty.
// Saves_FreeScoreFile releases *out in both cases. The game version chunks
// are kept without the check of the executable that the original makes.
//
// Each Load function below scans the chunks as the original does,
// separately and in file order, and stops where the original stops: at an
// index out of range for its array. A chunk that reaches past the data
// also ends a scan, where the original reads out of bounds.
RESULT Saves_LoadScoreFile(READER *reader, SCORE_FILE *out);

// Releases the bytes of file and leaves it empty.
void Saves_FreeScoreFile(SCORE_FILE *file);

// Fills list with the ten defaults of difficulty: "--------", stage 0,
// from 100,000 down to 10,000.
void Saves_ResetHighScores(HIGH_SCORE_LIST *list, int32_t difficulty);

// Inserts entry before the first entry whose score is not higher, so that
// a tie places entry first. Returns the place of entry, from 0. A place of
// HIGH_SCORE_LIST_SIZE leaves list unchanged.
int32_t Saves_InsertHighScore(HIGH_SCORE_LIST *list, const HIGH_SCORE *entry);

// Inserts the high scores of version 4 of shot and difficulty from file
// into list, in file order.
void Saves_LoadHighScores(
    const SCORE_FILE *file, HIGH_SCORE_LIST *list, int32_t shot,
    int32_t difficulty);

// Returns the best high score of shot and difficulty in file, but at least
// SCORE_DEFAULT_HIGH_SCORE, and sets *continues to the continues of the
// best entry, or to 0 without one.
uint32_t Saves_GetHighScore(
    const SCORE_FILE *file, int32_t shot, int32_t difficulty,
    uint8_t *continues);

// Copies the spell card records of version 3 of file over cards, by their
// index, and leaves the cards that file does not have unchanged.
void Saves_LoadSpellCards(
    const SCORE_FILE *file, SPELL_CARD_HISTORY cards[SPELL_CARD_COUNT]);

// Sets the clears of every shot and of every shot together to stage 1,
// then copies the clears of version 4 of file over them, by shot.
void Saves_LoadClears(
    const SCORE_FILE *file, CLEARS clears[SCORE_SHOT_SLOT_COUNT]);

// Sets every practice score to 0, then copies the practice scores of
// version 2 of file over them, by shot.
void Saves_LoadPractice(
    const SCORE_FILE *file, PRACTICE_SCORES practice[SCORE_SHOT_COUNT]);

// Sets name to a blank last name, then copies the first one of
// file over it. Returns whether file has one.
bool Saves_LoadLastName(const SCORE_FILE *file, LAST_NAME *name);

// Copies the first Last Words record of file to last_words. Returns
// whether file has one, and leaves last_words unchanged without one.
bool Saves_LoadLastWords(const SCORE_FILE *file, LAST_WORDS *last_words);

// Copies the last play stats of version 2 of file to stats, or leaves
// stats unchanged when file has none.
void Saves_LoadPlayStats(const SCORE_FILE *file, PLAY_STATS *stats);

// Writes a packed and encrypted score file: the header, a TH8K chunk, the
// saved entries among the first ten of each list by difficulty and shot,
// the clears, the spell card records with the CATK magic, the practice
// scores of the shots practised, the last name, the Last Words, the play
// statistics and a game version chunk. Sets the sizes, versions and
// indices of the chunks as the original does. Keeps the header bytes that
// the original copies from previous, the score file loaded before. key and
// random are the original's two draws from the gameplay RNG. The game
// version chunk holds the size and checksum of the 1.00d executable.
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

// Returns the date and the frame counts.
const SAVES_CLOCK *Saves_GetClock(void);

// Returns whether Saves_RefuseReplays refuses every game.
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

#pragma once

#include "core/base/result.h"
#include "core/io/reader.h"
#include "core/io/writer.h"

#include <stddef.h>
#include <stdint.h>

// Records and plays original-format replays, one frame per calc of a stage.
// Playback reads the replay with Replay_Load.

// Identify retail th07.exe 1.00b, so its replays and score file carry the
// size and checksum (unsorted433e90.cpp, ChecksumExecutable) ZUN's exe
// checks before accepting them. Never checked on read.
#define EXE_SIZE ((uint32_t)650752)
#define EXE_CHECKSUM ((uint32_t)0xaec5445c)

typedef enum {
    REPLAY_RECORD = 0,
    REPLAY_PLAY = 1,
} REPLAY_MODE;

// Marks what happened in a calc of a recording.
typedef enum {
    REPLAY_EVENT_BOMB = 0x1,
    REPLAY_EVENT_HIT = 0x2,
    REPLAY_EVENT_DEATH = 0x4,
    REPLAY_EVENT_BORDER = 0x8,
    REPLAY_EVENT_BORDER_BROKEN = 0x10,
    REPLAY_EVENT_ENEMY_GONE = 0x20,
    REPLAY_EVENT_ITEM = 0x40,
    REPLAY_EVENT_PAUSE = 0x100, // a pause was requested
} REPLAY_EVENT;

// Holds what one calc of a recording stores. Recording stores a frame on
// every calc of a stage.
typedef struct {
    uint16_t buttons;
    // Holds the REPLAY_EVENT bits of the calc. The empty frames at the
    // start and the end of a stage hold uninitialized words.
    uint16_t events;
} REPLAY_FRAME;

// Holds the game's state at the start of a stage, then the stage's frames.
typedef struct {
    // Holds the score at the end of this stage, in units of ten points.
    // The next stage restores it.
    int32_t score;
    uint16_t rng_seed;
    int32_t point_items_total;
    uint8_t power;
    uint8_t lives;
    uint8_t bombs;
    uint8_t rank;
    uint8_t power_item_combo;
    // Hold the cherry counters without the game's obfuscation offset.
    int32_t cherry;
    int32_t cherry_max;
    int32_t cherry_plus;
    int32_t graze_total;
    uint8_t spell_cards; // the spell cards captured
    // Hold the point item extends earned (-1 once none are left) and the
    // point items the next one needs.
    int32_t point_extends;
    int32_t next_extend_points;
    // Holds every physical entry: the initial empty frame, the recorded
    // frames, one empty frame (two in the final stage).
    REPLAY_FRAME *frames;
    int32_t frame_count;
} REPLAY_STAGE;

typedef struct {
    uint8_t shot; // character * 2 + shot type
    uint8_t difficulty; // 4 is Extra, 5 Phantasm
    // Hold the file's six bytes, MM/DD, and a terminator that the sixth
    // byte may not be.
    char date[7];
    char name[37]; // UTF-8, decoded from twelve CP932 bytes
    uint32_t score; // in units of ten points
    float slowdown; // percent
    uint8_t config[0x38]; // the original's th07.cfg as recorded
    // Hold the identity of the executable that recorded the replay.
    uint32_t exe_size;
    uint32_t exe_checksum;
    char exe_version[6];
    // Hold the encryption key, the random byte of the compressed header
    // and the fill before the key.
    uint8_t random[3];
    // Hold slots 1 to 7: a slot is the stage, and Extra and Phantasm both
    // use slot 7 (Phantasm runs as game stage 8).
    REPLAY_STAGE *stages[8];
    // Hold each slot's frame rates, one byte for every 30 calcs (0x80
    // set while the clock ran fast), and one more byte.
    uint8_t *fps[8];
    int32_t fps_counts[8];
} REPLAY_FILE;

// Holds what the replay menu shows of a replay.
typedef struct {
    uint8_t shot; // character * 2 + shot type
    uint8_t difficulty;
    // Hold the date as the menu prints it: the original's %s runs on
    // into the name when the date's six bytes hold no terminator.
    char date[6 + 37];
    char name[37]; // UTF-8
    uint32_t score; // in units of ten points
    float slowdown;
    bool stages[8]; // whether slots 1 to 7 are present
    // Hold the score at the end of each present slot, in units of ten
    // points.
    int32_t stage_scores[8];
} REPLAY_SUMMARY;

// Holds what the result screen stores in a replay that it saves.
typedef struct {
    const char *name; // UTF-8, at most twelve CP932 bytes
    const char *date; // MM/DD
    float slowdown; // percent
} REPLAY_SAVE_INFO;

// Names the playback speeds of the replay menu.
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
// recorded with scores disabled, as the original does, but keeps the
// executable identity without checking it.
RESULT Replay_Load(READER *reader, REPLAY_FILE **out);

// Writes file as an original-format replay: lays out its stages and frame
// rates, compresses them with Lzss_Encode, then stores the checksum and
// encrypts the body with the key in file->random. Reports failure when the
// name is longer than twelve CP932 bytes.
RESULT Replay_Write(WRITER *writer, const REPLAY_FILE *file);

// Releases a file returned by Replay_Load. Accepts nullptr.
void Replay_Free(REPLAY_FILE *file);

// Fills out from file.
void Replay_Summarize(const REPLAY_FILE *file, REPLAY_SUMMARY *out);

// Starts recording or playback, or sets up the next stage of the active
// session. Playback loads path and takes the replay_desync setting on the
// first registration; the setting stays for the whole playback. With it
// enabled, playback keeps stage headers intact. In a recording whose bombs
// start on the frame of their press, a frame before the original records
// them, as the original with VsyncPatch rev4 records them, it also takes
// the buttons on a pause marker as held the calc before, since that game
// reads the buttons while paused. A recording without bombs is taken as
// such from the end of a stage that ends a calc late, as that game's do.
// Recording is unchanged. With the fix disabled, playback is retail's.
//
// Playback sets the buttons gameplay acts on at chain priority 5, with key
// repeat stepped on them, and restarts the calc chain at priority 17 on 2
// calcs of 3 during skippable dialogue and 4 of 5 during fast playback
// without a boss. Recording marks pause events at 6 and keeps the buttons
// at 16.
RESULT Replay_Register(REPLAY_MODE mode, const char *path);

// Appends the empty frame that ends a recorded stage. During playback,
// with replay_desync enabled, only tells from the stage's end whether the
// recording is VsyncPatch's. With it disabled, clears the
// next input in the loaded file too; a stage that runs a calc late can
// clear the low word of the next stage's saved score.
void Replay_EndStage(void);

// Ends the stage being recorded and writes the recording to writer, with
// the score and info. Draws three values from the gameplay RNG when it
// writes. Writes nothing for a recording in slow mode, or for one made
// with another config than the current one outside practice, Extra and
// Phantasm. Then releases the session, also a playback session, also when
// the write fails. Leaves writer open.
RESULT Replay_Save(WRITER *writer, const REPLAY_SAVE_INFO *info);

// Releases the session without saving.
void Replay_Discard(void);

// Marks event in the calc being recorded. Does nothing without a recording.
void Replay_MarkEvent(REPLAY_EVENT event);

// Marks a pause event in the next calc that is recorded.
void Replay_MarkPause(void);

// Sets playback to normal speed at 60 fps, as the game starts.
void Replay_Reset(void);

// Sets the speed of the next playback.
void Replay_SetSpeed(REPLAY_SPEED speed);

// Writes the replay being played again to writer when the score differs
// from the one it holds: with the score set at the end of the current slot
// and in its header, and with new keys drawn from the gameplay RNG. Writes
// nothing when the replay was recorded with another config than the
// current one, outside practice, Extra and Phantasm, or when replay_desync
// is enabled. Then ends playback either way. Leaves writer open.
RESULT Replay_ResaveIfScoreChanged(WRITER *writer);

// With [fixes] input_lag enabled, sets the play words from the live word
// outside replay playback. Called after each calc reads the buttons, also
// while the game is paused. With the fix, gameplay outside playback acts on
// the buttons in the calc that reads them, also while paused, and recording
// skips each stage's first calc, as VsyncPatch rev4 makes the original do.
void Replay_TakeLiveButtons(void);

// Returns whether the replay being played holds stage (1 to 7); false
// without playback.
bool Replay_HasStage(int32_t stage);

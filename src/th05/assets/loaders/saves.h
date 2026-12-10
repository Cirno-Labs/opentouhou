#pragma once

#include "th05/session.h"

#include "core/vfs.h"

// Reads and writes GENSOU.SCR: twenty lists, one per character and rank,
// each encoded with its own keys and checksum. User files take precedence;
// the original file is read-only.

#define HIGH_SCORE_RANK_COUNT 5
// The rank of each character's Extra Stage list.
#define HIGH_SCORE_RANK_EXTRA 4
#define HIGH_SCORE_LIST_COUNT (CHARACTER_COUNT * HIGH_SCORE_RANK_COUNT)
#define HIGH_SCORE_LIST_SIZE 5
#define HIGH_SCORE_NAME_LENGTH 8
#define HIGH_SCORE_DIGITS 8
#define HIGH_SCORE_LIST_BYTES 96
// 4 characters by 5 ranks: 1920 bytes.
#define HIGH_SCORE_FILE_SIZE (HIGH_SCORE_LIST_BYTES * HIGH_SCORE_LIST_COUNT)
#define HIGH_SCORE_NO_ENTRY 255
#define HIGH_SCORE_GAIJI_ZERO 0xa0
// The clear markers: a clear without continues, and the recreated default.
#define HIGH_SCORE_CLEARED 0x80
#define HIGH_SCORE_NOT_CLEARED 18

// One list in its stored layout: encoded on disk and after Saves_EncodeList,
// plain after Saves_DecodeList. Names, scores and stages hold gaiji bytes;
// scores have their least significant digit first.
typedef struct {
    uint8_t keys[2];
    uint16_t checksum;
    uint8_t names[HIGH_SCORE_LIST_SIZE][HIGH_SCORE_NAME_LENGTH + 1];
    uint8_t scores[HIGH_SCORE_LIST_SIZE][HIGH_SCORE_DIGITS];
    uint8_t stages[HIGH_SCORE_LIST_SIZE];
    uint8_t cleared;
    uint8_t unused;
} HIGH_SCORE_LIST;

// GENSOU.SCR as read, trailing bytes included. Shorter than
// HIGH_SCORE_FILE_SIZE counts as missing. It keeps the encoded bytes: th05
// decodes one list at a time from them.
typedef struct {
    uint8_t *bytes;
    size_t size;
} HIGH_SCORE_FILE;

// Reads the user file, or the original when no user file exists, or leaves
// out empty when neither does. Never writes original_files.
RESULT Saves_LoadHighScores(
    VFS *original_files, VFS *user_files, HIGH_SCORE_FILE *out);
void Saves_FreeHighScores(HIGH_SCORE_FILE *file);

// Replaces the user file with the whole of file.
RESULT Saves_SaveHighScores(VFS *user_files, const HIGH_SCORE_FILE *file);

// Copies the stored bytes of a list over list; bytes past the end of the file
// keep list's own.
void Saves_ReadList(
    const HIGH_SCORE_FILE *file, size_t index, HIGH_SCORE_LIST *list);

// Stores list at index, growing the file with zeros as needed.
void Saves_WriteList(
    HIGH_SCORE_FILE *file, size_t index, const HIGH_SCORE_LIST *list);

// Sets the checksum of a plain list and encodes it with the given keys.
void Saves_EncodeList(HIGH_SCORE_LIST *list, uint8_t key, uint8_t mask);

// Decodes an encoded list in place and returns the stored checksum minus the
// decoded one: zero for an intact list.
uint16_t Saves_DecodeList(HIGH_SCORE_LIST *list);

// Fills the places with the factory names, scores and stages 6 down to 2,
// and sets HIGH_SCORE_NOT_CLEARED. Keeps the other bytes.
void Saves_ResetList(HIGH_SCORE_LIST *list);

// Copies a name through its first NUL, which may lie in later fields of the
// list's stored layout. Excludes the NUL from length. Fails if the list ends
// first, leaving length and out[0] zero.
RESULT Saves_GetName(
    const HIGH_SCORE_LIST *list, uint8_t place,
    uint8_t out[HIGH_SCORE_LIST_BYTES], size_t *length);

// Inserts a score before equal ones, comparing stored digits after signed
// gaiji subtraction, with a dotted name. Shifts only eight name bytes,
// keeping row terminators. Returns HIGH_SCORE_NO_ENTRY without change when
// the score is below the last place. Endings store the All marker, the
// Extra Stage stage 1, other stages their number.
uint8_t Saves_InsertHighScore(
    HIGH_SCORE_LIST *list, const uint8_t digits[HIGH_SCORE_DIGITS], STAGE stage,
    END_SEQUENCE end);

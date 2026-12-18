#include "th09/session.h"

#include "th09/progress.h"
#include "th09/settings.h"

#include "core/base/assert.h"
#include "stg/random.h"

#include <string.h>

// The characters with a story: their opponent lists.
#define M_STORY_CHARACTER_COUNT 14
// Counts the characters that a random match stage may pick from.
#define M_RANDOM_STAGE_COUNT 14
#define M_MAX_SCORE 999999999u
#define M_MAX_SCORE_STEP 0x8d55eu
#define M_ITEM_GAUGE_FULL 10000
#define M_ITEM_COUNT 4
#define M_MAX_LIVES 7.0f
#define M_NO_EXTENDS 99999
#define M_LAST_EXTEND 9999 // the story's last round: past every threshold
#define M_MAX_TIER 6
#define M_LEVEL_COLUMNS 5 // the CPU levels of a story round

static SESSION m_Session;
const SESSION *const g_Session = &m_Session;

// Holds each story character's opponents, then the stage of a match by
// the character whose stage it is. The CPU's levels go by difficulty and
// story round: the first when P1 has lost no life and used no continue,
// the others by the rounds played, the last after a continue; in a match
// by difficulty alone.
static const SESSION_OPPONENT m_StoryOpponents0[] = {
    { 0, 4, 5, 50, 51, 52, 7, 128 },
    { 0, 6, 7, 70, 71, 72, 9, 96 },
    { 1, 4, 5, 50, 51, 52, 7, 96 },
    { 1, 6, 7, 70, 71, 72, 9, 128 },
    { 1, 5, 6, 60, 61, 62, 8, 32 },
    { 2, 5, 6, 60, 61, 62, 8, 128 },
    { 2, 7, 8, 80, 81, 82, 10, 96 },
    { 3, 5, 6, 60, 61, 62, 8, 128 },
    { 3, 7, 8, 80, 81, 82, 10, 96 },
    { 3, 3, 4, 40, 41, 42, 6, 32 },
    { 4, 3, 4, 40, 41, 42, 6, 128 },
    { 4, 2, 3, 30, 31, 32, 5, 128 },
    { 4, 1, 2, 20, 21, 22, 4, 128 },
    { 4, 0, 1, 10, 11, 12, 3, 128 },
    { 5, 0, 1, 13, 14, 15, 3, 128 },
    { 5, 1, 2, 23, 24, 25, 4, 128 },
    { 6, 9, 10, 100, 101, 102, 12, 256 },
    { 7, 11, 12, 120, 121, 122, 14, 256 },
    { 8, 12, 13, 130, 131, 132, 15, 256 },
    { 9, 0, -1, 200, 0, 0, 2, 256 },
    { -1, -1, -1, -1, 0, 0, 0, 0 },
};

static const SESSION_OPPONENT m_StoryOpponents1[] = {
    { 0, 4, 5, 50, 51, 52, 7, 128 },
    { 0, 6, 7, 70, 71, 72, 9, 96 },
    { 1, 4, 5, 50, 51, 52, 7, 96 },
    { 1, 6, 7, 70, 71, 72, 9, 128 },
    { 1, 5, 6, 60, 61, 62, 8, 32 },
    { 2, 5, 6, 60, 61, 62, 8, 128 },
    { 2, 7, 8, 80, 81, 82, 10, 96 },
    { 2, 3, 4, 40, 41, 42, 6, 32 },
    { 2, 2, 3, 30, 31, 32, 5, 32 },
    { 3, 5, 6, 60, 61, 62, 8, 128 },
    { 3, 7, 8, 80, 81, 82, 10, 96 },
    { 3, 3, 4, 40, 41, 42, 6, 32 },
    { 3, 2, 3, 30, 31, 32, 5, 32 },
    { 4, 3, 4, 40, 41, 42, 6, 128 },
    { 4, 2, 3, 30, 31, 32, 5, 128 },
    { 4, 1, 2, 20, 21, 22, 4, 128 },
    { 4, 0, 0, 0, 1, 2, 2, 128 },
    { 5, 1, 2, 23, 24, 25, 4, 128 },
    { 5, 0, 0, 3, 4, 5, 2, 128 },
    { 6, 9, 10, 100, 101, 102, 12, 256 },
    { 7, 11, 12, 120, 121, 122, 14, 256 },
    { 8, 12, 13, 130, 131, 132, 15, 256 },
    { 9, 0, -1, 200, 0, 0, 2, 256 },
    { -1, -1, -1, -1, 0, 0, 0, 0 },
};

static const SESSION_OPPONENT m_StoryOpponents2[] = {
    { 0, 4, 5, 50, 51, 52, 7, 128 },
    { 0, 6, 7, 70, 71, 72, 9, 96 },
    { 1, 4, 5, 50, 51, 52, 7, 96 },
    { 1, 6, 7, 70, 71, 72, 9, 128 },
    { 1, 5, 6, 60, 61, 62, 8, 32 },
    { 2, 5, 6, 60, 61, 62, 8, 128 },
    { 2, 3, 4, 40, 41, 42, 6, 32 },
    { 2, 2, 3, 30, 31, 32, 5, 128 },
    { 3, 5, 6, 60, 61, 62, 8, 128 },
    { 3, 3, 4, 40, 41, 42, 6, 128 },
    { 3, 2, 3, 30, 31, 32, 5, 128 },
    { 3, 0, 0, 0, 1, 2, 2, 128 },
    { 3, 0, 1, 10, 11, 12, 3, 128 },
    { 4, 3, 4, 40, 41, 42, 6, 128 },
    { 4, 2, 3, 30, 31, 32, 5, 128 },
    { 4, 0, 0, 0, 1, 2, 2, 128 },
    { 4, 0, 1, 10, 11, 12, 3, 128 },
    { 5, 7, 8, 80, 81, 82, 10, 256 },
    { 6, 10, 11, 110, 111, 112, 13, 256 },
    { 7, 11, 12, 120, 121, 122, 14, 256 },
    { 8, 12, 13, 130, 131, 132, 15, 256 },
    { 9, 0, -1, 200, 0, 0, 2, 256 },
    { -1, -1, -1, -1, 0, 0, 0, 0 },
};

static const SESSION_OPPONENT m_StoryOpponents3[] = {
    { 0, 4, 5, 50, 51, 52, 7, 128 },
    { 0, 6, 7, 70, 71, 72, 9, 96 },
    { 1, 4, 5, 50, 51, 52, 7, 96 },
    { 1, 6, 7, 70, 71, 72, 9, 128 },
    { 1, 5, 6, 60, 61, 62, 8, 32 },
    { 2, 5, 6, 60, 61, 62, 8, 128 },
    { 2, 6, 7, 70, 71, 72, 9, 128 },
    { 2, 7, 8, 80, 81, 82, 10, 96 },
    { 2, 0, 0, 0, 1, 2, 2, 48 },
    { 2, 0, 1, 10, 11, 12, 3, 48 },
    { 3, 5, 6, 60, 61, 62, 8, 128 },
    { 3, 3, 4, 40, 41, 42, 6, 96 },
    { 3, 7, 8, 80, 81, 82, 10, 96 },
    { 3, 0, 0, 0, 1, 2, 2, 48 },
    { 3, 0, 1, 10, 11, 12, 3, 48 },
    { 4, 3, 4, 40, 41, 42, 6, 128 },
    { 4, 0, 0, 0, 1, 2, 2, 24 },
    { 4, 0, 1, 10, 11, 12, 3, 24 },
    { 5, 1, 2, 20, 21, 22, 4, 128 },
    { 6, 9, 10, 100, 101, 102, 12, 256 },
    { 7, 11, 12, 120, 121, 122, 14, 256 },
    { 8, 12, 13, 130, 131, 132, 15, 256 },
    { 9, 0, -1, 200, 0, 0, 2, 256 },
    { -1, -1, -1, -1, 0, 0, 0, 0 },
};

static const SESSION_OPPONENT m_StoryOpponents4[] = {
    { 0, 4, 5, 50, 51, 52, 7, 128 },
    { 0, 6, 7, 70, 71, 72, 9, 96 },
    { 1, 4, 5, 50, 51, 52, 7, 96 },
    { 1, 6, 7, 70, 71, 72, 9, 128 },
    { 1, 5, 6, 60, 61, 62, 8, 32 },
    { 2, 5, 6, 60, 61, 62, 8, 128 },
    { 2, 7, 8, 80, 81, 82, 10, 96 },
    { 3, 5, 6, 60, 61, 62, 8, 128 },
    { 3, 7, 8, 80, 81, 82, 10, 96 },
    { 3, 2, 3, 30, 31, 32, 5, 128 },
    { 3, 0, 0, 0, 1, 2, 2, 128 },
    { 3, 0, 1, 10, 11, 12, 3, 128 },
    { 4, 2, 3, 30, 31, 32, 5, 128 },
    { 4, 0, 0, 0, 1, 2, 2, 128 },
    { 4, 0, 1, 10, 11, 12, 3, 128 },
    { 5, 1, 2, 20, 21, 22, 4, 128 },
    { 6, 10, 11, 110, 111, 112, 13, 256 },
    { 7, 11, 12, 120, 121, 122, 14, 256 },
    { 8, 12, 13, 130, 131, 132, 15, 256 },
    { 9, 0, -1, 200, 0, 0, 2, 256 },
    { -1, -1, -1, -1, 0, 0, 0, 0 },
};

static const SESSION_OPPONENT m_StoryOpponents5[] = {
    { 0, 6, 7, 70, 71, 72, 9, 96 },        { 1, 5, 6, 60, 61, 62, 8, 128 },
    { 2, 1, 2, 20, 21, 22, 4, 64 },        { 2, 0, 1, 10, 11, 12, 3, 64 },
    { 2, 5, 6, 60, 61, 62, 8, 128 },       { 2, 7, 8, 80, 81, 82, 10, 96 },
    { 2, 1, 2, 20, 21, 22, 4, 64 },        { 2, 0, 1, 10, 11, 12, 3, 64 },
    { 3, 5, 6, 60, 61, 62, 8, 128 },       { 3, 7, 8, 80, 81, 82, 10, 96 },
    { 3, 4, 3, 30, 31, 32, 5, 64 },        { 3, 1, 2, 20, 21, 22, 4, 64 },
    { 3, 0, 1, 10, 11, 12, 3, 64 },        { 3, 0, 0, 0, 1, 2, 2, 64 },
    { 4, 7, 8, 80, 81, 82, 10, 96 },       { 4, 4, 3, 30, 31, 32, 5, 128 },
    { 4, 1, 2, 20, 21, 22, 4, 64 },        { 4, 0, 1, 10, 11, 12, 3, 64 },
    { 4, 0, 0, 0, 1, 2, 2, 64 },           { 5, 4, 4, 40, 41, 42, 6, 256 },
    { 6, 9, 10, 100, 101, 102, 12, 256 },  { 7, 8, 9, 90, 91, 92, 11, 256 },
    { 8, 12, 13, 130, 131, 132, 15, 256 }, { 9, 0, -1, 200, 0, 0, 2, 256 },
    { -1, -1, -1, -1, 0, 0, 0, 0 },
};

static const SESSION_OPPONENT m_StoryOpponents6[] = {
    { 0, 4, 5, 50, 51, 52, 7, 128 },  { 1, 6, 7, 70, 71, 72, 9, 128 },
    { 1, 7, 8, 80, 81, 82, 10, 64 },  { 2, 6, 7, 70, 71, 72, 9, 128 },
    { 2, 7, 8, 80, 81, 82, 10, 96 },  { 2, 5, 4, 40, 41, 42, 6, 128 },
    { 3, 5, 4, 40, 41, 42, 6, 128 },  { 3, 7, 8, 80, 81, 82, 10, 96 },
    { 3, 1, 2, 20, 21, 22, 4, 128 },  { 3, 0, 1, 10, 11, 12, 3, 128 },
    { 3, 0, 0, 0, 1, 2, 2, 128 },     { 4, 1, 2, 20, 21, 22, 4, 128 },
    { 4, 0, 1, 10, 11, 12, 3, 128 },  { 4, 0, 0, 0, 1, 2, 2, 128 },
    { 5, 5, 3, 30, 31, 32, 5, 128 },  { 6, 9, 10, 100, 101, 102, 12, 256 },
    { 7, 8, 9, 90, 91, 92, 11, 256 }, { 8, 12, 13, 130, 131, 132, 15, 256 },
    { 9, 0, -1, 200, 0, 0, 2, 256 },  { -1, -1, -1, -1, 0, 0, 0, 0 },
};

static const SESSION_OPPONENT m_StoryOpponents7[] = {
    { 0, 4, 5, 50, 51, 52, 7, 128 },       { 1, 5, 6, 60, 61, 62, 8, 64 },
    { 1, 7, 8, 80, 81, 82, 10, 64 },       { 2, 5, 6, 60, 61, 62, 8, 64 },
    { 2, 7, 8, 80, 81, 82, 10, 64 },       { 2, 6, 4, 40, 41, 42, 6, 64 },
    { 2, 6, 3, 30, 31, 32, 5, 64 },        { 3, 6, 3, 30, 31, 32, 5, 64 },
    { 3, 6, 4, 40, 41, 42, 6, 64 },        { 3, 5, 6, 60, 61, 62, 8, 64 },
    { 3, 7, 8, 80, 81, 82, 10, 64 },       { 3, 6, 3, 30, 31, 32, 5, 64 },
    { 3, 6, 4, 40, 41, 42, 6, 64 },        { 4, 1, 2, 20, 21, 22, 4, 128 },
    { 4, 0, 1, 10, 11, 12, 3, 128 },       { 5, 0, 0, 3, 4, 5, 2, 128 },
    { 6, 10, 11, 110, 111, 112, 13, 256 }, { 7, 8, 9, 90, 91, 92, 11, 256 },
    { 8, 12, 13, 130, 131, 132, 15, 256 }, { 9, 0, -1, 200, 0, 0, 2, 256 },
    { -1, -1, -1, -1, 0, 0, 0, 0 },
};

static const SESSION_OPPONENT m_StoryOpponents8[] = {
    { 0, 4, 5, 50, 51, 52, 7, 128 },
    { 0, 6, 7, 70, 71, 72, 9, 128 },
    { 1, 4, 5, 50, 51, 52, 7, 128 },
    { 1, 6, 7, 70, 71, 72, 9, 128 },
    { 2, 5, 6, 60, 61, 62, 8, 128 },
    { 2, 1, 2, 20, 21, 22, 4, 48 },
    { 3, 2, 3, 30, 31, 32, 5, 96 },
    { 3, 5, 6, 60, 61, 62, 8, 128 },
    { 3, 0, 1, 10, 11, 12, 3, 48 },
    { 4, 2, 3, 30, 31, 32, 5, 128 },
    { 4, 1, 2, 20, 21, 22, 4, 64 },
    { 4, 0, 1, 10, 11, 12, 3, 64 },
    { 4, 0, 0, 0, 1, 2, 2, 64 },
    { 5, 7, 4, 40, 41, 42, 6, 128 },
    { 6, 10, 11, 110, 111, 112, 13, 256 },
    { 7, 11, 12, 120, 121, 122, 14, 256 },
    { 8, 12, 13, 130, 131, 132, 15, 256 },
    { 9, 0, -1, 200, 0, 0, 2, 256 },
    { -1, -1, -1, -1, 0, 0, 0, 0 },
};

static const SESSION_OPPONENT m_StoryOpponents9[] = {
    { 0, 4, 5, 50, 51, 52, 7, 128 },
    { 0, 6, 7, 70, 71, 72, 9, 128 },
    { 1, 4, 5, 50, 51, 52, 7, 128 },
    { 1, 6, 7, 70, 71, 72, 9, 128 },
    { 1, 5, 6, 60, 61, 62, 8, 128 },
    { 2, 5, 6, 60, 61, 62, 8, 128 },
    { 2, 1, 2, 20, 21, 22, 4, 48 },
    { 2, 7, 8, 80, 81, 82, 10, 64 },
    { 2, 0, 1, 10, 11, 12, 3, 48 },
    { 3, 2, 3, 30, 31, 32, 5, 96 },
    { 3, 1, 2, 20, 21, 22, 4, 64 },
    { 3, 0, 1, 10, 11, 12, 3, 48 },
    { 3, 1, 4, 40, 41, 42, 6, 64 },
    { 3, 7, 8, 80, 81, 82, 10, 64 },
    { 4, 2, 3, 30, 31, 32, 5, 128 },
    { 4, 1, 2, 20, 21, 22, 4, 64 },
    { 4, 0, 1, 10, 11, 12, 3, 64 },
    { 4, 1, 4, 40, 41, 42, 6, 64 },
    { 5, 0, 0, 0, 1, 2, 2, 128 },
    { 6, 9, 10, 100, 101, 102, 12, 256 },
    { 7, 11, 12, 120, 121, 122, 14, 256 },
    { 8, 12, 13, 130, 131, 132, 15, 256 },
    { 9, 0, -1, 200, 0, 0, 2, 256 },
    { -1, -1, -1, -1, 0, 0, 0, 0 },
};

static const SESSION_OPPONENT m_StoryOpponents10[] = {
    { 0, 4, 5, 50, 51, 52, 7, 128 },
    { 0, 6, 7, 70, 71, 72, 9, 128 },
    { 1, 4, 5, 50, 51, 52, 7, 128 },
    { 1, 6, 7, 70, 71, 72, 9, 128 },
    { 1, 5, 6, 60, 61, 62, 8, 128 },
    { 2, 5, 6, 60, 61, 62, 8, 128 },
    { 2, 1, 2, 20, 21, 22, 4, 96 },
    { 2, 0, 0, 0, 1, 2, 2, 64 },
    { 2, 7, 8, 80, 81, 82, 10, 64 },
    { 3, 2, 3, 30, 31, 32, 5, 96 },
    { 3, 1, 2, 20, 21, 22, 4, 64 },
    { 3, 0, 0, 0, 1, 2, 2, 64 },
    { 3, 3, 4, 40, 41, 42, 6, 64 },
    { 3, 7, 8, 80, 81, 82, 10, 64 },
    { 4, 2, 3, 30, 31, 32, 5, 128 },
    { 4, 1, 2, 20, 21, 22, 4, 128 },
    { 4, 0, 0, 0, 1, 2, 2, 128 },
    { 4, 3, 4, 40, 41, 42, 6, 128 },
    { 5, 0, 1, 10, 11, 12, 3, 128 },
    { 6, 10, 11, 110, 111, 112, 13, 256 },
    { 7, 11, 12, 120, 121, 122, 14, 256 },
    { 8, 12, 13, 130, 131, 132, 15, 256 },
    { 9, 0, -1, 200, 0, 0, 2, 256 },
    { -1, -1, -1, -1, 0, 0, 0, 0 },
};

static const SESSION_OPPONENT m_StoryOpponents11[] = {
    { 0, 14, 7, 70, 71, 72, 2, 96 },      { 0, 14, 6, 60, 61, 62, 2, 64 },
    { 1, 14, 7, 70, 71, 72, 2, 128 },     { 1, 14, 6, 60, 61, 62, 2, 64 },
    { 2, 14, 7, 70, 71, 72, 2, 128 },     { 2, 14, 6, 60, 61, 62, 2, 128 },
    { 2, 14, 8, 80, 81, 82, 2, 128 },     { 3, 14, 4, 40, 41, 42, 2, 128 },
    { 3, 14, 0, 0, 1, 2, 2, 128 },        { 3, 14, 1, 10, 11, 12, 2, 128 },
    { 3, 14, 8, 80, 81, 82, 2, 96 },      { 4, 14, 4, 40, 41, 42, 2, 128 },
    { 4, 14, 0, 0, 1, 2, 2, 128 },        { 4, 14, 1, 10, 11, 12, 2, 128 },
    { 5, 14, 2, 20, 21, 22, 2, 128 },     { 6, 8, 9, 90, 91, 92, 2, 256 },
    { 7, 11, 12, 120, 121, 122, 2, 256 }, { 8, 12, 13, 130, 131, 132, 2, 256 },
    { 9, 0, -1, 200, 0, 0, 2, 256 },      { -1, -1, -1, -1, 0, 0, 0, 0 },
};

static const SESSION_OPPONENT m_StoryOpponents12[] = {
    { 0, 4, 5, 50, 51, 52, 7, 128 }, { 1, 3, 4, 40, 41, 42, 6, 64 },
    { 1, 7, 8, 80, 81, 82, 10, 64 }, { 1, 3, 4, 40, 41, 42, 6, 64 },
    { 1, 7, 8, 80, 81, 82, 10, 64 }, { 2, 1, 2, 20, 21, 22, 4, 96 },
    { 3, 2, 3, 30, 31, 32, 5, 96 },  { 3, 1, 2, 20, 21, 22, 4, 64 },
    { 3, 3, 4, 40, 41, 42, 6, 64 },  { 3, 7, 8, 80, 81, 82, 10, 64 },
    { 4, 2, 3, 30, 31, 32, 5, 96 },  { 4, 1, 2, 20, 21, 22, 4, 64 },
    { 4, 3, 4, 40, 41, 42, 6, 64 },  { 4, 7, 8, 80, 81, 82, 10, 64 },
    { 5, 0, 1, 10, 11, 12, 3, 128 }, { 6, 8, 9, 90, 91, 92, 11, 256 },
    { 7, 11, 0, 0, 1, 2, 2, 256 },   { 8, 12, 13, 130, 131, 132, 15, 256 },
    { 9, 0, -1, 200, 0, 0, 2, 256 }, { -1, -1, -1, -1, 0, 0, 0, 0 },
};

static const SESSION_OPPONENT m_StoryOpponents13[] = {
    { 0, 4, 5, 50, 51, 52, 7, 128 },      { 0, 6, 7, 70, 71, 72, 9, 128 },
    { 1, 4, 5, 50, 51, 52, 7, 128 },      { 1, 6, 7, 70, 71, 72, 9, 128 },
    { 1, 5, 6, 60, 61, 62, 8, 128 },      { 2, 5, 6, 60, 61, 62, 8, 128 },
    { 2, 7, 8, 80, 81, 82, 10, 64 },      { 2, 3, 4, 40, 41, 42, 6, 64 },
    { 2, 2, 3, 30, 31, 32, 5, 96 },       { 3, 3, 4, 40, 41, 42, 6, 64 },
    { 3, 2, 3, 30, 31, 32, 5, 96 },       { 3, 7, 8, 80, 81, 82, 10, 64 },
    { 4, 1, 2, 20, 21, 22, 4, 128 },      { 4, 3, 4, 40, 41, 42, 6, 64 },
    { 4, 2, 3, 30, 31, 32, 5, 96 },       { 5, 0, 1, 10, 11, 12, 3, 128 },
    { 6, 9, 10, 100, 101, 102, 12, 256 }, { 7, 11, 12, 120, 121, 122, 14, 256 },
    { 8, 12, 0, 0, 1, 2, 2, 256 },        { 9, 0, -1, 200, 0, 0, 2, 256 },
    { -1, -1, -1, -1, 0, 0, 0, 0 },
};

static const SESSION_OPPONENT *const
    m_StoryOpponents[M_STORY_CHARACTER_COUNT] = {
        m_StoryOpponents0,  m_StoryOpponents1,  m_StoryOpponents2,
        m_StoryOpponents3,  m_StoryOpponents4,  m_StoryOpponents5,
        m_StoryOpponents6,  m_StoryOpponents7,  m_StoryOpponents8,
        m_StoryOpponents9,  m_StoryOpponents10, m_StoryOpponents11,
        m_StoryOpponents12, m_StoryOpponents13,
    };

static const SESSION_OPPONENT m_MatchStages[] = {
    { 9, 0, 0, 200, 0, 0, 2, 86 },    { 9, 0, 1, 200, 0, 0, 3, 86 },
    { 9, 1, 2, 200, 0, 0, 4, 86 },    { 9, 2, 3, 200, 0, 0, 5, 86 },
    { 9, 3, 4, 200, 0, 0, 6, 86 },    { 9, 4, 5, 200, 0, 0, 7, 86 },
    { 9, 5, 6, 200, 0, 0, 8, 86 },    { 9, 6, 7, 200, 0, 0, 9, 86 },
    { 9, 0, 8, 200, 0, 0, 10, 86 },   { 9, 13, 9, 200, 0, 0, 11, 86 },
    { 9, 9, 10, 200, 0, 0, 12, 86 },  { 9, 14, 11, 200, 0, 0, 13, 86 },
    { 9, 11, 12, 200, 0, 0, 14, 86 }, { 9, 15, 13, 200, 0, 0, 15, 86 },
    { 9, 5, 14, 200, 0, 0, 8, 86 },   { 9, 5, 15, 200, 0, 0, 8, 86 },
    { -1, -1, -1, -1, 0, 0, 0, 0 },
};

static const int32_t m_StoryCpuLevels[DIFFICULTY_COUNT][SESSION_MATCH_ROUND]
                                     [M_LEVEL_COLUMNS] = {
                                         {
                                             { 5, 4, 3, 2, 1 },
                                             { 5, 4, 3, 2, 1 },
                                             { 5, 4, 3, 2, 1 },
                                             { 8, 8, 4, 2, 1 },
                                             { 10, 10, 5, 3, 1 },
                                             { 22, 12, 6, 3, 1 },
                                             { 26, 14, 7, 4, 1 },
                                             { 40, 16, 8, 4, 1 },
                                             { 55, 30, 9, 5, 1 },
                                         },
                                         {
                                             { 5, 4, 3, 2, 1 },
                                             { 5, 4, 3, 2, 1 },
                                             { 5, 4, 3, 2, 1 },
                                             { 10, 10, 12, 9, 7 },
                                             { 12, 18, 15, 11, 9 },
                                             { 38, 20, 18, 15, 10 },
                                             { 45, 32, 25, 20, 15 },
                                             { 50, 32, 25, 20, 15 },
                                             { 60, 59, 45, 40, 30 },
                                         },
                                         {
                                             { 8, 5, 3, 2, 1 },
                                             { 8, 5, 3, 2, 1 },
                                             { 8, 5, 3, 2, 1 },
                                             { 10, 10, 12, 9, 7 },
                                             { 12, 18, 15, 11, 9 },
                                             { 45, 20, 18, 15, 10 },
                                             { 50, 32, 25, 20, 15 },
                                             { 50, 32, 25, 20, 15 },
                                             { 60, 59, 45, 40, 30 },
                                         },
                                         {
                                             { 12, 8, 3, 2, 1 },
                                             { 12, 8, 3, 2, 1 },
                                             { 12, 8, 3, 2, 1 },
                                             { 15, 10, 12, 9, 7 },
                                             { 18, 18, 15, 11, 9 },
                                             { 45, 20, 18, 15, 10 },
                                             { 50, 32, 25, 20, 15 },
                                             { 50, 32, 25, 20, 15 },
                                             { 60, 59, 45, 40, 30 },
                                         },
                                         {
                                             { 61, 61, 61, 61, 61 },
                                             { 62, 62, 61, 61, 61 },
                                             { 63, 63, 61, 61, 61 },
                                             { 64, 64, 61, 61, 61 },
                                             { 65, 65, 61, 61, 61 },
                                             { 66, 65, 61, 61, 61 },
                                             { 67, 65, 64, 61, 61 },
                                             { 68, 66, 64, 61, 61 },
                                             { 70, 69, 68, 67, 65 },
                                         },
                                     };

static const int32_t m_MatchCpuLevels[DIFFICULTY_COUNT] = { 10, 30, 50, 60, 0 };

// Returns column of the story's CPU levels for the difficulty and the
// round. The original reads its table flat: a column past the row's 5
// reads on into the next rows, and past the last into m_MatchCpuLevels.
static int32_t M_GetStoryCpuLevel(const int32_t column)
{
    const int32_t row =
        m_Session.run.difficulty * SESSION_MATCH_ROUND + m_Session.story.round;
    const int32_t index = row * M_LEVEL_COLUMNS + column;
    const int32_t size =
        DIFFICULTY_COUNT * SESSION_MATCH_ROUND * M_LEVEL_COLUMNS;
    ASSERT(index >= 0 && index < size + DIFFICULTY_COUNT);
    if (index >= size) {
        return m_MatchCpuLevels[index - size];
    }
    const int32_t at = index / M_LEVEL_COLUMNS;
    return m_StoryCpuLevels[at / SESSION_MATCH_ROUND][at % SESSION_MATCH_ROUND]
                           [index % M_LEVEL_COLUMNS];
}

static bool M_IsStory(void)
{
    return m_Session.run.mode == SESSION_MODE_STORY
        || m_Session.run.mode == SESSION_MODE_EXTRA;
}

static void M_ResetState(void)
{
    m_Session.match.frozen[SIDE_P1] = false;
    m_Session.match.frozen[SIDE_P2] = false;
    m_Session.rank.frames = 0;
    m_Session.rank.tier = 2;
    m_Session.rank.tier_frames = 0;
    m_Session.rank.clock_frames = 0;
    m_Session.rank.cpu = 0;
}

// Returns what the item gauge gains a frame: more as the round goes on.
static int32_t M_GetItemGaugeGain(const uint32_t frames)
{
    if (frames < 1800) {
        return 3;
    }
    if (frames < 3600) {
        return 4;
    }
    return frames < 5400 ? 6 : 7;
}

static void M_PickStoryOpponent(void)
{
    const int32_t character = m_Session.run.characters[SIDE_P1];
    ASSERT(character >= 0 && character < M_STORY_CHARACTER_COUNT);
    const SESSION_OPPONENT *picks[CHARACTER_COUNT] = {};
    int32_t count = 0;
    int32_t total = 0;
    for (const SESSION_OPPONENT *it = m_StoryOpponents[character];
         it->round >= 0; it++) {
        if (it->round == m_Session.story.round) {
            ASSERT(count < CHARACTER_COUNT);
            total += it->weight;
            picks[count] = it;
            count++;
        }
    }
    ASSERT(count > 0);
    int16_t weight = (int16_t)Random_U32InRange((uint32_t)total);
    int32_t i = 0;
    for (; i < count; i++) {
        if (weight < picks[i]->weight
            && !m_Session.story.met[picks[i]->character]) {
            break;
        }
        weight = (int16_t)(weight - picks[i]->weight);
    }
    if (i >= count) {
        for (i = 0; m_Session.story.met[picks[i]->character]; i++) {
            ASSERT(i + 1 < count);
        }
    }
    const SESSION_OPPONENT *const opponent = picks[i];
    m_Session.match.stage = opponent->stage;
    m_Session.run.characters[SIDE_P2] = opponent->character;
    Progress_CountMatchMet(opponent->character);
    m_Session.story.met[opponent->character] = true;
    m_Session.story.opponent = opponent;
    const SESSION_STATS *const p1 = &m_Session.sides[SIDE_P1];
    if (p1->continues_used == 0 && p1->lives > 0.0f) {
        m_Session.story.cpu_levels[SIDE_P2] = M_GetStoryCpuLevel(0);
        return;
    }
    const int32_t played = m_Session.match.rounds_played;
    m_Session.story.cpu_levels[SIDE_P2] =
        M_GetStoryCpuLevel((played > 3 ? 3 : played) + 1);
}

static const SESSION_OPPONENT *M_FindMatchStage(const int32_t character)
{
    const SESSION_OPPONENT *it = m_MatchStages;
    while (it->round >= 0 && it->character != character) {
        it++;
    }
    return it->round >= 0 ? it : m_MatchStages;
}

// Returns the character of a random open stage. Counts the open ones
// among the first 14 but picks among all 16.
static int32_t M_PickRandomStage(void)
{
    const uint8_t *const open = g_Progress->play_stats.versus_open;
    uint32_t count = 0;
    for (int32_t i = 0; i < M_RANDOM_STAGE_COUNT; i++) {
        if (open[i] != 0) {
            count++;
        }
    }
    const uint32_t pick = Random_U32InRange(count);
    uint32_t n = 0;
    int32_t i = 0;
    for (; i < CHARACTER_COUNT; i++) {
        if (open[i] != 0) {
            if (n == pick) {
                break;
            }
            n++;
        }
    }
    return i;
}

static void M_PickMatchStage(void)
{
    m_Session.story.round = SESSION_MATCH_ROUND;
    int32_t character = m_Session.run.stage_choice;
    if (character == SESSION_STAGE_EITHER) {
        const uint32_t side = Random_U32InRange(2);
        character = m_Session.run.characters[side];
    } else if (character == SESSION_STAGE_RANDOM) {
        character = M_PickRandomStage();
    }
    const SESSION_OPPONENT *const opponent = M_FindMatchStage(character);
    const int32_t level = m_MatchCpuLevels[m_Session.run.difficulty];
    m_Session.story.cpu_levels[SIDE_P1] = level;
    m_Session.story.cpu_levels[SIDE_P2] = level;
    m_Session.match.stage = opponent->stage;
    m_Session.story.opponent = opponent;
}

static void M_CheckSide(const SIDE_ID side)
{
    ASSERT(side == SIDE_P1 || side == SIDE_P2);
}

void Session_Reset(void)
{
    memset(&m_Session, 0, sizeof(m_Session));
    m_Session.run.characters[SIDE_P2] = 1;
    m_Session.rank.last_item = -1;
}

void Session_Restore(const SESSION *const state)
{
    m_Session = *state;
}

void Session_SetMode(const SESSION_MODE mode)
{
    m_Session.run.mode = mode;
}

void Session_SetMatch(const SESSION_MATCH match)
{
    m_Session.run.match = match;
}

void Session_SetDifficulty(const int32_t difficulty)
{
    m_Session.run.difficulty = difficulty;
}

void Session_SetCharacter(const SIDE_ID side, const int32_t character)
{
    M_CheckSide(side);
    m_Session.run.characters[side] = character;
}

void Session_SetLives(const SIDE_ID side, const int32_t lives)
{
    M_CheckSide(side);
    m_Session.run.lives[side] = lives;
}

void Session_SetCpu(const SIDE_ID side, const bool cpu)
{
    M_CheckSide(side);
    m_Session.run.cpu[side] = cpu;
}

void Session_SetVariant(const SIDE_ID side, const int32_t variant)
{
    M_CheckSide(side);
    m_Session.run.variants[side] = variant;
}

void Session_SetStageChoice(const int32_t stage)
{
    m_Session.run.stage_choice = stage;
}

void Session_SetReplay(const bool in_replay)
{
    m_Session.run.in_replay = in_replay;
}

void Session_SetDemo(const bool in_demo)
{
    m_Session.run.in_demo = in_demo;
}

void Session_SetOutOfLives(const bool out_of_lives)
{
    m_Session.run.out_of_lives = out_of_lives;
}

void Session_SetPlaying(const bool playing)
{
    m_Session.run.playing = playing;
}

void Session_SetPaused(const bool paused)
{
    m_Session.run.paused = paused;
}

void Session_SetRngSeed(const uint16_t seed)
{
    m_Session.run.rng_seed = seed;
}

void Session_SetCharges(const int32_t charges[2])
{
    for (SIDE_ID side = SIDE_P1; side < SIDE_SHARED; side++) {
        m_Session.run.charges[side] =
            m_Session.run.cpu[side] ? SETTINGS_CHARGE_SLOW : charges[side];
    }
}

void Session_SetCpuRank(const int32_t rank)
{
    m_Session.rank.cpu = rank;
}

void Session_SetRound(const int32_t round)
{
    m_Session.story.round = round;
}

void Session_StartStage(const bool loads)
{
    M_ResetState();
    m_Session.match.held[SIDE_P1] = false;
    m_Session.match.held[SIDE_P2] = false;
    m_Session.run.continued_this_stage = false;
    m_Session.rank.last_item = -1;
    m_Session.run.frames = 0;
    m_Session.rank.item_gauge = 0;
    m_Session.match.rounds_played = 0;
    m_Session.match.wins_needed =
        m_Session.run.mode == SESSION_MODE_MATCH ? 2 : 1;
    m_Session.match.wins[SIDE_P1] = 0;
    m_Session.match.wins[SIDE_P2] = 0;
    if (loads || m_Session.run.in_replay) {
        memset(m_Session.story.met, 0, sizeof(m_Session.story.met));
    }
    if (!loads && M_IsStory()) {
        m_Session.story.round++;
    }
    m_Session.run.timeline_speed = 1.0f;
    if (loads) {
        m_Session.run.continued = false;
    }
}

void Session_StartGame(const int32_t extra_lives)
{
    memset(m_Session.sides, 0, sizeof(m_Session.sides));
    if (m_Session.run.mode == SESSION_MODE_STORY) {
        m_Session.sides[SIDE_P1].lives = (float)extra_lives + 2.0f;
    }
}

void Session_PickOpponent(void)
{
    if (M_IsStory()) {
        M_PickStoryOpponent();
    } else {
        M_PickMatchStage();
    }
}

void Session_ResetOpponentStats(void)
{
    memset(&m_Session.sides[SIDE_P2], 0, sizeof(m_Session.sides[SIDE_P2]));
}

void Session_ResetRank(void)
{
    const bool match = m_Session.run.mode == SESSION_MODE_MATCH;
    const int32_t round = m_Session.story.round;
    switch (m_Session.run.difficulty) {
    case DIFFICULTY_EXTRA:
        m_Session.rank.value = 18;
        m_Session.rank.interval = 600;
        m_Session.rank.max = 22;
        break;
    case DIFFICULTY_LUNATIC:
        m_Session.rank.value = match ? 8 : round + 6;
        m_Session.rank.interval = match ? 900 : 720;
        m_Session.rank.max = match ? 22 : round / 2 + 17;
        break;
    case DIFFICULTY_HARD:
        m_Session.rank.value = match ? 6 : round + 3;
        m_Session.rank.interval = match ? 720 : 900;
        m_Session.rank.max = match ? 22 : round / 2 + 15;
        break;
    case DIFFICULTY_NORMAL:
        m_Session.rank.value = match ? 1 : round + 1;
        m_Session.rank.interval = match ? 900 : 1200;
        m_Session.rank.max = match ? 20 : round + 10;
        break;
    case DIFFICULTY_EASY:
        m_Session.rank.value = match ? 1 : round / 3 + 1;
        m_Session.rank.interval = 1800;
        m_Session.rank.max = match ? 16 : round / 2 + 6;
        break;
    default:
        break;
    }
}

void Session_ResetRound(void)
{
    M_ResetState();
    const int32_t played = m_Session.match.rounds_played;
    const int32_t round = m_Session.story.round;
    if (m_Session.run.mode == SESSION_MODE_MATCH) {
        m_Session.rank.value -= 8;
        if (m_Session.rank.value < played) {
            m_Session.rank.value = played;
        }
    } else {
        switch (m_Session.run.difficulty) {
        case DIFFICULTY_EASY:
            m_Session.rank.value = round / 3 + 1;
            m_Session.rank.max = round / 2 + 6;
            m_Session.rank.interval = (uint32_t)(played + 3) * 600;
            break;
        case DIFFICULTY_NORMAL:
            m_Session.rank.value = round + 1;
            m_Session.rank.max = round + 10;
            m_Session.rank.interval = (uint32_t)(played + 2) * 600;
            break;
        case DIFFICULTY_HARD:
            m_Session.rank.value = round + 3;
            m_Session.rank.max = round / 2 + 15;
            m_Session.rank.interval = (uint32_t)played * 600 + 900;
            break;
        case DIFFICULTY_LUNATIC:
            m_Session.rank.value = round + 6;
            m_Session.rank.max = round / 2 + 17;
            m_Session.rank.interval = (uint32_t)played * 600 + 900;
            break;
        case DIFFICULTY_EXTRA:
            m_Session.rank.value = 18;
            m_Session.rank.max = 22;
            m_Session.rank.interval = (uint32_t)(played + 1) * 600;
            break;
        default:
            break;
        }
        m_Session.rank.value -= played * 2;
        if (m_Session.rank.value < 1) {
            m_Session.rank.value = 1;
        }
    }
    m_Session.rank.frames = 0;
    m_Session.run.frames = 0;
    Session_LowerItemGauge(1000);
}

void Session_LowerItemGauge(const int32_t amount)
{
    m_Session.rank.item_gauge -= amount;
    if (m_Session.rank.item_gauge < 0) {
        m_Session.rank.item_gauge = 0;
    }
}

void Session_LowerRankOnDeath(void)
{
    Session_LowerItemGauge(1500);
    if (m_Session.rank.tier > 4) {
        m_Session.rank.tier -= 2;
    } else if (m_Session.rank.tier > 2) {
        m_Session.rank.tier--;
    }
}

void Session_SetStoryCpuLevel(void)
{
    if (!M_IsStory()) {
        return;
    }
    const int32_t played = m_Session.match.rounds_played;
    const bool continued = m_Session.run.continued_this_stage;
    m_Session.story.cpu_levels[SIDE_P2] =
        M_GetStoryCpuLevel(played >= 4 && continued ? 4 : played + 1);
}

void Session_LoseLife(void)
{
    m_Session.sides[SIDE_P1].lives -= 1.0f;
    m_Session.sides[SIDE_P1].lives_lost += 1.0f;
}

void Session_Continue(const int32_t extra_lives)
{
    m_Session.sides[SIDE_P1].continues_used++;
    m_Session.run.continued = true;
    for (SIDE_ID side = SIDE_P1; side < SIDE_SHARED; side++) {
        m_Session.sides[side].score.shown = 0;
        m_Session.sides[side].score.value = 0;
        m_Session.sides[side].score.step = 0;
        m_Session.match.wins[side] = 0;
    }
    m_Session.sides[SIDE_P1].lives = (float)extra_lives + 2.0f;
    m_Session.run.continued_this_stage = true;
}

bool Session_AddRoundWin(const SIDE_ID side)
{
    M_CheckSide(side);
    m_Session.match.rounds_played++;
    m_Session.match.wins[side]++;
    return m_Session.match.wins[side] >= m_Session.match.wins_needed;
}

SESSION_RANK_RESULT Session_AdvanceRank(const bool dialogue_running)
{
    SESSION_RANK_RESULT result = { .raise_players = false, .item = -1 };
    if (dialogue_running) {
        return result;
    }
    ASSERT(m_Session.rank.interval != 0);
    m_Session.rank.clock_frames++;
    m_Session.rank.frames++;
    const uint32_t frames = m_Session.rank.frames;
    const uint32_t interval = m_Session.rank.interval;
    if (frames % interval == interval - 1) {
        m_Session.rank.value++;
        if (m_Session.rank.value > m_Session.rank.max) {
            m_Session.rank.value = m_Session.rank.max;
        }
    }
    m_Session.rank.tier_frames++;
    result.raise_players = frames % 3600 == 3599;
    if (m_Session.rank.tier < M_MAX_TIER
        && m_Session.rank.tier_frames % 720 == 719) {
        m_Session.rank.tier++;
    }
    if (!Session_IsHeld() && !m_Session.match.frozen[SIDE_P1]) {
        m_Session.rank.item_gauge += M_GetItemGaugeGain(frames);
    }
    if (m_Session.rank.item_gauge > M_ITEM_GAUGE_FULL) {
        int32_t item = (uint16_t)(Random_U16() % M_ITEM_COUNT);
        if (item == m_Session.rank.last_item) {
            item++;
            if (item >= M_ITEM_COUNT) {
                item = 0;
            }
        }
        m_Session.rank.item_gauge -= M_ITEM_GAUGE_FULL;
        m_Session.rank.last_item = item;
        result.item = item;
    }
    return result;
}

void Session_CountScore(void)
{
    for (SIDE_ID side = SIDE_P1; side <= SIDE_P2; side++) {
        SESSION_STATS *const stats = &m_Session.sides[side];
        if (stats->score.value > M_MAX_SCORE) {
            stats->score.value = M_MAX_SCORE;
        }
        if (stats->score.shown == stats->score.value) {
            continue;
        }
        if (stats->score.value < stats->score.shown) {
            stats->score.value = stats->score.shown;
        }
        uint32_t step = (stats->score.value - stats->score.shown) / 15;
        if (step >= M_MAX_SCORE_STEP) {
            step = M_MAX_SCORE_STEP;
        } else if (step == 0) {
            step = 1;
        }
        if (stats->score.step < step) {
            stats->score.step = step;
        }
        if (stats->score.shown + stats->score.step > stats->score.value) {
            stats->score.step = stats->score.value - stats->score.shown;
        }
        stats->score.shown += stats->score.step;
        if (stats->score.shown >= stats->score.value) {
            stats->score.step = 0;
            stats->score.shown = stats->score.value;
        }
    }
}

void Session_EndScore(void)
{
    for (SIDE_ID side = SIDE_P1; side <= SIDE_P2; side++) {
        SESSION_STATS *const stats = &m_Session.sides[side];
        if (stats->score.value > M_MAX_SCORE) {
            stats->score.value = M_MAX_SCORE;
        }
        stats->score.shown = stats->score.value;
    }
}

void Session_AddScore(const SIDE_ID side, const int32_t points)
{
    M_CheckSide(side);
    m_Session.sides[side].score.value += (uint32_t)(points / 10);
}

bool Session_GiveExtend(void)
{
    SESSION_STATS *const p1 = &m_Session.sides[SIDE_P1];
    // The thresholds wrap as the original's 32-bit products do.
    const uint32_t extends = (uint32_t)p1->extends;
    uint32_t next;
    int32_t last;
    switch (m_Session.run.mode) {
    case SESSION_MODE_STORY:
        next = extends * 2000000u + 1000000u;
        last = 5;
        break;
    case SESSION_MODE_EXTRA:
        next = (extends + 1) * 500000u;
        last = 8;
        break;
    default:
        return false;
    }
    if (p1->score.shown < next) {
        return false;
    }
    const bool gained = p1->lives < M_MAX_LIVES;
    if (gained) {
        p1->lives += 1.0f;
    }
    p1->extends++;
    if (p1->extends >= last) {
        p1->extends = M_NO_EXTENDS;
    }
    return gained;
}

void Session_StopExtends(void)
{
    m_Session.sides[SIDE_P1].extends = M_LAST_EXTEND;
}

void Session_SetFrozen(const SIDE_ID side, const bool frozen)
{
    M_CheckSide(side);
    m_Session.match.frozen[side] = frozen;
}

void Session_SetHeld(const SIDE_ID side, const bool held)
{
    M_CheckSide(side);
    m_Session.match.held[side] = held;
}

bool Session_IsHeld(void)
{
    return m_Session.match.held[SIDE_P1] || m_Session.match.held[SIDE_P2];
}

void Session_AddFrame(void)
{
    m_Session.run.frames++;
}

void Session_EndMatch(void)
{
    m_Session.match.prev_characters[SIDE_P1] =
        m_Session.run.characters[SIDE_P1];
    m_Session.match.prev_characters[SIDE_P2] =
        m_Session.run.characters[SIDE_P2];
    m_Session.match.prev_stage = m_Session.match.stage;
}

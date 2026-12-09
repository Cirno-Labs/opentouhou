#pragma once

#include "pc98/pmd/data.h"

// The types that more than one part of pc98/pmd shares, to avoid a
// circular include between them.

typedef struct PMD PMD;

typedef enum { PMD_BOARD_26, PMD_BOARD_86, PMD_BOARD_YMF288 } PMD_BOARD;

// The music tracks' read positions and the tempo and measure state that
// pmd/sequence.h steps and the driver holds.

#define PMD_SEQUENCE_PART_COUNT 14
#define PMD_SEQUENCE_WORK_SIZE 65536

typedef struct {
    uint16_t position;
    uint16_t repeat_position;
    uint8_t remaining;
    uint8_t loop_check;
    uint8_t mask;
    uint8_t slots;
    uint8_t key_ons;
    bool active;
} PMD_SEQUENCE_PART;

typedef struct {
    const PMD_SONG *song;
    uint8_t *work;
    PMD_SEQUENCE_PART parts[PMD_SEQUENCE_PART_COUNT];
    uint64_t step;
    uint16_t rhythm_position;
    uint16_t measure;
    uint8_t timer_b;
    uint8_t tempo;
    uint8_t measure_length;
    uint8_t measure_tick;
    uint8_t status;
    uint8_t loops;
    bool playing;
    bool failed;
} PMD_SEQUENCE;

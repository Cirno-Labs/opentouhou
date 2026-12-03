#pragma once

#include "th04/screens/opening.h"

typedef enum {
    FAKE_OPENING_OK,
    FAKE_OPENING_LOAD,
    FAKE_OPENING_BEGIN,
    FAKE_OPENING_UPDATE,
} FAKE_OPENING_FAILURE;

typedef struct {
    uint64_t chip_time;
    uint64_t edges;
    uint16_t count;
    uint16_t actions;
    uint8_t blink;
} FAKE_OPENING_STEP;

void FakeOpening_Reset(void);
void FakeOpening_Fail(FAKE_OPENING_FAILURE failure);
void FakeOpening_QuitAfter(uint64_t edges);
void FakeOpening_SetAction(OPENING_ACTION action);
FAKE_OPENING_STEP FakeOpening_Observe(void);
size_t FakeOpening_GetSteps(void);
FAKE_OPENING_STEP FakeOpening_GetStep(size_t index);
bool FakeOpening_IsActive(void);

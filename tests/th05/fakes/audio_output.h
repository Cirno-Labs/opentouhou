#pragma once

#include "pc98/pmd.h"

PMD *FakeAudioOutput_GetDriver(void);
uint64_t FakeAudioOutput_GetHash(void);
void FakeAudioOutput_Reset(void);
void FakeAudioOutput_FailNextRender(void);

#pragma once

// A fake th03/charge.c. Each call logs its name with Fake_Called and
// counts in fake_Charge. Charge_Add and Charge_AddHyper return what
// fake_Charge holds; updates and hits are silent and hit nothing. The
// character strategies are empty and the shared helpers do nothing.

#include "th03/charge.h"

#include <stddef.h>

typedef struct {
    CHARGE_RESULT add;
    CHARGE_RESULT add_hyper;
    size_t adds;
    size_t hypers;
    size_t hyper_ends;
} FAKE_CHARGE;

extern FAKE_CHARGE fake_Charge;

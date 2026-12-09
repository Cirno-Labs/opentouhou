#pragma once

#include "pc98/pmd/driver.h"
#include "pc98/pmd/effect.h"
#include "pc98/pmd/fm.h"
#include "pc98/pmd/rhythm.h"
#include "pc98/pmd/ssg.h"
#include "pc98/pmd/ssg_effect.h"
#include "pc98/pmd/types.h"

// Combines PMD's FM, SSG, rhythm and effect parts over one chip into the
// driver that pc98/pmd/driver.h exposes. Only the parts and their tests
// include this header.

struct PMD {
    PMD_CHIP chip;
    PMD_BOARD board;
    PMD_SEQUENCE sequence;
    PMD_FM fm;
    PMD_SSG ssg;
    PMD_CONTROL control;
    PMD_EFFECT_PLAYER effect;
    PMD_SSG_EFFECTS ssg_effect;
    PMD_SSG_EFFECT_BANK ssg_effect_bank;
    RESULT error;
    PMD_RHYTHM rhythm;
    uint16_t deferred_masks;
    uint8_t timer_b;
    uint8_t timer_a;
    uint8_t last_timer_a;
    uint8_t timer_delta;
    uint8_t dispatch_part;
    bool dispatching;
    bool failed;
    bool pending_a;
};

void Pmd_StartPorts(PMD *pmd);
void Pmd_Silence(PMD *pmd);

RESULT Pmd_StopEffect(PMD *pmd);

// Shares SSG3 with music. Melody can take over low-priority percussion.
RESULT Pmd_PlaySsgEffect(PMD *pmd, uint8_t id);
void Pmd_StopSsgEffect(PMD *pmd);

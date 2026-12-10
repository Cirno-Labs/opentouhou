#include "core/base/assert.h"
#include "pc98/pmd/data.h"
#include "pc98/pmd/sequence.h"
#include "pc98/pmd/state.h"

#include <string.h>

static void M_Require(const RESULT result)
{
    if (!IS_OK(result)) {
        LOG_FATAL("PMD: %s", result.message);
    }
}

static RESULT M_ReleaseEffect(PMD *const pmd)
{
    pmd->fm.effect_active = false;
    if (pmd->sequence.playing) {
        MUST(PmdFm_Restore(
            &pmd->fm, pmd->sequence.song, pmd->sequence.work,
            PMD_SEQUENCE_WORK_SIZE));
        if (pmd->board == PMD_BOARD_26) {
            PmdChip_Write(&pmd->chip, 0x27, 0x0f);
        }
    }
    return OK;
}

static void M_TimerA(PMD *const pmd)
{
    pmd->timer_a++;
    PMD_FADE *const fade = &pmd->control.fade;
    if ((pmd->timer_a & 7) == 0 && fade->speed != 0) {
        const unsigned sum = (unsigned)fade->volume + fade->speed;
        if (fade->speed < 128) {
            if (sum >= 256) {
                fade->volume = 255;
                fade->speed = 0;
                if (fade->stop_on_end) {
                    fade->pending_stop = true;
                }
            } else {
                fade->volume = (uint8_t)sum;
            }
        } else if (sum < 256) {
            fade->volume = fade->speed = 0;
        } else {
            fade->volume = (uint8_t)sum;
        }
    }
    RESULT result = OK;
    if (!pmd->failed && pmd->ssg_effect.priority != 0) {
        result = PmdSsgEffect_Step(&pmd->ssg_effect);
        pmd->ssg.effect_active = pmd->ssg_effect.priority != 0;
        pmd->ssg.effect_id = pmd->ssg_effect.id;
    }
    if (IS_OK(result) && !pmd->failed && pmd->effect.playing) {
        pmd->effect.control.random_seed = pmd->control.random_seed;
        pmd->effect.control.tied = pmd->control.tied;
        result = PmdEffect_Step(
            &pmd->effect, (uint8_t)(pmd->timer_a - pmd->last_timer_a),
            fade->speed != 0);
        pmd->control.random_seed = pmd->effect.control.random_seed;
        pmd->control.tied = pmd->effect.control.tied;
        if (IS_OK(result) && !pmd->effect.playing) {
            result = M_ReleaseEffect(pmd);
        }
    }
    if (!IS_OK(result)) {
        pmd->error = result;
        pmd->failed = true;
        PmdEffect_Stop(&pmd->effect);
        Pmd_StopSsgEffect(pmd);
        pmd->fm.effect_active = false;
        PmdSequence_Stop(pmd);
    }
}

static void M_SetEffectMask(PMD *const pmd, const uint8_t part)
{
    if (pmd->dispatching && pmd->dispatch_part == part
        && pmd->sequence.parts[part].mask == 0) {
        // Inline effects do not switch their issuing part's current parser
        // branch. Apply its mask after dispatch, or at an explicit mask change.
        pmd->deferred_masks |= (uint16_t)(1u << part);
    } else {
        PmdSequence_SetMask(
            &pmd->sequence, part, (pmd->sequence.parts[part].mask & 15) | 2);
    }
}

static void M_Stop(PMD *const pmd, const bool external)
{
    if (external) {
        pmd->control.fade.inline_requested = false;
    }
    if (pmd->sequence.playing) {
        PmdSequence_Stop(pmd);
    } else {
        Pmd_Silence(pmd);
    }
}

static void M_TimerB(PMD *const pmd)
{
    if (pmd->failed) {
        return;
    }
    if (pmd->control.fade.pending_stop) {
        M_Stop(pmd, false);
    }
    const bool playing = pmd->sequence.playing;
    pmd->timer_delta = (uint8_t)(pmd->timer_a - pmd->last_timer_a);
    const RESULT result = PmdSequence_Step(pmd);
    if (playing) {
        pmd->last_timer_a = pmd->timer_a;
    }
    if (!IS_OK(result)) {
        if (IS_OK(pmd->error)) {
            pmd->error = result;
        } else {
            Result_Ignore(result);
        }
        pmd->failed = true;
        PmdEffect_Stop(&pmd->effect);
        if (pmd->ssg_effect.priority != 0) {
            Pmd_StopSsgEffect(pmd);
        }
        pmd->fm.effect_active = false;
        return;
    }
    if (pmd->failed) {
        pmd->sequence.failed = true;
        PmdEffect_Stop(&pmd->effect);
        if (pmd->ssg_effect.priority != 0) {
            Pmd_StopSsgEffect(pmd);
        }
        pmd->fm.effect_active = false;
        PmdSequence_Stop(pmd);
        return;
    }
    if (pmd->timer_b != pmd->sequence.timer_b) {
        pmd->timer_b = pmd->sequence.timer_b;
        PmdChip_Write(&pmd->chip, 0x26, pmd->timer_b);
    }
}

static void M_Timer(
    void *const context, OPNA *const chip, const unsigned timer,
    const uint64_t time)
{
    PMD *const pmd = context;
    if (timer == 1) {
        PmdChip_ReloadTimerB(&pmd->chip, time);
    }
    if ((Opna_ReadPort(chip, 0) & (1u << timer)) == 0) {
        return;
    }
    // A shared IRQ acknowledges coincident timers once, then handles B first.
    if (timer == 0 && pmd->chip.next_b == time) {
        pmd->pending_a = true;
        return;
    }
    PmdChip_Write(&pmd->chip, 0x27, 0x3f);
    if (timer == 0) {
        M_TimerA(pmd);
    } else {
        M_TimerB(pmd);
        if (pmd->pending_a) {
            pmd->pending_a = false;
            M_TimerA(pmd);
        }
    }
}

void Pmd_StartPorts(PMD *const pmd)
{
    PmdChip_Write(&pmd->chip, 0x29, 0x83);
    if (!pmd->ssg.effect_active) {
        PmdChip_Write(&pmd->chip, 6, 0);
    }
    const PMD_BOARD_LAYOUT *const layout = PmdBoard_GetLayout(pmd->board);
    for (uint8_t bank = 0; bank < layout->fm_bank_count; bank++) {
        for (uint16_t reg = 0xb4; reg <= 0xb6; reg++) {
            if (bank == 0 || reg != 0xb6 || !pmd->fm.effect_active) {
                PmdChip_Write(&pmd->chip, bank * 256 + reg, 0xc0);
            }
        }
    }
    PmdChip_Write(&pmd->chip, 0x22, 0);
    if (pmd->board != PMD_BOARD_26) {
        PmdRhythm_Reset(&pmd->rhythm);
    } else {
        PmdChip_Write(&pmd->chip, 0x110, 0x80);
        PmdChip_Write(&pmd->chip, 0x110, 0x18);
    }
    if (pmd->timer_b != pmd->sequence.timer_b) {
        pmd->timer_b = pmd->sequence.timer_b;
        PmdChip_Write(&pmd->chip, 0x26, pmd->timer_b);
    }
    PmdChip_Write(&pmd->chip, 0x25, 0);
    PmdChip_Write(&pmd->chip, 0x24, 0);
    PmdChip_Write(&pmd->chip, 0x27, 0x3f);
}

void Pmd_Silence(PMD *const pmd)
{
    pmd->dispatching = false;
    pmd->deferred_masks = 0;
    pmd->control.fade.volume = 255;
    pmd->control.fade.speed = 0;
    pmd->control.fade.pending_stop = false;
    g_PmdFmPart.stop(&pmd->fm);
    g_PmdSsgPart.stop(&pmd->ssg);
    if (pmd->board == PMD_BOARD_86) {
        PmdChip_Write(&pmd->chip, 0x110, 0x80);
        PmdChip_Write(&pmd->chip, 0x110, 0x18);
    }
}

RESULT Pmd_PlayEffect(PMD *const pmd, const uint8_t effect)
{
    FAIL_IF(
        pmd->failed || effect >= PMD_EFFECT_COUNT,
        "Invalid PMD effect request");
    MUST(Pmd_StopEffect(pmd));
    const PMD_BOARD_LAYOUT *const layout = PmdBoard_GetLayout(pmd->board);
    for (uint8_t part = layout->effect_part; part <= 5; part++) {
        M_SetEffectMask(pmd, part);
    }
    pmd->fm.effect_active = true;
    return PmdEffect_Play(&pmd->effect, effect);
}

RESULT Pmd_StopEffect(PMD *const pmd)
{
    if (!pmd->effect.playing) {
        return OK;
    }
    PmdEffect_Stop(&pmd->effect);
    return M_ReleaseEffect(pmd);
}

RESULT Pmd_PlaySsgEffect(PMD *const pmd, const uint8_t id)
{
    FAIL_IF(
        pmd->failed || id >= pmd->ssg_effect.bank->count,
        "Invalid PMD SSG effect request");
    if (pmd->ssg_effect.priority <= pmd->ssg_effect.bank->priorities[id]) {
        M_SetEffectMask(pmd, 8);
    }
    MUST(PmdSsgEffect_Play(&pmd->ssg_effect, id));
    pmd->ssg.effect_active = pmd->ssg_effect.priority != 0;
    pmd->ssg.effect_id = pmd->ssg_effect.id;
    return OK;
}

void Pmd_StopSsgEffect(PMD *const pmd)
{
    PmdSsgEffect_Stop(&pmd->ssg_effect);
    pmd->ssg.effect_active = false;
    pmd->ssg.effect_id = pmd->ssg_effect.id;
}

RESULT Pmd_Create(
    const PMD_EFFECTS *const effects, const PMD_BOARD board,
    const uint8_t initial_timer_b, const ALLOCATOR *const allocator,
    PMD **const out)
{
    *out = nullptr;
    FAIL_IF(effects == nullptr, "Missing PMD effects");
    FAIL_IF(
        board != PMD_BOARD_26 && board != PMD_BOARD_86
            && board != PMD_BOARD_YMF288,
        "Invalid PMD board");
    PMD *const pmd = Allocator_AllocZ(allocator, sizeof(*pmd));
    pmd->board = board;
    PmdSequence_Init(pmd, allocator);
    PmdRhythm_Init(&pmd->rhythm, &pmd->chip, &pmd->control);
    pmd->control.fade.stop_on_end = true;
    PmdChip_Init(&pmd->chip, allocator, M_Timer, pmd);
    g_PmdFmPart.init(&pmd->fm, &pmd->control, &pmd->chip, board);
    g_PmdSsgPart.init(&pmd->ssg, &pmd->control, &pmd->chip, board);
    if (board != PMD_BOARD_26) {
        PmdChip_Write(&pmd->chip, 0x29, 0x83);
    }
    PmdChip_Write(&pmd->chip, 7, 0xbf);
    pmd->timer_b = pmd->sequence.timer_b;
    PmdChip_Write(&pmd->chip, 0x25, 0);
    PmdChip_Write(&pmd->chip, 0x24, 0);
    PmdChip_Write(&pmd->chip, 0x26, initial_timer_b);
    PmdChip_Write(&pmd->chip, 0x27, 0x3f);
    PmdChip_Write(&pmd->chip, 0x26, pmd->timer_b);
    MUST(PmdSsgEffect_LoadTable(&pmd->ssg_effect_bank));
    PmdSsgEffect_Init(&pmd->ssg_effect, &pmd->ssg_effect_bank, &pmd->chip);
    MUST(PmdEffect_Init(
        &pmd->effect, effects, allocator, &pmd->chip,
        PmdBoard_GetLayout(board)->effect_part));
    if (board != PMD_BOARD_26) {
        Pmd_Silence(pmd);
    }
    *out = pmd;
    return OK;
}

void Pmd_SetSong(PMD *const pmd, const PMD_SONG *const song)
{
    M_Require(PmdSequence_Load(pmd, song));
    Result_Ignore(pmd->error);
    pmd->error = OK;
    pmd->failed = false;
}

RESULT Pmd_LoadEffects(PMD *const pmd, const PMD_EFFECTS *const effects)
{
    return PmdEffect_Load(&pmd->effect, effects);
}

void Pmd_Start(PMD *const pmd)
{
    if (pmd->failed) {
        LOG_FATAL("PMD: PMD clock requires a song reload");
    }
    if (pmd->sequence.song == nullptr) {
        LOG_FATAL("PMD: Missing PMD song");
    }
    pmd->sequence.timer_b = 200;
    pmd->sequence.tempo = 78;
    M_Require(PmdSequence_Start(pmd));
}

void Pmd_Stop(PMD *const pmd)
{
    M_Stop(pmd, true);
}

void Pmd_Fade(PMD *const pmd, const int8_t speed)
{
    pmd->control.fade.speed = (uint8_t)speed;
}

uint16_t Pmd_GetMeasure(const PMD *const pmd)
{
    return pmd->sequence.measure;
}

PMD_PART_NOTE Pmd_GetPartNote(const PMD *const pmd, const uint8_t part)
{
    ASSERT(part < 9);
    const PMD_PART *const channel =
        part < 6 ? &pmd->fm.channels[part] : &pmd->ssg.channels[part - 6];
    const PMD_PART_NOTE note = {
        .note = channel->pitch.note,
        .remaining = pmd->sequence.parts[part].remaining,
        .gate = channel->note.gate,
    };
    return note;
}

uint64_t Pmd_GetNextTimerTime(const PMD *const pmd)
{
    return Opna_GetNextTimerTime(pmd->chip.opna);
}

void Pmd_Render(PMD *const pmd, OPNA_FRAME *const output, const size_t frames)
{
    if (pmd->failed) {
        LOG_FATAL("PMD: PMD clock requires a song reload");
    }
    Opna_Render(pmd->chip.opna, output, frames);
    const RESULT result = pmd->error;
    pmd->error = OK;
    M_Require(result);
}

void Pmd_AdvanceTo(PMD *const pmd, const uint64_t time)
{
    if (pmd->failed) {
        LOG_FATAL("PMD: PMD clock requires a song reload");
    }
    Opna_AdvanceTo(pmd->chip.opna, time);
    const RESULT result = pmd->error;
    pmd->error = OK;
    M_Require(result);
}

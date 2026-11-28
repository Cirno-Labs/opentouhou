#include "th02/dialogue.h"

#include "th02/audio.h"
#include "th02/background.h"
#include "th02/display/palette.h"
#include "th02/display/video.h"
#include "th02/hud.h"
#include "th02/player.h"
#include "th02/score.h"
#include "th02/stage.h"

#include "core/base/assert.h"
#include "pc98/zun/math16.h"

#include <string.h>

static DIALOGUE_RESULT M_NextInput(DIALOGUE *const dialogue)
{
    dialogue->phase =
        dialogue->cursor <= 80 ? DIALOGUE_REVEAL : DIALOGUE_CONFIRM_INPUT;
    return DIALOGUE_INPUT;
}

void Dialogue_BeginBox(
    DIALOGUE *const dialogue, DIALOGUE_RUNTIME *const runtime,
    const DIALOGUE_VIEW *const view, const int16_t face)
{
    memset(dialogue, 0, sizeof(*dialogue));
    dialogue->runtime = runtime;
    dialogue->view = view;
    dialogue->face = face;
    dialogue->cursor = 6;
    dialogue->box = runtime->box;
    if (view != nullptr && view->wipe != nullptr) {
        view->wipe(view->context);
    }
}

DIALOGUE_RESULT Dialogue_UpdateBox(
    DIALOGUE *const dialogue, const INPUT_SAMPLE *const sample)
{
    if (dialogue->phase == DIALOGUE_FINISHED) {
        return DIALOGUE_DONE;
    }
    if (dialogue->phase == DIALOGUE_FIRST_INPUT) {
        dialogue->phase = DIALOGUE_REVEAL;
        return DIALOGUE_INPUT;
    }
    if (dialogue->phase == DIALOGUE_REVEAL_FRAME) {
        if (dialogue->iterations % 3 == 0) {
            dialogue->cursor += 2;
        }
        return M_NextInput(dialogue);
    }
    ASSERT(sample != nullptr);
    if (dialogue->phase == DIALOGUE_CONFIRM_INPUT) {
        Input_BeginWait(&dialogue->wait, sample);
        dialogue->phase = DIALOGUE_CONFIRM_FRAMES;
        return DIALOGUE_FRAME;
    }
    if (dialogue->phase == DIALOGUE_CONFIRM_FRAMES) {
        if (Input_AdvanceWait(&dialogue->wait, sample)) {
            dialogue->runtime->box++;
            dialogue->phase = DIALOGUE_FINISHED;
            return DIALOGUE_DONE;
        }
        return DIALOGUE_FRAME;
    }
    ASSERT(dialogue->phase == DIALOGUE_REVEAL);
    dialogue->runtime->keys = Input_Sense(sample);
    const DIALOGUE_VIEW *const view = dialogue->view;
    if (view != nullptr && view->face != nullptr) {
        view->face(view->context, dialogue->face);
    }
    if (dialogue->cursor <= 72 && view != nullptr && view->text != nullptr) {
        const uint8_t line = dialogue->cursor <= 36 ? 0 : 1;
        view->text(
            view->context, dialogue->box, line, dialogue->cursor - line * 36);
    }
    dialogue->iterations++;
    if (dialogue->runtime->keys == 0) {
        dialogue->phase = DIALOGUE_REVEAL_FRAME;
        return DIALOGUE_FRAME;
    }
    dialogue->cursor += 2;
    return M_NextInput(dialogue);
}

static int16_t M_Top(const int16_t top, const int16_t scroll)
{
    const int16_t sum = Math16_Wrap((int32_t)top + scroll);
    return sum >= 400 ? sum - 400 : sum;
}

static void M_BeginSlide(
    DIALOGUE_SLIDE *const slide, const PATTERN_BANK *const patterns,
    const bool leave)
{
    ASSERT(g_Background->pages.front < 2 && g_Background->pages.back < 2);
    ASSERT(g_Background->pages.line >= 0 && g_Background->pages.line < 400);
    ASSERT(g_Grcg->mode == 0);
    slide->patterns = patterns;
    slide->leave = leave;
    slide->pending = false;
    slide->done = false;
    slide->left = leave ? 32 : 400;
    slide->top = M_Top(320, g_Background->pages.line);
    slide->bottom = M_Top(32, slide->top);
}

static void M_PutSlide(
    const PATTERN_BANK *const patterns, const uint16_t image,
    const int16_t left, const int16_t top, const bool tiny)
{
    const PATTERN *const pattern = &patterns->entries[image];
    ASSERT(pattern->data != nullptr);
    if (tiny) {
        Draw_SpriteRollTiny(pattern, left, top);
    } else {
        Draw_SpriteRoll(pattern, left, top);
    }
}

static int16_t M_DrawSlide(const DIALOGUE_SLIDE *const slide)
{
    const PATTERN_BANK *const patterns = slide->patterns;
    Background_Mark(g_Background->pages.line, 32, 320, 384, 80);
    Background_RepaintDirty();
    M_PutSlide(
        patterns, 0, g_Player->current.x,
        M_Top(g_Player->current.y, g_Background->pages.line), false);
    const ENTITY_POINT option = g_Player->option[g_Background->pages.back];
    const int16_t top = M_Top(option.y, g_Background->pages.line);
    M_PutSlide(patterns, 72, option.x, top, true);
    M_PutSlide(patterns, 72, Math16_Wrap((int32_t)option.x + 48), top, true);
    int16_t left = slide->left;
    for (uint16_t part = 0; part < 12; part++) {
        const uint16_t image = part < 3 ? 34 + part : part == 11 ? 38 : 37;
        if (left >= 16 && left <= 400) {
            M_PutSlide(patterns, image, left, slide->top, false);
            M_PutSlide(patterns, image + 8, left, slide->bottom, false);
        }
        left += 32;
    }
    return left;
}

void Dialogue_BeginSlideEnter(
    DIALOGUE_SLIDE *const slide, const PATTERN_BANK *const patterns)
{
    memset(slide, 0, sizeof(*slide));
    Hud_WipePlayfield();
    Score_GrantBonus();
    Video_ScrollUp(g_Background->pages.line);
    Palette_SetTone(100);
    Video_AccessPage(g_Background->pages.front);
    Hud_WipePlayfield();
    M_BeginSlide(slide, patterns, false);
    slide->restore_disabled = g_Background->cache.mode == TILE_DISABLED;
    if (slide->restore_disabled) {
        Background_SetMode(TILE_BLACK);
    }
}

void Dialogue_BeginSlideLeave(
    DIALOGUE_SLIDE *const slide, const PATTERN_BANK *const patterns)
{
    Hud_WipePlayfield();
    M_BeginSlide(slide, patterns, true);
}

DIALOGUE_SLIDE_RESULT Dialogue_UpdateSlide(DIALOGUE_SLIDE *const slide)
{
    if (slide->done) {
        return DIALOGUE_SLIDE_DONE;
    }
    if (slide->pending) {
        const int16_t end = M_DrawSlide(slide);
        if (slide->leave ? end < 48 : slide->left <= 32) {
            if (slide->leave) {
                if (slide->restore_disabled) {
                    Background_SetMode(TILE_DISABLED);
                    slide->restore_disabled = false;
                }
                Video_AccessPage(g_Background->pages.back);
            }
            slide->done = true;
            return DIALOGUE_SLIDE_DONE;
        }
    }
    slide->left -= 16;
    slide->pending = true;
    return DIALOGUE_SLIDE_FRAME;
}

static void M_Circles(const int radius, const bool erase)
{
    Draw_ChargerSetColor(erase ? 0 : 10);
    Draw_CircleFill(224, 144, radius);
    Draw_ChargerSetColor(erase ? 0 : 13);
    Draw_Circle(224, 144, (radius % 50) * 4);
    Draw_ChargerSetColor(erase ? 0 : 15);
    Draw_Circle(224, 144, (radius % 30) * 7);
}

void Dialogue_BeginSummon(
    DIALOGUE_SUMMON *const summon, const PATTERN_BANK *const patterns,
    void (*const draw)(const PATTERN_BANK *patterns))
{
    memset(summon, 0, sizeof(*summon));
    summon->patterns = patterns;
    summon->draw = draw;
    summon->radius = 150;
    Draw_ClipSetSummonArea();
    Audio_PlayEffect(SOUND_EFFECT_ATTACK_START);
    M_Circles(summon->radius, false);
    Wait_Delay(&summon->wait, 1);
}

bool Dialogue_UpdateSummon(DIALOGUE_SUMMON *const summon)
{
    if (summon->done) {
        return true;
    }
    if (!Wait_Ready(&summon->wait, nullptr, 0)) {
        return false;
    }
    if (summon->radius != 0) {
        M_Circles(summon->radius, true);
        Palette_SetTone((int16_t)(((150 - summon->radius) / 3) * 2 + 100));
        Audio_UpdateEffects();
        summon->radius--;
        if (summon->radius != 0) {
            M_Circles(summon->radius, false);
            Wait_Delay(&summon->wait, 1);
            return false;
        }
        Draw_ChargerSetColor(0);
        Draw_BoxFill(
            g_Clip, g_Clip->left, g_Clip->top, g_Clip->right, g_Clip->bottom);
        Draw_ChargerOff();
        if (summon->draw != nullptr) {
            summon->draw(summon->patterns);
        }
    } else {
        summon->fade++;
    }
    Palette_SetTone((int16_t)(200 - summon->fade * 10));
    if (summon->fade == 10) {
        summon->done = true;
        return true;
    }
    Wait_Delay(&summon->wait, 3);
    return false;
}

static void M_Tile(
    const uint8_t *const pixels, const int16_t left, const int16_t top)
{
    uint8_t *const page = g_Video.pages[g_Video.drawing_page];
    for (size_t row = 0; row < 16; row++) {
        const size_t offset = ((size_t)top + row) * 80 + left / 8;
        if (offset < VIDEO_PLANE_SIZE) {
            memcpy(page + offset * 8, pixels + row * 16, 16);
        } else {
            // Only blue and red stores reach another VRAM plane.
            uint8_t *const destination = page + (offset - VIDEO_PLANE_SIZE) * 8;
            for (size_t x = 0; x < 16; x++) {
                destination[x] =
                    (destination[x] & ~6u) | ((pixels[row * 16 + x] & 3u) << 1);
            }
        }
    }
}

static void M_Wipe(void *const context)
{
    DIALOGUE_RENDER *const render = context;
    for (uint16_t line = 0; line < 2; line++) {
        Text_PutText(14, 21 + line, &render->assets->blank, UINT16_MAX, 0xe1);
    }
}

static void M_Face(void *const context, const int16_t image)
{
    DIALOGUE_RENDER *const render = context;
    ASSERT(g_Background->pages.line >= 0 && g_Background->pages.line < 400);
    int16_t top = 328 + g_Background->pages.line;
    if (top >= 400) {
        top -= 400;
    }
    ASSERT(g_Grcg->mode == 0);
    if (image == 255) {
        Draw_ChargerSetColor(0);
        Draw_BoxFill(g_Clip, 40, top, 87, top + 47);
        Draw_ChargerOff();
        return;
    }
    ASSERT(image >= 0 && image + 34 < render->assets->faces.count);
    for (size_t row = 0; row < 3; row++) {
        for (size_t column = 0; column < 3; column++) {
            const size_t tile = image + row * 16 + column;
            M_Tile(
                render->assets->faces.pixels + tile * 256,
                (int16_t)(40 + column * 16), top);
        }
        top += 16;
        if (top >= 400) {
            top -= 400;
        }
    }
}

static void M_Text(
    void *const context, const uint8_t box, const uint8_t line,
    const uint16_t bytes)
{
    DIALOGUE_RENDER *const render = context;
    ASSERT(box < render->assets->count && line < 2 && bytes <= 36);
    const TRAM_TEXT *const text =
        render->show_continues && box == render->continued_box && line == 0
        ? &render->continued_line
        : &render->assets->boxes[box].lines[line];
    Text_PutText(14, 21 + line, text, bytes, 0xe1);
}

DIALOGUE_VIEW Dialogue_View(DIALOGUE_RENDER *const render)
{
    return (DIALOGUE_VIEW) { M_Wipe, M_Face, M_Text, render };
}

void Dialogue_Continues(
    DIALOGUE_RENDER *const render, const uint8_t box,
    const TRAM_CHARACTER digits[10], const uint16_t continues)
{
    ASSERT(continues > 0 && continues <= 99);
    ASSERT(box < render->assets->count);
    const TRAM_TEXT *const text = &render->assets->boxes[box].lines[0];
    ASSERT(text->count <= 36);
    memcpy(
        render->continued_characters, text->characters,
        (size_t)text->count * sizeof(*text->characters));
    unsigned replaced = 0;
    uint16_t previous = 0;
    for (int32_t i = 0; i < text->count; i++) {
        TRAM_CHARACTER *const character = &render->continued_characters[i];
        const uint16_t end = character->source_end;
        if (previous == 8 || previous == 10) {
            ASSERT(character->wide && end == previous + 2);
            const unsigned digit =
                previous == 8 ? continues / 10 : continues % 10;
            if (previous == 10 || digit != 0) {
                const uint32_t offset = character->text_offset;
                *character = digits[digit];
                character->source_end = end;
                character->text_offset = offset;
            }
            replaced++;
        }
        previous = end;
    }
    ASSERT(replaced == 2);
    render->continued_line = *text;
    render->continued_line.characters = render->continued_characters;
    render->continued_box = box;
    render->show_continues = true;
}

static bool M_Wait(DIALOGUE_SEQUENCE *const sequence)
{
    Wait_Delay(&sequence->wait, 1);
    sequence->waiting = true;
    return false;
}

static void M_BeginSequence(
    DIALOGUE_SEQUENCE *const sequence, const PATTERN_BANK *const patterns,
    const DIALOGUE_ASSETS *const assets, DIALOGUE_RUNTIME *const runtime,
    const bool slide)
{
    memset(sequence, 0, sizeof(*sequence));
    sequence->patterns = patterns;
    sequence->render = (DIALOGUE_RENDER) {
        .assets = assets,
    };
    sequence->view = Dialogue_View(&sequence->render);
    sequence->runtime = runtime;
    if (slide) {
        Dialogue_BeginSlideEnter(&sequence->slide, sequence->patterns);
    } else {
        sequence->phase = DIALOGUE_SEQUENCE_BOXES;
    }
}

static void M_Generic(
    DIALOGUE_SEQUENCE *const sequence, const DIALOGUE_SCRIPTS *const scripts,
    const uint8_t stage, const bool post)
{
    ASSERT(stage < 6);
    const unsigned script = stage * 2 + post;
    sequence->faces = scripts->faces[script];
    sequence->count = scripts->counts[script];
    sequence->leave = !post;
    ASSERT(
        (unsigned)sequence->runtime->box + sequence->count
        <= sequence->render.assets->count);
}

void Dialogue_Begin(
    DIALOGUE_SEQUENCE *const sequence, const PATTERN_BANK *const patterns,
    const DIALOGUE_ASSETS *const assets, const DIALOGUE_SCRIPTS *const scripts,
    DIALOGUE_RUNTIME *const runtime, const uint8_t stage, const bool post)
{
    M_BeginSequence(sequence, patterns, assets, runtime, true);
    M_Generic(sequence, scripts, stage, post);
}

void Dialogue_BeginPart(
    DIALOGUE_SEQUENCE *const sequence, const PATTERN_BANK *const patterns,
    const DIALOGUE_ASSETS *const assets, DIALOGUE_RUNTIME *const runtime,
    const uint8_t *const faces, const uint8_t count)
{
    M_BeginSequence(sequence, patterns, assets, runtime, true);
    ASSERT((unsigned)runtime->box + count <= assets->count);
    sequence->faces = faces;
    sequence->count = count;
}

void Dialogue_BeginBare(
    DIALOGUE_SEQUENCE *const sequence, const PATTERN_BANK *const patterns,
    const DIALOGUE_ASSETS *const assets, DIALOGUE_RUNTIME *const runtime,
    const uint8_t *const faces, const uint8_t count)
{
    M_BeginSequence(sequence, patterns, assets, runtime, false);
    ASSERT((unsigned)runtime->box + count <= assets->count);
    sequence->faces = faces;
    sequence->count = count;
}

void Dialogue_SlideOut(DIALOGUE_SEQUENCE *const sequence)
{
    ASSERT(sequence->phase == DIALOGUE_SEQUENCE_DONE);
    Dialogue_BeginSlideLeave(&sequence->slide, sequence->patterns);
    sequence->phase = DIALOGUE_SEQUENCE_LEAVE;
}

void Dialogue_NextPart(
    DIALOGUE_SEQUENCE *const sequence, const uint8_t *const faces,
    const uint8_t count)
{
    ASSERT(sequence->phase == DIALOGUE_SEQUENCE_DONE);
    ASSERT(
        (unsigned)sequence->runtime->box + count
        <= sequence->render.assets->count);
    sequence->faces = faces;
    sequence->count = count;
    sequence->index = 0;
    sequence->box_active = false;
    sequence->leave = false;
    sequence->phase = DIALOGUE_SEQUENCE_BOXES;
}

void Dialogue_BeginIntro(
    DIALOGUE_SEQUENCE *const sequence, const PATTERN_BANK *const patterns,
    const DIALOGUE_ASSETS *const assets, DIALOGUE_RUNTIME *const runtime,
    const uint8_t stage)
{
    ASSERT(stage == 1 || stage == 5);
    M_BeginSequence(sequence, patterns, assets, runtime, true);
    sequence->intro_faces[0] = stage == 1 ? 0 : 255;
    sequence->intro_faces[1] = stage == 1 ? 96 : 0;
    sequence->intro_faces[2] = 255;
    sequence->faces = sequence->intro_faces;
    sequence->count = stage == 1 ? 2 : 3;
    ASSERT((unsigned)runtime->box + sequence->count <= assets->count);
}

void Dialogue_Continue(
    DIALOGUE_SEQUENCE *const sequence, const DIALOGUE_SCRIPTS *const scripts,
    const uint8_t stage)
{
    ASSERT(sequence->phase == DIALOGUE_SEQUENCE_DONE);
    M_Generic(sequence, scripts, stage, false);
    sequence->index = 0;
    sequence->box_active = false;
    sequence->phase = DIALOGUE_SEQUENCE_BOXES;
}

bool Dialogue_Update(
    DIALOGUE_SEQUENCE *const sequence, const INPUT_SAMPLE *const input)
{
    if (sequence->phase == DIALOGUE_SEQUENCE_DONE) {
        return true;
    }
    if (sequence->waiting) {
        if (!Wait_Ready(&sequence->wait, nullptr, 0)) {
            return false;
        }
        sequence->waiting = false;
    }
    while (true) {
        if (sequence->phase == DIALOGUE_SEQUENCE_ENTER
            || sequence->phase == DIALOGUE_SEQUENCE_LEAVE) {
            if (Dialogue_UpdateSlide(&sequence->slide)
                == DIALOGUE_SLIDE_FRAME) {
                return M_Wait(sequence);
            }
            if (sequence->phase == DIALOGUE_SEQUENCE_LEAVE) {
                sequence->phase = DIALOGUE_SEQUENCE_DONE;
                return true;
            }
            sequence->phase = DIALOGUE_SEQUENCE_BOXES;
        }
        if (sequence->index == sequence->count) {
            if (!sequence->leave) {
                sequence->phase = DIALOGUE_SEQUENCE_DONE;
                return true;
            }
            Dialogue_BeginSlideLeave(&sequence->slide, sequence->patterns);
            sequence->phase = DIALOGUE_SEQUENCE_LEAVE;
            continue;
        }
        if (!sequence->box_active) {
            Dialogue_BeginBox(
                &sequence->box, sequence->runtime, &sequence->view,
                sequence->faces[sequence->index]);
            sequence->box_active = true;
        }
        const DIALOGUE_RESULT result =
            Dialogue_UpdateBox(&sequence->box, input);
        if (result == DIALOGUE_FRAME) {
            return M_Wait(sequence);
        }
        if (result == DIALOGUE_DONE) {
            sequence->index++;
            sequence->box_active = false;
        }
    }
}

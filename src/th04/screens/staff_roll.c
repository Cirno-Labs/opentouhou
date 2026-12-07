#include "th04/screens/staff_roll.h"

#include "th04/assets/loaders/pictures.h"
#include "th04/assets/loaders/sprites.h"
#include "th04/audio.h"
#include "th04/display/draw.h"
#include "th04/display/palette.h"
#include "th04/display/video.h"

#include "core/base/assert.h"

#include <stdio.h>
#include <string.h>

typedef enum {
    STAFF_START,
    STAFF_FIRST_FADE,
    STAFF_FIRST_OUT,
    STAFF_FIRST_IN,
    STAFF_SECOND_OUT,
    STAFF_THIRD_OUT,
    STAFF_FIRST_TWO,
    STAFF_CHANGE_FADE_OUT,
    STAFF_CHANGE_FADE_IN,
    STAFF_FOURTH_OUT,
    STAFF_FIFTH_OUT,
    STAFF_FIFTH_IN,
    STAFF_EIGHTH_OUT,
    STAFF_EIGHTH_IN,
    STAFF_NINTH_OUT,
    STAFF_NINTH_IN,
    STAFF_SIXTH_OUT,
    STAFF_SECOND_TWO,
    STAFF_SEVENTH_OUT,
    STAFF_FINISH,
    STAFF_LAST_FADE,
    STAFF_COMPLETE,
} STAFF_PHASE;

typedef enum {
    STAFF_RADIAL,
    STAFF_DIAGONAL,
    STAFF_AXIS,
} STAFF_SHAPE;

typedef enum {
    STAFF_OUT,
    STAFF_IN,
    STAFF_TWO,
} STAFF_DISSOLVE_KIND;

typedef struct {
    const SPRITE_BANK *bank;
    uint16_t width;
    uint16_t height;
} STAFF_SLOT;

struct STAFF_ROLL_DATA {
    PI_IMAGE backgrounds[2];
    SPRITE_BANK sprites[9][2];
};

static struct {
    const STAFF_ROLL_ASSETS *assets;
    WAIT_CLOCK *clock;
    WAIT wait;
    PALETTE_FADE fade;
    STAFF_SLOT slots[6];
    uint8_t background[4][32000];
    uint16_t measure;
    uint8_t slot;
    uint8_t angle;
    bool musical_wait;
    bool failed;
    STAFF_PHASE phase;
    struct {
        bool active;
        bool waiting;
        uint8_t distance;
        uint8_t page;
    } dissolve;
} m_Staff;

static void M_BindPair(const uint8_t slot, const uint8_t number)
{
    for (size_t plane = 0; plane < 2; plane++) {
        STAFF_SLOT *const binding = &m_Staff.slots[slot + plane];
        binding->bank = &m_Staff.assets->data->sprites[number - 1][plane];
        binding->width = binding->bank->width;
        binding->height = binding->bank->height;
    }
}

static void M_FreeSlots(void)
{
    for (size_t i = 0; i < 6; i++) {
        m_Staff.slots[i].bank = nullptr;
    }
}

static void M_Background(const uint8_t number)
{
    const PI_IMAGE *const picture =
        &m_Staff.assets->data->backgrounds[number - 1];
    Video_AccessPage(1);
    Palette_Import(picture->palette);
    Palette_Show();
    Draw_Picture(picture, 0, 0, UINT16_MAX);
    Video_CopyPage(0);
    for (uint8_t plane = 0; plane < 4; plane++) {
        for (uint16_t offset = 0; offset < 32000; offset++) {
            m_Staff.background[plane][offset] =
                Video_ReadPlaneByte(g_Video->drawing_page, plane, offset);
        }
    }
}

static void M_Restore(
    const uint8_t slot, const int16_t left, const int16_t top,
    const uint16_t distance)
{
    const uint16_t half = distance / 2;
    const int16_t x = Math16_Wrap(left - half);
    const int16_t y = Math16_Wrap(top - half);
    const uint16_t width = m_Staff.slots[slot].width + half * 2u;
    const uint16_t height = m_Staff.slots[slot].height + half * 2u;
    const uint16_t misalignment = (uint16_t)x & 15u;
    const uint16_t words =
        (uint16_t)(misalignment + width) / 16u + (misalignment != 0 ? 1u : 0u);
    const uint16_t first = (uint16_t)((x >> 4) * 2 + y * 80);
    for (uint8_t plane = 0; plane < 4; plane++) {
        for (uint16_t row = 0; row <= height; row++) {
            const uint16_t start = (uint16_t)(first + row * 80u);
            for (uint16_t byte = 0; byte < words * 2u; byte++) {
                const uint16_t offset = (uint16_t)(start + byte);
                if (offset < 32000) {
                    Video_WritePlaneByte(
                        plane, offset, m_Staff.background[plane][offset]);
                }
            }
        }
    }
}

static void M_Draw(
    const STAFF_SHAPE shape, const int16_t left, const int16_t top,
    const uint8_t distance)
{
    if (distance == 0) {
        ASSERT(m_Staff.slots[m_Staff.slot].bank != nullptr);
        Draw_Sprite(m_Staff.slots[m_Staff.slot].bank, 0, left, top);
        return;
    }
    const SPRITE_BANK *const bank = m_Staff.slots[m_Staff.slot + 1].bank;
    ASSERT(bank != nullptr);
    for (uint8_t plane = 0; plane < 4; plane++) {
        int16_t x = left;
        int16_t y = top;
        if (shape == STAFF_RADIAL) {
            x = Math16_PolarX(left, distance / 4, m_Staff.angle);
            y = Math16_PolarY(top, distance / 4, m_Staff.angle);
            m_Staff.angle += 64;
        } else {
            const int16_t half = distance / 2;
            const int16_t radius = (plane & 1) != 0 ? half : half / 2;
            if (shape == STAFF_AXIS) {
                x = Math16_PolarX(left, radius, plane < 2 ? 0 : 128);
            } else {
                const uint8_t angle =
                    (uint8_t)(96 - (plane & 1) * 32 + (plane >= 2 ? 128 : 0));
                x = Math16_PolarX(left, radius, angle);
                y = Math16_PolarX(top, radius, (uint8_t)(angle - 64));
            }
        }
        Draw_SpritePlane(bank, 0, plane, x, y, 15);
    }
}

static bool M_Dissolve(
    const STAFF_DISSOLVE_KIND kind, const STAFF_SHAPE shape, const int16_t left,
    const int16_t top, const int16_t other_left, const int16_t other_top)
{
    if (!m_Staff.dissolve.active) {
        memset(&m_Staff.dissolve, 0, sizeof(m_Staff.dissolve));
        m_Staff.dissolve.active = true;
        m_Staff.dissolve.distance = kind == STAFF_OUT ? 63 : 0;
        Video_AccessPage(0);
        Video_ShowPage(1);
    }
    while (true) {
        if (m_Staff.dissolve.waiting) {
            if (m_Staff.clock->count1 < 2) {
                return false;
            }
            Wait_ResetCount(m_Staff.clock);
            Video_ShowPage(m_Staff.dissolve.page);
            m_Staff.dissolve.page = 1 - m_Staff.dissolve.page;
            Video_AccessPage(m_Staff.dissolve.page);
            m_Staff.dissolve.waiting = false;
            if (kind == STAFF_OUT && m_Staff.dissolve.distance == 0) {
                Video_CopyPage(m_Staff.dissolve.page);
                m_Staff.dissolve.active = false;
                return true;
            }
        }
        if (kind == STAFF_OUT) {
            M_Restore(m_Staff.slot, left, top, m_Staff.dissolve.distance + 1);
            m_Staff.dissolve.distance--;
            m_Staff.angle += 8;
        } else {
            if (kind == STAFF_TWO) {
                M_Restore(2, left, top, m_Staff.dissolve.distance);
                M_Restore(0, other_left, other_top, m_Staff.dissolve.distance);
            } else {
                M_Restore(m_Staff.slot, left, top, m_Staff.dissolve.distance);
            }
            m_Staff.dissolve.distance++;
            m_Staff.angle += kind == STAFF_TWO ? -8 : 8;
            if (m_Staff.dissolve.distance >= 64) {
                Video_CopyPage(1 - m_Staff.dissolve.page);
                m_Staff.dissolve.active = false;
                return true;
            }
        }
        if (kind == STAFF_TWO) {
            m_Staff.slot = 2;
            M_Draw(shape, left, top, m_Staff.dissolve.distance);
            m_Staff.slot = 0;
            M_Draw(shape, other_left, other_top, m_Staff.dissolve.distance);
        } else {
            M_Draw(shape, left, top, m_Staff.dissolve.distance);
        }
        m_Staff.dissolve.waiting = true;
    }
}

static void M_Measure(
    const uint16_t measure, const uint16_t fallback, const STAFF_PHASE phase)
{
    m_Staff.measure = measure;
    m_Staff.musical_wait = g_Audio->music != MUSIC_OFF;
    if (!m_Staff.musical_wait) {
        Wait_Delay(&m_Staff.wait, m_Staff.clock, fallback);
    }
    m_Staff.phase = phase;
}

static RESULT M_Update(void)
{
    while (true) {
        if (!Wait_IsReady(&m_Staff.wait, m_Staff.clock)
            || (m_Staff.musical_wait
                && Audio_GetSongMeasure() < m_Staff.measure)) {
            return OK;
        }
        m_Staff.wait.kind = WAIT_READY;
        m_Staff.musical_wait = false;
        switch (m_Staff.phase) {
        case STAFF_START:
            Palette_SetTone(0);
            M_Background(1);
            Audio_StopSong();
            MUST(Audio_LoadSong("staff"));
            Audio_StartSong();
            Palette_BeginFade(
                &m_Staff.fade, m_Staff.clock, PALETTE_BLACK_IN, 12);
            m_Staff.phase = STAFF_FIRST_FADE;
            break;
        case STAFF_FIRST_FADE:
            if (!Palette_UpdateFade(&m_Staff.fade, m_Staff.clock)) {
                return OK;
            }
            M_BindPair(0, 1);
            M_Measure(3, 64, STAFF_FIRST_OUT);
            break;
        case STAFF_FIRST_OUT:
            if (!M_Dissolve(STAFF_OUT, STAFF_RADIAL, 352, 160, 0, 0)) {
                return OK;
            }
            M_BindPair(2, 2);
            M_Measure(7, 160, STAFF_FIRST_IN);
            break;
        case STAFF_FIRST_IN:
            if (!M_Dissolve(STAFF_IN, STAFF_DIAGONAL, 352, 160, 0, 0)) {
                return OK;
            }
            m_Staff.slot = 2;
            m_Staff.phase = STAFF_SECOND_OUT;
            break;
        case STAFF_SECOND_OUT:
            if (!M_Dissolve(STAFF_OUT, STAFF_AXIS, 192, 128, 0, 0)) {
                return OK;
            }
            Video_AccessPage(0);
            m_Staff.slot = 0;
            M_BindPair(0, 3);
            M_Measure(11, 160, STAFF_THIRD_OUT);
            break;
        case STAFF_THIRD_OUT:
            if (!M_Dissolve(STAFF_OUT, STAFF_AXIS, 288, 200, 0, 0)) {
                return OK;
            }
            M_Measure(19, 160, STAFF_FIRST_TWO);
            break;
        case STAFF_FIRST_TWO:
            if (!M_Dissolve(STAFF_TWO, STAFF_DIAGONAL, 192, 128, 288, 200)) {
                return OK;
            }
            Palette_BeginFade(
                &m_Staff.fade, m_Staff.clock, PALETTE_BLACK_OUT, 4);
            m_Staff.phase = STAFF_CHANGE_FADE_OUT;
            break;
        case STAFF_CHANGE_FADE_OUT:
            if (!Palette_UpdateFade(&m_Staff.fade, m_Staff.clock)) {
                return OK;
            }
            M_FreeSlots();
            M_Background(2);
            Palette_BeginFade(
                &m_Staff.fade, m_Staff.clock, PALETTE_BLACK_IN, 4);
            m_Staff.phase = STAFF_CHANGE_FADE_IN;
            break;
        case STAFF_CHANGE_FADE_IN:
            if (!Palette_UpdateFade(&m_Staff.fade, m_Staff.clock)) {
                return OK;
            }
            M_BindPair(2, 4);
            M_Measure(23, 160, STAFF_FOURTH_OUT);
            break;
        case STAFF_FOURTH_OUT:
            if (!m_Staff.dissolve.active) {
                m_Staff.slot = 2;
            }
            if (!M_Dissolve(STAFF_OUT, STAFF_AXIS, 32, 112, 0, 0)) {
                return OK;
            }
            m_Staff.slots[2].bank = nullptr;
            M_BindPair(4, 5);
            M_Measure(27, 160, STAFF_FIFTH_OUT);
            break;
        case STAFF_FIFTH_OUT:
            if (!m_Staff.dissolve.active) {
                m_Staff.slot = 4;
            }
            if (!M_Dissolve(STAFF_OUT, STAFF_DIAGONAL, 32, 184, 0, 0)) {
                return OK;
            }
            M_BindPair(0, 8);
            M_Measure(31, 160, STAFF_FIFTH_IN);
            break;
        case STAFF_FIFTH_IN:
            if (!M_Dissolve(STAFF_IN, STAFF_AXIS, 32, 184, 0, 0)) {
                return OK;
            }
            m_Staff.slot = 0;
            m_Staff.phase = STAFF_EIGHTH_OUT;
            break;
        case STAFF_EIGHTH_OUT:
            if (!M_Dissolve(STAFF_OUT, STAFF_AXIS, 64, 184, 0, 0)) {
                return OK;
            }
            M_BindPair(4, 9);
            M_Measure(35, 160, STAFF_EIGHTH_IN);
            break;
        case STAFF_EIGHTH_IN:
            if (!M_Dissolve(STAFF_IN, STAFF_RADIAL, 64, 184, 0, 0)) {
                return OK;
            }
            m_Staff.slot = 4;
            m_Staff.phase = STAFF_NINTH_OUT;
            break;
        case STAFF_NINTH_OUT:
            if (!M_Dissolve(STAFF_OUT, STAFF_RADIAL, 64, 184, 0, 0)) {
                return OK;
            }
            M_BindPair(0, 6);
            M_Measure(39, 160, STAFF_NINTH_IN);
            break;
        case STAFF_NINTH_IN:
            if (!M_Dissolve(STAFF_IN, STAFF_DIAGONAL, 64, 184, 0, 0)) {
                return OK;
            }
            m_Staff.slot = 0;
            m_Staff.phase = STAFF_SIXTH_OUT;
            break;
        case STAFF_SIXTH_OUT:
            if (!M_Dissolve(STAFF_OUT, STAFF_DIAGONAL, 32, 184, 0, 0)) {
                return OK;
            }
            M_Measure(43, 160, STAFF_SECOND_TWO);
            break;
        case STAFF_SECOND_TWO:
            if (!M_Dissolve(STAFF_TWO, STAFF_AXIS, 32, 112, 32, 184)) {
                return OK;
            }
            M_BindPair(0, 7);
            m_Staff.phase = STAFF_SEVENTH_OUT;
            break;
        case STAFF_SEVENTH_OUT:
            if (!M_Dissolve(STAFF_OUT, STAFF_AXIS, 32, 336, 0, 0)) {
                return OK;
            }
            M_Measure(48, 160, STAFF_FINISH);
            break;
        case STAFF_FINISH:
            M_FreeSlots();
            Palette_BeginFade(
                &m_Staff.fade, m_Staff.clock, PALETTE_BLACK_OUT, 4);
            m_Staff.phase = STAFF_LAST_FADE;
            break;
        case STAFF_LAST_FADE:
            if (!Palette_UpdateFade(&m_Staff.fade, m_Staff.clock)) {
                return OK;
            }
            m_Staff.phase = STAFF_COMPLETE;
            break;
        case STAFF_COMPLETE:
            return OK;
        }
    }
}

static RESULT M_Load(
    VFS *const files, const ALLOCATOR *const allocator,
    STAFF_ROLL_ASSETS *const out)
{
    STAFF_ROLL_DATA *const data = Allocator_AllocZ(allocator, sizeof(*data));
    out->data = data;
    for (size_t i = 0; i < 2; i++) {
        char path[32];
        snprintf(path, sizeof(path), "op/SFF%zu.PI", i + 1);
        MUST(Pictures_Load(files, path, allocator, &data->backgrounds[i]));
        FAIL_IF(
            data->backgrounds[i].width != VIDEO_WIDTH
                || data->backgrounds[i].height != VIDEO_HEIGHT,
            "Staff background must be 640 by 400: %s", path);
    }
    for (size_t i = 0; i < 9; i++) {
        for (size_t member = 0; member < 2; member++) {
            char path[32];
            snprintf(
                path, sizeof(path), "op/SFF%zu%s.CDG", i + 1,
                member != 0 ? "B" : "");
            READER reader;
            MUST(Vfs_Open(files, path, VFS_STREAM, &reader));
            SPRITE_BANK *const bank = &data->sprites[i][member];
            const RESULT result = Sprites_LoadCdg(&reader, allocator, bank);
            Reader_Close(&reader);
            MUST(result);
            FAIL_IF(
                bank->count != 1 || bank->width > VIDEO_WIDTH
                    || bank->height > VIDEO_HEIGHT
                    || (member == 0 && bank->layout != CDG_ALPHA_COLORS)
                    || bank->layout == CDG_ALPHA,
                "Invalid staff sprite: %s", path);
        }
    }
    return OK;
}

RESULT StaffRoll_Load(
    VFS *const files, const ALLOCATOR *const allocator,
    STAFF_ROLL_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    const RESULT result = M_Load(files, allocator, out);
    if (!IS_OK(result)) {
        StaffRoll_Free(out, allocator);
    }
    return result;
}

void StaffRoll_Free(
    STAFF_ROLL_ASSETS *const assets, const ALLOCATOR *const allocator)
{
    ASSERT(m_Staff.assets != assets);
    STAFF_ROLL_DATA *const data = (STAFF_ROLL_DATA *)assets->data;
    if (data != nullptr) {
        for (size_t i = 0; i < 2; i++) {
            Pictures_Free(&data->backgrounds[i], allocator);
        }
        for (size_t i = 0; i < 9; i++) {
            for (size_t member = 0; member < 2; member++) {
                Sprites_Free(&data->sprites[i][member], allocator);
            }
        }
        Allocator_Free(allocator, data, sizeof(*data));
    }
    memset(assets, 0, sizeof(*assets));
}

void StaffRoll_Begin(
    const STAFF_ROLL_ASSETS *const assets, WAIT_CLOCK *const clock)
{
    ASSERT(m_Staff.assets == nullptr && assets->data != nullptr);
    memset(&m_Staff, 0, sizeof(m_Staff));
    m_Staff.assets = assets;
    m_Staff.clock = clock;
}

RESULT StaffRoll_Update(bool *const complete)
{
    ASSERT(m_Staff.assets != nullptr);
    *complete = false;
    FAIL_IF(m_Staff.failed, "Staff roll requires End after failure");
    const RESULT result = M_Update();
    m_Staff.failed = !IS_OK(result);
    *complete = m_Staff.phase == STAFF_COMPLETE;
    return result;
}

void StaffRoll_End(void)
{
    memset(&m_Staff, 0, sizeof(m_Staff));
}

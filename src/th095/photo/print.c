#include "th095/photo/print.h"

#include "th095/anm.h"
#include "th095/bullet_pool.h"
#include "th095/laser_pool.h"
#include "th095/screen_effect.h"
#include "th095/session.h"

#include "core/base/color.h"
#include "stg/chain.h"

#include <string.h>

#define M_CALC_PRIORITY 8
#define M_FLASH_PRIORITY 29
#define M_FLASH_COLOR COLOR_ARGB(0xc0, 0xff, 0xaf, 0xcf)
#define M_FLASH_FRAMES 15
#define M_SHOW_FRAME 1
#define M_FLASH_FRAME 2
#define M_LAST_FRAME 35

typedef struct {
    // Counts the shutter's frames: it shows the photo from frame 1,
    // flashes on frame 2 and lets play go on frame 35.
    int32_t frame;
    bool blank; // a photo let go of with no charge left: no flash
    PHOTO_SCORE photo; // the photo's score
} M_PRINT;

static PHOTO_PRINT m_Print;
static M_PRINT m_Private;

const PHOTO_PRINT *const g_PhotoPrint = &m_Print;

static CHAIN_ELEM m_CalcElem;

// Runs the shutter: it shows the photo from its first frame; on the second
// unless the photo is blank, it flashes, adds a scoring photo's score and
// cuts the lasers and clears the bullets in the photo's frame; it lets
// play go after the last.
static CHAIN_STATUS M_Update(void *const arg)
{
    if (m_Print.shutter == PHOTO_PRINT_SHUTTER_CLOSED) {
        return CHAIN_CONTINUE;
    }
    if (m_Private.frame == M_SHOW_FRAME) {
        m_Print.shutter = PHOTO_PRINT_SHUTTER_SHOWING;
        Anm_SetPhotoCapturing(false);
    } else if (m_Private.frame == M_FLASH_FRAME && !m_Private.blank) {
        ScreenEffect_Flash(M_FLASH_PRIORITY, M_FLASH_FRAMES, 1, M_FLASH_COLOR);
        if ((m_Private.photo.flags & PHOTO_SCORE_TARGET) != 0) {
            Session_AddScore(m_Private.photo.score);
        }
        LaserPool_ClearRect();
        BulletPool_ClearRect();
    } else if (m_Private.frame == M_LAST_FRAME) {
        m_Print.shutter = PHOTO_PRINT_SHUTTER_CLOSED;
        Anm_SetPhotoHold(false);
    }
    m_Private.frame++;
    return CHAIN_CONTINUE;
}

RESULT PhotoPrint_Register(void)
{
    memset(&m_Print, 0, sizeof(m_Print));
    memset(&m_Private, 0, sizeof(m_Private));
    Chain_InitElem(&m_CalcElem, M_Update, nullptr);
    return Chain_AddCalc(&m_CalcElem, M_CALC_PRIORITY);
}

void PhotoPrint_Remove(void)
{
    Chain_Remove(&m_CalcElem);
    Anm_SetPhotoHold(false);
    Anm_SetPhotoCapturing(false);
    memset(&m_Print, 0, sizeof(m_Print));
    memset(&m_Private, 0, sizeof(m_Private));
}

void PhotoPrint_Show(
    const VEC3 center, const int32_t width, const int32_t height,
    const PHOTO_SCORE *const photo)
{
    if (m_Print.shutter != PHOTO_PRINT_SHUTTER_CLOSED) {
        return;
    }
    m_Print.shutter = PHOTO_PRINT_SHUTTER_OPEN;
    m_Private.frame = 0;
    m_Private.blank = width <= 0;
    m_Private.photo = *photo;
    Anm_SetPhotoHold(true);
    Anm_SetPhotoCapturing(true);
}

bool PhotoPrint_IsCaptureFrame(void)
{
    return m_Print.shutter != PHOTO_PRINT_SHUTTER_CLOSED
        && m_Private.frame == M_SHOW_FRAME;
}

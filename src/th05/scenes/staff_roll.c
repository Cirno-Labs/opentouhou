#include "th05/scenes/staff_roll.h"

#include "th05/assets/state.h"
#include "th05/audio.h"
#include "th05/display/draw.h"
#include "th05/display/text.h"
#include "th05/display/video.h"
#include "th05/input.h"
#include "th05/verdict.h"
#include "th05/wait.h"

#include "core/base/assert.h"
#include "pc98/zun/math16.h"
#include "pc98/zun/palette.h"
#include "pc98/zun/random.h"

#include <string.h>

// Positions in space are Q12.4 from the window's center. Each frame moves
// the particles, draws the window on the accessed page, waits a frame and
// flips. The verdict is drawn straight onto both pages, while its intensity
// plane and the stage score page's are kept as a bitmap that the player
// scrolls through in color 13.

#define STAFF_PARTICLES 64
#define STAFF_TRAILS 8
#define STAFF_STARS 48
#define STAFF_NONE (-999 * 16)
#define STAFF_ORB_FULL 16
#define STAFF_ORB_SIZE 32
#define STAFF_STAR_BIG STAFF_ROLL_PARTICLE_CELS
#define STAFF_GATHER_MEASURE 30
#define STAFF_OPEN_MEASURE 48
#define STAFF_HOLD_MEASURE 3996
#define STAFF_WIPE_STEP 4
#define STAFF_WIPE_LEAD 7
#define STAFF_WIPE_FULL 128
#define STAFF_WIPE_COVER 0x98
#define STAFF_WIPE_FADE_LAST 0x9f
#define STAFF_WIPE_EMPTY 0x02
#define STAFF_BITMAP_ROWS 352
#define STAFF_BITMAP_ROW_BYTES 40
#define STAFF_SCREEN_SIZE (STAFF_BITMAP_ROWS * STAFF_BITMAP_ROW_BYTES)
#define STAFF_SCROLL_STEP (8 * STAFF_BITMAP_ROW_BYTES)
#define STAFF_VERDICT_FRAME 256
#define STAFF_COMMENT_FRAME 320
#define STAFF_SNAP_FRAME 350
#define STAFF_INPUT_FRAME 400
#define STAFF_BLACK 0
#define STAFF_BACKDROP 1
#define STAFF_TRAIL_FIRST_COLOR 6
#define STAFF_ORB_COLOR 15
#define STAFF_TEXT_COLOR 13

typedef enum {
    STAFF_FADE_IN,
    STAFF_GATHER,
    STAFF_FALL,
    STAFF_FIRST_PICTURES,
    STAFF_THIRD_PICTURE,
    STAFF_FALL_PICTURES,
    STAFF_BURST,
    STAFF_RAIN,
    STAFF_VERDICT,
    STAFF_FADE_OUT,
    STAFF_COMPLETE,
} STAFF_PHASE;

typedef enum {
    STAFF_WIPE_ACTIVE,
    STAFF_WIPE_CLEARED,
    STAFF_WIPE_COVERED,
} STAFF_WIPE;

typedef enum {
    STAFF_SCROLL_HOLD,
    STAFF_SCROLL_FORWARD,
    STAFF_SCROLL_BACKWARD,
} STAFF_SCROLL;

typedef struct {
    int32_t x;
    int32_t y;
    MATH16_VECTOR velocity;
    int16_t speed;
    int16_t gather_frame;
    uint8_t cel;
    uint8_t angle;
    // In pixels; only the orb grows.
    uint8_t radius;
    // Only rain sways.
    bool sway_left;
} STAFF_PARTICLE;

// One of the two picture slots: drawn on both pages under black text
// cells, revealed by a wipe, then hidden by one at a measure.
typedef struct {
    int16_t phase;
    int16_t extent;
    int16_t frame;
} STAFF_PICTURE;

// The pictures of the rain, STF05.CDG to STF09.CDG, and their measures.
static const int16_t m_RainMeasures[5] = { 172, 188, 204, 220, 236 };

static const VERDICT_LAYOUT m_Layout = {
    .left = 32,
    .top = 16,
    .color = STAFF_TEXT_COLOR,
    .comment_color = STAFF_TEXT_COLOR,
};

static const CLIP m_Screen = { 0, 0, VIDEO_WIDTH - 1, VIDEO_HEIGHT - 1 };

static const TEXT_GLYPH m_Spaces[2] = {
    { .selector = ' ', .advance = 8 },
    { .selector = ' ', .advance = 8 },
};

static const FONTS_TEXT m_Cover = { .glyphs = m_Spaces, .count = 2 };

static struct {
    const STAFF_ROLL_ASSETS *assets;
    WAIT wait;
    STAFF_PHASE phase;
    bool iterated;
    bool flipping;
    // The orb follows the 64 particles.
    STAFF_PARTICLE particles[STAFF_PARTICLES + 1];
    MATH16_VECTOR trails[STAFF_TRAILS];
    // Even stars are big, odd ones small.
    MATH16_VECTOR stars[STAFF_STARS];
    MATH16_VECTOR camera;
    MATH16_VECTOR window;
    int16_t window_width;
    int16_t window_height;
    CLIP clip;
    int16_t decay;
    int16_t staff_frame;
    int16_t measure;
    uint8_t back_page;
    bool clear_text;
    int16_t spark_cursor;
    int16_t opening_frame;
    uint8_t camera_phase;
    int16_t rain_cursor;
    int16_t rain_frame;
    uint8_t orb_frame;
    STAFF_PICTURE pictures[2];
    int16_t frame;
    bool done;
    uint8_t slot;
    uint16_t offset;
    STAFF_SCROLL scroll;
    uint8_t bitmap[2 * STAFF_SCREEN_SIZE];
} m_Staff;

static int16_t M_Random(const int16_t range)
{
    return (int16_t)(Random_U15() % range);
}

// Moves the window and clips drawing to it plus an 8-pixel border.
static void M_SetWindow(
    const int16_t x, const int16_t y, const int16_t width, const int16_t height)
{
    m_Staff.window = (MATH16_VECTOR) { x, y };
    m_Staff.window_width = width;
    m_Staff.window_height = height;
    m_Staff.clip = (CLIP) {
        .left = MAX(0, x - width / 2 - 8),
        .top = MAX(0, y - height / 2 - 8),
        .right = MIN(VIDEO_WIDTH - 1, x + width / 2 + 7),
        .bottom = MIN(VIDEO_HEIGHT - 1, y + height / 2 + 7),
    };
}

static int16_t M_RandomX(void)
{
    const int16_t width = m_Staff.window_width;
    return (int16_t)(M_Random(width) * 16 - width * 8);
}

static int16_t M_RandomY(void)
{
    const int16_t height = m_Staff.window_height;
    return (int16_t)(M_Random(height) * 16 - height * 8);
}

static void M_Aim(STAFF_PARTICLE *const particle)
{
    particle->velocity = Math16_ToVector(particle->speed, particle->angle);
}

// A point 12 pixels from the orb's center.
static void M_PlaceAtOrb(STAFF_PARTICLE *const particle)
{
    const STAFF_PARTICLE *const orb = &m_Staff.particles[STAFF_PARTICLES];
    const int16_t x = Math16_Wrap(orb->x);
    const int16_t y = Math16_Wrap(orb->y);
    particle->x = Math16_PolarX(x, 12 * 16, particle->angle);
    particle->y = Math16_PolarY(y, 12 * 16, particle->angle);
}

static void M_InitParticles(void)
{
    M_SetWindow(320, 200, 384, 320);
    m_Staff.decay = 0;
    for (size_t i = 0; i < STAFF_PARTICLES; i++) {
        STAFF_PARTICLE *const particle = &m_Staff.particles[i];
        particle->x = M_RandomX();
        particle->y = M_RandomY();
        particle->angle = (uint8_t)Random_U15();
        particle->speed = 10;
        particle->cel = 0;
        particle->sway_left = false;
        M_Aim(particle);
    }
    STAFF_PARTICLE *const orb = &m_Staff.particles[STAFF_PARTICLES];
    orb->x = STAFF_NONE;
    orb->radius = 0;
    orb->velocity = (MATH16_VECTOR) {};
    m_Staff.camera = (MATH16_VECTOR) {};
    for (size_t i = 0; i < STAFF_TRAILS; i++) {
        m_Staff.trails[i].x = STAFF_NONE;
    }
    for (size_t i = 0; i < STAFF_STARS; i++) {
        m_Staff.stars[i].x = M_RandomX();
        m_Staff.stars[i].y = M_RandomY();
    }
}

// Sends every particle towards the center, where the orb starts growing.
static void M_Gather(void)
{
    for (size_t i = 0; i < STAFF_PARTICLES; i++) {
        STAFF_PARTICLE *const particle = &m_Staff.particles[i];
        const int16_t x = Math16_Wrap(particle->x);
        const int16_t y = Math16_Wrap(particle->y);
        const int16_t away_x = Math16_Wrap(-particle->x);
        const int16_t away_y = Math16_Wrap(-particle->y);
        particle->angle = Math16_AngleAbs32(away_y, away_x);
        particle->speed = (int16_t)(Math16_Hypot(x, y) / 32);
        particle->gather_frame = 0;
        M_Aim(particle);
    }
    STAFF_PARTICLE *const orb = &m_Staff.particles[STAFF_PARTICLES];
    orb->x = 0;
    orb->y = 0;
    orb->radius = 1;
}

// Shows the fully grown orb alone; its sparks decay.
static void M_ClearParticles(void)
{
    for (size_t i = 0; i < STAFF_PARTICLES; i++) {
        m_Staff.particles[i].x = STAFF_NONE;
    }
    m_Staff.particles[STAFF_PARTICLES].radius = STAFF_ORB_FULL;
    m_Staff.decay = 1;
}

// Bursts every particle out of the orb, then hides the orb.
static void M_Scatter(void)
{
    for (size_t i = 0; i < STAFF_PARTICLES; i++) {
        STAFF_PARTICLE *const particle = &m_Staff.particles[i];
        particle->cel = 0;
        particle->angle = (uint8_t)(Random_U15() & 0x7f);
        particle->speed = (int16_t)(M_Random(4 * 16) + 5 * 16 + 12);
        M_PlaceAtOrb(particle);
        M_Aim(particle);
    }
    m_Staff.particles[STAFF_PARTICLES].x = STAFF_NONE;
    m_Staff.decay = 1;
}

// Emits a spark from the orb into a random downward direction.
static void M_AddSpark(void)
{
    STAFF_PARTICLE *const particle = &m_Staff.particles[m_Staff.spark_cursor++];
    particle->cel = 0;
    particle->angle = (uint8_t)(Random_U15() & 0x7f);
    particle->speed = 3 * 16;
    M_PlaceAtOrb(particle);
    if (m_Staff.spark_cursor >= STAFF_PARTICLES) {
        m_Staff.spark_cursor = 0;
    }
}

static void M_UpdateTrails(void)
{
    for (size_t i = STAFF_TRAILS - 1; i > 0; i--) {
        m_Staff.trails[i] = m_Staff.trails[i - 1];
    }
    const STAFF_PARTICLE *const orb = &m_Staff.particles[STAFF_PARTICLES];
    m_Staff.trails[0] = (MATH16_VECTOR) {
        Math16_Wrap(orb->x),
        Math16_Wrap(orb->y),
    };
}

// Shrinks the gathering particles every 8 frames; the orb grows a pixel
// every second frame.
static void M_Age(void)
{
    for (size_t i = 0; i < STAFF_PARTICLES; i++) {
        STAFF_PARTICLE *const particle = &m_Staff.particles[i];
        particle->gather_frame++;
        if (particle->gather_frame % 8 == 0
            && particle->cel < STAFF_ROLL_PARTICLE_CELS - 1) {
            particle->cel++;
        }
    }
    STAFF_PARTICLE *const orb = &m_Staff.particles[STAFF_PARTICLES];
    if (orb->radius < STAFF_ORB_FULL) {
        orb->radius += m_Staff.back_page;
    }
}

static void M_MoveParticle(STAFF_PARTICLE *const particle)
{
    const int16_t dx = Math16_Wrap(particle->velocity.x - m_Staff.camera.x);
    const int16_t dy = Math16_Wrap(particle->velocity.y - m_Staff.camera.y);
    particle->x += dx;
    particle->y += dy;
}

// Wraps a particle around a 4-pixel margin outside the window.
static void M_WrapParticle(STAFF_PARTICLE *const particle)
{
    const int32_t width = m_Staff.window_width;
    const int32_t height = m_Staff.window_height;
    if (particle->x <= -width * 8 - 64) {
        particle->x += width * 16 + 128;
    } else if (particle->x >= width * 8 + 64) {
        particle->x -= width * 16 + 128;
    }
    if (particle->y <= -height * 8 - 64) {
        particle->y += height * 16 + 128;
    } else if (particle->y >= height * 8 + 64) {
        particle->y -= height * 16 + 128;
    }
}

static void M_DecayParticle(STAFF_PARTICLE *const particle)
{
    particle->speed = Math16_Wrap(particle->speed - m_Staff.decay);
    if (particle->speed == 0) {
        particle->x = STAFF_NONE;
        return;
    }
    if (particle->speed > 2 * 16 + 3) {
        particle->cel = 0;
    } else if (particle->speed % 7 == 0) {
        particle->cel++;
    }
    M_Aim(particle);
}

static void M_MoveStar(const size_t i)
{
    MATH16_VECTOR *const star = &m_Staff.stars[i];
    const int16_t half_width = Math16_Wrap(m_Staff.window_width * 8);
    const int16_t half_height = Math16_Wrap(m_Staff.window_height * 8);
    const int16_t divisor = i % 2 == 0 ? 1 : 2;
    star->x = Math16_Wrap(star->x - m_Staff.camera.x / divisor);
    star->y = Math16_Wrap(star->y - m_Staff.camera.y / divisor);
    if (m_Staff.camera.x == 0) {
        if (star->x <= -half_width || star->x >= half_width) {
            star->x = M_RandomX();
            star->y = half_height;
        }
    } else if (star->x <= -half_width) {
        star->x = half_width;
    } else if (star->x >= half_width) {
        star->x = -half_width;
    }
    if (star->y <= -half_height) {
        star->y = half_height;
    } else if (star->y >= half_height) {
        star->y = -half_height;
    }
}

// Moves the particles, trails and stars by their velocity and the camera.
static void M_UpdateParticles(void)
{
    for (size_t i = 0; i < STAFF_PARTICLES; i++) {
        STAFF_PARTICLE *const particle = &m_Staff.particles[i];
        if (particle->x == STAFF_NONE) {
            continue;
        }
        M_MoveParticle(particle);
        if (m_Staff.decay == 0) {
            M_WrapParticle(particle);
        } else {
            M_DecayParticle(particle);
        }
    }
    for (size_t i = 0; i < STAFF_TRAILS; i++) {
        MATH16_VECTOR *const trail = &m_Staff.trails[i];
        if (trail->x != STAFF_NONE) {
            trail->x = Math16_Wrap(trail->x - m_Staff.camera.x);
            trail->y = Math16_Wrap(trail->y - m_Staff.camera.y);
        }
    }
    for (size_t i = 0; i < STAFF_STARS; i++) {
        M_MoveStar(i);
    }
    STAFF_PARTICLE *const orb = &m_Staff.particles[STAFF_PARTICLES];
    if (orb->x != STAFF_NONE) {
        M_MoveParticle(orb);
        if (orb->radius >= STAFF_ORB_FULL && m_Staff.back_page != 0) {
            M_AddSpark();
            if (orb->velocity.y < 11 * 16 + 4) {
                orb->velocity.y++;
            }
        }
    }
    if (m_Staff.staff_frame % 3 == 0) {
        M_UpdateTrails();
    }
}

// The camera falls with the orb, then sways around 11.25 pixels a frame,
// while the window narrows, grows and moves left. Returns true from frame
// 512 on; from frame 992, the orb and then the camera drift left.
static bool M_UpdateOpening(void)
{
    const int16_t frame = ++m_Staff.opening_frame;
    if (frame < 80) {
        return false;
    }
    MATH16_VECTOR *const camera = &m_Staff.camera;
    const bool beat = m_Staff.staff_frame % 16 == 0;
    if (frame < 176) {
        camera->y++;
    } else if (frame < 344) {
        camera->y += m_Staff.back_page;
    } else if (m_Staff.camera_phase == 0) {
        camera->y += beat;
        if (camera->y > 11 * 16 + 6) {
            m_Staff.camera_phase++;
        }
    } else {
        camera->y -= beat;
        if (camera->y < 11 * 16 + 2) {
            m_Staff.camera_phase--;
        }
    }
    if (frame < 234) {
        return false;
    }
    if (frame < 512) {
        const int16_t elapsed = frame - 234;
        const int16_t shift = elapsed > 88 ? elapsed - 88 : 0;
        const int16_t width = 384 - elapsed / 2;
        const int16_t height = 320 + elapsed / 8;
        M_SetWindow(320 - shift, 200, width, height);
        return false;
    }
    if (frame >= 992 && frame <= 1024) {
        m_Staff.particles[STAFF_PARTICLES].velocity.x--;
    }
    if (frame >= 1008 && frame <= 1040) {
        camera->x--;
    }
    return true;
}

// Spawns a drop at the top edge, falling at 45 to 135 degrees. As in the
// original, the cursor never reaches the last particle.
static void M_SpawnRain(void)
{
    const int16_t cursor = m_Staff.rain_cursor++;
    if (m_Staff.rain_cursor >= STAFF_PARTICLES) {
        return;
    }
    STAFF_PARTICLE *const particle = &m_Staff.particles[cursor];
    particle->speed = (int16_t)(M_Random(24) + 8);
    particle->angle = (uint8_t)(M_Random(64) + 32);
    particle->cel = (uint8_t)M_Random(STAFF_ROLL_PARTICLE_CELS);
    particle->x = M_RandomX();
    particle->y = -m_Staff.window_height * 8 - 64;
    particle->sway_left = particle->angle >= 0x40;
    M_Aim(particle);
}

static void M_Sway(void)
{
    for (size_t i = 0; i < STAFF_PARTICLES; i++) {
        STAFF_PARTICLE *const particle = &m_Staff.particles[i];
        if (!particle->sway_left) {
            particle->angle++;
            particle->sway_left = particle->angle >= 0x60;
        } else {
            particle->angle--;
            particle->sway_left = particle->angle > 0x20;
        }
        M_Aim(particle);
    }
}

// The camera slows and reverses, then the window moves right as drops
// fall and sway, and the background turns blue. Returns true once the
// window reaches the right edge.
static bool M_UpdateRain(void)
{
    MATH16_VECTOR *const camera = &m_Staff.camera;
    if (camera->x < 0) {
        camera->x += m_Staff.back_page;
    }
    const int16_t frame = ++m_Staff.rain_frame;
    if (frame < 32) {
        return false;
    }
    if (frame < 128) {
        camera->y--;
    } else if (frame < 308) {
        camera->y -= m_Staff.back_page;
    } else {
        const int16_t width = m_Staff.window_width;
        if (m_Staff.window.x + width / 2 < 630) {
            const int16_t x = m_Staff.window.x + 4;
            M_SetWindow(x, 200, width, m_Staff.window_height);
        }
        m_Staff.decay = 0;
        if (frame % 8 == 0) {
            M_SpawnRain();
            M_Sway();
        }
        if (frame >= 30000) {
            m_Staff.rain_frame = 29992;
        }
        if (m_Staff.window.x + width / 2 >= 630) {
            return true;
        }
    }
    const uint8_t *const background = g_Palette->colors[0];
    if (m_Staff.rain_frame % 4 == 0 && background[2] < 96) {
        const uint8_t blue = (uint8_t)(background[2] + 1);
        Palette_SetColor(0, background[0], background[1], blue);
        Palette_Show();
    }
    return false;
}

// Draws one wipe step over a pixel rectangle on the text layer: column i,
// from the left when direction is positive or else from the right, shows
// fade cel extent - i, black from 7 and clear below 0. A negative extent
// clears the text layer at the next flip instead, and one past the
// rectangle fills it with color 1 on the accessed page.
static STAFF_WIPE M_Wipe(
    int16_t left, int16_t top, int16_t width, int16_t height, int16_t extent,
    const int16_t direction)
{
    if (extent < 0) {
        m_Staff.clear_text = true;
        return STAFF_WIPE_CLEARED;
    }
    if (extent > width / 16 + STAFF_WIPE_LEAD) {
        const int16_t right = (left + width - 1) / 8 * 8 + 7;
        const int16_t bottom = top + height - 1;
        Draw_BoxFill(
            &m_Screen, left / 8 * 8, top, right, bottom, STAFF_BACKDROP);
        return STAFF_WIPE_COVERED;
    }
    left /= 8;
    top /= 16;
    width /= 16;
    height /= 16;
    ASSERT(width >= 0 && width <= VIDEO_WIDTH / 16);
    uint8_t row[VIDEO_WIDTH / 16] = {};
    int16_t column = direction > 0 ? 0 : width - 1;
    for (int16_t i = 0; i < width; i++, column += direction, extent--) {
        if (extent >= STAFF_WIPE_LEAD) {
            row[column] = STAFF_WIPE_COVER;
        } else if (extent < 0) {
            row[column] = STAFF_WIPE_EMPTY;
        } else {
            row[column] = (uint8_t)(STAFF_WIPE_FADE_LAST - extent);
        }
    }
    for (int16_t i = 0; i <= height; i++, top++) {
        if (left < TEXT_COLUMNS) {
            Text_PutGaijiText(left, top, row, (size_t)width, TEXT_BLACK);
        }
    }
    return STAFF_WIPE_ACTIVE;
}

// Shows picture slot centered on the point in picture state, and hides it
// again from measure on; returns true once it is gone. The hold measure
// keeps it. As in the original, the cover covers one more row and column
// of text cells than the picture.
static bool M_Picture(
    STAFF_PICTURE *const picture, const int16_t x, const int16_t y,
    const uint8_t slot, const int16_t measure)
{
    const SPRITE_BANK *const bank = &m_Staff.assets->pictures[slot];
    const int16_t width = (int16_t)bank->width;
    const int16_t height = (int16_t)bank->height;
    const int16_t left = x - width / 2;
    const int16_t top = y - height / 2;
    if (picture->phase <= 1) {
        picture->extent = width / 16 + STAFF_WIPE_LEAD;
        picture->frame = 0;
        picture->phase++;
        Draw_OpaqueSprite(bank, 0, left, top);
        const uint16_t attribute = TEXT_BLACK | TEXT_REVERSE;
        int16_t cell_top = top;
        for (int16_t row = 0; row <= height; row += 16, cell_top += 16) {
            for (int16_t column = 0; column <= width; column += 16) {
                const int16_t cell = left / 8 + column / 8;
                if (cell < TEXT_COLUMNS) {
                    Text_PutText(cell, cell_top / 16, &m_Cover, attribute);
                }
            }
        }
    } else if (picture->phase <= 3) {
        picture->frame++;
        if (picture->frame % STAFF_WIPE_STEP == 0) {
            picture->extent--;
        }
        const STAFF_WIPE wipe =
            M_Wipe(left, top, width, height, picture->extent, 1);
        if (wipe == STAFF_WIPE_CLEARED) {
            picture->phase++;
            picture->extent = 0;
            picture->frame = 0;
        }
    } else if (m_Staff.measure >= measure && measure != STAFF_HOLD_MEASURE) {
        if (picture->phase == 4) {
            picture->frame++;
            if (picture->frame % STAFF_WIPE_STEP == 0) {
                picture->extent++;
            }
            const STAFF_WIPE wipe =
                M_Wipe(left, top, width, height, picture->extent, -1);
            if (wipe == STAFF_WIPE_COVERED) {
                picture->phase++;
            }
        } else {
            M_Wipe(left, top, width, height, STAFF_WIPE_FULL, -1);
            picture->phase = 0;
            m_Staff.clear_text = true;
            return true;
        }
    }
    return false;
}

static void M_FillWindow(void)
{
    const int16_t left = m_Staff.window.x - m_Staff.window_width / 2;
    const int16_t top = m_Staff.window.y - m_Staff.window_height / 2;
    const int16_t right = m_Staff.window.x + m_Staff.window_width / 2 - 1;
    const int16_t bottom = m_Staff.window.y + m_Staff.window_height / 2 - 1;
    const CLIP *const clip = &m_Staff.clip;
    Draw_BoxFill(clip, left, top, right, bottom, STAFF_BLACK);
}

static void M_DrawBorder(void)
{
    const int16_t left = m_Staff.window.x - m_Staff.window_width / 2;
    const int16_t top = m_Staff.window.y - m_Staff.window_height / 2;
    const int16_t right = m_Staff.window.x + m_Staff.window_width / 2;
    const int16_t bottom = m_Staff.window.y + m_Staff.window_height / 2;
    const CLIP *const clip = &m_Staff.clip;
    Draw_BoxFill(clip, left - 8, top, left - 1, bottom - 1, STAFF_BACKDROP);
    Draw_BoxFill(clip, right, top, right + 7, bottom - 1, STAFF_BACKDROP);
    Draw_BoxFill(clip, left - 8, top - 8, right + 7, top - 1, STAFF_BACKDROP);
    Draw_BoxFill(clip, left - 8, bottom, right + 7, bottom + 7, STAFF_BACKDROP);
}

static void M_DrawOrb(void)
{
    const STAFF_PARTICLE *const orb = &m_Staff.particles[STAFF_PARTICLES];
    if (orb->x == STAFF_NONE) {
        return;
    }
    const int16_t half = STAFF_ORB_SIZE / 2;
    const int16_t x = (int16_t)(orb->x / 16) + m_Staff.window.x - half;
    const int16_t y = (int16_t)(orb->y / 16) + m_Staff.window.y - half;
    if (orb->radius < STAFF_ORB_FULL) {
        const MATH16_VECTOR center = {
            (int16_t)(x + half),
            (int16_t)(y + half),
        };
        Draw_ClippedCircleFill(
            &m_Staff.clip, center, orb->radius, STAFF_ORB_COLOR);
        return;
    }
    const uint16_t cel = m_Staff.orb_frame / 4 % STAFF_ROLL_ORB_CELS;
    Draw_WindowedPattern(&m_Staff.clip, &m_Staff.assets->orb, cel, x, y);
    m_Staff.orb_frame++;
}

static bool M_InWindow(const STAFF_PARTICLE *const particle)
{
    const int32_t width = m_Staff.window_width;
    const int32_t height = m_Staff.window_height;
    return particle->x != STAFF_NONE && particle->x > -width * 8 - 64
        && particle->x < width * 8 + 64 && particle->y > -height * 8 - 64
        && particle->y < height * 8 + 64;
}

// Clears the window, draws stars, trails, the orb and the particles, then
// the window's border.
static void M_Render(void)
{
    const BFNT_PATTERN_BANK *const cels = &m_Staff.assets->particles;
    const MATH16_VECTOR window = m_Staff.window;
    M_FillWindow();
    for (size_t i = 0; i < STAFF_STARS; i++) {
        const int16_t x = m_Staff.stars[i].x / 16 + window.x - 4;
        const int16_t y = m_Staff.stars[i].y / 16 + window.y - 4;
        const uint16_t cel = (uint16_t)(STAFF_STAR_BIG + i % 2);
        Draw_PackedTinyPattern(cels, cel, x, y, 8);
    }
    uint8_t color = STAFF_TRAIL_FIRST_COLOR;
    for (size_t i = STAFF_TRAILS; i-- > 0;) {
        const MATH16_VECTOR trail = m_Staff.trails[i];
        if (trail.x == STAFF_NONE) {
            continue;
        }
        const MATH16_VECTOR center = {
            (int16_t)(trail.x / 16 + window.x),
            (int16_t)(trail.y / 16 + window.y),
        };
        Draw_ClippedCircleFill(&m_Staff.clip, center, STAFF_ORB_FULL, color++);
    }
    M_DrawOrb();
    for (size_t i = STAFF_PARTICLES; i-- > 0;) {
        const STAFF_PARTICLE *const particle = &m_Staff.particles[i];
        if (!M_InWindow(particle)) {
            continue;
        }
        ASSERT(particle->cel < cels->count);
        const int16_t x = (int16_t)(particle->x / 16) + window.x - 4;
        const int16_t y = (int16_t)(particle->y / 16) + window.y - 4;
        Draw_PackedTinyPattern(cels, particle->cel, x, y, 8);
    }
    M_DrawBorder();
}

// Keeps the accessed page's intensity plane over the verdict's area.
static void M_Snap(const size_t offset)
{
    const uint8_t page = g_Video->drawing_page;
    for (uint16_t row = 0; row < STAFF_BITMAP_ROWS; row++) {
        for (uint16_t byte = 0; byte < STAFF_BITMAP_ROW_BYTES; byte++) {
            const uint16_t at = (uint16_t)(row * 80 + byte);
            const size_t to = offset + row * STAFF_BITMAP_ROW_BYTES + byte;
            m_Staff.bitmap[to] = Video_ReadPlaneByte(page, 3, at);
        }
    }
}

// Fills the verdict's area with color 1 and puts the bitmap from offset
// on it in color 13.
static void M_Put(const size_t offset)
{
    for (uint16_t row = 0; row < STAFF_BITMAP_ROWS; row++) {
        for (uint16_t byte = 0; byte < STAFF_BITMAP_ROW_BYTES; byte++) {
            const uint16_t at = (uint16_t)(row * 80 + byte);
            const size_t from = offset + row * STAFF_BITMAP_ROW_BYTES + byte;
            const uint8_t bits = m_Staff.bitmap[from];
            Video_WritePlaneByte(0, at, 0xff);
            Video_WritePlaneByte(1, at, 0);
            Video_WritePlaneByte(2, at, bits);
            Video_WritePlaneByte(3, at, bits);
        }
    }
}

// Ends a frame: moves and draws, then flips after a frame's wait.
static void M_Advance(void)
{
    M_UpdateParticles();
    M_Render();
    Wait_Delay(&m_Staff.wait, 1);
    m_Staff.flipping = true;
}

static void M_Flip(void)
{
    m_Staff.flipping = false;
    Video_AccessPage(m_Staff.back_page);
    m_Staff.back_page = 1 - m_Staff.back_page;
    Video_ShowPage(m_Staff.back_page);
    if (m_Staff.clear_text) {
        Text_Clear(TEXT_WHITE);
        m_Staff.clear_text = false;
    }
    m_Staff.staff_frame++;
    m_Staff.measure = Audio_IsMusicOn() //
        ? (int16_t)Audio_GetSongMeasure()
        : m_Staff.staff_frame / 22;
}

static void M_Next(const STAFF_PHASE phase)
{
    m_Staff.phase = phase;
    m_Staff.iterated = false;
}

// Ends a frame of the original's current loop.
static void M_Iterate(void)
{
    m_Staff.iterated = true;
    M_Advance();
}

// Scrolls between the verdict and the stage scores once the input frame
// is reached; returns true when the player leaves.
static bool M_Scroll(void)
{
    const uint16_t keys = g_Input->actions;
    if ((keys & (GAME_KEY_CANCEL | GAME_KEY_BOMB)) != 0) {
        return true;
    }
    if (m_Staff.scroll == STAFF_SCROLL_HOLD) {
        if ((keys & (GAME_KEY_SHOT | GAME_KEY_OK)) != 0) {
            if (m_Staff.offset != 0) {
                return true;
            }
            m_Staff.scroll = STAFF_SCROLL_FORWARD;
        }
        if ((keys & GAME_KEY_DOWN) != 0 && m_Staff.offset == 0) {
            m_Staff.scroll = STAFF_SCROLL_FORWARD;
        }
        const bool last = m_Staff.offset == STAFF_SCREEN_SIZE;
        if ((keys & GAME_KEY_UP) != 0 && last) {
            m_Staff.scroll = STAFF_SCROLL_BACKWARD;
        }
    }
    if (m_Staff.scroll == STAFF_SCROLL_FORWARD) {
        m_Staff.offset += STAFF_SCROLL_STEP;
        if (m_Staff.offset > STAFF_SCREEN_SIZE) {
            m_Staff.offset = STAFF_SCREEN_SIZE;
            m_Staff.scroll = STAFF_SCROLL_HOLD;
        }
        M_Put(m_Staff.offset);
    } else if (m_Staff.scroll == STAFF_SCROLL_BACKWARD) {
        m_Staff.offset -= STAFF_SCROLL_STEP;
        if ((int16_t)m_Staff.offset < 0) {
            m_Staff.offset = 0;
            m_Staff.scroll = STAFF_SCROLL_HOLD;
        }
        M_Put(m_Staff.offset);
    }
    return false;
}

static void M_VerdictFrame(const INPUT_SAMPLE *const sample)
{
    Input_KeepSample(sample);
    const int16_t frame = m_Staff.frame;
    if (frame == STAFF_VERDICT_FRAME || frame == STAFF_VERDICT_FRAME + 1) {
        Verdict_Draw(&m_Layout);
    } else if (
        frame == STAFF_COMMENT_FRAME || frame == STAFF_COMMENT_FRAME + 1) {
        Verdict_DrawComments();
    } else if (frame == STAFF_SNAP_FRAME) {
        M_Snap(0);
    }
    M_UpdateRain();
    M_Picture(&m_Staff.pictures[0], 176, 368, 10, STAFF_HOLD_MEASURE);
    m_Staff.frame++;
    if (m_Staff.frame >= STAFF_INPUT_FRAME && M_Scroll()) {
        M_Next(STAFF_FADE_OUT);
    }
    M_Advance();
}

// Runs the original's loops up to the next frame's wait.
static void M_Run(const INPUT_SAMPLE *const sample)
{
    STAFF_PICTURE *const first = &m_Staff.pictures[0];
    STAFF_PICTURE *const second = &m_Staff.pictures[1];
    while (true) {
        switch (m_Staff.phase) {
        case STAFF_FADE_IN:
            if (m_Staff.iterated && m_Staff.measure >= STAFF_GATHER_MEASURE) {
                M_Gather();
                m_Staff.frame = 0;
                M_Next(STAFF_GATHER);
                break;
            }
            if (m_Staff.frame <= 100) {
                Palette_SetTone(m_Staff.frame);
            }
            m_Staff.frame++;
            M_Iterate();
            return;
        case STAFF_GATHER:
            if (m_Staff.frame >= 32) {
                M_ClearParticles();
                M_Next(STAFF_FALL);
                break;
            }
            M_Age();
            m_Staff.frame++;
            M_Iterate();
            return;
        case STAFF_FALL:
            if (m_Staff.iterated && m_Staff.done
                && m_Staff.measure >= STAFF_OPEN_MEASURE) {
                m_Staff.frame = 0;
                m_Staff.done = false;
                M_Next(STAFF_FIRST_PICTURES);
                break;
            }
            m_Staff.done = M_UpdateOpening();
            M_Iterate();
            return;
        case STAFF_FIRST_PICTURES:
            if (m_Staff.iterated && m_Staff.done) {
                m_Staff.done = false;
                M_Next(STAFF_THIRD_PICTURE);
                break;
            }
            M_UpdateOpening();
            if (m_Staff.frame > 128 && M_Picture(second, 528, 240, 1, 76)) {
                m_Staff.frame = 0;
            }
            m_Staff.done = M_Picture(first, 464, 192, 0, 76);
            m_Staff.frame++;
            M_Iterate();
            return;
        case STAFF_THIRD_PICTURE:
            if (m_Staff.iterated && m_Staff.done) {
                m_Staff.frame = 0;
                m_Staff.done = false;
                M_Next(STAFF_FALL_PICTURES);
                break;
            }
            M_UpdateOpening();
            m_Staff.done = M_Picture(first, 464, 200, 2, 92);
            M_Iterate();
            return;
        case STAFF_FALL_PICTURES:
            if (m_Staff.iterated && m_Staff.done) {
                M_Scatter();
                m_Staff.done = false;
                M_Next(STAFF_BURST);
                break;
            }
            M_UpdateOpening();
            if (m_Staff.frame > 256 && M_Picture(second, 464, 224, 4, 120)) {
                m_Staff.frame = 0;
            }
            m_Staff.done = M_Picture(first, 464, 176, 3, 120);
            m_Staff.frame++;
            M_Iterate();
            return;
        case STAFF_BURST:
            if (m_Staff.iterated && m_Staff.done) {
                m_Staff.done = false;
                m_Staff.slot = 5;
                M_Next(STAFF_RAIN);
                break;
            }
            m_Staff.done = M_UpdateRain();
            M_Iterate();
            return;
        case STAFF_RAIN: {
            if (m_Staff.iterated && m_Staff.done) {
                m_Staff.done = false;
                m_Staff.slot++;
                M_Next(m_Staff.slot < 10 ? STAFF_RAIN : STAFF_VERDICT);
                m_Staff.frame = 0;
                break;
            }
            M_UpdateRain();
            const int16_t measure = m_RainMeasures[m_Staff.slot - 5];
            m_Staff.done = M_Picture(first, 176, 200, m_Staff.slot, measure);
            M_Iterate();
            return;
        }
        case STAFF_VERDICT:
            M_VerdictFrame(sample);
            return;
        case STAFF_FADE_OUT:
            if (!m_Staff.iterated) {
                Audio_FadeSong(4);
                m_Staff.frame = 100;
            } else if (m_Staff.frame <= 0) {
                M_Next(STAFF_COMPLETE);
                break;
            }
            Palette_SetTone(m_Staff.frame);
            M_UpdateRain();
            m_Staff.frame--;
            M_Iterate();
            return;
        case STAFF_COMPLETE:
            return;
        }
    }
}

// Draws the stage scores into the second half of the bitmap with the
// palette black, clears both pages, starts STAFF and spreads the particles.
static void M_Prepare(void)
{
    Palette_SetTone(0);
    Video_AccessPage(0);
    Draw_BoxFill(
        &m_Screen, 0, 0, VIDEO_WIDTH - 1, VIDEO_HEIGHT - 1, STAFF_BACKDROP);
    Verdict_DrawStageScores(&m_Layout);
    M_Snap(STAFF_SCREEN_SIZE);
    Draw_BoxFill(
        &m_Screen, 0, 0, VIDEO_WIDTH - 1, VIDEO_HEIGHT - 1, STAFF_BACKDROP);
    Video_AccessPage(1);
    Draw_BoxFill(
        &m_Screen, 0, 0, VIDEO_WIDTH - 1, VIDEO_HEIGHT - 1, STAFF_BACKDROP);
    Audio_LoadSong(MUSIC_STAFF);
    Audio_StartSong();
    const STAFF_ROLL_ASSETS *const assets = m_Staff.assets;
    if (assets->particles.has_palette) {
        Palette_Import(assets->particles.palette);
    }
    if (assets->orb.has_palette) {
        Palette_Import(assets->orb.palette);
    }
    const uint8_t *const background = g_Palette->colors[0];
    Palette_SetColor(0, background[0], background[1], 48);
    M_InitParticles();
}

static void M_SceneUpdate(void)
{
    if (m_Staff.phase == STAFF_COMPLETE || !Wait_Ready(&m_Staff.wait)) {
        return;
    }
    m_Staff.wait.kind = WAIT_READY;
    if (m_Staff.flipping) {
        M_Flip();
    }
    M_Run(g_InputSample);
    if (m_Staff.phase == STAFF_COMPLETE) {
        Scene_Notify(SCENE_EVENT_ENTER_SCORE);
    }
}

static RESULT M_SceneBegin(const SCENE from)
{
    const STAFF_ROLL_ASSETS *const assets = &g_Assets->staff_roll;
    ASSERT(assets->particles.bytes != nullptr && assets->orb.pixels != nullptr);
    memset(&m_Staff, 0, sizeof(m_Staff));
    m_Staff.assets = assets;
    M_Prepare();
    M_SceneUpdate();
    return OK;
}

static void M_SceneEnd(const SCENE next)
{
    memset(&m_Staff, 0, sizeof(m_Staff));
}

const SCENE_STRATEGY g_SceneStaffRoll = {
    .begin = M_SceneBegin,
    .update = M_SceneUpdate,
    .end = M_SceneEnd,
};

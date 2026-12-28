#include "th095/photo/print.h"

#include "th095/anm.h"
#include "th095/ascii.h"
#include "th095/bullet_pool.h"
#include "th095/laser_pool.h"
#include "th095/player/character.h"
#include "th095/progress.h"
#include "th095/render.h"
#include "th095/replay.h"
#include "th095/saves.h"
#include "th095/screen_effect.h"
#include "th095/session.h"
#include "th095/spell_card.h"

#include "core/base/assert.h"
#include "core/base/color.h"
#include "core/base/memory.h"
#include "core/gfx/texture.h"
#include "core/host.h"
#include "core/image.h"
#include "core/math/x87.h"
#include "stg/chain.h"

#include <string.h>

#define M_CALC_PRIORITY 8
#define M_DRAW_PRIORITY 26
#define M_FLASH_PRIORITY 29
#define M_FLASH_COLOR COLOR_ARGB(0xc0, 0xff, 0xaf, 0xcf)
#define M_FLASH_FRAMES 15

#define M_SHOW_FRAME 1
#define M_FLASH_FRAME 2
#define M_STAR_FRAME 10
#define M_LAST_FRAME 35

// photo.anm's scripts: a print's flight at twice its slot, the popup's
// digits and the breakdown's sprites; and its sprites.
#define M_SCRIPTS_PER_PRINT 2
// The interrupts of a filed print: it pulses, then stops.
#define M_PRINT_PULSE 2
#define M_PRINT_PULSE_END 3
#define M_SCRIPT_POPUP 0x1e
#define M_SCRIPT_BREAKDOWN 0x23
#define M_SPRITE_DIGIT_0 0x0f
#define M_SPRITE_POINT 0x1a
#define M_SPRITE_BOSS_SHOT 0x1f
#define M_SPRITE_SELF_SHOT 0x20
#define M_SPRITE_TWO_SHOT 0x21
#define M_SPRITE_NICE_SHOT 0x22
#define M_SPRITE_RISK_SHOT 0x23
#define M_SPRITE_RED_SHOT 0x25 // then the other six colors
#define M_SPRITE_COLORFUL_SHOT 0x2c
#define M_SPRITE_RAINBOW_SHOT 0x2d
#define M_SPRITE_EMPTY_SHOT 0x2e
#define M_SPRITE_SOLO_SHOT 0x2f

// front.anm's scripts: a filed photo's star, its glint and an empty star;
// and the stars' interrupt that fades them out.
#define M_SCRIPT_STAR 10
#define M_SCRIPT_GLINT 11
#define M_SCRIPT_EMPTY_STAR 12
#define M_STAR_FADE_OUT 1

// The bonuses that the breakdown shows.
#define M_BONUS_COLOR_SHOT 300
#define M_BONUS_COLORFUL_SHOT 900
#define M_BONUS_RAINBOW_SHOT 2100
#define M_BONUS_NO_BULLETS 100
#define M_COLOR_COUNT 7

// The album: five rows down each side of the play area, the stars above
// the prints.
#define M_ALBUM_ROWS 5
#define M_ALBUM_LEFT_X 64.0f
#define M_ALBUM_RIGHT_X 576.0f
#define M_ALBUM_ROW_SPACING 80.0f
#define M_ALBUM_STAR_Y 400.0f
#define M_ALBUM_PRINT_Y 440.0f
// A filed print's star sits this part of its height above its middle, and
// the glint 6 pixels above the star.
#define M_STAR_RAISE 0.4f
#define M_GLINT_RAISE 6.0f

// The breakdown starts on the side away from Aya.
#define M_BREAKDOWN_LEFT_X 160.0f
#define M_BREAKDOWN_RIGHT_X 352.0f
#define M_BREAKDOWN_Y 80.0f
#define M_BREAKDOWN_HEADER 16.0f
#define M_BREAKDOWN_ROW 12.0f
#define M_DIGIT_ADVANCE 9.0f
#define M_VALUE_X 90.0f
#define M_RATE_X 99.0f
#define M_ROW_DELAY 4
// The breakdown dims while Aya is above its end and 32 pixels more, on
// its side of the play area.
#define M_PASS_MARGIN 32.0f
#define M_SIDE_X 320.0f
#define M_DIMMED_ALPHA 0x20
#define M_OPAQUE_ALPHA 0xff
#define M_FADE_FRAMES 16
// Its sprites take the row's delay in variable 10000 and follow Aya while
// variable 10009 is set.
#define M_VAR_DELAY 0
#define M_VAR_FOLLOWS 5

// The print's texture and its border, within the play area's pixels.
#define M_TEXTURE_SIZE 256.0f
#define M_BORDER 3
#define M_BLANK_WIDTH 64
#define M_BLANK_HEIGHT 48
#define M_SCREEN_LEFT 128
#define M_SCREEN_TOP 16
#define M_SCREEN_RIGHT 512
#define M_SCREEN_BOTTOM 464
#define M_FIELD_HALF_HEIGHT 224.0f

// The best photo's popup turns yellow when it beats the scene's best
// shot, and pale orange otherwise.
#define M_POPUP_COLOR COLOR_WHITE
#define M_POPUP_RECORD_COLOR COLOR_ARGB(0xff, 0xff, 0xff, 0x00)
#define M_POPUP_BEST_COLOR COLOR_ARGB(0xff, 0xff, 0xe0, 0x80)

// A best shot keeps its print's pixels as BGR24 from a texture of 8-bit
// channels, else as A4R4G4B4.
#define M_BEST_SHOT_VERSION 0x102
#define M_BGR24_BYTES 3
#define M_A4R4G4B4_BYTES 2
// The game keeps its frame rate, so no photo is slowed.
#define M_SLOW_RATE 0.0f

#define M_SLOT_COUNT (PHOTO_PRINT_UNNUMBERED + 1)
#define M_POPUP_DIGITS 6
#define M_BREAKDOWN_SPRITES 80

typedef struct {
    PHOTO_SCORE photo;
    // The print's size, and when the photo was taken, as a time_t of 32
    // bits, with the card's name as its comment, which its best shot keeps.
    int32_t width;
    int32_t height;
    int32_t time;
    uint8_t comment[PHOTO_COMMENT_BYTES];
    // The score in six digits over the photo's place in the album, the
    // leading zeros of the first four left as they were.
    ANM_VM popup[M_POPUP_DIGITS];
} M_SLOT;

typedef struct {
    // Counts the shutter's frames: it copies the frame and shows the
    // print from frame 1, flashes on frame 2, fades the photo's star on
    // frame 10 and files the print and lets play go on frame 35.
    int32_t frame;
    bool blank; // a photo let go of with no charge left: no flash
    PHOTO_SCORE photo; // the photo's score
    int32_t slot; // the photo's slot
    VEC3 center; // the photo's frame, in the play area
    // The print's size: the frame within the play area and a border of 3
    // pixels; 64 by 48 for a blank photo.
    int32_t width;
    int32_t height;
    ANM_ID prints[M_SLOT_COUNT];
    // The rows of the last photo's breakdown, and where they end.
    ANM_VM breakdown[M_BREAKDOWN_SPRITES];
    VEC3 breakdown_end;
    bool aya_under_breakdown; // the breakdown dims while she is
    M_SLOT slots[M_SLOT_COUNT];
    // The album's stars, empty until a photo files there.
    ANM_ID stars[M_SLOT_COUNT];
    int32_t album_size; // the photos of the scene's limit
    // Whether each slot's texture was made transparent since the module
    // was registered.
    bool cleared[M_SLOT_COUNT];
} M_PRINT;

static PHOTO_PRINT m_Print;
static M_PRINT m_Private;

const PHOTO_PRINT *const g_PhotoPrint = &m_Print;

static CHAIN_ELEM m_CalcElem;
static CHAIN_ELEM m_DrawElem;

// Builds the breakdown's rows, as M_AddSprite places them.
typedef struct {
    VEC3 pos;
    float left;
    int32_t delay;
    int32_t count;
} M_ROWS;

static int32_t M_Texture(const int32_t slot)
{
    return ANM_SLOT_TEXTURE(PHOTO_PRINT_ANM_SLOT, slot);
}

static void M_AddSprite(M_ROWS *const rows, const int32_t sprite)
{
    if (rows->count >= M_BREAKDOWN_SPRITES) {
        return;
    }
    ANM_VM *const vm = &m_Private.breakdown[rows->count++];
    Anm_StartScript(vm, PHOTO_PRINT_ANM_SLOT, M_SCRIPT_BREAKDOWN);
    Anm_SetSprite(vm, sprite);
    vm->pos_offset = rows->pos;
    vm->int_vars[M_VAR_DELAY] = rows->delay;
    vm->int_vars[M_VAR_FOLLOWS] = 1;
}

static void M_NextRow(M_ROWS *const rows)
{
    rows->pos.x = rows->left;
    rows->delay += M_ROW_DELAY;
    rows->pos.y += M_BREAKDOWN_ROW;
}

// Adds a row of label and value, its digits from the thousands on with
// the leading zeros left out.
static void M_AddValueRow(
    M_ROWS *const rows, const int32_t label, const int32_t value)
{
    M_AddSprite(rows, label);
    rows->pos.x += M_VALUE_X;
    if (value >= 1000) {
        M_AddSprite(rows, value / 1000 % 10 + M_SPRITE_DIGIT_0);
    }
    rows->pos.x += M_DIGIT_ADVANCE;
    if (value >= 100) {
        M_AddSprite(rows, value / 100 % 10 + M_SPRITE_DIGIT_0);
    }
    rows->pos.x += M_DIGIT_ADVANCE;
    if (value >= 10) {
        M_AddSprite(rows, value / 10 % 10 + M_SPRITE_DIGIT_0);
    }
    rows->pos.x += M_DIGIT_ADVANCE;
    M_AddSprite(rows, value % 10 + M_SPRITE_DIGIT_0);
    M_NextRow(rows);
}

// Adds a row of label and a rate in tenths, as "1.5".
static void M_AddRateRow(
    M_ROWS *const rows, const int32_t label, const int32_t tenths)
{
    M_AddSprite(rows, label);
    rows->pos.x += M_RATE_X;
    M_AddSprite(rows, tenths / 10 + M_SPRITE_DIGIT_0);
    rows->pos.x += M_DIGIT_ADVANCE;
    M_AddSprite(rows, M_SPRITE_POINT);
    rows->pos.x += M_DIGIT_ADVANCE;
    M_AddSprite(rows, tenths % 10 + M_SPRITE_DIGIT_0);
    M_NextRow(rows);
}

// Returns a rate in tenths, its product kept unrounded.
static int32_t M_Tenths(const float rate)
{
    return (int32_t)((double)rate * 10.0);
}

// Shows the breakdown of photo's score from pos down.
static void M_ShowBreakdown(const PHOTO_SCORE *const photo, const VEC3 pos)
{
    M_ROWS rows = {
        .pos = { pos.x, pos.y + M_BREAKDOWN_HEADER, 0.0f },
        .left = pos.x,
        .delay = M_ROW_DELAY,
    };
    for (int32_t i = 0; i < M_BREAKDOWN_SPRITES; i++) {
        Anm_InitVm(&m_Private.breakdown[i]);
    }
    m_Private.aya_under_breakdown = false;
    const uint32_t flags = photo->flags;
    for (int32_t i = 0; i < M_COLOR_COUNT; i++) {
        if ((flags & (PHOTO_SCORE_RED << i)) != 0) {
            M_AddValueRow(&rows, M_SPRITE_RED_SHOT + i, M_BONUS_COLOR_SHOT);
        }
    }
    if ((flags & PHOTO_SCORE_COLORFUL) != 0) {
        const int32_t label = M_SPRITE_COLORFUL_SHOT;
        M_AddValueRow(&rows, label, M_BONUS_COLORFUL_SHOT);
    }
    if ((flags & PHOTO_SCORE_RAINBOW) != 0) {
        const int32_t label = M_SPRITE_RAINBOW_SHOT;
        M_AddValueRow(&rows, label, M_BONUS_RAINBOW_SHOT);
    }
    if ((flags & PHOTO_SCORE_EMPTY) != 0) {
        M_AddValueRow(&rows, M_SPRITE_EMPTY_SHOT, 0);
    }
    if ((flags & PHOTO_SCORE_NO_BULLETS) != 0) {
        M_AddValueRow(&rows, M_SPRITE_SOLO_SHOT, M_BONUS_NO_BULLETS);
    }
    if ((flags & PHOTO_SCORE_NEARBY) != 0) {
        M_AddValueRow(&rows, M_SPRITE_RISK_SHOT, photo->nearby_bonus);
    }
    if ((flags & PHOTO_SCORE_TARGET) != 0) {
        const int32_t tenths = M_Tenths(photo->distance_rate);
        M_AddRateRow(&rows, M_SPRITE_BOSS_SHOT, tenths);
    }
    if ((flags & PHOTO_SCORE_SELF) != 0) {
        M_AddRateRow(&rows, M_SPRITE_SELF_SHOT, 12);
    }
    if ((flags & PHOTO_SCORE_TWO_SHOT) != 0) {
        M_AddRateRow(&rows, M_SPRITE_TWO_SHOT, 15);
    }
    if ((flags & PHOTO_SCORE_BOSS_RATE) != 0) {
        const int32_t tenths = M_Tenths(photo->boss_rate);
        M_AddRateRow(&rows, M_SPRITE_NICE_SHOT, tenths);
    }
    m_Private.breakdown_end = rows.pos;
}

// Starts popup digit index of slot showing digit at pos.
static void M_StartPopupDigit(
    M_SLOT *const slot, const int32_t index, const int32_t digit)
{
    ANM_VM *const vm = &slot->popup[index];
    Anm_StartScript(vm, PHOTO_PRINT_ANM_SLOT, M_SCRIPT_POPUP);
    Anm_SetSprite(vm, digit + M_SPRITE_DIGIT_0);
}

// Shows score in six digits from pos: the first four from the first that
// is not zero on, the last two always. A digit left out keeps its sprite
// and only moves.
static void M_ShowPopup(M_SLOT *const slot, const int32_t score, const VEC3 pos)
{
    static const int32_t divisors[M_POPUP_DIGITS] = {
        100000, 10000, 1000, 100, 10, 1,
    };
    const int32_t always = M_POPUP_DIGITS - 2;
    bool shown = false;
    VEC3 at = pos;
    for (int32_t i = 0; i < M_POPUP_DIGITS; i++) {
        const int32_t digit = score / divisors[i] % 10;
        if (digit != 0 || shown || i >= always) {
            M_StartPopupDigit(slot, i, digit);
            shown = true;
        }
        slot->popup[i].pos_offset = at;
        at.x += M_DIGIT_ADVANCE;
    }
}

static float M_AlbumX(const int32_t index)
{
    return index >= M_ALBUM_ROWS ? M_ALBUM_RIGHT_X : M_ALBUM_LEFT_X;
}

static float M_AlbumRowY(const int32_t index)
{
    return (float)(index % M_ALBUM_ROWS) * M_ALBUM_ROW_SPACING;
}

// Fills the print's rows and columns of its texture: a white border of 3
// pixels around transparent black, which the copy of the frame then
// fills. The rest of the texture, which the print's edges sample, is made
// transparent on the slot's first print and keeps what earlier prints
// left there.
static void M_PaintBorder(void)
{
    const int32_t texture = M_Texture(m_Private.slot);
    const GFX_TEXTURE *const target = Anm_GetTexture(texture);
    if (target == nullptr) {
        return;
    }
    const int32_t width = GfxTexture_GetWidth(target);
    const int32_t height = GfxTexture_GetHeight(target);
    // A new RGBA8 texture is opaque black, but the original's photo
    // textures start transparent.
    if (!m_Private.cleared[m_Private.slot]) {
        m_Private.cleared[m_Private.slot] = true;
        IMAGE clear = Image_Create(width, height, &g_HeapAllocator);
        const GFX_RECT whole = { 0, 0, width, height };
        Result_Log(
            Anm_UpdateTexture(texture, whole, &clear), LOG_LEVEL_WARNING);
        Image_Free(&clear);
    }
    const int32_t w = m_Private.width < width ? m_Private.width : width;
    const int32_t h = m_Private.height < height ? m_Private.height : height;
    IMAGE image = Image_Create(w, h, &g_HeapAllocator);
    for (int32_t y = 0; y < h; y++) {
        for (int32_t x = 0; x < w; x++) {
            const bool border = x < M_BORDER || y < M_BORDER
                || x >= w - M_BORDER || y >= h - M_BORDER;
            if (border) {
                const size_t at = ((size_t)y * (size_t)w + (size_t)x) * 4;
                memset(image.pixels + at, 0xff, 4);
            }
        }
    }
    const GFX_RECT print = { 0, 0, w, h };
    Result_Log(Anm_UpdateTexture(texture, print, &image), LOG_LEVEL_WARNING);
    Image_Free(&image);
}

// Sizes the print to the photo's frame within the play area and asks for
// a copy of it from the screen as this frame draws it; a blank photo
// prints 64 by 48 with nothing in it.
static void M_RequestCopy(void)
{
    if (m_Private.width <= 0) {
        m_Private.width = M_BLANK_WIDTH;
        m_Private.height = M_BLANK_HEIGHT;
        m_Private.blank = true;
        return;
    }
    const VEC3 screen = Player_ToScreen(m_Private.center);
    const int32_t border = 2 * M_BORDER;
    int32_t left = (int32_t)screen.x - (m_Private.width - border) / 2;
    int32_t right = left - border + m_Private.width;
    int32_t top = (int32_t)screen.y - (m_Private.height - border) / 2;
    int32_t bottom = top - border + m_Private.height;
    if (left < M_SCREEN_LEFT) {
        left = M_SCREEN_LEFT;
    }
    if (right >= M_SCREEN_RIGHT) {
        right = M_SCREEN_RIGHT - 1;
    }
    if (top < M_SCREEN_TOP) {
        top = M_SCREEN_TOP;
    }
    if (bottom >= M_SCREEN_BOTTOM) {
        bottom = M_SCREEN_BOTTOM - 1;
    }
    m_Private.width = right - left + border;
    m_Private.height = bottom - top + border;
    const GFX_RECT source = { left, top, right - left, bottom - top };
    const GFX_RECT dest = { M_BORDER, M_BORDER, source.width, source.height };
    Anm_RequestScreenCopy(M_Texture(m_Private.slot), source, dest);
}

// Fits the print's sprite to its size in its texture of 256 pixels.
static void M_FitPrint(ANM_VM *const vm)
{
    const ANM_FILE *const file = Anm_GetFile(vm->file);
    if (file != nullptr && vm->sprite_data != nullptr) {
        ANM_SPRITE sprite = *vm->sprite_data;
        sprite.u1 = (float)m_Private.width / M_TEXTURE_SIZE;
        sprite.v1 = (float)m_Private.height / M_TEXTURE_SIZE;
        const int32_t index = (int32_t)(vm->sprite_data - file->sprites);
        Anm_SetSpriteEntry(vm->file, index, &sprite);
    }
    vm->sprite_width = (float)m_Private.width;
    vm->sprite_height = (float)m_Private.height;
}

// Shows the print: its texture takes the border, the copy of the frame as
// this frame draws it is asked for, and its flight starts over the frame.
static void M_StartFlight(void)
{
    M_RequestCopy();
    M_PaintBorder();
    const int32_t slot = m_Private.slot;
    Anm_Remove(&m_Private.prints[slot]);
    const int32_t script = slot * M_SCRIPTS_PER_PRINT;
    m_Private.prints[slot] = Anm_Spawn(PHOTO_PRINT_ANM_SLOT, script);
    ANM_VM *const vm = Anm_Find(m_Private.prints[slot]);
    if (vm != nullptr) {
        M_FitPrint(vm);
        vm->pos_offset = Player_ToScreen(m_Private.center);
    }
}

// Files the print: its empty star fades and a star with a glint shows
// over the print.
static void M_FilePrint(void)
{
    const int32_t slot = m_Private.slot;
    Anm_Interrupt(m_Private.stars[slot], M_STAR_FADE_OUT);
    const ANM_VM *const vm = Anm_Find(m_Private.prints[slot]);
    if (vm == nullptr) {
        return;
    }
    // Turns the raise by the print's angle, the second coordinate taking
    // the first as already turned.
    const float raise = -vm->sprite_height * M_STAR_RAISE / 2.0f;
    const double sine = X87_Sin(vm->rotation.z);
    const double cosine = X87_Cos(vm->rotation.z);
    const float x = (float)(-(double)raise * sine);
    const float y = (float)((double)raise * cosine + (double)x * sine);
    VEC3 pos = { x + vm->pos.x, y + vm->pos.y, vm->pos.z };
    const int32_t file = PHOTO_PRINT_FRONT_SLOT;
    m_Private.stars[slot] = Anm_SpawnAt(file, M_SCRIPT_STAR, pos);
    pos.y -= M_GLINT_RAISE;
    Anm_SpawnAt(file, M_SCRIPT_GLINT, pos);
}

// Keeps the print's size, the time and the card's name in the photo's
// slot.
static void M_KeepPhoto(void)
{
    M_SLOT *const entry = &m_Private.slots[m_Private.slot];
    entry->width = m_Private.width;
    entry->height = m_Private.height;
    entry->time = (int32_t)Host_GetDate();
    memset(entry->comment, 0, sizeof(entry->comment));
    const char *const name = g_SpellCard->name;
    const char *const end = memchr(name, '\0', sizeof(g_SpellCard->name));
    const size_t length =
        end == nullptr ? sizeof(g_SpellCard->name) : (size_t)(end - name);
    memcpy(entry->comment, name, length);
}

// Saves the photo as the scene's best shot when it scores above the best
// shot of the scene's record and that one is not locked.
static void M_ReplaceBestShot(void)
{
    const SCORE_RECORD *const record =
        Progress_GetRecord(g_Session->level, g_Session->scene);
    const int32_t score = m_Private.slots[m_Private.slot].photo.score;
    if ((record->flags & SCORE_RECORD_BEST_SHOT_LOCKED) == 0
        && score > record->best_shot.score) {
        PhotoPrint_SaveBestShot(m_Private.slot);
    }
}

// Runs the shutter's frame.
static void M_StepShutter(void)
{
    const bool filed =
        !m_Private.blank && m_Private.slot != PHOTO_PRINT_UNNUMBERED;
    if (m_Private.frame == M_FLASH_FRAME) {
        // The print takes the copy read after the show frame's draw.
        Result_Log(Anm_MakeScreenCopy(), LOG_LEVEL_WARNING);
    }
    if (m_Private.frame == M_SHOW_FRAME) {
        m_Print.shutter = PHOTO_PRINT_SHUTTER_SHOWING;
        Anm_SetPhotoCapturing(false);
        M_StartFlight();
    } else if (m_Private.frame == M_FLASH_FRAME && !m_Private.blank) {
        ScreenEffect_Flash(M_FLASH_PRIORITY, M_FLASH_FRAMES, 1, M_FLASH_COLOR);
        if ((m_Private.photo.flags & PHOTO_SCORE_TARGET) != 0) {
            Session_AddScore(m_Private.photo.score);
        }
        M_KeepPhoto();
        // A replay leaves the scene's record alone, so the best photo's
        // popup compares with the record that the replay started on.
        if (!Replay_IsPlaying()) {
            Progress_CountAttempt(g_Session->level, g_Session->scene);
            M_ReplaceBestShot();
        }
        LaserPool_ClearRect();
        BulletPool_ClearRect();
    } else if (m_Private.frame == M_STAR_FRAME && filed) {
        Anm_Interrupt(m_Private.stars[m_Private.slot], M_STAR_FADE_OUT);
    } else if (m_Private.frame == M_LAST_FRAME) {
        if (filed) {
            M_FilePrint();
        }
        m_Print.shutter = PHOTO_PRINT_SHUTTER_CLOSED;
        Anm_SetPhotoHold(false);
    }
    m_Private.frame++;
    // The HUD's text stays out of the frame that the photo is captured.
    Ascii_HideLateStrings(m_Private.frame == M_SHOW_FRAME);
}

// Starts the breakdown's sprites that follow Aya fading to alpha over 16
// frames.
static void M_FadeBreakdown(const uint8_t alpha)
{
    for (int32_t i = 0; i < M_BREAKDOWN_SPRITES; i++) {
        ANM_VM *const vm = &m_Private.breakdown[i];
        if (vm->int_vars[M_VAR_FOLLOWS] == 0) {
            continue;
        }
        FrameTimer_Set(&vm->interp_time[ANM_INTERP_ALPHA], 0);
        FrameTimer_Set(&vm->interp_end[ANM_INTERP_ALPHA], M_FADE_FRAMES);
        vm->interp_mode[ANM_INTERP_ALPHA] = ANM_EASE_LINEAR;
        const uint32_t from = vm->color & 0xff000000u;
        vm->color_start = (vm->color_start & 0x00ffffffu) | from;
        const uint32_t to = (uint32_t)alpha << 24;
        vm->color_goal = (vm->color_goal & 0x00ffffffu) | to;
    }
}

// Dims the breakdown while Aya is above its end, on its side.
static void M_FollowAya(void)
{
    const VEC3 end = m_Private.breakdown_end;
    const VEC3 aya = g_Player->pos;
    const bool left = end.x < M_SIDE_X && aya.x < 0.0f;
    const bool right = end.x >= M_SIDE_X && aya.x >= 0.0f;
    const bool under = end.y + M_PASS_MARGIN > aya.y && (left || right);
    if (under == m_Private.aya_under_breakdown) {
        return;
    }
    m_Private.aya_under_breakdown = under;
    M_FadeBreakdown(under ? M_DIMMED_ALPHA : M_OPAQUE_ALPHA);
}

static CHAIN_STATUS M_Update(void *const arg)
{
    for (int32_t i = 0; i < M_SLOT_COUNT; i++) {
        for (int32_t j = 0; j < M_POPUP_DIGITS; j++) {
            Anm_Step(&m_Private.slots[i].popup[j]);
        }
    }
    if (m_Private.stars[0] == 0) {
        for (int32_t i = 0; i < m_Private.album_size; i++) {
            const float y = M_ALBUM_STAR_Y - M_AlbumRowY(i);
            const VEC3 pos = { M_AlbumX(i), y, 0.0f };
            const int32_t script = M_SCRIPT_EMPTY_STAR;
            const int32_t file = PHOTO_PRINT_FRONT_SLOT;
            m_Private.stars[i] = Anm_SpawnAt(file, script, pos);
        }
    }
    if (m_Print.shutter != PHOTO_PRINT_SHUTTER_CLOSED) {
        M_StepShutter();
    }
    M_FollowAya();
    for (int32_t i = 0; i < M_BREAKDOWN_SPRITES; i++) {
        Anm_Step(&m_Private.breakdown[i]);
    }
    return CHAIN_CONTINUE;
}

// Draws the breakdown, then the score popups, the best photo's tinted.
static CHAIN_STATUS M_Draw(void *const arg)
{
    Render_SelectFlat(RENDER_STAGE_SCREEN);
    for (int32_t i = 0; i < M_BREAKDOWN_SPRITES; i++) {
        Anm_DrawSprite(&m_Private.breakdown[i], Render_GetDraw());
    }
    int32_t best = 0;
    int32_t best_score = 0;
    for (int32_t i = 0; i < M_SLOT_COUNT; i++) {
        if (best_score < m_Private.slots[i].photo.score) {
            best_score = m_Private.slots[i].photo.score;
            best = i;
        }
    }
    const SCORE_RECORD *const record =
        Progress_GetRecord(g_Session->level, g_Session->scene);
    for (int32_t i = 0; i < M_SLOT_COUNT; i++) {
        M_SLOT *const slot = &m_Private.slots[i];
        uint32_t color = M_POPUP_COLOR;
        if (i == best) {
            const bool record_beaten =
                slot->photo.score >= record->best_shot.score;
            color = record_beaten ? M_POPUP_RECORD_COLOR : M_POPUP_BEST_COLOR;
        }
        for (int32_t j = 0; j < M_POPUP_DIGITS; j++) {
            slot->popup[j].color = color;
            Anm_DrawSprite(&slot->popup[j], Render_GetDraw());
        }
    }
    return CHAIN_CONTINUE;
}

RESULT PhotoPrint_Register(void)
{
    memset(&m_Print, 0, sizeof(m_Print));
    memset(&m_Private, 0, sizeof(m_Private));
    for (int32_t i = 0; i < M_SLOT_COUNT; i++) {
        for (int32_t j = 0; j < M_POPUP_DIGITS; j++) {
            Anm_InitVm(&m_Private.slots[i].popup[j]);
        }
    }
    for (int32_t i = 0; i < M_BREAKDOWN_SPRITES; i++) {
        Anm_InitVm(&m_Private.breakdown[i]);
    }
    Chain_InitElem(&m_CalcElem, M_Update, nullptr);
    MUST(Chain_AddCalc(&m_CalcElem, M_CALC_PRIORITY));
    Chain_InitElem(&m_DrawElem, M_Draw, nullptr);
    return Chain_AddDraw(&m_DrawElem, M_DRAW_PRIORITY);
}

void PhotoPrint_Remove(void)
{
    Chain_Remove(&m_CalcElem);
    Chain_Remove(&m_DrawElem);
    for (int32_t i = 0; i < M_SLOT_COUNT; i++) {
        Anm_Remove(&m_Private.prints[i]);
        Anm_Remove(&m_Private.stars[i]);
    }
    Anm_SetPhotoHold(false);
    Anm_SetPhotoCapturing(false);
    Ascii_HideLateStrings(false);
    memset(&m_Print, 0, sizeof(m_Print));
    memset(&m_Private, 0, sizeof(m_Private));
}

void PhotoPrint_SetAlbumSize(const int32_t photos)
{
    m_Private.album_size =
        photos < PHOTO_PRINT_UNNUMBERED ? photos : PHOTO_PRINT_UNNUMBERED;
}

void PhotoPrint_StepAlbum(void)
{
    for (int32_t i = 0; i < m_Private.album_size; i++) {
        ANM_VM *const vm = Anm_Find(m_Private.prints[i]);
        if (vm != nullptr) {
            Anm_Step(vm);
        }
    }
}

void PhotoPrint_Show(
    const int32_t slot, const VEC3 center, const int32_t width,
    const int32_t height, const PHOTO_SCORE *const photo)
{
    if (m_Print.shutter != PHOTO_PRINT_SHUTTER_CLOSED) {
        return;
    }
    m_Print.shutter = PHOTO_PRINT_SHUTTER_OPEN;
    m_Private.frame = 0;
    m_Private.blank = width <= 0;
    m_Private.photo = *photo;
    m_Private.slot = slot;
    m_Private.center = center;
    m_Private.width = width;
    m_Private.height = height;
    Anm_SetPhotoHold(true);
    Anm_SetPhotoCapturing(true);

    // The breakdown shows on the side away from Aya.
    const VEC3 aya = g_Player->pos;
    const bool top_left = aya.y < M_FIELD_HALF_HEIGHT && aya.x < 0.0f;
    const float x = top_left ? M_BREAKDOWN_RIGHT_X : M_BREAKDOWN_LEFT_X;
    M_SLOT *const entry = &m_Private.slots[slot];
    entry->photo = *photo;
    if (slot != PHOTO_PRINT_UNNUMBERED) {
        const float y = M_ALBUM_PRINT_Y - M_AlbumRowY(slot);
        M_ShowPopup(entry, photo->score, (VEC3) { M_AlbumX(slot), y, 0.0f });
    }
    M_ShowBreakdown(photo, (VEC3) { x, M_BREAKDOWN_Y, 0.0f });
}

bool PhotoPrint_IsCaptureFrame(void)
{
    return m_Print.shutter != PHOTO_PRINT_SHUTTER_CLOSED
        && m_Private.frame == M_SHOW_FRAME;
}

int32_t PhotoPrint_GetScore(const int32_t slot)
{
    ASSERT(slot >= 0 && slot < M_SLOT_COUNT);
    return m_Private.slots[slot].photo.score;
}

int32_t PhotoPrint_FindBestShot(void)
{
    int32_t best = PHOTO_PRINT_NO_SLOT;
    int32_t best_score = PHOTO_PRINT_NO_SLOT;
    for (int32_t i = 0; i < M_SLOT_COUNT; i++) {
        if (m_Private.slots[i].photo.score > best_score) {
            best_score = m_Private.slots[i].photo.score;
            best = i;
        }
    }
    return best;
}

void PhotoPrint_Pulse(const int32_t slot, const bool on)
{
    ASSERT(slot >= 0 && slot < M_SLOT_COUNT);
    const int16_t interrupt = on ? M_PRINT_PULSE : M_PRINT_PULSE_END;
    Anm_Interrupt(m_Private.prints[slot], interrupt);
}

// Copies the print of slot from its texture, width by height pixels from
// the top left, into a buffer from Mem_Alloc, in the best shot's format.
static uint8_t *M_CopyPixels(const int32_t slot, BEST_SHOT *const shot)
{
    const IMAGE *const image = Anm_GetTextureImage(M_Texture(slot));
    const IMAGE_DEPTH depth = Anm_GetTextureDepth(M_Texture(slot));
    const bool wide = depth == IMAGE_DEPTH_RGBA8 || depth == IMAGE_DEPTH_RGB8;
    shot->bytes_per_pixel = wide ? M_BGR24_BYTES : M_A4R4G4B4_BYTES;
    const size_t size =
        (size_t)shot->width * shot->height * shot->bytes_per_pixel;
    if (size == 0 || image == nullptr || shot->width > image->width
        || shot->height > image->height) {
        return nullptr;
    }
    uint8_t *const pixels = Mem_Alloc(size);
    uint8_t *out = pixels;
    for (int32_t y = 0; y < shot->height; y++) {
        const uint8_t *in = image->pixels + (size_t)y * image->width * 4;
        for (int32_t x = 0; x < shot->width; x++, in += 4) {
            if (wide) {
                out[0] = in[2];
                out[1] = in[1];
                out[2] = in[0];
            } else {
                // The alpha is saved opaque.
                out[0] = (uint8_t)((in[1] & 0xf0) | in[2] >> 4);
                out[1] = (uint8_t)(0xf0 | in[0] >> 4);
            }
            out += shot->bytes_per_pixel;
        }
    }
    return pixels;
}

void PhotoPrint_SaveBestShot(const int32_t slot)
{
    ASSERT(slot >= 0 && slot < M_SLOT_COUNT);
    const M_SLOT *const entry = &m_Private.slots[slot];
    BEST_SHOT shot = {
        .format = BEST_SHOT_FORMAT_COMMENT_PIXELS,
        .level = (uint16_t)(g_Session->level + 1),
        .scene = (uint16_t)(g_Session->scene + 1),
        .version = M_BEST_SHOT_VERSION,
        .width = (uint16_t)entry->width,
        .height = (uint16_t)entry->height,
        .score = entry->photo.score,
        .slowdown = M_SLOW_RATE,
    };
    memcpy(shot.comment, entry->comment, sizeof(shot.comment));
    shot.pixels = M_CopyPixels(slot, &shot);
    if (shot.pixels == nullptr) {
        shot.width = 0;
        shot.height = 0;
    }
    Saves_PutBestShot(&shot);
    const PHOTO_SCORE *const photo = &entry->photo;
    const SCORE_BEST_SHOT score = {
        .score = photo->score,
        .base_score = photo->base,
        .bullet_count = photo->bullets,
        .nearby_count = photo->nearby,
        .nearby_bonus = photo->nearby_bonus,
        .distance_rate = photo->distance_rate,
        .boss_rate = photo->boss_rate,
        .flags = photo->flags,
    };
    Progress_RecordBestShot(&shot, &score, entry->time);
    Mem_Free(shot.pixels);
}

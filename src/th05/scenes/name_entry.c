#include "th05/scenes/name_entry.h"

#include "th05/assets/state.h"
#include "th05/audio.h"
#include "th05/display/draw.h"
#include "th05/display/fade.h"
#include "th05/display/text.h"
#include "th05/display/video.h"
#include "th05/high_scores.h"
#include "th05/input.h"
#include "th05/session.h"
#include "th05/wait.h"

#include "core/base/assert.h"
#include "pc98/zun/math16.h"
#include "pc98/zun/palette.h"
#include "pc98/zun/random.h"

#include <string.h>

typedef enum {
    NAME_ENTRY_START,
    NAME_ENTRY_FADE_IN,
    NAME_ENTRY_EDIT,
    // A chosen glyph waits for the previous ball at its name position.
    NAME_ENTRY_SPAWN_WAIT,
    // Every ball flies straight home before the save.
    NAME_ENTRY_COMMIT,
    // input_wait_for_change(0) without an entry: the spin while a key is
    // held, then the sense after each VSync edge.
    NAME_ENTRY_RELEASE,
    NAME_ENTRY_PRESS,
    NAME_ENTRY_FADE_OUT,
    NAME_ENTRY_COMPLETE,
} NAME_ENTRY_PHASE;

typedef enum {
    BALL_FREE,
    BALL_CLOUD,
    // Writes the glyph into the name on arrival.
    BALL_FLOAT,
    BALL_SPLASH,
    BALL_DONE,
    BALL_REMOVE,
} BALL_PHASE;

// A glyph on its way to the name, in Q12.4 screen coordinates.
typedef struct {
    BALL_PHASE phase;
    uint8_t glyph;
    MATH16_VECTOR position;
    MATH16_VECTOR previous;
    MATH16_VECTOR target;
    uint8_t angle;
    uint8_t speed;
    uint16_t frame;
} BALL;

#define M_COLUMNS 17
#define M_SPACE 0xcd
#define M_EMPTY 2
#define M_LEFT 0xce
#define M_RIGHT 0xcf
#define M_END 0xd5
#define M_CLOUD_SIZE 32
#define M_BALL_SIZE 16
// Cels of MAINE's one super pattern list: SCNUM's twenty digits, then
// SCTM0's four clouds and four splashes, then SCTM1's four balls.
#define M_CLOUD_CEL 20
#define M_SPLASH_CEL 24
#define M_BALL_CEL 28

static const uint8_t m_Alphabet[3 * M_COLUMNS] = {
    0xaa, 0xab, 0xac, 0xad, 0xae, 0xaf, 0xb0, 0xb1, 0xb2, 0xb3, 0xb4,
    0xb5, 0xb6, 0xb7, 0xb8, 0xb9, 0xba, 0xbb, 0xbc, 0xbd, 0xbe, 0xbf,
    0xc0, 0xc1, 0xc2, 0xc3, 0xc4, 0xc5, 0x03, 0x06, 0x07, 0x08, 0x0c,
    0x0f, 0xa0, 0xa1, 0xa2, 0xa3, 0xa4, 0xa5, 0xa6, 0xa7, 0xa8, 0xa9,
    0xe6, 0xe7, 0xe8, 0xce, 0xcf, 0xcd, 0xd5,
};

static const CLIP m_Screen = { 0, 0, VIDEO_WIDTH - 1, VIDEO_HEIGHT - 1 };

static struct {
    const NAME_ENTRY_ASSETS *assets;
    const TEXT_GLYPH *gaiji;
    WAIT wait;
    FADE fade;
    NAME_ENTRY_PHASE phase;
    // The key wait's VSync edge, and the current host frame's.
    VSYNC_WAIT edge;
    VSYNC_WAIT frame_edge;
    INPUT_SAMPLE frame_sample;
    INPUT_SAMPLE previous_sample;
    BALL balls[HIGH_SCORE_NAME_LENGTH];
    uint16_t input_lock;
    // The keys of the press whose glyph waits in NAME_ENTRY_SPAWN_WAIT.
    uint16_t pending_keys;
    int16_t column;
    int16_t row;
    uint8_t name_cursor;
    uint8_t place;
    uint8_t rank;
    uint8_t repeat;
    // The page the next flip shows.
    uint8_t page;
    bool flip;
    // The commit's frame with every ball home has run.
    bool committed;
    bool failed;
} m_NameEntry;

// Finds the top left of a place's name in a character's quarter of the
// screen; the first place has 8 more pixels below it.
static void M_Origin(
    const CHARACTER character, const uint8_t place, int16_t *const x,
    int16_t *const y)
{
    const bool right =
        character == CHARACTER_MARISA || character == CHARACTER_YUUKA;
    const bool lower =
        character == CHARACTER_MIMA || character == CHARACTER_YUUKA;
    const int16_t top = lower ? 224 : 88;
    *x = right ? 328 : 8;
    *y = place == 0 ? top : (int16_t)(place * 16 + top + 8);
}

static void M_Numeral(const int16_t left, const int16_t top, const int pattern)
{
    const BFNT *const numerals = &m_NameEntry.assets->numerals;
    if ((uint16_t)pattern < numerals->count) {
        Draw_Pattern(numerals, (uint16_t)pattern, left, top);
    }
}

static RESULT M_Place(const CHARACTER character, const uint8_t place)
{
    const HIGH_SCORE_LIST *const list = &g_HighScores->first;
    const bool selected =
        character == g_Session->character && place == m_NameEntry.place;
    int16_t x = 0;
    int16_t y = 0;
    M_Origin(character, place, &x, &y);
    const int bank = selected ? 10 : 0;
    const int high = (int)list->scores[place][7] - HIGH_SCORE_GAIJI_ZERO;
    int16_t digit_x = (int16_t)(x + 166);
    if (high >= 10) {
        M_Numeral((int16_t)(digit_x - 32), y, high / 10 + bank);
    }
    M_Numeral((int16_t)(digit_x - 16), y, high % 10 + bank);
    for (int digit = 6; digit >= 0; digit--, digit_x += 16) {
        const int value = (int)list->scores[place][digit] + bank;
        M_Numeral(digit_x, y, value - HIGH_SCORE_GAIJI_ZERO);
    }
    const uint8_t stage = list->stages[place];
    const uint8_t stage_color = selected ? 7 : 2;
    const int16_t stage_x = (int16_t)(x + 286);
    Draw_GaijiString(
        m_NameEntry.gaiji, (int16_t)(stage_x + 2), (int16_t)(y + 2), 16, &stage,
        1, 14);
    Draw_GaijiString(m_NameEntry.gaiji, stage_x, y, 16, &stage, 1, stage_color);
    if (selected) {
        return OK;
    }
    uint8_t name[HIGH_SCORE_LIST_BYTES];
    size_t length = 0;
    MUST(Saves_GetName(list, place, name, &length));
    Draw_GaijiString(
        m_NameEntry.gaiji, (int16_t)(x + 2), (int16_t)(y + 2), 16, name, length,
        14);
    Draw_GaijiString(m_NameEntry.gaiji, x, y, 16, name, length, 2);
    return OK;
}

static RESULT M_Table(const CHARACTER character)
{
    for (uint8_t place = 0; place < HIGH_SCORE_LIST_SIZE; place++) {
        MUST(M_Place(character, place));
    }
    return OK;
}

// Restores the edited name's field from the snapshot and draws the name,
// the cursor's glyph and the frame around the row.
static RESULT M_Name(void)
{
    const HIGH_SCORE_LIST *const list = &g_HighScores->first;
    const uint8_t place = m_NameEntry.place;
    int16_t x = 0;
    int16_t y = 0;
    M_Origin(g_Session->character, place, &x, &y);
    Video_RestoreRect16(x, y, 130, 18);
    uint8_t name[HIGH_SCORE_LIST_BYTES];
    size_t length = 0;
    MUST(Saves_GetName(list, place, name, &length));
    Draw_GaijiString(
        m_NameEntry.gaiji, (int16_t)(x + 2), (int16_t)(y + 2), 16, name, length,
        14);
    Draw_GaijiString(m_NameEntry.gaiji, x, y, 16, name, length, 6);
    const int16_t cursor = (int16_t)(x + m_NameEntry.name_cursor * 16);
    const uint8_t glyph = list->names[place][m_NameEntry.name_cursor];
    Draw_GaijiString(m_NameEntry.gaiji, cursor, y, 16, &glyph, 1, 7);
    const int16_t right = (int16_t)(x + 306);
    const int16_t top = (int16_t)(y - 1);
    const int16_t bottom = (int16_t)(y + 16);
    Draw_BoxFill(
        &m_Screen, cursor, (int16_t)(y + 15), (int16_t)(cursor + 16),
        (int16_t)(y + 15), 7);
    Draw_BoxFill(&m_Screen, (int16_t)(x - 2), top, (int16_t)(x - 2), bottom, 7);
    Draw_BoxFill(&m_Screen, right, top, right, bottom, 7);
    Draw_BoxFill(&m_Screen, (int16_t)(x - 2), top, right, top, 7);
    Draw_BoxFill(&m_Screen, (int16_t)(x - 2), bottom, right, bottom, 7);
    return OK;
}

static void M_Cel(const int16_t left, const int16_t top, const int cel)
{
    const NAME_ENTRY_ASSETS *const assets = m_NameEntry.assets;
    if (cel >= M_BALL_CEL) {
        Draw_ClippedPattern(
            &assets->balls, (uint16_t)(cel - M_BALL_CEL), left, top);
    } else {
        Draw_ClippedPattern(
            &assets->clouds, (uint16_t)(cel - M_CLOUD_CEL), left, top);
    }
}

// Turns a floating ball toward its target: straight onto it within 2
// units, by 1 within 16 while speeding up, else by a sixteenth of the
// difference while slowing down.
static void M_Steer(BALL *const ball)
{
    const int16_t dy = (int16_t)(ball->target.y - ball->position.y);
    const int16_t dx = (int16_t)(ball->target.x - ball->position.x);
    const uint8_t target = Math16_AngleAbs32(dy, dx);
    const uint8_t delta = (uint8_t)(ball->angle - target);
    const bool left = delta >= 0x80;
    const uint8_t distance = left ? (uint8_t)-delta : delta;
    const uint8_t turn = distance < 0x10 ? 1 : (uint8_t)(distance / 16);
    if (distance <= 2) {
        ball->angle = target;
    } else if (left) {
        ball->angle = (uint8_t)(ball->angle + turn);
    } else {
        ball->angle = (uint8_t)(ball->angle - turn);
    }
    if (distance < 0x10) {
        if (ball->speed < 8 * 16) {
            ball->speed += 2;
        }
    } else if (ball->speed > 8) {
        ball->speed -= 2;
    }
}

// Moves a floating ball, bouncing off the screen edges, and returns its
// cel's top left.
static void M_Float(
    BALL *const ball, const uint8_t index, int16_t *const left,
    int16_t *const top)
{
    ball->previous = ball->position;
    const MATH16_VECTOR velocity = Math16_ToVector(ball->speed, ball->angle);
    ball->position.x = (int16_t)(ball->position.x + velocity.x);
    ball->position.y = (int16_t)(ball->position.y + velocity.y);
    *left = (int16_t)(ball->position.x / 16 - M_BALL_SIZE / 2);
    *top = (int16_t)(ball->position.y / 16 - M_BALL_SIZE / 2);
    if (*left < 0) {
        *left = 0;
        ball->angle = (uint8_t)(0x80 - ball->angle);
        ball->position.x = M_BALL_SIZE / 2 * 16;
    } else if (*left >= VIDEO_WIDTH - M_BALL_SIZE) {
        *left = VIDEO_WIDTH - M_BALL_SIZE;
        ball->angle = (uint8_t)(0x80 - ball->angle);
        ball->position.x = (VIDEO_WIDTH - M_BALL_SIZE / 2) * 16;
    }
    if (*top < 0) {
        *top = 0;
        ball->angle = (uint8_t)-ball->angle;
        ball->position.y = M_BALL_SIZE / 2 * 16;
    } else if (*top >= VIDEO_HEIGHT - M_BALL_SIZE) {
        *top = VIDEO_HEIGHT - M_BALL_SIZE;
        ball->angle = (uint8_t)-ball->angle;
        ball->position.y = (VIDEO_HEIGHT - M_BALL_SIZE / 2) * 16;
    }
    M_Steer(ball);
    const uint16_t near_x =
        (uint16_t)(ball->position.x - ball->target.x + 4 * 16);
    const uint16_t near_y =
        (uint16_t)(ball->position.y - ball->target.y + 4 * 16);
    if (near_x < 8 * 16 && near_y < 8 * 16) {
        ball->phase = BALL_SPLASH;
        ball->frame = 0;
        const uint8_t place = m_NameEntry.place;
        HighScores_Edit()->first.names[place][index] = ball->glyph;
    }
}

// Erases every ball from the snapshot, redraws the name, then moves and
// draws the balls.
static RESULT M_Balls(void)
{
    for (size_t i = 0; i < HIGH_SCORE_NAME_LENGTH; i++) {
        BALL *const ball = &m_NameEntry.balls[i];
        if (ball->phase == BALL_FREE) {
            continue;
        }
        if (ball->phase == BALL_DONE) {
            ball->phase = BALL_FREE;
        }
        if (ball->previous.x < 0) {
            ball->previous.x = 0;
        }
        if (ball->previous.y < 0) {
            ball->previous.y = 0;
        }
        Video_RestoreRect16(
            (int16_t)(ball->previous.x / 16 - M_CLOUD_SIZE / 2),
            (int16_t)(ball->previous.y / 16 - M_CLOUD_SIZE / 2), M_CLOUD_SIZE,
            M_CLOUD_SIZE);
    }
    MUST(M_Name());
    for (uint8_t i = 0; i < HIGH_SCORE_NAME_LENGTH; i++) {
        BALL *const ball = &m_NameEntry.balls[i];
        int16_t left = 0;
        int16_t top = 0;
        int cel = 0;
        switch (ball->phase) {
        case BALL_FREE:
        case BALL_DONE:
            continue;
        case BALL_REMOVE:
            ball->phase = BALL_DONE;
            continue;
        case BALL_CLOUD:
            ball->previous = ball->position;
            cel = (ball->frame >> 1) + M_CLOUD_CEL;
            if (cel < M_SPLASH_CEL) {
                left = (int16_t)(ball->position.x / 16 - M_CLOUD_SIZE / 2);
                top = (int16_t)(ball->position.y / 16 - M_CLOUD_SIZE / 2);
                break;
            }
            // The ball starts moving on this frame, keeping its count.
            ball->phase = BALL_FLOAT;
            [[fallthrough]];
        case BALL_FLOAT:
            M_Float(ball, i, &left, &top);
            cel = ((ball->frame >> 2) & 3) + M_BALL_CEL;
            break;
        case BALL_SPLASH:
            cel = (ball->frame >> 2) + M_SPLASH_CEL;
            if (cel >= M_SPLASH_CEL + 4) {
                ball->phase = BALL_DONE;
                continue;
            }
            ball->previous = ball->target;
            left = (int16_t)(ball->target.x / 16 - M_CLOUD_SIZE / 2);
            top = (int16_t)(ball->target.y / 16 - M_CLOUD_SIZE / 2);
            break;
        }
        ball->frame++;
        M_Cel(left, top, cel);
    }
    return OK;
}

// Ends a frame: updates the effects and the balls, then waits a frame
// before the pages flip.
static RESULT M_Frame(void)
{
    Audio_UpdateEffects();
    MUST(M_Balls());
    Wait_Delay(&m_NameEntry.wait, 1);
    m_NameEntry.flip = true;
    return OK;
}

static void M_Flip(void)
{
    Video_AccessPage(m_NameEntry.page);
    m_NameEntry.page ^= 1;
    Video_ShowPage(m_NameEntry.page);
}

static void M_Alphabet(const uint16_t attribute)
{
    const int16_t column = m_NameEntry.column;
    const int16_t row = m_NameEntry.row;
    Text_PutGaiji(
        (uint16_t)(column * 2 + 23), (uint16_t)(row + 21),
        m_Alphabet[row * M_COLUMNS + column], attribute);
}

// Sends the ball at a name position away, as do Backspace and the left
// arrow for the cursor's ball and the one before it.
static void M_Remove(const uint8_t index)
{
    if (m_NameEntry.balls[index].phase != BALL_FREE) {
        m_NameEntry.balls[index].phase = BALL_REMOVE;
    }
}

static void M_Back(void)
{
    const uint8_t place = m_NameEntry.place;
    HighScores_Edit()->first.names[place][m_NameEntry.name_cursor] = M_EMPTY;
    M_Remove(m_NameEntry.name_cursor);
    if (m_NameEntry.name_cursor > 0) {
        m_NameEntry.name_cursor--;
    }
    M_Remove(m_NameEntry.name_cursor);
    Audio_PlayEffect(AUDIO_EFFECT_HIT);
}

// Starts the chosen glyph's ball as a cloud over its key, aimed at random,
// once the previous ball at the cursor is gone.
static void M_Spawn(void)
{
    BALL *const ball = &m_NameEntry.balls[m_NameEntry.name_cursor];
    const int16_t column = m_NameEntry.column;
    const int16_t row = m_NameEntry.row;
    ball->phase = BALL_CLOUD;
    ball->frame = 0;
    ball->glyph = m_Alphabet[row * M_COLUMNS + column];
    if (ball->glyph == M_SPACE) {
        ball->glyph = M_EMPTY;
    }
    ball->position.x = (int16_t)((column * 2 + 23) * 16 * 8 + 8 * 16);
    ball->position.y = (int16_t)((row + 21) * 16 * 16 + 8 * 16);
    ball->angle = (uint8_t)Random_U15();
    ball->speed = (uint8_t)(Random_U15() % (4 * 16) + 4 * 16);
    int16_t x = 0;
    int16_t y = 0;
    M_Origin(g_Session->character, m_NameEntry.place, &x, &y);
    const int16_t cursor = m_NameEntry.name_cursor;
    ball->target.x = (int16_t)(x * 16 + cursor * 16 * 16 + 8 * 16);
    ball->target.y = (int16_t)(y * 16 + 8 * 16);
}

// Moves the cursor after a glyph; the last position jumps the keyboard
// cursor to End.
static void M_AfterSpawn(void)
{
    if (m_NameEntry.name_cursor == HIGH_SCORE_NAME_LENGTH - 1) {
        M_Alphabet(TEXT_WHITE);
        m_NameEntry.column = M_COLUMNS - 1;
        m_NameEntry.row = 2;
        M_Alphabet(TEXT_GREEN | TEXT_REVERSE);
    }
    if (m_NameEntry.name_cursor < HIGH_SCORE_NAME_LENGTH - 1) {
        m_NameEntry.name_cursor++;
    }
}

// Sends every ball still on its way straight home at speed 6.
static void M_Commit(void)
{
    Audio_PlayEffect(AUDIO_EFFECT_ITEM);
    for (size_t i = 0; i < HIGH_SCORE_NAME_LENGTH; i++) {
        BALL *const ball = &m_NameEntry.balls[i];
        if (ball->phase == BALL_CLOUD) {
            ball->phase = BALL_FLOAT;
        }
        if (ball->phase == BALL_FLOAT) {
            const int16_t dy = (int16_t)(ball->target.y - ball->position.y);
            const int16_t dx = (int16_t)(ball->target.x - ball->position.x);
            ball->angle = Math16_AngleAbs32(dy, dx);
            ball->speed = 6 * 16;
        }
    }
    m_NameEntry.committed = false;
    m_NameEntry.phase = NAME_ENTRY_COMMIT;
}

// Handles Bomb and Cancel after a press, then latches its keys.
static void M_Finish(const uint16_t keys)
{
    if ((keys & GAME_KEY_BOMB) != 0) {
        M_Back();
    }
    if ((keys & GAME_KEY_CANCEL) != 0) {
        M_Commit();
        return;
    }
    m_NameEntry.input_lock = keys;
}

static void M_Move(const uint16_t keys)
{
    M_Alphabet(TEXT_WHITE);
    if ((keys & GAME_KEY_UP) != 0) {
        m_NameEntry.row--;
    }
    if ((keys & GAME_KEY_DOWN) != 0) {
        m_NameEntry.row++;
    }
    if ((keys & GAME_KEY_LEFT) != 0) {
        m_NameEntry.column--;
    }
    if ((keys & GAME_KEY_RIGHT) != 0) {
        m_NameEntry.column++;
    }
    if (m_NameEntry.row < 0) {
        m_NameEntry.row = 2;
    } else if (m_NameEntry.row > 2) {
        m_NameEntry.row = 0;
    }
    if (m_NameEntry.column < 0) {
        m_NameEntry.column = M_COLUMNS - 1;
    } else if (m_NameEntry.column > M_COLUMNS - 1) {
        m_NameEntry.column = 0;
    }
    M_Alphabet(TEXT_GREEN | TEXT_REVERSE);
    Audio_PlayEffect(AUDIO_EFFECT_SHOT);
}

// Handles a press of Shot or OK on the keyboard; returns false when the
// press ends the edit or waits for a ball.
static bool M_Choose(const uint16_t keys)
{
    const int16_t index = m_NameEntry.row * M_COLUMNS + m_NameEntry.column;
    const uint8_t glyph = m_Alphabet[index];
    if (glyph == M_LEFT) {
        M_Back();
    } else if (glyph == M_RIGHT) {
        Audio_PlayEffect(AUDIO_EFFECT_ITEM);
        if (m_NameEntry.name_cursor < HIGH_SCORE_NAME_LENGTH - 1) {
            m_NameEntry.name_cursor++;
        }
    } else if (glyph == M_END) {
        M_Commit();
        return false;
    } else {
        Audio_PlayEffect(AUDIO_EFFECT_ITEM);
        BALL *const ball = &m_NameEntry.balls[m_NameEntry.name_cursor];
        if (ball->phase != BALL_FREE) {
            ball->phase = BALL_REMOVE;
            m_NameEntry.pending_keys = keys;
            m_NameEntry.phase = NAME_ENTRY_SPAWN_WAIT;
            return false;
        }
        M_Spawn();
        M_AfterSpawn();
    }
    return true;
}

static RESULT M_Edit(const INPUT_SAMPLE *const sample)
{
    Input_Accumulate(sample);
    const uint16_t keys = g_Input->actions;
    if (m_NameEntry.input_lock == 0) {
        if ((keys & 15) != 0) {
            M_Move(keys);
        }
        const bool choose = (keys & (GAME_KEY_SHOT | GAME_KEY_OK)) != 0;
        if (!choose || M_Choose(keys)) {
            M_Finish(keys);
        }
        if (m_NameEntry.phase == NAME_ENTRY_COMMIT) {
            return OK;
        }
    } else if (keys == m_NameEntry.input_lock) {
        m_NameEntry.repeat++;
        if (m_NameEntry.repeat > 30 && (m_NameEntry.repeat & 1) == 0) {
            m_NameEntry.input_lock = 0;
        }
    } else {
        if (keys == 0) {
            m_NameEntry.input_lock = 0;
        }
        m_NameEntry.repeat = 0;
    }
    Input_KeepSample(sample);
    return M_Frame();
}

static RESULT M_SpawnWait(void)
{
    if (m_NameEntry.balls[m_NameEntry.name_cursor].phase != BALL_FREE) {
        return M_Frame();
    }
    M_Spawn();
    M_AfterSpawn();
    m_NameEntry.phase = NAME_ENTRY_EDIT;
    M_Finish(m_NameEntry.pending_keys);
    if (m_NameEntry.phase == NAME_ENTRY_COMMIT) {
        return OK;
    }
    return M_Frame();
}

// Clears the text and fades out.
static void M_Release(void)
{
    Text_Clear(0);
    Fade_Begin(&m_NameEntry.fade, PALETTE_FADE_TO_BLACK, 1);
    m_NameEntry.phase = NAME_ENTRY_FADE_OUT;
}

// Counts the balls before each frame and ends after a frame that began
// with none.
static RESULT M_CommitStep(void)
{
    if (m_NameEntry.committed) {
        HighScores_QueueSave();
        M_Release();
        return OK;
    }
    bool pending = false;
    for (size_t i = 0; i < HIGH_SCORE_NAME_LENGTH; i++) {
        pending = pending || m_NameEntry.balls[i].phase != BALL_FREE;
    }
    m_NameEntry.committed = !pending;
    return M_Frame();
}

static RESULT M_Start(void)
{
    const SESSION *const session = g_Session;
    const NAME_ENTRY_ASSETS *const assets = m_NameEntry.assets;
    Video_AccessPage(0);
    Video_ShowPage(0);
    Palette_SetTone(0);
    Palette_Show();
    Video_AccessPage(1);
    Palette_Import(assets->background.palette);
    Palette_Show();
    Draw_Picture(&assets->background, 0, 0);
    Video_CopyPage(0);
    for (CHARACTER other = CHARACTER_REIMU; other < CHARACTER_COUNT; other++) {
        if (other != session->character) {
            HighScores_LoadList(other, m_NameEntry.rank);
            MUST(M_Table(other));
        }
    }
    HighScores_LoadList(session->character, m_NameEntry.rank);
    if (session->options.turbo || m_NameEntry.rank == HIGH_SCORE_RANK_EXTRA) {
        HIGH_SCORE_LIST *const list = &HighScores_Edit()->first;
        m_NameEntry.place = Saves_InsertHighScore(
            list, session->score, session->stage, session->end_sequence);
        MUST(M_Table(session->character));
    } else {
        MUST(M_Table(session->character));
        const FONTS_TEXT *const text = &assets->slow_notice;
        const bool fix = session->options.fix_bold_text;
        Draw_Text(text->glyphs, text->count, 124, 196, 9, 2, 16, fix);
        Draw_Text(text->glyphs, text->count, 120, 192, 2, 2, 16, fix);
    }
    if (session->end_sequence >= END_SEQUENCE_EXTRA && session->score[0] == 0) {
        HighScores_MarkClear();
    }
    Video_CopyPage(1);
    Video_Snap();
    Audio_StopSong();
    Audio_LoadSong(MUSIC_NAME);
    Audio_StartSong();
    Fade_Begin(&m_NameEntry.fade, PALETTE_FADE_FROM_BLACK, 2);
    m_NameEntry.phase = NAME_ENTRY_FADE_IN;
    return OK;
}

// Draws the name on both pages and the keyboard, then starts the edit.
static RESULT M_Open(const INPUT_SAMPLE *const sample)
{
    MUST(M_Name());
    Video_AccessPage(0);
    MUST(M_Name());
    Video_AccessPage(1);
    for (int16_t row = 0; row < 3; row++) {
        for (int16_t column = 0; column < M_COLUMNS; column++) {
            Text_PutGaiji(
                (uint16_t)(column * 2 + 23), (uint16_t)(row + 21),
                m_Alphabet[row * M_COLUMNS + column], TEXT_WHITE);
        }
    }
    M_Alphabet(TEXT_GREEN | TEXT_REVERSE);
    Input_KeepSample(sample);
    m_NameEntry.input_lock = 1;
    m_NameEntry.phase = NAME_ENTRY_EDIT;
    return OK;
}

// Notes each new host frame's sample and keeps the one before it.
static void M_TrackFrame(const INPUT_SAMPLE *const sample)
{
    if (sample->frame_microseconds
        == m_NameEntry.frame_sample.frame_microseconds) {
        return;
    }
    m_NameEntry.previous_sample = m_NameEntry.frame_sample;
    m_NameEntry.frame_sample = *sample;
    Wait_BeginEdge(&m_NameEntry.frame_edge);
}

// Steps input_wait_for_change(0), as the Game Over key wait does: spins
// while a key is held, then senses after each VSync edge until one is
// pressed. Neither restarts count1. The spin sees a frame's keys only once
// that frame's VSync came, and the previous frame's keys before. Reports
// whether a key was pressed.
static bool M_InputWait(const INPUT_SAMPLE *const sample)
{
    if (m_NameEntry.phase == NAME_ENTRY_RELEASE) {
        const bool synced = Wait_EdgeReady(&m_NameEntry.frame_edge);
        Input_KeepSample(synced ? sample : &m_NameEntry.previous_sample);
        if (g_Input->actions != 0) {
            return false;
        }
        m_NameEntry.phase = NAME_ENTRY_PRESS;
    } else {
        Input_KeepSample(sample);
        if (g_Input->actions != 0) {
            return true;
        }
    }
    Wait_BeginEdge(&m_NameEntry.edge);
    return false;
}

static RESULT M_Update(const INPUT_SAMPLE *const sample)
{
    while (true) {
        if (!Wait_Ready(&m_NameEntry.wait)) {
            return OK;
        }
        m_NameEntry.wait.kind = WAIT_READY;
        if (m_NameEntry.flip) {
            m_NameEntry.flip = false;
            M_Flip();
        }
        switch (m_NameEntry.phase) {
        case NAME_ENTRY_START:
            MUST(M_Start());
            break;
        case NAME_ENTRY_FADE_IN:
            if (!Fade_Update(&m_NameEntry.fade)) {
                return OK;
            }
            if (m_NameEntry.place == HIGH_SCORE_NO_ENTRY) {
                HighScores_QueueSave();
                m_NameEntry.phase = NAME_ENTRY_RELEASE;
            } else {
                MUST(M_Open(sample));
            }
            break;
        case NAME_ENTRY_EDIT:
            MUST(M_Edit(sample));
            if (m_NameEntry.phase == NAME_ENTRY_EDIT) {
                return OK;
            }
            break;
        case NAME_ENTRY_SPAWN_WAIT:
            MUST(M_SpawnWait());
            if (m_NameEntry.phase != NAME_ENTRY_COMMIT) {
                return OK;
            }
            break;
        case NAME_ENTRY_COMMIT:
            MUST(M_CommitStep());
            if (m_NameEntry.phase == NAME_ENTRY_COMMIT) {
                return OK;
            }
            break;
        case NAME_ENTRY_RELEASE:
        case NAME_ENTRY_PRESS:
            if (m_NameEntry.phase == NAME_ENTRY_PRESS
                && !Wait_EdgeReady(&m_NameEntry.edge)) {
                return OK;
            }
            if (!M_InputWait(sample)) {
                if (m_NameEntry.phase == NAME_ENTRY_RELEASE) {
                    return OK;
                }
                break;
            }
            M_Release();
            break;
        case NAME_ENTRY_FADE_OUT:
            if (!Fade_Update(&m_NameEntry.fade)) {
                return OK;
            }
            m_NameEntry.phase = NAME_ENTRY_COMPLETE;
            break;
        case NAME_ENTRY_COMPLETE:
            return OK;
        }
    }
}

static void M_SceneUpdate(void)
{
    ASSERT(m_NameEntry.assets != nullptr);
    if (m_NameEntry.failed) {
        return;
    }
    M_TrackFrame(g_InputSample);
    const RESULT result = M_Update(g_InputSample);
    m_NameEntry.failed = !Result_Log(result, LOG_LEVEL_ERROR);
    if (m_NameEntry.failed) {
        Scene_Notify(SCENE_EVENT_SHUTDOWN);
        return;
    }
    if (m_NameEntry.phase != NAME_ENTRY_COMPLETE) {
        return;
    }
    if (g_Session->end_sequence == END_SEQUENCE_SCORE) {
        Scene_Notify(SCENE_EVENT_OPEN_VERDICT);
    } else {
        Audio_FadeSong(4);
        Scene_Notify(SCENE_EVENT_DONE);
    }
}

static RESULT M_SceneBegin(const SCENE from)
{
    const SESSION *const session = g_Session;
    ASSERT(m_NameEntry.assets == nullptr);
    memset(&m_NameEntry, 0, sizeof(m_NameEntry));
    m_NameEntry.assets = &g_Assets->name_entry;
    m_NameEntry.gaiji = g_Assets->opening.gaiji;
    m_NameEntry.place = HIGH_SCORE_NO_ENTRY;
    m_NameEntry.rank = session->stage == STAGE_EXTRA
        ? HIGH_SCORE_RANK_EXTRA
        : (uint8_t)session->options.rank;
    m_NameEntry.frame_sample = *g_InputSample;
    m_NameEntry.previous_sample = *g_InputSample;
    Wait_BeginEdge(&m_NameEntry.frame_edge);
    M_SceneUpdate();
    return OK;
}

static void M_SceneEnd(const SCENE next)
{
    memset(&m_NameEntry, 0, sizeof(m_NameEntry));
}

const SCENE_STRATEGY g_SceneNameEntry = {
    .begin = M_SceneBegin,
    .update = M_SceneUpdate,
    .end = M_SceneEnd,
};

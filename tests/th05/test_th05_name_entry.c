#include "tests/test.h"
#include "tests/th05/fakes/program.h"
#include "tests/th05/fakes/scene.h"
#include "tests/th05/th05_session.h"
#include "th05/assets/loaders/name_entry.h"
#include "th05/audio.h"
#include "th05/display/text.h"
#include "th05/display/video.h"
#include "th05/high_scores.h"
#include "th05/input.h"
#include "th05/scenes/name_entry.h"
#include "th05/session.h"
#include "th05/wait.h"

#include "pc98/zun/palette.h"
#include "pc98/zun/random.h"

// A fake th05/high_scores.c: every list starts with five zero scores
// named 0xbb at stage 1, and saves and clear marks are counted.
static HIGH_SCORES m_Scores;

const HIGH_SCORES *const g_HighScores = &m_Scores;

static unsigned m_Saves;
static unsigned m_Clears;
static char m_Audio[16];
static size_t m_AudioCount;
static int8_t m_Fade;

bool HighScores_LoadList(const CHARACTER character, const uint8_t rank)
{
    HIGH_SCORE_LIST *const list = &m_Scores.first;
    memset(list, 0, sizeof(*list));
    for (uint8_t place = 0; place < HIGH_SCORE_LIST_SIZE; place++) {
        memset(list->names[place], 0xbb, HIGH_SCORE_NAME_LENGTH);
        memset(list->scores[place], HIGH_SCORE_GAIJI_ZERO, HIGH_SCORE_DIGITS);
        list->stages[place] = HIGH_SCORE_GAIJI_ZERO + 1;
    }
    return false;
}

HIGH_SCORES *HighScores_Edit(void)
{
    return &m_Scores;
}

void HighScores_QueueSave(void)
{
    m_Saves++;
}

void HighScores_MarkClear(void)
{
    m_Clears++;
}

static void M_Audio(const char event)
{
    CHECK(m_AudioCount + 1 < sizeof(m_Audio));
    m_Audio[m_AudioCount++] = event;
    m_Audio[m_AudioCount] = 0;
}

void Audio_StopSong(void)
{
    M_Audio('s');
}

void Audio_LoadSong(const MUSIC_ID song)
{
    CHECK_EQ_INT(song, MUSIC_NAME);
    M_Audio('n');
}

void Audio_StartSong(void)
{
    M_Audio('p');
}

void Audio_FadeSong(const int8_t speed)
{
    m_Fade = speed;
}

void Audio_PlayEffect(const AUDIO_EFFECT id)
{
}

void Audio_UpdateEffects(void)
{
}

static const TEXT_GLYPH m_Notice = { .rows = { 0x8000 }, .advance = 16 };

typedef struct {
    NAME_ENTRY_ASSETS assets;
    bool begun;
} FIXTURE;

static BFNT M_Bank(const int32_t size, const int32_t count, const uint8_t color)
{
    const BFNT bank = {
        .width = size,
        .height = size,
        .count = count,
        .bits_per_pixel = 4,
        .pixels = Mem_Alloc((size_t)(size * size * count)),
    };
    memset(bank.pixels, color, (size_t)(size * size * count));
    return bank;
}

static void M_Init(FIXTURE *const f, const bool turbo)
{
    memset(f, 0, sizeof(*f));
    m_Saves = m_Clears = 0;
    m_AudioCount = 0;
    m_Audio[0] = 0;
    m_Fade = 0;
    const SETTINGS settings = {
        .difficulty = 1,
        .lives = 3,
        .bombs = 2,
        .turbo = turbo,
    };
    Settings_Set(&settings);
    Session_Init();
    Session_BeginNormal(CHARACTER_REIMU);
    SESSION *const session = TestSession_Edit();
    memset(session->score, 0, sizeof(session->score));
    session->score[7] = 1;
    Session_PrepareScore();
    Random_Init(RANDOM_RING_END_CURSOR);
    Random_Reset();
    f->assets.background = (PI_IMAGE) {
        .width = VIDEO_WIDTH,
        .height = VIDEO_HEIGHT,
        .pixels = Mem_Alloc(VIDEO_VISIBLE_SIZE),
    };
    memset((void *)f->assets.background.pixels, 1, VIDEO_VISIBLE_SIZE);
    f->assets.numerals = M_Bank(16, 20, 3);
    f->assets.clouds = M_Bank(32, 8, 4);
    f->assets.balls = M_Bank(16, 4, 5);
    f->assets.slow_notice = (FONTS_TEXT) { &m_Notice, 1 };
    fake_Assets.name_entry = f->assets;
    for (unsigned glyph = 0; glyph < 256; glyph++) {
        fake_Assets.opening.gaiji[glyph] = m_Notice;
    }
    Video_Init(&g_HeapAllocator);
    Text_InitRam();
    Palette_Bind(Video_SetDac);
    Wait_BeginApplication();
    Wait_BeginProgram();
}

static void M_End(FIXTURE *const f)
{
    g_SceneNameEntry.end(SCENE_OPENING);
    Mem_Free((void *)f->assets.background.pixels);
    Mem_Free(f->assets.numerals.pixels);
    Mem_Free(f->assets.clouds.pixels);
    Mem_Free(f->assets.balls.pixels);
    Text_ShutdownRam();
    Video_Shutdown();
}

// Runs one step of the scene, then a vsync; returns whether it notified.
static bool M_Step(FIXTURE *const f, const INPUT_SAMPLE sample)
{
    fake_Scene = (FAKE_SCENE) {};
    Input_Store(&sample);
    if (f->begun) {
        g_SceneNameEntry.update();
    } else {
        f->begun = true;
        CHECK(Result_Ignore(g_SceneNameEntry.begin(SCENE_ENDING)));
    }
    Wait_VSync();
    CHECK(fake_Scene.notifies == 0 || fake_Scene.event != SCENE_EVENT_SHUTDOWN);
    return fake_Scene.notifies > 0;
}

// Presses keys, then releases them until the latch lets go.
static void M_Press(FIXTURE *const f, const INPUT_SAMPLE sample)
{
    CHECK(!M_Step(f, sample));
    CHECK(!M_Step(f, (INPUT_SAMPLE) {}));
    CHECK(!M_Step(f, (INPUT_SAMPLE) {}));
}

static void M_Editing(FIXTURE *const f)
{
    for (unsigned edge = 0; edge < 100; edge++) {
        CHECK(!M_Step(f, (INPUT_SAMPLE) {}));
        if (g_Text->attributes[21][23] == (TEXT_GREEN | TEXT_REVERSE)) {
            return;
        }
    }
    CHECK(false);
}

// Whether seven A balls and the last space ball wrote the new name.
static bool M_Arrived(void)
{
    const uint8_t *const name = g_HighScores->first.names[0];
    for (size_t i = 0; i + 1 < HIGH_SCORE_NAME_LENGTH; i++) {
        if (name[i] != 0xaa) {
            return false;
        }
    }
    return name[HIGH_SCORE_NAME_LENGTH - 1] == 2;
}

// Whether a row of page 0 holds color between two columns.
static bool M_Has(
    const int32_t y, const int32_t left, const int32_t right,
    const uint8_t color)
{
    for (int32_t x = left; x < right; x++) {
        if (g_Video->pages[0][y * VIDEO_WIDTH + x] == color) {
            return true;
        }
    }
    return false;
}

TEST(turbo_entry_flies_glyphs_into_the_name_then_opens_the_verdict)
{
    FIXTURE f;
    M_Init(&f, true);
    M_Editing(&f);
    CHECK_EQ_STR(m_Audio, "snp");
    CHECK_EQ_INT(g_HighScores->first.scores[0][7], HIGH_SCORE_GAIJI_ZERO + 1);
    CHECK_EQ_INT(g_HighScores->first.names[1][0], 0xbb);
    // The new name's frame on both pages; Marisa's table at the right.
    CHECK_EQ_INT(g_Video->pages[0][87 * VIDEO_WIDTH + 100], 7);
    CHECK_EQ_INT(g_Video->pages[1][87 * VIDEO_WIDTH + 100], 7);
    CHECK_EQ_INT(g_Video->pages[0][88 * VIDEO_WIDTH + 328], 2);
    const uint8_t shown = g_Video->visible_page;
    CHECK(!M_Step(&f, (INPUT_SAMPLE) {}));
    CHECK(g_Video->visible_page != shown);
    CHECK(!M_Step(&f, (INPUT_SAMPLE) {}));
    CHECK_EQ_INT(g_Video->visible_page, shown);
    for (unsigned glyph = 0; glyph < HIGH_SCORE_NAME_LENGTH; glyph++) {
        M_Press(&f, (INPUT_SAMPLE) { .shot = true });
    }
    CHECK_EQ_INT(g_Text->attributes[23][55], TEXT_GREEN | TEXT_REVERSE);
    // The key left of End is the space, which waits for the last ball.
    M_Press(&f, (INPUT_SAMPLE) { .left = true });
    M_Press(&f, (INPUT_SAMPLE) { .shot = true });
    for (unsigned edge = 0; edge < 2000 && !M_Arrived(); edge++) {
        CHECK(!M_Step(&f, (INPUT_SAMPLE) {}));
    }
    CHECK(M_Arrived());
    CHECK_EQ_INT(m_Saves, 0);
    bool complete = M_Step(&f, (INPUT_SAMPLE) { .cancel = true });
    for (unsigned edge = 0; edge < 200 && !complete; edge++) {
        complete = M_Step(&f, (INPUT_SAMPLE) {});
    }
    CHECK(complete);
    CHECK_EQ_INT(fake_Scene.event, SCENE_EVENT_OPEN_VERDICT);
    CHECK_EQ_INT(m_Saves, 1);
    CHECK_EQ_INT(m_Clears, 0);
    CHECK_EQ_INT(g_Text->attributes[21][23], 0);
    M_End(&f);
}

// Each press reads only the keys held now, as input_reset_sense_held does:
// one frame without keys between two presses enters both glyphs.
TEST(entry_sees_a_release_of_one_frame)
{
    FIXTURE f;
    M_Init(&f, true);
    M_Editing(&f);
    for (unsigned glyph = 0; glyph < HIGH_SCORE_NAME_LENGTH; glyph++) {
        CHECK(!M_Step(&f, (INPUT_SAMPLE) { .shot = true }));
        CHECK(!M_Step(&f, (INPUT_SAMPLE) {}));
    }
    CHECK_EQ_INT(g_Text->attributes[23][55], TEXT_GREEN | TEXT_REVERSE);
    M_End(&f);
}

TEST(slow_mode_shows_the_notice_and_saves_without_an_entry)
{
    FIXTURE f;
    M_Init(&f, false);
    bool complete = false;
    for (unsigned edge = 0; edge < 100 && m_Saves == 0; edge++) {
        complete = M_Step(&f, (INPUT_SAMPLE) {});
    }
    CHECK(!complete);
    CHECK_EQ_INT(m_Saves, 1);
    CHECK_EQ_INT(g_HighScores->first.scores[0][7], HIGH_SCORE_GAIJI_ZERO);
    CHECK(M_Has(196, 124, 140, 9));
    CHECK(M_Has(192, 120, 136, 2));
    CHECK(g_Text->attributes[21][23] != (TEXT_GREEN | TEXT_REVERSE));
    // input_wait_for_change waits on count1 without restarting it.
    const uint16_t count1 = g_WaitVSync->count1;
    for (unsigned edge = 0; edge < 8; edge++) {
        CHECK(!M_Step(&f, (INPUT_SAMPLE) {}));
    }
    CHECK_EQ_INT(g_WaitVSync->count1, count1 + 8);
    complete = M_Step(&f, (INPUT_SAMPLE) { .ok = true });
    for (unsigned edge = 0; edge < 100 && !complete; edge++) {
        complete = M_Step(&f, (INPUT_SAMPLE) {});
    }
    CHECK(complete);
    CHECK_EQ_INT(fake_Scene.event, SCENE_EVENT_OPEN_VERDICT);
    CHECK_EQ_INT(m_Saves, 1);
    M_End(&f);
}

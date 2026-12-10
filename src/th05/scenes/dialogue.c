#include "th05/scenes/dialogue.h"

#include "th05/assets/state.h"
#include "th05/audio.h"
#include "th05/display/draw.h"
#include "th05/display/fade.h"
#include "th05/display/text.h"
#include "th05/display/video.h"
#include "th05/gameplay.h"
#include "th05/input.h"
#include "th05/session.h"
#include "th05/transition.h"
#include "th05/wait.h"

#include "core/base/assert.h"
#include "pc98/zun/palette.h"

#include <string.h>

// Runs a TX2 script as the original's dialog_animate: the boxes fade in
// over three 12-frame steps, faces come after two frames, each character
// waits two frames unless a key is held, and a box's end waits for a key
// to be released and pressed again, without a timeout.

typedef enum {
    DIALOGUE_IDLE,
    DIALOGUE_BOX_WAIT,
    DIALOGUE_RUN,
    DIALOGUE_FACE_WAIT,
    DIALOGUE_FACE_DRAW,
    DIALOGUE_TEXT_WAIT,
    DIALOGUE_FADING,
    DIALOGUE_RELEASE,
    DIALOGUE_PRESS,
    DIALOGUE_POST_WAIT,
    DIALOGUE_DONE,
} DIALOGUE_PHASE;

// Text cells of each side's box and pixels of its face: player, boss.
static const uint8_t m_TextLeft[2] = { 20, 6 };
static const uint8_t m_TextTop[2] = { 20, 12 };
static const int16_t m_FaceLeft[2] = { 32, 288 };
static const int16_t m_FaceTop[2] = { 240, 112 };

static const uint16_t m_BoxTiles[3][4] = {
    { 0x8888, 0x4444, 0x2222, 0x1111 },
    { 0xcccc, 0x6666, 0x3333, 0x9999 },
    { 0xeeee, 0x7777, 0xbbbb, 0xdddd },
};

static const TEXT_GLYPH m_Space = { .selector = ' ', .advance = 8 };

static struct {
    const DIALOGUE_ASSETS *assets;
    const DIALOGUE_SCRIPT *script;
    const DIALOGUE_COMMAND *command;
    WAIT wait;
    VSYNC_WAIT edge;
    VSYNC_WAIT frame_edge;
    INPUT_SAMPLE frame_sample;
    INPUT_SAMPLE previous_sample;
    FADE fade;
    DIALOGUE_PHASE phase;
    int32_t cursor;
    STAGE stage;
    uint16_t column;
    uint16_t row;
    uint8_t side;
    uint8_t box_tile;
    uint8_t front_page;
    uint8_t back_page;
    bool box;
    bool failed;
} m_Dialogue;

static void M_BoxTile(
    const uint16_t left, const uint16_t top, const uint8_t tile)
{
    for (uint16_t row = 0; row < 48; row++) {
        const uint16_t pattern = m_BoxTiles[tile][row & 3];
        for (uint16_t x = 0; x < 320; x++) {
            const uint8_t bits = (uint8_t)(pattern >> ((x & 8) != 0 ? 8 : 0));
            if ((bits & (0x80 >> (x & 7))) != 0) {
                Video_WritePixel((top + row) * VIDEO_WIDTH + left + x, 0, 1);
            }
        }
    }
}

static void M_Boxes(void)
{
    M_BoxTile(48, 192, m_Dialogue.box_tile);
    M_BoxTile(80, 320, m_Dialogue.box_tile);
    Wait_Delay(&m_Dialogue.wait, 12);
    m_Dialogue.phase = DIALOGUE_BOX_WAIT;
}

static void M_Wipe(const uint16_t left, const uint16_t top)
{
    for (uint16_t row = top; row < top + 3; row++) {
        for (uint16_t column = left; column < left + 30; column++) {
            Text_PutGlyph(column, row, &m_Space, TEXT_WHITE);
        }
    }
}

static void M_Side(const uint8_t side)
{
    m_Dialogue.side = side;
    m_Dialogue.column = m_TextLeft[side];
    m_Dialogue.row = m_TextTop[side];
}

// Steps input_wait_for_change(0): spins while a key is held, then senses
// after each VSync edge until one is pressed. The spin halts until the next
// frame between senses, so it sees a frame's keys only once that frame's
// VSync came, and the previous frame's keys before.
static void M_InputWait(
    const DIALOGUE_PHASE phase, const INPUT_SAMPLE *const sample)
{
    m_Dialogue.phase = phase;
    Input_Clear();
    if (phase == DIALOGUE_RELEASE) {
        const bool synced = Wait_EdgeReady(&m_Dialogue.frame_edge);
        Input_KeepSample(synced ? sample : &m_Dialogue.previous_sample);
        if (g_Input->actions != 0) {
            return;
        }
        m_Dialogue.phase = DIALOGUE_PRESS;
    } else {
        Input_KeepSample(sample);
        if (g_Input->actions != 0) {
            m_Dialogue.box = false;
            m_Dialogue.phase = DIALOGUE_RUN;
            return;
        }
    }
    Wait_BeginEdge(&m_Dialogue.edge);
}

// Notes each new host frame's sample and keeps the one before it.
static void M_TrackFrame(const INPUT_SAMPLE *const sample)
{
    if (sample->frame_microseconds
        == m_Dialogue.frame_sample.frame_microseconds) {
        return;
    }
    m_Dialogue.previous_sample = m_Dialogue.frame_sample;
    m_Dialogue.frame_sample = *sample;
    Wait_BeginEdge(&m_Dialogue.frame_edge);
}

static RESULT M_Face(void)
{
    const uint8_t side = m_Dialogue.side;
    const int16_t left = m_FaceLeft[side];
    const int16_t top = m_FaceTop[side];
    Video_AccessPage(m_Dialogue.front_page);
    Video_CopyRect(m_Dialogue.back_page, left, top, 128, 128, left, top);
    const uint8_t face = m_Dialogue.command->command.value;
    if (face != UINT8_MAX) {
        const SPRITE_BANK *const bank = side == 0
            ? &m_Dialogue.assets->player_faces[g_Session->character]
            : &m_Dialogue.assets->boss_faces[m_Dialogue.stage];
        FAIL_IF(
            face >= bank->count, "Dialogue face %u outside its sheet", face);
        Draw_Sprite(bank, face, left, top);
    }
    m_Dialogue.phase = DIALOGUE_RUN;
    return OK;
}

static void M_Stop(void)
{
    Transition_ClearText();
    Video_AccessPage(m_Dialogue.back_page);
    Wait_Delay(&m_Dialogue.wait, 1);
    m_Dialogue.phase = DIALOGUE_POST_WAIT;
}

static RESULT M_Command(const INPUT_SAMPLE *const sample)
{
    FAIL_IF(
        m_Dialogue.cursor >= m_Dialogue.script->count,
        "Dialogue ended without a stop");
    const DIALOGUE_COMMAND *const command =
        &m_Dialogue.script->commands[m_Dialogue.cursor++];
    const SCRIPT_COMMAND *const op = &command->command;
    m_Dialogue.command = command;
    if (m_Dialogue.box) {
        Input_KeepSample(sample);
    }
    switch (op->kind) {
    case DIALOGUE_SIDE_PLAYER:
    case DIALOGUE_SIDE_BOSS:
        M_Side(op->kind == DIALOGUE_SIDE_BOSS);
        break;
    case DIALOGUE_FACE:
        Wait_Delay(&m_Dialogue.wait, 1);
        m_Dialogue.phase = DIALOGUE_FACE_WAIT;
        break;
    case DIALOGUE_LOAD_PATTERNS:
        MUST(Gameplay_AppendBossPatterns(command->bank));
        break;
    case DIALOGUE_CLEAR_PATTERNS:
        MUST(Gameplay_ClearStagePatterns());
        break;
    case DIALOGUE_MUSIC:
        if (op->name[0] == '$') {
            Audio_StopSong();
        } else {
            MUSIC_ID song;
            MUST(Audio_FindSong(op->name, &song));
            Audio_LoadSong(song);
            Audio_StartSong();
        }
        break;
    case DIALOGUE_SPRITE: {
        const BFNT_PATTERN_IMAGE image = Gameplay_GetPatterns()[op->value];
        FAIL_IF(
            image.bank == nullptr || image.image >= image.bank->count,
            "Dialogue references an unbound pattern");
        Draw_PackedPattern(image.bank, image.image, op->left, op->top, true);
        break;
    }
    case DIALOGUE_WHITE_OUT:
    case DIALOGUE_WHITE_IN: {
        if (op->kind == DIALOGUE_WHITE_OUT) {
            M_Wipe(m_TextLeft[1], m_TextTop[1]);
            M_Wipe(m_TextLeft[0], m_TextTop[0]);
        }
        const PALETTE_FADE_KIND kind = op->kind == DIALOGUE_WHITE_OUT
            ? PALETTE_FADE_TO_WHITE
            : PALETTE_FADE_FROM_WHITE;
        Fade_Begin(&m_Dialogue.fade, kind, op->value);
        m_Dialogue.phase = DIALOGUE_FADING;
        break;
    }
    case DIALOGUE_LINE:
        m_Dialogue.row++;
        m_Dialogue.column = m_TextLeft[m_Dialogue.side];
        break;
    case DIALOGUE_GAIJI:
        Text_PutGaiji(m_Dialogue.column, m_Dialogue.row, op->value, TEXT_WHITE);
        m_Dialogue.column += 2;
        break;
    case DIALOGUE_BOX:
        M_Side(m_Dialogue.side);
        Text_FillAttributes(20, 20, 50, 23, TEXT_BLUE);
        Text_FillAttributes(6, 12, 36, 15, TEXT_BLUE);
        M_Wipe(m_Dialogue.column, m_Dialogue.row);
        m_Dialogue.box = true;
        break;
    case DIALOGUE_WIPE:
        M_Wipe(m_Dialogue.column, m_Dialogue.row);
        break;
    case DIALOGUE_TEXT:
        Text_PutGlyph(
            m_Dialogue.column, m_Dialogue.row, &command->glyph, TEXT_WHITE);
        m_Dialogue.column += 2;
        Input_Accumulate(sample);
        if (g_Input->actions == 0) {
            Wait_Delay(&m_Dialogue.wait, 2);
            m_Dialogue.phase = DIALOGUE_TEXT_WAIT;
        }
        break;
    case DIALOGUE_KEY:
        M_InputWait(DIALOGUE_RELEASE, sample);
        break;
    case DIALOGUE_STOP:
        M_Stop();
        break;
    }
    return OK;
}

static RESULT M_Update(const INPUT_SAMPLE *const sample)
{
    while (true) {
        switch (m_Dialogue.phase) {
        case DIALOGUE_FADING:
            if (!Fade_Update(&m_Dialogue.fade)) {
                return OK;
            }
            m_Dialogue.phase = DIALOGUE_RUN;
            continue;
        case DIALOGUE_RELEASE:
            M_InputWait(DIALOGUE_RELEASE, sample);
            if (m_Dialogue.phase == DIALOGUE_RELEASE) {
                return OK;
            }
            continue;
        case DIALOGUE_PRESS:
            if (!Wait_EdgeReady(&m_Dialogue.edge)) {
                return OK;
            }
            M_InputWait(DIALOGUE_PRESS, sample);
            if (m_Dialogue.phase == DIALOGUE_PRESS) {
                return OK;
            }
            continue;
        default:
            break;
        }
        if (!Wait_Ready(&m_Dialogue.wait)) {
            return OK;
        }
        memset(&m_Dialogue.wait, 0, sizeof(m_Dialogue.wait));
        switch (m_Dialogue.phase) {
        case DIALOGUE_BOX_WAIT:
            m_Dialogue.box_tile++;
            if (m_Dialogue.box_tile < 3) {
                M_Boxes();
                return OK;
            }
            Video_AccessPage(m_Dialogue.back_page);
            Video_CopyRect(m_Dialogue.front_page, 32, 16, 384, 368, 32, 16);
            Video_AccessPage(m_Dialogue.front_page);
            m_Dialogue.phase = DIALOGUE_RUN;
            break;
        case DIALOGUE_RUN:
            MUST(M_Command(sample));
            break;
        case DIALOGUE_FACE_WAIT:
            Wait_Delay(&m_Dialogue.wait, 1);
            m_Dialogue.phase = DIALOGUE_FACE_DRAW;
            return OK;
        case DIALOGUE_FACE_DRAW:
            MUST(M_Face());
            break;
        case DIALOGUE_TEXT_WAIT:
            m_Dialogue.phase = DIALOGUE_RUN;
            break;
        case DIALOGUE_POST_WAIT:
            m_Dialogue.phase = DIALOGUE_DONE;
            return OK;
        case DIALOGUE_DONE:
            return OK;
        default:
            return FAIL("Invalid dialogue phase");
        }
    }
}

// Starts one dialogue call on the displayed page; a new stage's script
// starts from its beginning, the same one resumes after its last stop.
// Stage 4's survivor replaces the stage's script with hers, as the
// original's load of _DM08.TX2 or _DM09.TX2 does.
static void M_Start(void)
{
    const SESSION *const session = g_Session;
    const DIALOGUE_ASSETS *const assets = m_Dialogue.assets;
    const BOSS_SURVIVOR survivor = Gameplay_GetSurvivor();
    const DIALOGUE_SCRIPT *const script = survivor != BOSS_SURVIVOR_NONE
        ? &assets->survivors[session->character][survivor == BOSS_SURVIVOR_YUKI]
        : &assets->scripts[session->character][session->stage];
    if (m_Dialogue.script != script) {
        m_Dialogue.script = script;
        m_Dialogue.cursor = 0;
    }
    m_Dialogue.stage = session->stage;
    m_Dialogue.front_page = g_Video->visible_page;
    m_Dialogue.back_page = m_Dialogue.front_page ^ 1;
    m_Dialogue.box_tile = 0;
    m_Dialogue.box = false;
    memset(&m_Dialogue.wait, 0, sizeof(m_Dialogue.wait));
    Transition_ClearText();
    Palette_SetTone(100);
    Video_AccessPage(m_Dialogue.front_page);
    M_Boxes();
}

void Dialogue_Begin(const DIALOGUE_ASSETS *const assets)
{
    ASSERT(m_Dialogue.assets == nullptr);
    memset(&m_Dialogue, 0, sizeof(m_Dialogue));
    m_Dialogue.assets = assets;
}

void Dialogue_End(void)
{
    memset(&m_Dialogue, 0, sizeof(m_Dialogue));
}

static void M_SceneUpdate(void)
{
    ASSERT(m_Dialogue.assets != nullptr && !m_Dialogue.failed);
    M_TrackFrame(g_InputSample);
    const RESULT result = M_Update(g_InputSample);
    m_Dialogue.failed = !IS_OK(result);
    if (!Result_Log(result, LOG_LEVEL_ERROR)) {
        Scene_Notify(SCENE_EVENT_SHUTDOWN);
    } else if (m_Dialogue.phase == DIALOGUE_DONE) {
        Scene_Notify(SCENE_EVENT_DONE);
        Gameplay_ResumeDialogue();
    }
}

static RESULT M_SceneBegin([[maybe_unused]] const SCENE from)
{
    ASSERT(m_Dialogue.assets != nullptr && !m_Dialogue.failed);
    m_Dialogue.frame_sample = *g_InputSample;
    m_Dialogue.previous_sample = *g_InputSample;
    Wait_BeginEdge(&m_Dialogue.frame_edge);
    M_Start();
    M_SceneUpdate();
    return OK;
}

const SCENE_STRATEGY g_SceneDialogue = {
    .begin = M_SceneBegin,
    .update = M_SceneUpdate,
};

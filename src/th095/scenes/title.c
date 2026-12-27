#include "th095/scenes/title.h"

#include "th095/anm.h"
#include "th095/loading.h"

#include "core/base/hook.h"
#include "core/base/utils.h"

#include <string.h>

#define M_CALC_PRIORITY 4
#define M_SLOT 11
#define M_VERSION_SLOT 12
#define M_STREAK_INTERVAL 5
#define M_MENU_X 64.0f
#define M_MENU_Y 130.0f
#define M_MENU_STEP_Y 38.0f
#define M_MENU_ROWS 6

typedef enum {
    M_SCRIPT_JAPANESE_LOGO = 0x19,
    M_SCRIPT_ENGLISH_SUBTITLE = 0x1a,
    M_SCRIPT_COPYRIGHT = 0x1b,
    M_SCRIPT_STREAK = 0x1c,
    M_SCRIPT_GRAIN_TOP = 0x64,
    M_SCRIPT_GRAIN_BOTTOM = 0x65,
    M_SCRIPT_BACKGROUND_LEFT = 0x66,
    M_SCRIPT_BACKGROUND_RIGHT = 0x67,
} M_SCRIPT;

// The menu's scripts: a streak, dim text and bright text for each row.
typedef enum {
    M_MENU_STREAK = 0,
    M_MENU_BRIGHT = 6,
    M_MENU_DIM = 12,
} M_MENU_SCRIPT;

#define M_BACKGROUND_WIDTH 512.0f

typedef struct {
    bool initialized;
    int32_t frame;
    ANM_ID background_left;
    ANM_ID background_right;
} M_TITLE;

static M_TITLE m_Title;

static const M_SCRIPT m_Scripts[] = {
    M_SCRIPT_BACKGROUND_LEFT,
    M_SCRIPT_BACKGROUND_RIGHT,
    M_SCRIPT_JAPANESE_LOGO,
    M_SCRIPT_ENGLISH_SUBTITLE,
};

static const M_SCRIPT m_LateScripts[] = {
    M_SCRIPT_COPYRIGHT,
    M_SCRIPT_GRAIN_TOP,
    M_SCRIPT_GRAIN_BOTTOM,
};

static void M_SpawnMenuRows(const M_MENU_SCRIPT script)
{
    for (int32_t row = 0; row < M_MENU_ROWS; row++) {
        const VEC3 pos = { M_MENU_X, M_MENU_Y + M_MENU_STEP_Y * row, 0.0f };
        Anm_SpawnAt(M_SLOT, script + row, pos);
    }
}

// Creates the VMs of the title and of its menu, in the original's order.
static void M_Initialize(void)
{
    m_Title.background_left = Anm_Spawn(M_SLOT, m_Scripts[0]);
    m_Title.background_right = Anm_Spawn(M_SLOT, m_Scripts[1]);
    for (size_t i = 2; i < ARRAY_SIZE(m_Scripts); i++) {
        Anm_Spawn(M_SLOT, m_Scripts[i]);
    }
    Anm_Spawn(M_VERSION_SLOT, 0);
    for (size_t i = 0; i < ARRAY_SIZE(m_LateScripts); i++) {
        Anm_Spawn(M_SLOT, m_LateScripts[i]);
    }
    M_SpawnMenuRows(M_MENU_STREAK);
    M_SpawnMenuRows(M_MENU_DIM);
    M_SpawnMenuRows(M_MENU_BRIGHT);
    m_Title.initialized = true;
}

// Keeps the right half of the background beside the left half, in its
// color.
static void M_JoinBackground(void)
{
    const ANM_VM *const left = Anm_Find(m_Title.background_left);
    ANM_VM *const right = Anm_Find(m_Title.background_right);
    if (left == nullptr || right == nullptr) {
        return;
    }
    right->pos = left->pos;
    right->pos.x += M_BACKGROUND_WIDTH;
    right->color = left->color;
}

static RESULT M_Begin(const SCENE from)
{
    memset(&m_Title, 0, sizeof(m_Title));
    MUST(Anm_LoadCached(M_SLOT, "title.anm"));
    MUST(Anm_LoadCached(M_VERSION_SLOT, "title_v.anm"));
    Loading_StopSprites();
    Hook_Call(TITLE_EVENT_START, nullptr);
    return OK;
}

static CHAIN_STATUS M_Update(void)
{
    if (!m_Title.initialized) {
        M_Initialize();
    }
    M_JoinBackground();
    if (m_Title.frame % M_STREAK_INTERVAL == 0) {
        Anm_Spawn(M_SLOT, M_SCRIPT_STREAK);
    }
    m_Title.frame++;
    return CHAIN_CONTINUE;
}

const SCENE_STRATEGY g_SceneTitle = {
    .begin = M_Begin,
    .update = M_Update,
    .calc_priority = M_CALC_PRIORITY,
};

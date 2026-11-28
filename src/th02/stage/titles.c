#include "th02/stage/titles.h"

#include "th02/display/text.h"

#include "core/base/assert.h"

#include <string.h>

// MAIN.EXE's gaiji/title tables (DGROUP), baked in verbatim.
typedef struct {
    const STAGE_TITLE_ASSETS *assets;
    uint8_t stage;
    uint8_t music_id;
    uint8_t music_timer;
    bool demo;
    bool banner_active;
} STAGE_TITLES;

static STAGE_TITLES m_Titles;

void StageTitles_Begin(
    const STAGE_TITLE_ASSETS *const assets, const uint8_t stage,
    const bool demo)
{
    ASSERT(stage < 6);
    memset(&m_Titles, 0, sizeof(m_Titles));
    m_Titles.assets = assets;

    m_Titles.stage = stage;
    m_Titles.demo = demo;
    m_Titles.banner_active = true;
    m_Titles.music_id = stage * 2;
    m_Titles.music_timer = demo ? 0 : 1;
}

void StageTitles_Reveal(void)
{
    const STAGE_TITLE_ASSETS *const assets = m_Titles.assets;
    if (m_Titles.demo) {
        Text_PutGaijiString(18, 12, assets->demo_label, 0xc3);
    } else {
        if (m_Titles.stage == 5) {
            Text_PutGaijiString(16, 12, assets->extra_label, 0xc1);
        } else {
            uint8_t label[sizeof(assets->stage_label)];
            memcpy(label, assets->stage_label, sizeof(label));
            label[5] += m_Titles.stage;
            Text_PutGaijiString(22, 12, label, 0xc1);
        }
        Text_PutText(
            28 - assets->halfwidths[m_Titles.stage], 13,
            &assets->stages[m_Titles.stage], UINT16_MAX, 0xe1);
    }
}

void StageTitles_Update(const uint32_t frame)
{
    if (!m_Titles.banner_active || frame != 160) {
        return;
    }
    if (!m_Titles.demo) {
        Text_PutText(4, 12, &m_Titles.assets->blank, UINT16_MAX, 0xe1);
        Text_PutText(4, 13, &m_Titles.assets->blank, UINT16_MAX, 0xe1);
    }
    m_Titles.banner_active = false;
}

void StageTitles_UpdateMusic(void)
{
    if (m_Titles.music_timer == 0) {
        return;
    }
    if (m_Titles.music_timer == 1) {
        Text_PutGaiji(24, 23, 0xd8, 0xc1);
        Text_PutText(
            26, 23, &m_Titles.assets->music[m_Titles.music_id], UINT16_MAX,
            0xe1);
    }
    m_Titles.music_timer++;
    if (m_Titles.music_timer >= 160) {
        Text_PutText(24, 23, &m_Titles.assets->music_blank, UINT16_MAX, 0xe1);
        m_Titles.music_timer = 0;
    }
}

void StageTitles_Boss(void)
{
    m_Titles.music_id = m_Titles.stage * 2 + 1;
    m_Titles.music_timer = 1;
}

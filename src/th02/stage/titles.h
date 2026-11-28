#pragma once

#include "th02/assets/scripts.h"
#include "th02/display/text.h"

// Starts the titles of stage 0..5, keeping assets bound until the stage
// ends; demos show no music title.
void StageTitles_Begin(
    const STAGE_TITLE_ASSETS *assets, uint8_t stage, bool demo);

// Shows a blinking gaiji label instead of a stage banner in demos.
void StageTitles_Reveal(void);

// Clears a normal banner once at world frame 160, retaining demo banners.
void StageTitles_Update(uint32_t frame);

// Draws the music title at timer 1 and clears it at 160.
void StageTitles_UpdateMusic(void);

// Restarts the music title timer for the boss theme.
void StageTitles_Boss(void);

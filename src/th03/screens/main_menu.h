#pragma once

// Owns menu selection and release gates. The opening scene owns box
// transitions, waits and the resident seed increment after each iteration.

#include "th03/session.h"

typedef enum {
    MAIN_MENU_MAIN,
    MAIN_MENU_OPTIONS,
    MAIN_MENU_VERSUS,
} MAIN_MENU_KIND;

typedef enum {
    MAIN_MENU_NONE,
    MAIN_MENU_STORY,
    MAIN_MENU_VS,
    MAIN_MENU_MUSIC,
    MAIN_MENU_SCORES,
    MAIN_MENU_VS_START,
} MAIN_MENU_ACTION;

typedef struct {
    MAIN_MENU_KIND kind;
    int8_t selection;
    bool input_allowed;
} MAIN_MENU_VIEW;

typedef struct {
    MAIN_MENU_ACTION action;
    uint8_t music_toggles;
    bool quit;
    bool changed;
    bool menu_changed;
} MAIN_MENU_EVENTS;

// Starts a menu. Initial main entry admits held input after the original's
// dummy zero-input initialization; later entries require a release.
void MainMenu_Begin(MAIN_MENU_KIND kind, int8_t selection, bool input_allowed);

MAIN_MENU_VIEW MainMenu_GetView(void);

// Consumes the merged interface mask. Music selection is disabled when
// the loaded audio profile does not offer a selectable driver.
MAIN_MENU_EVENTS MainMenu_Update(
    uint16_t keys, SESSION *session, bool music_available);

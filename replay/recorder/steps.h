#pragma once

#include "replay/recorder/plan.h"

// The verbs of the runner's plans, one per file of recorder/steps.

extern const RECORDER_STEP_KIND g_RecorderEnter;
extern const RECORDER_STEP_KIND g_RecorderFile;
extern const RECORDER_STEP_KIND g_RecorderInput;
extern const RECORDER_STEP_KIND g_RecorderLose;
extern const RECORDER_STEP_KIND g_RecorderRpy;
extern const RECORDER_STEP_KIND g_RecorderSearch;
extern const RECORDER_STEP_KIND g_RecorderSet;
extern const RECORDER_STEP_KIND g_RecorderWait;
extern const RECORDER_STEP_KIND g_RecorderTap;
extern const RECORDER_STEP_KIND g_RecorderUnlock;
extern const RECORDER_STEP_KIND g_RecorderSave;

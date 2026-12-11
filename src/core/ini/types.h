#pragma once

// An INI file: our own settings format, one per game in its user folder,
// such as "opentouhou/th06/config.ini". The app loads it once, each part
// gets and sets the keys of its own sections, and the app saves it once.

typedef struct INI INI;

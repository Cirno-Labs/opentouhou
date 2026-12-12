#pragma once

// Names the two playfields and the shared one beside them. Each gameplay
// module keeps its state per side, and its calls take the side.

// P1 and P2 add a module's chain elements at its base priority plus the
// side. Shared elements take a fixed priority of their own: base + 2
// would fall on another module's base.
typedef enum {
    SIDE_P1,
    SIDE_P2,
    // The effects that both playfields share, and the input that the menus
    // read.
    SIDE_SHARED,
    SIDE_COUNT,
} SIDE_ID;

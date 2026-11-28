#pragma once

// A fake th02/stage.c: the world setters store their fields in
// fake_Stage, every other entry point only logs its call through fake.h
// and returns what Fake_SetReturn gave it. fake_Stage is test-owned
// state, not a view into src/th02.

#include "th02/stage.h"

extern STAGE_STATE fake_Stage;

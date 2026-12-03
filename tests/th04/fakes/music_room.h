#pragma once

#include "th04/screens/music_room.h"

void FakeMusicRoom_Reset(void);
void FakeMusicRoom_FailLoad(bool fail);
void FakeMusicRoom_FailUpdate(bool fail);
void FakeMusicRoom_Complete(void);
bool FakeMusicRoom_IsActive(void);

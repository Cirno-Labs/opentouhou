#pragma once

// Fakes the font loader; the other FontAssets_ calls give empty glyphs
// and text, which the program tests never draw.
void FakeFontAssets_FailLoad(bool fail);
bool FakeFontAssets_IsLoaded(void);

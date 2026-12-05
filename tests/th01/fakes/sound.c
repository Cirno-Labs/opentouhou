#include "th01/sound.h"

#include "tests/th01/fakes/fake.h"
#include "tests/th01/fakes/sound.h"

FAKE_SOUND fake_Sound;

void Sound_Effect(const SOUND_EFFECT number)
{
    Fake_Called("Sound_Effect");
    fake_Sound.effect = number;
}

void Sound_Load(const size_t song)
{
    Fake_Called("Sound_Load");
    fake_Sound.song = song;
}

void Sound_Play(void)
{
    Fake_Called("Sound_Play");
}

void Sound_Fade(void)
{
    Fake_Called("Sound_Fade");
}

void Sound_Stop(void)
{
    Fake_Called("Sound_Stop");
}

#pragma once
#include "sound.h"

// Starts the speaker; call after Wire.begin(). Returns false if it isn't found,
// in which case the game simply stays silent.
bool startSpeaker(Synth& synth, int volume);  // volume 0..100

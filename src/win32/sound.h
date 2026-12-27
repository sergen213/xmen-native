#pragma once
// The host's side of DirectSound: output, volumes and diagnostics.
#include "audio/mixer.h"

namespace xmn::win32 {
// Quality, headphones, focus, pause and statistics. Usable at any time; nothing is opened before the game asks for sound.
// The volumes and the device in Options take effect at that moment; later changes go through set_volumes() here.
audio::Mixer& sound_mixer();
// The same for sounds of our own in the game: opens the output if nobody has yet, and without a device moves it to the guest's clock.
audio::Mixer& running_mixer();
// Moves the sound to another device, or remembers it for the start. channels: 2, 6, 8, or 0 for the device's own layout.
void set_sound_device(const std::string& name, int channels = 0);
// No device: sound and cursors follow the guest's clock, clock_ns(), so that runs with a manual clock are repeatable.
// Call before the game starts. The Mixer's sink receives what would have been played.
void set_sound_offline();
} // namespace xmn::win32

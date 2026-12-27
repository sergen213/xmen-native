#pragma once
#include "port/port.h"
#include <span>
#include <vector>

namespace xmn::sounds {
std::vector<std::span<const port::Binding>> bindings();    // the sound library: banks, buses, tones, sequences, streams, voices
}

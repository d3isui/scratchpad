#pragma once
#include <cstdint>
#include <vector>

#include "beat.h"

namespace beat {

// Renders one hit of `drum` from the given kit with the user's tune/decay/tone. Mono, peak-normalized.
std::vector<float> RenderDrum(Style kit, int drum, const DrumParams& p, uint32_t sr);

} // namespace beat

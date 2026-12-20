#pragma once
#include <array>
#include <cstddef>
#include <vector>

namespace bgp {
struct Sample {
    std::vector<float> mono;
    double rate = 44100;
    float at(double seconds) const noexcept {
        const double position = seconds * rate;
        if (position < 0 || position >= double(mono.size())) return 0;
        const auto index = static_cast<std::size_t>(position);
        const auto next = index + 1 < mono.size() ? mono[index + 1] : 0;
        return float(mono[index] + (next - mono[index]) * (position - double(index)));
    }
};
struct Kit {
    std::array<Sample, 16> pads;
    static constexpr std::array<int, 16> notes{36,38,39,42,46,49,45,50,37,82,64,60,56,75,76,35};
    const Sample* forNote(int pitch) const noexcept {
        if (pitch==47) pitch=50;
        for (std::size_t i = 0; i < notes.size(); ++i)
            if (notes[i] == pitch && !pads[i].mono.empty()) return &pads[i];
        return nullptr;
    }
};
}

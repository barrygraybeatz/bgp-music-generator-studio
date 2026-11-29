#pragma once
#include "Sampler.h"
#include <algorithm>
#include <cmath>

namespace bgp {
enum class ChopMode { even, transients, beats, eighths, sixteenths, triplets };

struct ChopBank {
    Sample source;
    std::array<size_t, 17> edges{};
    std::array<bool, 16> reverse{};
    int count = 0;

    void slice(ChopMode mode, int requested, double bpm) {
        const auto frames = source.mono.size();
        count = int(std::min<size_t>(frames, std::clamp(requested, 1, 16)));
        reverse.fill(false);
        edges.fill(0);
        if (count == 0) return;
        const double divisions = mode == ChopMode::eighths ? 2 : mode == ChopMode::sixteenths ? 4
                               : mode == ChopMode::triplets ? 3 : 1;
        const auto step = size_t(std::max(1.0, std::round(source.rate * 60 / std::clamp(bpm, 40.0, 240.0) / divisions)));
        if (mode >= ChopMode::beats) count = int(std::min<size_t>(count, (frames - 1) / step + 1));
        edges[size_t(count)] = mode >= ChopMode::beats ? std::min(frames, step * size_t(count)) : frames;
        for (int i = 1; i < count; ++i) {
            const auto index = size_t(i);
            const auto target = frames * index / size_t(count);
            edges[index] = mode >= ChopMode::beats ? step * index : target;
            if (mode != ChopMode::transients) continue;
            const auto radius = frames / size_t(count) / 3;
            const auto hop = size_t(std::max(1.0, source.rate * 0.003));
            const auto begin = std::max(target - radius, edges[index - 1] + 1);
            const auto end = std::min(target + radius, frames - size_t(count - i));
            double strongest = 0.001;
            for (size_t frame = begin; frame < end && frame + hop <= frames; frame += hop) {
                double rise = 0;
                for (size_t k = 0; k < hop; ++k) {
                    rise += std::abs(source.mono[frame + k]);
                    if (frame >= hop) rise -= std::abs(source.mono[frame - hop + k]);
                }
                if (rise / double(hop) > strongest) {
                    strongest = rise / double(hop);
                    edges[index] = frame;
                }
            }
        }
    }

    float at(int pad, double age) const noexcept {
        const auto index = size_t(pad);
        const auto length = edges[index + 1] - edges[index];
        const auto offset = age * source.rate;
        if (offset >= double(length)) return 0;
        const auto position = reverse[index] ? double(edges[index + 1] - 1) - offset
                                             : double(edges[index]) + offset;
        const auto fade = std::min(1.0, std::min(offset + 1, double(length) - offset) / (source.rate * 0.002));
        // Keep interpolation inside the selected slice.
        const auto frame = std::clamp(position, double(edges[index]), double(edges[index + 1] - 1));
        const auto first = size_t(frame);
        const auto second = std::min(first + 1, edges[index + 1] - 1);
        const auto value = source.mono[first] + (source.mono[second] - source.mono[first]) * float(frame - double(first));
        return value * float(fade);
    }
};
}

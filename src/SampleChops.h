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
    std::array<size_t,16> takeStart{}, takeEnd{};
    int sourceBpm=0;
    double sourceOffset=0;
    unsigned stemMask=15, stemsAvailable=0;

    size_t start(int pad) const { return takeEnd[size_t(pad)] ? takeStart[size_t(pad)] : edges[size_t(pad)]; }
    size_t end(int pad) const { return takeEnd[size_t(pad)] ? takeEnd[size_t(pad)] : edges[size_t(pad+1)]; }
    size_t length(int pad) const { return end(pad)-start(pad); }
    double speed(double bpm) const { return sourceBpm>0 ? std::clamp(bpm/sourceBpm,.25,4.) : 1.; }
    bool setTake(int pad,size_t first,size_t last) {
        if (pad<0 || pad>=count || first>=last || last>source.mono.size()) return false;
        takeStart[size_t(pad)]=first;
        takeEnd[size_t(pad)]=last;
        return true;
    }
    bool reroll(int pad,double fraction) {
        if (pad<0 || pad>=count || !std::isfinite(fraction)) return false;
        const auto size=length(pad), range=source.mono.size()-size;
        if (!range || !size) return false;
        auto first=size_t(std::clamp(fraction,0.,1.)*range);
        if (first==start(pad)) first=(first+std::max<size_t>(1,range/2))%(range+1);
        return setTake(pad,first,first+size);
    }

    void slice(ChopMode mode, int requested, double bpm) {
        const auto frames = source.mono.size();
        count = int(std::min<size_t>(frames, std::clamp(requested, 1, 16)));
        reverse.fill(false);
        takeStart.fill(0);
        takeEnd.fill(0);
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
        const auto firstFrame=start(pad), endFrame=end(pad);
        const auto length=endFrame-firstFrame;
        const auto offset = age * source.rate;
        if (offset >= double(length)) return 0;
        const auto position = reverse[index] ? double(endFrame - 1) - offset
                                             : double(firstFrame) + offset;
        const auto fade = std::min(1.0, std::min(offset + 1, double(length) - offset) / (source.rate * 0.002));
        // Keep interpolation inside the selected slice.
        const auto frame = std::clamp(position, double(firstFrame), double(endFrame - 1));
        const auto first = size_t(frame);
        const auto second = std::min(first + 1, endFrame - 1);
        const auto value = source.mono[first] + (source.mono[second] - source.mono[first]) * float(frame - double(first));
        return value * float(fade);
    }
};
}

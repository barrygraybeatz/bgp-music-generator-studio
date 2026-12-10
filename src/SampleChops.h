#pragma once
#include "Sampler.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>

namespace bgp {
enum class ChopMode { even, transients, beats, eighths, sixteenths, triplets };

struct ChopBank {
    std::shared_ptr<const Sample> source;
    std::array<size_t, 33> edges{};
    std::array<bool, 32> reverse{};
    std::array<signed char, 32> pitch{};   // semitones, -12..12
    std::array<signed char, 32> levelDb{}; // -24..6
    float lofi = 0, tape = 0;              // 0..1, applied to every pad
    int count = 0;

    static constexpr int maxPitch = 12, minLevel = -24, maxLevel = 6;
    static float ratio(int semitones) noexcept { return std::exp2(float(std::clamp(semitones, -maxPitch, maxPitch)) / 12.0f); }

    // Playback length of a pad in seconds, after pitch shifting.
    double seconds(int pad) const noexcept {
        if (!source || pad < 0 || pad >= count || edges[size_t(pad) + 1] <= edges[size_t(pad)]) return 0;
        return double(edges[size_t(pad) + 1] - edges[size_t(pad)]) / source->rate / ratio(pitch[size_t(pad)]);
    }

    // Reverses, repitches and re-levels slices from a seed; the same seed always gives the same result.
    void randomize(uint32_t seed) {
        static constexpr std::array<signed char, 12> shifts{-12, -7, -5, -3, 0, 0, 0, 0, 3, 5, 7, 12};
        uint32_t state = seed * 2654435761u + 0x9e3779b9u;
        const auto next = [&] { state ^= state << 13; state ^= state >> 17; state ^= state << 5; return state; };
        for (int i = 0; i < count; ++i) {
            const auto index = size_t(i);
            reverse[index] = next() % 4 == 0;
            pitch[index] = shifts[next() % shifts.size()];
            levelDb[index] = static_cast<signed char>(-int(next() % 4));
        }
    }

    // Tape saturation then bit reduction. Returns the input unchanged when both are off.
    float shape(float x) const noexcept {
        if (tape > 0) {
            const float drive = 1.0f + tape * 3.0f;
            x = std::tanh(x * drive) / std::tanh(drive);
        }
        if (lofi > 0) {
            const float steps = std::exp2(15.0f - lofi * 11.0f);
            x = std::round(x * steps) / steps;
        }
        return x;
    }

    void slice(ChopMode mode, int requested, double bpm) {
        const auto frames = source ? source->mono.size() : 0;
        count = int(std::min<size_t>(frames, std::clamp(requested, 1, 32)));
        reverse.fill(false);
        pitch.fill(0);
        levelDb.fill(0);
        edges.fill(0);
        if (count == 0) return;
        const double divisions = mode == ChopMode::eighths ? 2 : mode == ChopMode::sixteenths ? 4
                               : mode == ChopMode::triplets ? 3 : 1;
        const auto step = size_t(std::max(1.0, std::round(source->rate * 60 / std::clamp(bpm, 40.0, 240.0) / divisions)));
        if (mode >= ChopMode::beats) count = int(std::min<size_t>(count, (frames - 1) / step + 1));
        edges[size_t(count)] = mode >= ChopMode::beats ? std::min(frames, step * size_t(count)) : frames;
        for (int i = 1; i < count; ++i) {
            const auto index = size_t(i);
            const auto target = frames * index / size_t(count);
            edges[index] = mode >= ChopMode::beats ? step * index : target;
            if (mode != ChopMode::transients) continue;
            const auto radius = frames / size_t(count) / 3;
            const auto hop = size_t(std::max(1.0, source->rate * 0.003));
            const auto begin = std::max(target - radius, edges[index - 1] + 1);
            const auto end = std::min(target + radius, frames - size_t(count - i));
            edges[index] = std::clamp(target, begin, end);
            double strongest = 0.001;
            for (size_t frame = begin; frame < end && frame + hop <= frames; frame += hop) {
                double rise = 0;
                for (size_t k = 0; k < hop; ++k) {
                    rise += std::abs(source->mono[frame + k]);
                    if (frame >= hop) rise -= std::abs(source->mono[frame - hop + k]);
                }
                if (rise / double(hop) > strongest) {
                    strongest = rise / double(hop);
                    edges[index] = frame;
                }
            }
        }
    }

    float at(int pad, double age, int channel = 0) const noexcept {
        if (!source || pad < 0 || pad >= count || !std::isfinite(age) || age < 0) return 0;
        const auto index = size_t(pad);
        if (edges[index] >= edges[index + 1] || edges[index + 1] > source->mono.size()) return 0;
        const auto length = edges[index + 1] - edges[index];
        const auto offset = age * source->rate * ratio(pitch[index]);
        if (offset >= double(length)) return 0;
        const auto position = reverse[index] ? double(edges[index + 1] - 1) - offset
                                             : double(edges[index]) + offset;
        const auto fade = std::min(1.0, std::min(offset + 1, double(length) - offset) / (source->rate * 0.002));
        // Keep interpolation inside the selected slice.
        const auto frame = std::clamp(position, double(edges[index]), double(edges[index + 1] - 1));
        const auto first = size_t(frame);
        const auto second = std::min(first + 1, edges[index + 1] - 1);
        const auto& samples = channel == 1 && source->right.size() == source->mono.size() ? source->right : source->mono;
        const auto value = samples[first] + (samples[second] - samples[first]) * float(frame - double(first));
        const auto level = levelDb[index] == 0 ? 1.0f : std::pow(10.0f, float(levelDb[index]) / 20.0f);
        return shape(value * float(fade) * level);
    }
};
}

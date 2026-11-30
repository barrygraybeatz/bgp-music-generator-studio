#pragma once
#include <algorithm>
#include <array>
#include <cmath>

namespace bgp {
struct SynthPatch {
    enum Control { waveA, waveB, blend, detune, cutoff, attack, decay, sustain, release, lfoRate, lfoDepth, lfoTarget, size };
    inline static constexpr std::array<int, size> defaults{1,2,35,7,65,10,150,75,180,20,25,0};
    inline static constexpr std::array<int, size> minimum{0,0,0,-50,0,1,1,0,5,1,0,0};
    inline static constexpr std::array<int, size> maximum{3,3,100,50,100,500,1000,100,1000,200,100,1};
    std::array<int, size> values = defaults;
    bool enabled = false;
    static constexpr double tau = 6.283185307179586;

    static double wave(int shape, double phase, int harmonics, double rolloff = 1e9) {
        if (shape == 0) return std::sin(phase);
        double signal = 0;
        for (int h = 1; h <= harmonics; ++h) {
            if (shape != 1 && h % 2 == 0) continue;
            const double weight = shape == 2 ? ((h % 4 == 1 ? 1.0 : -1.0) / (h*h))
                                             : 1.0 / h;
            signal += weight * std::min(1.0, rolloff / (h*h)) * std::sin(phase*h);
        }
        return signal * (shape == 1 ? -0.55 : shape == 2 ? 0.81 : 0.90);
    }

    double tail() const { return values[release] / 1000.0; }

    double render(double hz, double age, double releaseAge, double velocity, double sampleRate) const {
        const auto depth = values[lfoDepth] * 0.01;
        const auto lfo = std::sin(tau * (values[lfoRate] * 0.1) * age);
        const auto sweep = values[lfoTarget] == 1 ? depth * lfo * 30 : 0.0;
        const auto colour = 100.0 * std::pow(160.0, std::clamp(values[cutoff] + sweep, 0.0, 100.0) * 0.01);
        const auto frequencyB = hz * std::exp2(values[detune] / 1200.0);
        const auto oscillator = [&](int shape, double frequency) {
            if (frequency >= sampleRate * 0.49) return 0.0;
            const auto harmonicLimit = std::clamp(int(sampleRate * 0.49 / frequency), 1, 12);
            const auto fundamentalGain = std::min(1.0, colour / frequency);
            return shape == 0 ? std::sin(tau * frequency * age) * fundamentalGain
                              : wave(shape, tau * frequency * age, harmonicLimit, colour / frequency);
        };
        const auto held = std::max(0.0, age - releaseAge);
        const auto rise = values[attack] / 1000.0;
        const auto fall = values[decay] / 1000.0;
        const auto level = values[sustain] * 0.01;
        const auto envelope = held < rise ? held / rise : 1.0 - (1.0 - level) * std::min(1.0, (held - rise) / fall);
        const auto releaseGain = std::max(0.0, 1.0 - releaseAge / tail());
        const auto amp = values[lfoTarget] == 0 ? 1.0 - depth * (0.5 + 0.5*lfo) : 1.0;
        const auto mix = values[blend] * 0.01;
        return 0.19 * velocity * envelope * releaseGain * amp
            * ((1.0 - mix) * oscillator(values[waveA], hz) + mix * oscillator(values[waveB], frequencyB));
    }
};
}

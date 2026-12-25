#include "BalancedSynthBank.h"
#include "ContemporarySynthBank.h"
#include <cmath>
#include <iostream>
#include <set>
#include <string>

template <typename Bank>
bool checkBank(const Bank& bank, const char* label) {
    std::set<std::string> names;
    for (const auto& preset : bank) {
        if (!preset.name || !*preset.name || !names.insert(preset.name).second) {
            std::cerr << label << ": duplicate or missing preset name\n";
            return false;
        }
        if (preset.lowNote < 0 || preset.highNote > 127 || preset.lowNote >= preset.highNote) {
            std::cerr << preset.name << ": invalid suggested keyboard range\n";
            return false;
        }
        const auto patch = preset.patch();
        if (!patch.enabled) return false;
        for (std::size_t i = 0; i < patch.values.size(); ++i) {
            if (patch.values[i] < bgp::SynthPatch::minimum[i] ||
                patch.values[i] > bgp::SynthPatch::maximum[i]) {
                std::cerr << preset.name << ": parameter out of range at " << i << '\n';
                return false;
            }
        }
        for (const int sampleRate : {44100, 48000}) {
            for (const int note : {preset.lowNote, (preset.lowNote + preset.highNote) / 2, preset.highNote}) {
                const double frequency = 440.0 * std::exp2((note - 69) / 12.0);
                double energy = 0.0;
                for (int frame = 1; frame <= sampleRate / 4; ++frame) {
                    const double age = double(frame) / sampleRate;
                    const double sample = patch.render(frequency, age, 0.0, 0.8, sampleRate);
                    if (!std::isfinite(sample) || std::abs(sample) > 1.0) {
                        std::cerr << preset.name << ": invalid audio at " << sampleRate << " Hz\n";
                        return false;
                    }
                    energy += sample * sample;
                }
                if (energy <= 1e-5) {
                    std::cerr << preset.name << ": silent preset\n";
                    return false;
                }
            }
        }
    }
    std::cout << label << ": validated " << names.size() << " presets\n";
    return true;
}

int main() {
    return checkBank(bgp::balancedSynthBank, "Balanced") &&
           checkBank(bgp::contemporarySynthBank, "Contemporary") ? 0 : 1;
}

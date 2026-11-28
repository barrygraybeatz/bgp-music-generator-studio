#include "Engine.h"
#include <algorithm>
#include <fstream>
#include <iostream>
#include <string>

int main(int argc, char** argv) {
    using namespace bgp;
    for (int key = 0; key < 12; ++key)
        for (int scale = 0; scale < int(scales.size()); ++scale)
            for (int bars : {4, 32}) {
                Settings s;
                s.key = key; s.scale = scale; s.bars = bars;
                auto pattern = generate(s);
                unsigned seen = 0;
                for (auto n : pattern) {
                    if (!valid(s, n)) return 1;
                    seen |= 1u << n.role;
                    if (n.role < drums) {
                        int pitch = (n.pitch + 12 - key) % 12;
                        if (std::find(scales[scale].begin(), scales[scale].end(), pitch)
                            == scales[scale].end()) return 2;
                    }
                }
                if (seen != 63) return 3;
                s.mask = 1u << melody;
                for (auto n : generate(s)) if (n.role != melody) return 4;
            }
    for (int genre = 0; genre < int(genreNames.size()); ++genre) {
        Settings profile;
        profile.genre = genre;
        profile.tempo = genreTempo(genre);
        auto pattern = generate(profile);
        if (pattern.empty() || !std::all_of(pattern.begin(), pattern.end(),
                [&](auto note) { return valid(profile, note); })) return 6;
    }
    Settings s;
    auto pattern = generate(s);
    auto target = argc > 1 ? std::filesystem::path(argv[1]) : std::filesystem::current_path();
    if (!exportWave(target / "verification.wav", s, pattern)
        || !exportMidi(target / "verification.mid", s, pattern)) return 5;
    std::cout << "672 key/scale/length combinations, 40 genre profiles, track masks, and export writes verified\n";
}

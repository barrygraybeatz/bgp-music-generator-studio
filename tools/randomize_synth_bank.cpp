#include "SynthPatch.h"
#include <iostream>

int main() {
    uint32_t seed;
    while (std::cin >> seed) {
        bgp::SynthPatch patch;
        for (auto& control : patch.values)
            if (!(std::cin >> control)) return 1;
        const auto voiced=patch.randomized(seed,12);
        for (const auto control : voiced.values)
            std::cout << control << ' ';
        std::cout << '\n';
    }
}

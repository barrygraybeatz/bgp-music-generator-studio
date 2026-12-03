#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace bgp {
struct PitchMotion {
    static constexpr int maxHoldCents=100;
    bool enabled=false;
    int glideMs=150, holdRate=12, attackMs=30, sustain=75, releaseMs=180, holdCents=maxHoldCents, range=4;

    static double randomBipolar(uint32_t random) {
        random=(random^(random>>16))*0x85ebca6bu;
        random^=random>>13;
        return double(random&65535)/32767.5-1;
    }

    double offset(int pitch, int from, uint32_t seed, double age, double released) const {
        const double glide=glideMs*.001;
        const double attack=attackMs*.001;
        const double attackLevel=std::min(age/attack,1.0);
        const double level=attackLevel*(1-(1-sustain*.01)*std::clamp((age-attack)/.025,0.0,1.0))
            *std::max(0.0,1-released/(releaseMs*.001));
        if (age>=glide) {
            // Trigger the second envelope at the glide boundary.
            const auto rise=std::min((age-glide)/attack,1.0);
            const auto decay=std::max(0.0,1-(age-glide-attack)/(releaseMs*.001));
            const auto target=range*randomBipolar(seed^0xd1b54a35u);
            return target*rise*std::min(1.0,decay)
                *std::max(0.0,1-released/(releaseMs*.001));
        }
        const auto progress=age/glide;
        const auto held=randomBipolar(seed+(uint32_t(age*holdRate)+1u)*0x9e3779b9u);
        const auto fade=std::min(1.0,(1-progress)*8);
        return (from-pitch)*(1-progress)+held*(std::clamp(holdCents,0,maxHoldCents)/100.0)*level*fade;
    }
};
}

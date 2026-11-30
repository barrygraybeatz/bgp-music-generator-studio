#pragma once
#include "Sampler.h"
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace bgp {
struct GranularTexture {
    Sample source;
    int mode = 0;
    double frame = 0.35, grain = 0.125, scatter = 0.3, pitch = 0;
    unsigned seed = 1;
    static constexpr double duration = 8.0;

    std::array<double,2> at(double time, int transpose=0) const noexcept {
        if (time < 0 || time >= duration || source.mono.empty()) return {};
        const double hop = grain / 4;
        const auto latest = int(time / hop);
        const double length = source.mono.size() / source.rate;
        const double fade = std::min({1.0,time*12,(duration-time)*10});
        const double speed = std::exp2((pitch + transpose) / 12);
        std::array<double,2> result{};
        for (int i=std::max(0,latest-3);i<=latest;++i) {
            const double position = (time-i*hop)/grain;
            if (position >= 1) continue;
            uint32_t hash = (uint32_t(i) + seed * 211u) * 747796405u + 2891336453u;
            hash = ((hash >> ((hash >> 28u) + 4u)) ^ hash) * 277803737u;
            const double noise = double(hash >> 8u) / 16777216.0 - 0.5;
            const double scan = mode==0 ? 0.19*std::sin(i*hop*0.81) : 0.0;
            const double centre = (frame+scan)*length + noise*scatter*std::min(length,mode==2 ? 0.18 : 1.3);
            const double start = centre + (position-0.5)*grain*speed;
            const double window = std::sin(3.141592653589793*position);
            const double offset = mode==1 ? 0.007*std::sin(i*hop*4.3) : 0.0015*noise;
            const auto read = [&](double point) { return source.at(point - std::floor(point/length)*length); };
            const double gain = 0.5 * fade * window * window;
            result[0] += gain * read(start-offset);
            result[1] += gain * read(start+offset);
        }
        return result;
    }
};
struct GranularStack {
    std::array<GranularTexture,3> layers;
    std::array<bool,3> muted{}, locked{};
    std::array<double,2> at(double time, int stem=-1, int transpose=0) const noexcept {
        if (stem>=0) return layers[size_t(stem)].at(time,transpose);
        std::array<double,2> mix{};
        for (size_t i=0;i<layers.size();++i) {
            if (muted[i]) continue;
            const auto voice=layers[i].at(time,transpose);
            for (size_t c=0;c<mix.size();++c) mix[c]+=voice[c]*0.3333333333333333;
        }
        return mix;
    }
};
}

#pragma once
#include "SynthRack.h"

namespace bgp {
struct MixerChannelSettings {
    static constexpr int slots=3;
    std::array<int,slots> inserts{};
    bool group=false;
};

class MixerRack {
public:
    using Stereo=SynthRack::Stereo;

    void prepare(double rate) { rack.prepare(rate); }
    void reset() { rack.reset(); }

    void configure(const MixerChannelSettings& settings) {
        if (settings.inserts==inserts) return;
        inserts=settings.inserts;
        SynthRackSettings config;
        int next=0;
        for (auto id : inserts) {
            if (id<=0 || id>SynthRackSettings::size || config.wet[id-1]) continue;
            config.order[next++]=id-1;
            config.wet[id-1]=id-1==SynthRackSettings::eq || id-1==SynthRackSettings::compressor ? 100 : 35;
        }
        for (int effect=0;effect<SynthRackSettings::size;++effect)
            if (!config.wet[effect]) config.order[next++]=effect;
        enabled=config.enabled();
        rack.reset();
        rack.configure(config);
    }

    Stereo process(Stereo signal) { return enabled ? rack.process(signal) : signal; }

private:
    SynthRack rack;
    std::array<int,MixerChannelSettings::slots> inserts{};
    bool enabled=false;
};
}

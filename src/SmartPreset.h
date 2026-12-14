#pragma once

#include "SynthPatch.h"
#include "SynthRack.h"

namespace bgp {
struct SmartPreset {
    enum Category { bass, bells, plucks, keys, leads, pads, strings, brass, count };
    enum Control { brightness, weight, motion, texture, space, controls };
    inline static constexpr std::array<const char*,count> categories{
        "Bass","Bells","Plucks","Keys","Leads","Pads","Strings","Brass"};
    inline static constexpr std::array<const char*,controls> labels{
        "Brightness","Weight","Motion","Texture","Space"};
    std::array<int,controls> values{50,50,30,25,20};

    SynthPatch buildSynth(Category category,int genre,uint32_t seed,const SynthPatch& previous) const {
        using P=SynthPatch;
        constexpr P::SoundType types[]{P::bassSound,P::pluckSound,P::pluckSound,P::keysSound,
                                      P::leadSound,P::padSound,P::padSound,P::leadSound};
        auto patch=P::generateSound(genre,types[category],seed,previous);
        auto& v=patch.values;
        const bool open=previous.values[P::cutoff]<=values[brightness];
        const auto unit=[seed](uint32_t lane) { return (P::randomBipolar(seed,lane)+1.)*.5; };
        if (category==bells) {
            v[P::waveA]=open ? P::fm : P::additive;
            v[P::waveB]=open ? P::sine : P::triangle;
            v[P::attack]=open ? 2 : 8;
            v[P::decay]=open ? 255+int(unit(41)*130) : 490+int(unit(41)*170);
            v[P::sustain]=5;
        } else if (category==strings || category==brass) {
            v[P::waveA]=open ? P::saw : P::wavetable;
            v[P::waveB]=category==strings ? P::triangle : P::square;
            v[P::attack]=category==strings ? (open ? 100 : 220) : (open ? 15 : 40);
            v[P::sustain]=76;
        }
        const int shading=8+int(unit(42)*10);
        v[P::cutoff]=std::clamp(values[brightness]+(open ? shading : -shading),3,100);
        v[P::waveC]=P::sine;
        v[P::levelC]=values[weight]*45/100;
        v[P::lfoDepth]=values[motion]*(open ? 83 : 49)/100;
        v[P::lfoDepth2]=values[motion]/4;
        v[P::lfoDepth3]=values[motion]/8;
        v[P::blend]=std::clamp(v[P::blend]/2+values[texture]/3,3,65);
        v[P::release]=std::clamp((v[P::release]+values[space]*6)/2,35,1000);
        return patch;
    }

    SynthPatch buildResonator(Category category,uint32_t seed,const SynthPatch& previous) const {
        auto patch=previous.generateResonator(seed);
        auto& r=patch.resonator;
        if (!(r.locks&Resonator::toneLock)) {
            constexpr int materialPairs[][2]{{0,1},{2,3},{0,1},{0,1},{2,3},{0,2},{0,0},{3,1}};
            const auto& pair=materialPairs[category];
            r.values[Resonator::material]=pair[unsigned(r.values[Resonator::material])%2];
            const int jitter=int(SynthPatch::randomBipolar(seed,89)*7);
            r.values[Resonator::strike]=std::clamp(74-values[brightness]*6/10+jitter,8,85);
            const int base=category==plucks || category==bass ? 150 : 450;
            r.values[Resonator::decay]=std::clamp(base+values[weight]*5+values[space]*9+
                                                   r.values[Resonator::decay]/5,80,2200);
        }
        if (!(r.locks&Resonator::rhythmLock))
            r.values[Resonator::motion]=values[motion];
        if (!(r.locks&Resonator::tuningLock))
            r.values[Resonator::tuning]=0;
        return patch;
    }

    void shapeRack(SynthRackSettings& rack) const {
        using R=SynthRackSettings;
        rack.wet[R::eq]=std::min(85,std::abs(values[brightness]-50)+std::abs(values[weight]-50));
        rack.amount[R::eq]=std::clamp(50+(values[brightness]-values[weight])/2,0,100);
        rack.wet[R::distortion]=values[texture]*48/100;
        rack.amount[R::distortion]=10+values[texture]/2;
        rack.wet[R::chorus]=values[motion]*36/100;
        rack.amount[R::chorus]=values[motion];
        rack.wet[R::reverb]=values[space]*48/100;
        rack.amount[R::reverb]=30+values[space]/2;
        rack.wet[R::delay]=values[space]/5;
    }

    struct Preview {
        double peak=0., power=0.;
        int frames=0;
        bool finite=true;

        void add(double left,double right) {
            if (!std::isfinite(left) || !std::isfinite(right)) { finite=false; return; }
            peak=std::max({peak,std::abs(left),std::abs(right)});
            power+=(left*left+right*right)*.5;
            ++frames;
        }

        // Keep transient patches below the peak ceiling while aiming for a
        // comparable average level. A zero result asks the caller to retry.
        int gain() const {
            if (!finite || frames==0 || peak<.001) return 0;
            const auto rms=std::sqrt(power/frames);
            const auto multiplier=std::min({4.,.12/std::max(rms,.0001),.72/peak});
            return rms*multiplier>=.008 ? int(std::round(multiplier*1000.)) : 0;
        }
    };
};
}

#pragma once
#include "SampleChops.h"

namespace bgp {
struct ChopVoice {
    int pad=-1, choke=-1;
    double age=0;
    float velocity=0, state=0;
    int transpose=0;
    bool pickup=false;
    float filterOverride=0, rightState=0;

    std::array<float,2> next(const ChopBank& bank,double rate,double speed) {
        const auto& sound=bank.pads[pad];
        const auto playback=speed*std::exp2((sound.pitch+transpose)/12.);
        const auto cutoff=std::min<double>(filterOverride>0 ? filterOverride : sound.cutoff,rate*.45);
        const auto coefficient=float(-std::expm1(-6.283185307179586*cutoff/rate));
        const auto left=bank.at(pad,age,playback,pickup,0);
        const auto right=bank.stereoSource ? bank.at(pad,age,playback,pickup,1) : left;
        state+=coefficient*(left-state);
        rightState+=coefficient*(right-rightState);
        const auto fade=choke<0 ? 1.f : float(choke)/float(std::max(1.,std::round(rate*.005)));
        const auto gain=sound.gain*velocity*fade;
        age+=playback/rate;
        if ((choke>=0 && --choke<=0) || age*bank.source.rate>=bank.length(pad)) pad=-1;
        return {state*gain*std::sqrt(1.f-sound.pan),rightState*gain*std::sqrt(1.f+sound.pan)};
    }
};

template<size_t N>
void startChopVoice(std::array<ChopVoice,N>& voices,ChopVoice voice,bool polyphonic,double rate) {
    if (!polyphonic)
        for (auto& playing:voices)
            if (playing.pad>=0 && playing.choke<0) playing.choke=int(std::max(1.,std::round(rate*.005)));
    const auto free=std::find_if(voices.begin(),voices.end(),[](const auto& v){return v.pad<0;});
    if (free!=voices.end()) *free=voice;
}

struct FlipHit {
    int tick,pad,velocity,transpose;
    bool pickup;
    float cutoff;
};

inline std::vector<FlipHit> makeChopFlip(const ChopBank& bank,int genre,unsigned variation) {
    std::vector<FlipHit> hits;
    if (!bank.count) return hits;
    const auto longPad=[&] {
        int longest=0;
        for (int pad=1;pad<bank.count;++pad)
            if (bank.length(pad)>bank.length(longest)) longest=pad;
        return longest;
    }();
    for (int bar=0;bar<4;++bar) {
        const auto add=[&](int step,int pad,int velocity,int pitch=0,bool reverse=false,float cutoff=0) {
            const int swing=genre==0 && step%4==2 ? 38+int(variation%5)*4 : 0;
            hits.push_back({bar*1920+step*60+swing,pad%bank.count,velocity,pitch,reverse,cutoff});
        };
        const int alt=1+int(variation%unsigned(bank.count));
        switch (genre) {
            case 0:
                add(0,0,110); add(2,0,82); add(6,1,100); add(10,alt,92);
                add(bar%2 ? 24 : 16,longPad,112);
                break;
            case 1:
                add(0,0,115,-3); add(12,alt,93,-4); add(20,0,106,-3);
                if (bar%2) for (int step=28;step<32;++step) add(step,alt,80+4*(step-28),-5);
                break;
            case 2:
                add(0,longPad,102); add(12,alt,77,0,true);
                add(16,alt+1,97); add(28,0,76,0,true);
                break;
            case 3:
                for (int step=0;step<32;step+=(variation%2 ? 2 : 4))
                    add(step,step/4+bar+alt,step%8 ? 87 : 107,0,false,500.f+320.f*(step+bar*4));
                break;
        }
    }
    return hits;
}
}

#pragma once
#include "Atmosphere.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace bgp {
struct SynthRackSettings {
    enum Effect { distortion, chorus, phaser, flanger, delay, reverb, eq, compressor, granular, size };
    inline static constexpr std::array<const char*,size> names{
        "Distortion","Chorus","Phaser","Flanger","Delay","Reverb","EQ","Compressor","Granular"};
    std::array<int,size> wet{};
    std::array<int,size> amount{35,45,50,45,45,50,50,45,45};
    std::array<int,size> order{0,1,2,3,4,5,6,7,8};
    std::array<int,4> atmosphere{62,45,56,0};
    void varyAtmosphere(unsigned seed,int mix) {
        for (size_t i=0;i<3;++i) {
            const int value=25+int((seed>>(i*5))%61);
            atmosphere[i]=value==atmosphere[i] ? value+1 : value;
        }
        atmosphere[3]=mix;
    }
    void varyGranular(unsigned seed,int intensity,bool required=false) {
        constexpr std::array<int,6> profiles{8,24,40,56,72,88};
        auto choice=seed%profiles.size();
        if (wet[granular] && std::abs(profiles[choice]-amount[granular])<9)
            choice=(choice+1)%profiles.size();
        amount[granular]=profiles[choice]+int((seed/7)%9)-4;
        wet[granular]=required ? std::clamp(intensity,20,85) : std::clamp(intensity,0,85);
    }
    bool enabled() const { return atmosphere[3]>0 || std::any_of(wet.begin(),wet.end(),[](int v){return v!=0;}); }
};

class SynthRack {
public:
    using Stereo=std::array<double,2>;
    void prepare(double rate) {
        sampleRate=rate;
        atmosphere.prepare(rate);
        slots[SynthRackSettings::chorus].line.resize(size_t(rate*0.026)+3);
        slots[SynthRackSettings::flanger].line.resize(size_t(rate*0.007)+3);
        slots[SynthRackSettings::delay].line.resize(size_t(rate*0.82)+3);
        slots[SynthRackSettings::reverb].line.resize(size_t(rate*0.084)+3);
        slots[SynthRackSettings::granular].line.resize(size_t(rate*0.30)+3);
        reset();
    }
    void reset() {
        atmosphere.reset();
        for (auto& slot : slots) {
            slot.head=slot.valid=0;
            slot.phase=0;
            slot.memory={};
            slot.allpass={};
        }
    }
    void configure(const SynthRackSettings& settings) { config=settings; }
    void setEighthDelay(bool enabled,double bpm) {
        eighthDelay=enabled ? 30./std::max(40.,bpm) : 0.;
    }
    Stereo process(Stereo signal) {
        using S=SynthRackSettings;
        constexpr double tau=6.283185307179586;
        for (const int effect : config.order) {
            if (!config.wet[effect]) {
                if (effect==S::granular) slots[effect].valid=0;
                continue;
            }
            auto& slot=slots[effect];
            const auto dry=signal;
            const double amount=config.amount[effect]*0.01;
            const double mix=config.wet[effect]*0.01;
            Stereo feedback{};
            const bool modulated=effect==S::chorus || effect==S::phaser || effect==S::flanger;
            for (size_t c=0;c<2;++c) {
                const double x=dry[c];
                const double motion=modulated ? std::sin(slot.phase+c*0.7) : 0;
                double y=x;
                switch (effect) {
                    case S::granular: {
                        // Crossfade overlapping grains sampled from the live FX input.
                        constexpr std::array<double,6> speeds{.5,1.5,-.65,2.,.75,-1.25};
                        const auto style=std::min<size_t>(5,size_t(config.amount[effect])*6/100);
                        const double cycle=sampleRate*(.028+.09*amount);
                        const double travel=(1-speeds[style])*cycle;
                        const double base=sampleRate*.008+std::max(0.,-travel);
                        const double ready=base+std::max(0.,travel)+2;
                        if (slot.valid<=ready) break;
                        y=0;
                        for (int grain=0;grain<3;++grain) {
                            const double t=slot.phase+grain/3.+c*.041*amount;
                            const double phase=t-std::floor(t);
                            y+=read(slot,base+phase*travel,c)*(1-std::cos(tau*phase))/3.;
                        }
                        const double fade=std::min(1.,(slot.valid-ready)/(sampleRate*.012));
                        y=x+(y-x)*fade;
                        break;
                    }
                    case S::distortion: y=std::tanh(x*(1+12*amount)); break;
                    case S::chorus:
                        y=0.55*x+0.45*read(slot,sampleRate*(0.017+(0.001+amount*0.007)*motion),c);
                        break;
                    case S::phaser: {
                        const double coefficient=0.18+0.63*amount*(0.5+0.5*motion);
                        for (auto& stage : slot.allpass) {
                            const double next=stage[c]-coefficient*y;
                            stage[c]=y+coefficient*next;
                            y=next;
                        }
                        y=(x+y)*0.5;
                        break;
                    }
                    case S::flanger:
                        feedback[c]=0.48*read(slot,sampleRate*(0.0035+(0.0008+0.0024*amount)*motion),c);
                        y=0.6*x+feedback[c];
                        break;
                    case S::delay:
                        y=read(slot,sampleRate*(eighthDelay>0 ? eighthDelay : (0.065+amount*0.52)*(1+c*0.07)),c);
                        feedback[c]=y*0.43;
                        break;
                    case S::reverb:
                        y=0.43*read(slot,sampleRate*(0.031+c*0.007),c)
                         +0.32*read(slot,sampleRate*(0.052+c*0.011),1-c)
                         +0.25*read(slot,sampleRate*0.083,c);
                        feedback[c]=y*(0.28+0.57*amount);
                        break;
                    case S::eq:
                        slot.memory[c]+=std::min(1.0,3500/sampleRate)*(x-slot.memory[c]);
                        y=x+(2*amount-1)*(x-slot.memory[c])*0.9;
                        break;
                    case S::compressor:
                        slot.memory[c]+=(std::abs(x)-slot.memory[c])*
                            (std::abs(x)>slot.memory[c] ? 0.018 : 0.00045)*44100/sampleRate;
                        y=x/(1+std::max(0.0,slot.memory[c]-(0.4-amount*0.37))*amount*12);
                        break;
                }
                signal[c]=x+mix*(y-x);
            }
            if (!slot.line.empty()) {
                slot.line[slot.head]={dry[0]+feedback[0],dry[1]+feedback[1]};
                slot.head=(slot.head+1)%slot.line.size();
                slot.valid=std::min(slot.valid+1,slot.line.size()-1);
            }
            if (effect==S::granular) {
                slot.phase+=1./(sampleRate*(.028+.09*amount));
                if (slot.phase>=1.) slot.phase-=1.;
            }
            if (modulated) {
                slot.phase+=tau*(0.16+0.9*amount)/sampleRate;
                if (slot.phase>=tau) slot.phase-=tau;
            }
        }
        const auto& room=config.atmosphere;
        return atmosphere.process(signal,room[0]*.01,room[1]*.01,room[2]*.01,room[3]*.01);
    }

private:
    struct Slot {
        std::vector<Stereo> line;
        size_t head=0, valid=0;
        double phase=0;
        Stereo memory{};
        std::array<Stereo,4> allpass{};
    };
    static double read(const Slot& slot,double delay,size_t channel) {
        if (slot.line.empty() || delay<1 || delay+1>double(slot.valid)) return 0;
        const auto offset=size_t(delay);
        const auto length=slot.line.size();
        const auto index=(slot.head+length-offset)%length;
        const auto fraction=delay-double(offset);
        return slot.line[index][channel]*(1-fraction)+slot.line[(index+length-1)%length][channel]*fraction;
    }
    SynthRackSettings config;
    Atmosphere atmosphere;
    std::array<Slot,SynthRackSettings::size> slots;
    double sampleRate=44100,eighthDelay=0.;
};
}

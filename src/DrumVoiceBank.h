#pragma once
#include "Engine.h"
#include <algorithm>
#include <array>
#include <cmath>

namespace bgp {
class DrumVoiceBank {
public:
    void prepare(double rate) { sampleRate=rate; reset(); }
    void reset() { voices={}; }
    struct Hit {
        int pitch=36,velocity=100,bus=0,gain=100,pan=0,tune=0,decay=100;
        const Sample* sample=nullptr;
    };
    static Hit fromPattern(const Settings& settings,const Note& note,int pad,int bus,const Sample* sample) {
        const auto index=size_t(std::clamp(pad,0,15));
        Hit hit{note.pitch,note.velocity,bus,settings.drumPadVolume[index],settings.drumPadPan[index],
            settings.drumPadPitch[index]+note.drumTune+(note.hatMidiPitch<0 ? 0 : note.hatMidiPitch-hatRootMidiPitch),
            settings.drumPadDecay[index],sample};
        if (const int hat=hatSoundLane(note.pitch);hat>=0) {
            const auto& sound=settings.hatSounds[size_t(hat)];
            hit.tune+=sound.tune;
            hit.gain=hit.gain*sound.level/100;
        }
        if (!sample && settings.drumSound>=4) {
            const auto variant=settings.drumSound-4;
            const auto generated=variant==5 ? settings.drumKitTake : unsigned(variant);
            constexpr int decay[]{62,84,100,138,180};
            constexpr int tuning[]{-4,-2,0,2,4};
            const auto color=(generated+unsigned(settings.genre)*3u+unsigned(pad)*2u)%5;
            hit.decay=std::clamp(hit.decay*decay[color]/100,10,200);
            hit.tune+=tuning[(color+generated/5)%5];
            if (variant==5) {
                hit.decay=std::clamp(hit.decay+int((generated/3+unsigned(pad)*7u)%31)-15,10,200);
                hit.tune+=int((generated/7+unsigned(pad))%5)-2;
            }
        }
        return hit;
    }
    void trigger(const Hit& hit) {
        const int pitch=gmDrumNote(hit.pitch);
        if (pitch==42)
            for (auto& voice:voices)
                if (voice.active && gmDrumNote(voice.hit.pitch)==46) {
                    if (voice.hit.sample) {
                        if (!voice.choke) voice.choke=std::max(1,int(sampleRate*.005));
                    } else voice.active=false;
                }
        auto* target=&voices.front();
        for (auto& voice:voices) {
            if (!voice.active) { target=&voice; break; }
            if (voice.age>target->age) target=&voice;
        }
        *target={};
        auto& voice=*target;
        voice.active=true;
        voice.hit=hit;
        voice.random=++sequence*2654435761u;
        voice.ratio=std::exp2(hit.tune/12.0);
        voice.gain=(hit.gain*.01)*(hit.velocity/127.0);
        voice.left=std::sqrt(1.0-hit.pan*.01);
        voice.right=std::sqrt(1.0+hit.pan*.01);
        const double decay=std::max(.15,hit.decay*.01);
        if (hit.sample) {
            voice.duration=hit.sample->mono.size()/(hit.sample->rate*voice.ratio);
            if (decay<1) voice.duration*=decay;
        } else {
            switch (pitch) {
                case 36: voice.duration=decay<=1 ? .2*decay : .2+1.3*(decay-1); break;
                case 38: voice.duration=.22*decay; break;
                case 39: voice.duration=.27*decay; break;
                case 42: voice.duration=.06*decay; break;
                case 46: voice.duration=.42*decay; break;
                default: voice.duration=.24*decay; break;
            }
        }
        voice.first.configure(sampleRate,pitch==39 ? 1200. : pitch==38 ? 2200. : 7000.,pitch!=38 && pitch!=39);
        voice.second.configure(sampleRate,7000.,true);
    }
    template<class Output> void render(Output&& output) {
        for (auto& voice:voices) {
            if (!voice.active) continue;
            double value;
            if (voice.hit.sample) {
                value=.25*voice.hit.sample->at(voice.age*voice.ratio);
                const double fade=std::min(.004,voice.duration*.25);
                if (fade>0 && voice.age>voice.duration-fade)
                    value*=std::clamp((voice.duration-voice.age)/fade,0.,1.);
            } else value=synthesize(voice);
            if (voice.choke>0) {
                value*=std::clamp(voice.choke/(sampleRate*.005),0.,1.);
                if (--voice.choke==0) voice.active=false;
            }
            value*=voice.gain;
            output(voice.hit.bus,value*voice.left,value*voice.right);
            voice.age+=1./sampleRate;
            if (voice.age>=voice.duration) voice.active=false;
        }
    }
    static double limit(double value) {
        const double magnitude=std::abs(value);
        return magnitude<=.8 ? value : std::copysign(.8+.2*std::tanh((magnitude-.8)/.2),value);
    }

private:
    static constexpr double tau=6.2831853071795864769;
    struct Filter {
        double b0=0,b1=0,b2=0,a1=0,a2=0,z1=0,z2=0;
        void configure(double rate,double hz,bool highpass) {
            const double w=tau*std::min(hz,rate*.42)/rate;
            const double cosine=std::cos(w),alpha=std::sin(w)/1.41421356237;
            const double norm=1./(1.+alpha);
            b0=(highpass ? (1.+cosine)*.5 : alpha)*norm;
            b1=highpass ? -2*b0 : 0.;
            b2=highpass ? b0 : -b0;
            a1=-2*cosine*norm;
            a2=(1-alpha)*norm;
        }
        double process(double input) {
            const double out=b0*input+z1;
            z1=b1*input+z2-a1*out;
            z2=b2*input-a2*out;
            return out;
        }
    };
    struct Voice {
        Hit hit;
        Filter first,second;
        std::array<double,6> metal{};
        double age=0,duration=0,phase=0,ratio=1,gain=1,left=1,right=1;
        uint32_t random=1;
        int choke=0;
        bool active=false;
    };
    std::array<Voice,16> voices{};
    double sampleRate=44100.;
    uint32_t sequence=0;
    double oscillator(Voice& voice,double hz) const {
        voice.phase+=hz*voice.ratio/sampleRate;
        voice.phase-=std::floor(voice.phase);
        return std::sin(tau*voice.phase);
    }
    double synthesize(Voice& voice) const {
        const double age=voice.age;
        const double tail=std::exp(-6.*age/std::max(.001,voice.duration));
        voice.random^=voice.random<<13;
        voice.random^=voice.random>>17;
        voice.random^=voice.random<<5;
        const double noise=voice.random*(2./4294967295.)-1.;
        switch (gmDrumNote(voice.hit.pitch)) {
            case 36: {
                const double body=oscillator(voice,50.+100.*std::exp(-age/.018));
                return .69*std::tanh(body*1.7)*std::min(1.,age/.001)*tail;
            }
            case 38: {
                const double body=oscillator(voice,140.+80.*std::exp(-age/.012));
                return .40*body*std::exp(-age/.024)+.78*voice.first.process(noise)*tail;
            }
            case 39: {
                double burst=.26*tail;
                for (int i=0;i<3;++i) if (age>=.010*i) burst+=std::exp(-(age-.010*i)/.0035);
                return .8*voice.first.process(noise)*burst;
            }
            case 42: case 46: {
                constexpr double frequencies[]{205.,304.,369.,522.,540.,800.};
                double metallic=0;
                for (size_t i=0;i<voice.metal.size();++i) {
                    auto& phase=voice.metal[i];
                    phase+=frequencies[i]*voice.ratio/sampleRate;
                    phase-=std::floor(phase);
                    metallic+=phase<.5 ? 1. : -1.;
                }
                return .75*voice.second.process(voice.first.process(.13*metallic+.42*noise))*tail;
            }
            default:
                return bgp::voice(drums,voice.hit.pitch,age*voice.ratio,0,tail,0);
        }
    }
};
}

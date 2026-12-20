#pragma once
#include "SampleChops.h"

#include <random>

namespace bgp {
class LoopFlip {
public:
    struct Step {
        int slice=0;
        bool reverse=false, rest=false, locked=false;
        float pitch=0, nudge=0, gate=1, filter=0, tape=0;
        int repeat=1, mode=0, effect=0;
        float effectMix=.5f;
    };
    using Pattern=std::array<Step,32>;
    struct Settings {
        double sourceBpm=120, targetBpm=120, downbeat=0;
        int bars=0, slices=16;
        bool tight=false;
        float tune=0, fine=0, level=0;
    };
    Settings settings;
    Pattern pattern{};

    void reset() {
        for (size_t i=0;i<pattern.size();++i) {
            pattern[i]={};
            pattern[i].slice=int(i);
        }
    }

    void align(const Sample& source) {
        const auto& samples=source.mono;
        if (samples.empty()) return;
        const auto peak=std::abs(*std::max_element(samples.begin(),samples.end(),
            [](float a,float b) { return std::abs(a)<std::abs(b); }));
        const auto first=std::find_if(samples.begin(),samples.end(),
            [peak](float sample) { return std::abs(sample)>peak*.015f; });
        settings.downbeat=first==samples.end() ? 0. : double(std::distance(samples.begin(),first))/source.rate;
        const size_t hop=std::max<size_t>(1,size_t(source.rate*.01));
        std::vector<double> onsets(samples.size()/hop);
        double previous=0;
        for (size_t i=0;i<onsets.size();++i) {
            double energy=0;
            for (size_t k=0;k<hop;++k) energy+=std::abs(samples[i*hop+k]);
            onsets[i]=std::max(0.,energy-previous);
            previous=energy;
        }
        double best=.38;
        for (int lag=30;lag<=100 && lag*3<int(onsets.size());++lag) {
            double cross=0, a=0, b=0;
            for (size_t i=size_t(lag);i<onsets.size();++i) {
                const auto x=onsets[i],y=onsets[i-size_t(lag)];
                cross+=x*y; a+=x*x; b+=y*y;
            }
            const double score=cross/std::max(1.e-9,std::sqrt(a*b));
            if (score<=best) continue;
            best=score;
            settings.sourceBpm=60*source.rate/(hop*lag);
        }
    }

    void generate(float rearrange,float reverse,float morph,float pocket,float variation,uint32_t seed) {
        std::mt19937 random(seed);
        std::uniform_real_distribution<float> chance(0,1);
        std::uniform_int_distribution<int> slice(0,settings.slices-1);
        for (int i=0;i<settings.slices;++i) {
            auto& step=pattern[size_t(i)];
            if (step.locked) continue;
            const auto prior=step;
            step={};
            // The generator changes the arrangement, while manual processing stays on its pad.
            step.effect=prior.effect;
            step.effectMix=prior.effectMix;
            step.filter=prior.filter;
            step.tape=prior.tape;
            step.slice=chance(random)<rearrange ? slice(random) : i;
            step.reverse=chance(random)<reverse;
            if (chance(random)<morph) {
                step.mode=1+int(random()%3);
                step.pitch=float(int(random()%13)-6);
            }
            step.nudge=(chance(random)-.5f)*.045f*pocket;
            step.rest=chance(random)<variation*.18f;
            if (chance(random)<variation*.45f) step.repeat=2+int(random()%3);
        }
    }

    struct ChopLayout {
        double start=0;
        double expectedSpan=0;
        double sourceSpan=0;
        int bars=0;
        int count=0;
        std::array<double,33> edges{};
    };

    ChopLayout chopLayout(const Sample& source) const {
        if (source.mono.empty() || source.rate<=0) return {};
        const double sourceBpm=std::clamp(settings.sourceBpm,40.,240.);
        const double start=std::clamp(settings.downbeat,0.,double(source.mono.size()-1)/source.rate);
        const double available=double(source.mono.size())/source.rate-start;
        const int bars=settings.bars ? settings.bars : std::clamp(int(std::lround(available*sourceBpm/240.)),1,16);
        const int count=std::clamp(settings.slices,1,32);
        const double expectedSourceSpan=bars*240./sourceBpm;
        const double sourceSpan=std::min(available,expectedSourceSpan);
        const double sliceDuration=sourceSpan/count;
        std::array<double,33> edges{};
        for (int i=1;i<=count;++i) edges[size_t(i)]=i*sliceDuration;
        if (settings.tight) {
            const size_t hop=std::max<size_t>(1,size_t(source.rate*.006));
            for (int i=1;i<count;++i) {
                const auto center=size_t((start+edges[size_t(i)])*source.rate);
                const auto radius=size_t(std::min(.075,sliceDuration*.22)*source.rate);
                const auto first=std::max(hop,center>radius ? center-radius : 0);
                const auto last=std::min(center+radius,source.mono.size());
                double strongest=.012*hop;
                for (auto frame=first;frame+hop<last;frame+=hop) {
                    double rise=0;
                    for (size_t k=0;k<hop;++k)
                        rise+=std::abs(source.mono[frame+k])-std::abs(source.mono[frame-hop+k]);
                    if (rise<=strongest) continue;
                    strongest=rise;
                    edges[size_t(i)]=frame/source.rate-start;
                }
            }
        }
        return {start,expectedSourceSpan,sourceSpan,bars,count,edges};
    }

    Sample render(const Sample& source) const {
        Sample result;
        result.rate=source.rate;
        const auto [start,expectedSourceSpan,sourceSpan,bars,count,edges]=chopLayout(source);
        if (count==0) return result;
        const double sourceBpm=std::clamp(settings.sourceBpm,40.,240.);
        const double tempo=std::clamp(settings.targetBpm,40.,240.);
        const bool partialLoop=sourceSpan+1./source.rate<expectedSourceSpan;
        const double outputSpan=bars*240./tempo;
        const auto frames=size_t(std::ceil(outputSpan*source.rate));
        result.mono.resize(frames);
        const double duration=outputSpan/count;
        const float gain=std::pow(10.f,settings.level/20.f);
        for (int i=0;i<count;++i) {
            const auto& step=pattern[size_t(i)];
            if (step.rest) continue;
            const double begin=i*duration+(settings.tight ? 0.f : step.nudge);
            const double part=duration/std::clamp(step.repeat,1,8);
            const double pitch=std::exp2((settings.tune+settings.fine*.01+step.pitch)/12.);
            const int sourceSlice=std::clamp(step.slice,0,count-1);
            const double sliceStart=edges[size_t(sourceSlice)];
            const double sliceLength=edges[size_t(sourceSlice+1)]-sliceStart;
            const auto first=size_t(std::max(0.,std::ceil(begin*source.rate)));
            const auto last=std::min(frames,size_t(std::max(0.,std::ceil((begin+duration)*source.rate))));
            float low=0, envelope=0, sweepLow=0;
            const bool temporal=step.effect==3 || step.effect==4;
            const auto delayLength=[&](double seconds) {
                return std::max<size_t>(1,size_t(source.rate*seconds));
            };
            const size_t echoFrames=delayLength(std::min(60/tempo*.375,part*.48));
            const size_t roomFrames=delayLength(std::min(.071,part*.60));
            const bool modulation=step.effect==9 || step.effect==10;
            std::vector<float> delay(step.effect==3 ? echoFrames : step.effect==4 ? roomFrames
                : modulation ? delayLength(.032)+2 : 0);
            const float attack=float(1-std::exp(-1/(source.rate*.005)));
            const float release=float(1-std::exp(-1/(source.rate*.075)));
            size_t delayCursor=0;
            for (size_t f=first;f<last;++f) {
                const double t=std::max(0.,std::fmod(double(f)/source.rate-begin,part));
                const double gate=part*step.gate;
                if (t>=gate && !temporal) continue;
                const double progress=t/part;
                const bool mapTiming=partialLoop || step.mode==1 || step.mode==2 || settings.tight || tempo!=sourceBpm;
                double offset=(mapTiming ? progress*sliceLength : t)*pitch;
                if (step.mode==2) offset=std::fmod(offset,sliceLength);
                if (step.mode==3) {
                    constexpr double grain=.025;
                    offset=progress*sliceLength+std::fmod(t,grain)*(pitch-1);
                }
                offset*=1-step.tape*progress*.8;
                const auto read=[&](double position) {
                    if (position<0 || position>=sliceLength) return 0.f;
                    if (step.reverse) position=std::max(0.,sliceLength-1/source.rate-position);
                    return source.at(start+sliceStart+position);
                };
                float input=read(offset);
                if ((tempo!=sourceBpm || settings.tight || step.mode==1) && step.mode<=1) {
                    const double grain=std::min(.035,part*.5);
                    const double phase=std::fmod(t,grain)/grain;
                    const double slope=sliceLength/part;
                    const double anchor=(t-phase*grain)*slope;
                    const auto current=read(anchor+phase*grain*pitch);
                    const auto prior=read(std::max(0.,anchor-grain*slope)+(phase+1)*grain*pitch);
                    const float blend=float((1-std::cos(phase*3.141592653589793))*.5);
                    input=prior+(current-prior)*blend;
                }
                low+=(input-low)*(1-step.filter*.94f);
                const float fade=float(std::clamp(std::min(t,gate-t)/.003,0.,1.));
                const float dry=temporal ? low*fade : low;
                float wet=dry;
                switch (step.effect) {
                    case 1: wet=std::tanh(low*4.f); break;
                    case 2: wet=std::round(low*15.f)/15.f; break;
                    case 3: {
                        wet=delay[delayCursor];
                        delay[delayCursor]=dry+wet*.46f;
                        delayCursor=(delayCursor+1)%delay.size();
                        break;
                    }
                    case 4: {
                        const auto tap=[&](double ratio) {
                            const auto lag=std::max<size_t>(1,size_t(delay.size()*ratio));
                            return delay[(delayCursor+delay.size()-lag)%delay.size()];
                        };
                        wet=tap(.31)*.44f+tap(.51)*.31f+tap(.73)*.19f+tap(1.)*.13f;
                        delay[delayCursor]=low+wet*.58f;
                        delayCursor=(delayCursor+1)%delay.size();
                        break;
                    }
                    case 5: {
                        if (sliceLength<=0) break;
                        constexpr double pi=3.141592653589793;
                        const double span=std::min(.026,part*.5);
                        const double half=span*.5;
                        const auto grain=[&](double shift) {
                            const double grainTime=std::floor((t+shift)/span)*span-shift;
                            const double phase=std::clamp((t-grainTime)/span,0.,1.);
                            const double anchor=std::max(0.,grainTime)*sliceLength/part;
                            const double position=std::fmod(anchor+phase*span*pitch*1.5,sliceLength);
                            const float window=float(.5-.5*std::cos(2*pi*phase));
                            return read(position)*window;
                        };
                        wet=grain(0)+grain(half);
                        break;
                    }
                    case 6:
                    case 7:
                    case 8: {
                        // Divide one beat into two, three or four equal hits.
                        const double grid=60/tempo/(step.effect-4);
                        const double cycle=std::fmod(t,grid);
                        const double window=std::min(.004,grid*.1);
                        const float edge=float(std::clamp(std::min(cycle,grid-cycle)/window,0.,1.));
                        const double scale=mapTiming ? sliceLength/part : 1.;
                        wet=read(cycle*scale*pitch)*edge;
                        break;
                    }
                    case 9:
                    case 10: {
                        const bool chorus=step.effect==9;
                        constexpr double tau=6.283185307179586;
                        const double age=double(f)/source.rate-begin;
                        const double lfo=std::sin(tau*(chorus ? .68 : .29)*age);
                        const double seconds=chorus ? .016+.005*lfo : .003+.002*lfo;
                        const double position=std::clamp(seconds*source.rate,1.,double(delay.size()-2));
                        const auto lag=size_t(position);
                        const auto index=(delayCursor+delay.size()-lag)%delay.size();
                        const float delayed=delay[index]+(delay[(index+delay.size()-1)%delay.size()]-delay[index])*float(position-lag);
                        delay[delayCursor]=low+(chorus ? 0.f : delayed*.42f);
                        delayCursor=(delayCursor+1)%delay.size();
                        wet=low*.54f+delayed*.46f;
                        break;
                    }
                    case 11: {
                        const float peak=std::abs(low);
                        envelope+=(peak-envelope)*(peak>envelope ? attack : release);
                        const float gainReduction=std::pow(std::max(1.f,envelope/.18f),-.75f);
                        wet=low*gainReduction*1.2f;
                        break;
                    }
                    case 12: {
                        constexpr double tau=6.283185307179586;
                        const double position=std::clamp((double(f)/source.rate-begin)/duration,0.,1.);
                        const double cutoff=std::min(source.rate*.45,170.*std::pow(36.,position));
                        sweepLow+=float(1.-std::exp(-tau*cutoff/source.rate))*(low-sweepLow);
                        wet=sweepLow;
                        break;
                    }
                    default: break;
                }
                const float signal=dry+(wet-dry)*step.effectMix;
                result.mono[f]=std::clamp(result.mono[f]+signal*(temporal ? std::clamp(float((begin+duration-double(f)/source.rate)/.003),0.f,1.f) : fade)*gain,-1.f,1.f);
            }
        }
        return result;
    }
};
}

#pragma once
#include "Atmosphere.h"
#include <juce_audio_basics/juce_audio_basics.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <complex>
#include <cstdint>
#include <vector>

namespace bgp {
class StompToneTools {
public:
    using Stereo=std::array<double,2>;
    enum Control {
        era,age,space,drive,noise,wobble,wear,digital,tone,vintageMix,
        low,body,high,compress,masterDrive,width,masterClip,masterMix,
        frequency1,gain1,q1,frequency2,gain2,q2,frequency3,gain3,q3,
        lowDrive,midDrive,highDrive,silk,saturationStyle,
        clipDrive,lowProtect,clipStyle,clipTone,ceiling,punch,delta,clipMix,
        vocalTone,vocalDrive,vocalStyle,vocalAir,vocalRoom,
        weight,bite,attack,presence,bassGlue,bassClip,bassMix,atmosSpace,atmosMotion,atmosColour,atmosMix,roomType,roomColour,roomPreDelay,roomDecay,roomDucking,roomSync,count
    };
    struct Param { const char* id; const char* name; float initial; };
    inline static constexpr std::array<Param,count> parameters{{
        {"era","Era",1},{"age","Age",0.f},{"space","Space",0.f},{"drive","Drive",0.f},{"noise","Noise",0.f},
        {"wobble","Wobble",0.f},{"wear","Wear",0.f},{"digital","Digital",0.f},{"tone","Tone",.5f},{"vintageMix","Mix",0.f},
        {"low","Low EQ",.5f},{"body","Body EQ",.5f},{"high","High EQ",.5f},{"comp","Compression",0.f},
        {"masterDrive","Saturation",0.f},{"width","Stereo Width",.5f},{"masterClip","Clip",0.f},{"masterMix","Mix",0.f},
        {"eqFreq1","Band 1 Frequency",.35f},{"eqGain1","Band 1 Gain",.5f},{"eqQ1","Band 1 Q",.18f},
        {"eqFreq2","Band 2 Frequency",.60f},{"eqGain2","Band 2 Gain",.5f},{"eqQ2","Band 2 Q",.18f},
        {"eqFreq3","Band 3 Frequency",.80f},{"eqGain3","Band 3 Gain",.5f},{"eqQ3","Band 3 Q",.18f},
        {"eqLowDrive","Low Drive",0.f},{"eqMidDrive","Mid Drive",0.f},{"eqHighDrive","High Drive",0.f},{"silk","Silk",0.f},
        {"satStyle","Drive Character",0.f},
        {"clipDrive","Drive",0.f},{"protect","Low-End Protection",0.f},{"clipStyle","Clip Character",0.f},
        {"clipTone","Tone",.5f},{"ceiling","Ceiling",.86f},{"punch","Punch / Release",0.f},{"delta","Delta",0.f},
        {"clipMix","Mix",0.f},
        {"vocalTone","Program EQ",.5f},{"vocalDrive","Saturation",0.f},{"vocalStyle","Saturation Character",0.f},
        {"vocalAir","Air",0.f},{"vocalRoom","Reverb Mix",0.f},
        {"weight","Weight",0.f},{"bite","Bite",0.f},{"attack","Punch",0.f},{"presence","Presence",0.f},
        {"bassGlue","Glue",0.f},{"bassClip","Clip",0.f},{"bassMix","Mix",0.f},
        {"atmosSpace","Atmosphere Space",.62f},{"atmosMotion","Atmosphere Motion",.45f},
        {"atmosColour","Atmosphere Color",.56f},{"atmosMix","Atmosphere Mix",0.f},
        {"roomType","Space Type",.5f},{"roomColour","Space Color",0.f},{"roomPreDelay","Pre-delay",.17f},
        {"roomDecay","Decay",.36f},{"roomDucking","Ducking",.35f},{"roomSync","Tempo Sync",0.f}
    }};
    using Values=std::array<float,count>;
    inline static constexpr std::array<double,12> centres{55,85,130,200,315,500,800,1250,2000,3150,5000,8500};
    static double hz(double x) { return 25*std::pow(640.0,x); }
    static double hzValue(double f) { return std::clamp(std::log(f/25)/std::log(640.),0.,1.); }
    static double gainDb(double x) { return (x-.5)*36; }
    static double quality(double x) { return .35+x*7.65; }

    void prepare(double newRate) {
        rate=std::max(8000.,newRate);
        atmosphere.prepare(rate);
        history.assign(size_t(rate*.51)+4,{});
        vocalReverb.setSampleRate(rate);
        vocalReverb.reset();
        roomEnvelope=0;
        index=0;phase=0;noiseState=0x95e73593u;
        vintageLP={}; eqSplitLow={}; eqSplitHigh={}; masterLo={}; masterHi={};
        clipLow={}; bassLow={}; bassHigh={}; vocalLo={}; vocalHi={};
        eq={}; analyse={}; monitor={}; monitorEnergy={};            energies={}; analyseLeft=0; analyseCount=0;
        limiterGain=1; masterEnv=0; bassEnv=0; lastRms=0; held={};
        prepareCoefficients();
    }

    void beginBlock(const Values& next,double bpm=0) {
        const bool roomWasOn=values[vocalRoom]>0;
        values=next;
        if (roomWasOn && !values[vocalRoom]) vocalReverb.reset();
        if (values[vocalRoom]>0) configureVocalRoom(bpm);
        prepareCoefficients();
        if (const int request=learnRequest.exchange(0);request!=0) {
            learnClass=request/10-1;
            learnGoal=request%10-1;
            analyse={};energies={};analyseCount=0;
            analyseLeft=int(rate*1.45);
        }
    }

    bool active() const {
        return values[atmosMix]>0 || values[vintageMix]>0 || values[masterMix]>0 || values[clipMix]>0 || values[bassMix]>0 ||
               values[vocalTone]!=.5f || values[vocalDrive]>0 || values[vocalAir]>0 || values[vocalRoom]>0 ||
               values[lowDrive]>0 || values[midDrive]>0 || values[highDrive]>0 ||
               values[gain1]!=.5f || values[gain2]!=.5f || values[gain3]!=.5f;
    }

    void learn(int source,int goal) {
        learnt.store(0);
        learnRequest.store((source+1)*10+goal+1);
    }
    int takeLearned() { return learnt.exchange(0); }
    void monitorSpectrum(bool on) { spectrumActive.store(on); }
    double spectrumDb(size_t band) const {
        return 10*std::log10(std::max(1.e-10,spectrum[band].load()));
    }
    double samplePeakDb() const { return 20*std::log10(std::max(1.e-6,peakMeter.load())); }
    double rmsDb() const { return 20*std::log10(std::max(1.e-6,rmsMeter.load())); }
    double reductionDb() const { return -20*std::log10(std::max(1.e-6,gainMeter.load())); }

    Stereo pre(Stereo in) {
        if (analyseLeft>0) inspect(in);
        const auto input=in;
        const auto n=history.size();
        if (n==0) return in;
        const auto read=[&](double seconds,size_t channel) {
            const double offset=std::clamp(seconds*rate,1.,double(n-2));
            const auto k=size_t(offset), a=(index+n-k)%n, b=(a+n-1)%n;
            return history[a][channel]+(offset-double(k))*(history[b][channel]-history[a][channel]);
        };
        if (const auto mix=values[vintageMix];mix>0) {
            const double worn=values[age];
            const double depth=values[wobble]*(.001+.005*worn);
            for (size_t c=0;c<2;++c) {
                double x=input[c];
                if (depth>0) x=read(.007+depth*std::sin(phase+c*.86)+depth*.12*std::sin(phase*7.),c);
                x=shape(x,values[drive]*(.5+worn*.5),values[era]<.48f ? 1 : 0);
                if (values[digital]>0) {
                    const unsigned span=1+unsigned(values[digital]*worn*24);
                    if (index%span==0) {
                        const auto steps=std::exp2(14-values[digital]*worn*10);
                        held[c]=std::round(x*steps)/steps;
                    }
                    x=held[c];
                }
                vintageLP[c]+=vintageFilter*(x-vintageLP[c]);
                x+=(vintageLP[c]-x)*std::clamp(.16*worn+(1.-values[era])*.31+values[wear]*.49+(.5-values[tone])*.31,0.,1.);
                x*=1.-values[wear]*worn*.21*std::pow(.5+.5*std::sin(phase*1.71+c),6.);
                noiseState=1664525u*noiseState+1013904223u;
                const double hiss=(double(noiseState>>8)/8388608.-1.)*.037*values[noise]*(.3+.7*worn);
                x+=hiss+values[space]*(.33*read(.031+c*.004,c)+.19*read(.068+c*.006,1-c));
                in[c]+=mix*(x-in[c]);
            }
        }
        if (values[vocalTone]!=.5f || values[vocalDrive]>0 || values[vocalAir]>0 || values[vocalRoom]>0) {
            for (size_t c=0;c<2;++c) {
                vocalLo[c]+=.021*(in[c]-vocalLo[c]);vocalHi[c]+=airCoefficient*(in[c]-vocalHi[c]);
                const double airy=in[c]-vocalHi[c];
                in[c]+=(values[vocalTone]-.5)*.9*(airy-vocalLo[c]);
                in[c]=shape(in[c],values[vocalDrive],int(std::round(values[vocalStyle]*3)));
                in[c]+=values[vocalAir]*(.6*airy+.22*std::tanh(5*airy));
            }
        }
        if (values[vocalRoom]>0) {
            const auto level=std::max(std::abs(in[0]),std::abs(in[1]));
            const auto smoothing=level>roomEnvelope ? envelopeAttack : envelopeRelease;
            roomEnvelope+=smoothing*(level-roomEnvelope);
            float left=float(roomDelay>0 ? read(roomDelay,0) : in[0]);
            float right=float(roomDelay>0 ? read(roomDelay,1) : in[1]);
            vocalReverb.processStereo(&left,&right,1);
            const double wet=.64*values[vocalRoom]/(1.+values[roomDucking]*14.*roomEnvelope);
            in[0]+=wet*left;
            in[1]+=wet*right;
        }
        history[index]=input;
        index=(index+1)%n;
        phase+=tau*(.26+values[age]*.83)/rate;
        if (phase>=tau) phase-=tau;
        for (auto& band:eq) for (size_t c=0;c<2;++c) in[c]=band.process(in[c],c);
        if (values[lowDrive]>0 || values[midDrive]>0 || values[highDrive]>0) {
            const auto character=int(std::round(values[saturationStyle]*3));
            for (size_t c=0;c<2;++c) {
                eqSplitLow[c]+=splitLow*(in[c]-eqSplitLow[c]);eqSplitHigh[c]+=splitHigh*(in[c]-eqSplitHigh[c]);
                const std::array<double,3> bands{eqSplitLow[c],eqSplitHigh[c]-eqSplitLow[c],in[c]-eqSplitHigh[c]};
                constexpr std::array<Control,3> drives{lowDrive,midDrive,highDrive};
                const double smooth=1-.7*values[silk];
                for (size_t b=0;b<bands.size();++b)
                    in[c]+=shape(bands[b],values[drives[b]]*smooth,character)-bands[b];
            }
        }
        if (const auto mix=values[bassMix];mix>0) {
            const double power=std::max(std::abs(in[0]),std::abs(in[1]));
            bassEnv+=(power>bassEnv ? envelopeAttack : envelopeRelease)*(power-bassEnv);
            for (size_t c=0;c<2;++c) {
                bassLow[c]+=splitLow*(in[c]-bassLow[c]);bassHigh[c]+=splitHigh*(in[c]-bassHigh[c]);
                const auto sub=bassLow[c],mid=bassHigh[c]-sub;
                auto bass=in[c]+values[weight]*.86*sub+values[presence]*.60*mid+
                    (shape(sub+mid*.35,values[bite],2)-(sub+mid*.35))+
                    values[attack]*.75*(power-bassEnv)*(in[c]-sub);
                bass/=1.+values[bassGlue]*3.*std::max(0.,bassEnv-.13);
                bass=shape(bass,values[bassClip],2);
                in[c]+=mix*(bass-in[c]);
            }
        }
        return atmosphere.process(in,values[atmosSpace],values[atmosMotion],values[atmosColour],values[atmosMix]);
    }

    Stereo post(Stereo in) {
        if (const auto mix=values[masterMix];mix>0) {
            auto wet=in;
            const auto power=std::max(std::abs(in[0]),std::abs(in[1]));
            masterEnv+=(power>masterEnv ? envelopeAttack : envelopeRelease)*(power-masterEnv);
            for (size_t c=0;c<2;++c) {
                masterLo[c]+=splitLow*(in[c]-masterLo[c]);masterHi[c]+=splitHigh*(in[c]-masterHi[c]);
                wet[c]+=(values[low]-.5)*1.25*masterLo[c]+(values[body]-.5)*1.25*(masterHi[c]-masterLo[c])
                      +(values[high]-.5)*1.25*(in[c]-masterHi[c]);
                wet[c]/=1.+values[compress]*5.*std::max(0.,masterEnv-.115);
                wet[c]=shape(wet[c],values[masterDrive],1);
                wet[c]=shape(wet[c],values[masterClip],2);
            }
            const auto mono=(wet[0]+wet[1])*.5, side=(wet[0]-wet[1])*.5*(.32+1.36*values[width]);
            in[0]+=mix*(mono+side-in[0]);in[1]+=mix*(mono-side-in[1]);
        }
        if (const auto mix=values[clipMix];mix>0) {
            Stereo wet{};
            const int character=int(std::round(values[clipStyle]*2));
            for (size_t c=0;c<2;++c) {
                clipLow[c]+=protectCoefficient*(in[c]-clipLow[c]);
                const auto protectedSignal=clipLow[c]*values[lowProtect];
                const auto shaped=in[c]-protectedSignal;
                wet[c]=protectedSignal+shape(shaped,values[clipDrive],character)+
                    (values[clipTone]-.5)*(shaped-clipLow[c])*.3;
            }
            const auto cap=std::pow(10.,(-12.+12.*values[ceiling])/20.);
            const auto peak=std::max(std::abs(wet[0]),std::abs(wet[1]));
            const auto target=peak>cap ? cap/peak : 1.;
            limiterGain=target<limiterGain ? target : limiterGain+limiterRecovery*(target-limiterGain);
            for (size_t c=0;c<2;++c) {
                wet[c]*=limiterGain;
                in[c]=values[delta]>.5f ? in[c]-wet[c] : in[c]+mix*(wet[c]-in[c]);
            }
        } else limiterGain=1;
        if (spectrumActive.load(std::memory_order_relaxed)) {
            const double x=(in[0]+in[1])*.5;
            for (size_t i=0;i<centres.size();++i)
                monitor[i]+=analysisCoeff[i]*(x-monitor[i]);
            for (size_t i=0;i<centres.size();++i) {
                const double d=monitor[i]-(i==0 ? 0. : monitor[i-1]);
                monitorEnergy[i]+=.002*(d*d-monitorEnergy[i]);
                if (meterTick%128==0) spectrum[i].store(monitorEnergy[i],std::memory_order_relaxed);
            }
        }
        const double peak=std::max(std::abs(in[0]),std::abs(in[1]));
        lastRms+=meterCoefficient*((in[0]*in[0]+in[1]*in[1])*.5-lastRms);
        if (++meterTick%128==0) {
            peakMeter.store(std::max(peak,peakMeter.load()*.94));
            rmsMeter.store(std::sqrt(std::max(0.,lastRms)));
            gainMeter.store(limiterGain);
        } else if (peak>peakMeter.load()) peakMeter.store(peak);
        return in;
    }

    static double response(double sampleRate,double f,double center,double gain,double q) {
        auto b=makeEq(sampleRate,center,gain,q);
        const auto z=std::polar(1.,-tau*f/sampleRate),z2=z*z;
        return 20*std::log10(std::max(.000001,std::abs((b.b0+b.b1*z+b.b2*z2)/(1.+b.a1*z+b.a2*z2))));
    }

private:
    static constexpr double tau=6.283185307179586;
    struct Filter {
        double b0=1,b1=0,b2=0,a1=0,a2=0;
        Stereo z1{},z2{};
        double process(double x,size_t channel) {
            const double y=x*b0+z1[channel];
            z1[channel]=x*b1-a1*y+z2[channel];z2[channel]=x*b2-a2*y;
            return y;
        }
    };
    static Filter makeEq(double rate,double frequency,double gain,double q) {
        if (std::abs(gain)<.001) return {};
        const auto w=tau*std::min(frequency,rate*.47)/rate,alpha=std::sin(w)/(2*q);
        const auto a=std::pow(10.,gain/40),c=-2*std::cos(w),scale=1/(1+alpha/a);
        return {(1+alpha*a)*scale,c*scale,(1-alpha*a)*scale,c*scale,(1-alpha/a)*scale};
    }
    static double shape(double x,double amount,int type) {
        if (amount<=0) return x;
        const double drive=1+amount*8., v=x*drive;
        double y=0;
        if (type==1) y=v/(1+std::abs(v));
        else if (type==2) y=std::clamp(v,-1.,1.);
        else if (type==3) y=std::sin(std::clamp(v,-3.14,3.14));
        else y=std::tanh(v);
        return x+std::min(1.,amount*1.45)*(y/std::sqrt(drive)-x);
    }
    void prepareCoefficients() {
        const auto lowPass=[this](double f) { return 1.-std::exp(-tau*f/rate); };
        splitLow=lowPass(160);splitHigh=lowPass(2700);protectCoefficient=lowPass(115);
        vintageFilter=lowPass(1250+10400*values[era]);airCoefficient=lowPass(5300);
        envelopeAttack=lowPass(46);envelopeRelease=lowPass(4.2);
        limiterRecovery=1-std::exp(-1./(rate*(.14-.11*values[punch])));
        meterCoefficient=1-std::exp(-1./(rate*.28));
        for (size_t i=0;i<eq.size();++i) {
            const auto base=frequency1+i*3;
            auto next=makeEq(rate,hz(values[base]),gainDb(values[base+1]),quality(values[base+2]));
            next.z1=eq[i].z1;next.z2=eq[i].z2;eq[i]=next;
        }
        for (size_t i=0;i<centres.size();++i)
            analysisCoeff[i]=lowPass(centres[i]);
    }
    void inspect(const Stereo& in) {
        const double x=(in[0]+in[1])*.5;
        for (size_t i=0;i<centres.size();++i)
            analyse[i]+=analysisCoeff[i]*(x-analyse[i]);
        for (size_t i=0;i<centres.size();++i) {
            const auto band=analyse[i]-(i==0 ? 0. : analyse[i-1]);
            energies[i]+=band*band;
        }
        ++analyseCount;
        if (--analyseLeft!=0) return;
        if (*std::max_element(energies.begin(),energies.end())/analyseCount < 1.e-9) { learnt.store(-1);return; }
        constexpr std::array<std::array<int,2>,4> ranges{{{{2,6}},{{6,11}},{{8,11}},{{3,9}}}};
        const auto range=ranges[size_t(std::clamp(learnGoal,0,3))];
        constexpr std::array<int,7> preferred{8,2,5,10,2,6,7};
        const int focus=preferred[size_t(std::clamp(learnClass,0,6))];
        int first=range[0], second=-1;
        const auto score=[&](int i) { return energies[size_t(i)]/(1+.22*std::abs(i-focus)); };
        for (int i=range[0];i<=range[1];++i) if (score(i)>score(first)) first=i;
        for (int i=range[0];i<=range[1];++i)
            if (std::abs(i-first)>1 && (second<0 || score(i)>score(second))) second=i;
        learnt.store((first+1)|((second+1)<<4)|((learnGoal+1)<<8));
    }

    void configureVocalRoom(double bpm) {
        const auto type=size_t(std::lround(values[roomType]*2));
        const auto colour=size_t(std::lround(values[roomColour]*2));
        const double beat=bpm>0 ? 60./bpm : 0.;
        const bool sync=values[roomSync]>=.5f && beat>0;
        constexpr std::array<double,5> subdivisions{.0625,.125,.25,.333333,.5};
        constexpr std::array<double,5> tails{.5,1.,2.,4.,8.};
        roomDelay=sync ? std::min(.48,beat*subdivisions[size_t(std::lround(values[roomPreDelay]*4))])
                       : .18*values[roomPreDelay];
        const double seconds=sync ? beat*tails[size_t(std::lround(values[roomDecay]*4))]
                                  : .24+values[roomDecay]*5.;
        constexpr std::array<double,3> sizeOffsets{-.13,.0,.10};
        constexpr std::array<float,3> damping{.39f,.72f,.22f};
        constexpr std::array<float,3> spread{.58f,.47f,.94f};
        juce::Reverb::Parameters params;
        params.roomSize=float(std::clamp(.34+seconds*.095+sizeOffsets[type],.15,.94));
        params.damping=damping[colour];
        params.width=std::clamp(spread[colour]+.07f*float(type),0.f,1.f);
        params.wetLevel=.6f;
        params.dryLevel=0.f;
        vocalReverb.setParameters(params);
    }

    juce::Reverb vocalReverb;
    double roomEnvelope=0,roomDelay=0;
    Values values{};
    Atmosphere atmosphere;
    double rate=48000,phase=0,splitLow=0,splitHigh=0,protectCoefficient=0,vintageFilter=0,airCoefficient=0;
    double envelopeAttack=0,envelopeRelease=0,limiterRecovery=0,meterCoefficient=0;
    double limiterGain=1,lastRms=0,masterEnv=0,bassEnv=0;
    size_t index=0;
    unsigned meterTick=0;
    uint32_t noiseState=0;
    std::vector<Stereo> history;
    Stereo vintageLP{},eqSplitLow{},eqSplitHigh{},masterLo{},masterHi{},clipLow{},bassLow{},bassHigh{},vocalLo{},vocalHi{},held{};
    std::array<Filter,3> eq{};
    std::array<double,12> analyse{},energies{},analysisCoeff{},monitor{},monitorEnergy{};
    std::array<std::atomic<double>,12> spectrum{};
    std::atomic<bool> spectrumActive{false};
    std::atomic<double> peakMeter{0},rmsMeter{0},gainMeter{1};
    std::atomic<int> learnRequest{0},learnt{0};
    int learnClass=0,learnGoal=0,analyseLeft=0,analyseCount=0;
};
}

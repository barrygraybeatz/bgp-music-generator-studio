#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include "Resonator.h"
#include "CategorySynth.h"

namespace bgp {
struct SynthPatch {
    enum Control { waveA, waveB, blend, detune, cutoff, attack, decay, sustain, release, lfoRate, lfoDepth, lfoTarget, waveC, levelC, detuneC, lfoRate2, lfoDepth2, lfoTarget2, lfoRate3, lfoDepth3, lfoTarget3, lfoShape1, lfoShape2, lfoShape3, size };
    enum Shape { sine, saw, triangle, square, supersaw, fm, wavetable, phaseDistortion, additive, shapeCount };
    inline static constexpr std::array<const char*,shapeCount> shapeNames{
        "Sine","Saw","Triangle","Square","Supersaw","FM","Morph Wavetable","Phase Distortion","Additive Organ"};
    inline static constexpr std::array<int, size> defaults{1,2,35,7,65,10,150,75,180,20,25,0,0,0,-12,5,0,1,70,0,0,0,0,0};
    inline static constexpr std::array<int, size> minimum{0,0,0,-50,0,1,1,0,5,1,0,0,0,0,-50,1,0,0,1,0,0,0,0,0};
    inline static constexpr std::array<int, size> maximum{shapeCount-1,shapeCount-1,100,50,100,1500,2000,100,2500,200,100,1,shapeCount-1,100,50,200,100,1,200,100,1,3,3,3};
    std::array<int, size> values = defaults;
    bool enabled = false;
    Resonator resonator;
    CategorySynth category;

    static SynthPatch categorySound(CategorySynth::Kind type,uint32_t seed,unsigned modifiers=0,unsigned variation=0) {
        SynthPatch patch;
        patch.enabled=true;
        patch.category=CategorySynth::make(type,seed,modifiers,variation);
        const auto& recipe=patch.category;
        auto& v=patch.values;
        v[attack]=recipe.attackMs; v[decay]=recipe.decayMs;
        v[sustain]=recipe.sustain; v[release]=recipe.releaseMs;
        v[cutoff]=50;
        v[detune]=int(recipe.spread);
        v[blend]=int(30+recipe.color*45);
        v[waveA]=type==CategorySynth::ep || type==CategorySynth::bell ? fm
                 : type==CategorySynth::bass ? (recipe.alternate ? sine : saw)
                 : type==CategorySynth::fx ? sine : saw;
        v[waveB]=type==CategorySynth::lead || type==CategorySynth::strings ? square : sine;
        v[lfoDepth]=0;
        return patch;
    }

    SynthPatch generateResonator(uint32_t seed) const {
        auto result=*this;
        result.enabled=result.resonator.enabled=true;
        auto& patch=result.resonator;
        constexpr int lockFor[]{Resonator::toneLock,Resonator::toneLock,Resonator::toneLock,
                                Resonator::tuningLock,Resonator::rhythmLock,Resonator::rhythmLock};
        for (int i=0;i<Resonator::size;++i) {
            if (patch.locks & lockFor[i]) continue;
            const int low=Resonator::minimum[i], high=Resonator::maximum[i];
            const auto unit=(randomBipolar(seed,70u+uint32_t(i))+1.)*.5;
            auto& value=patch.values[i];
            if (i==Resonator::material || i==Resonator::rhythm) {
                value=low+(value-low+1+std::min(high-low-1,int(unit*(high-low))))%(high-low+1);
            } else {
                const int next=low+int(std::round(unit*(high-low)));
                value=next==value ? (value<high ? value+1 : value-1) : next;
            }
        }
        return result;
    }
    inline static constexpr std::array<Control,3> waveControls{waveA,waveB,waveC};
    inline static constexpr std::array<Control,3> rateControls{lfoRate,lfoRate2,lfoRate3};
    inline static constexpr std::array<Control,3> depthControls{lfoDepth,lfoDepth2,lfoDepth3};
    inline static constexpr std::array<Control,3> targetControls{lfoTarget,lfoTarget2,lfoTarget3};
    inline static constexpr std::array<Control,3> lfoShapeControls{lfoShape1,lfoShape2,lfoShape3};
    inline static constexpr std::array<const char*,4> lfoShapeNames{"Sine","Triangle","Square","Saw"};
    static constexpr double tau = 6.283185307179586;

    static double lfoWave(int shape,double phase) {
        if (shape==0) return std::sin(phase);
        const auto turns=phase/tau;
        const auto cycle=turns-std::floor(turns);
        switch (shape) {
            case 1: return 1.0-4.0*std::abs(cycle-.5);
            case 2: return cycle<.5 ? 1.0 : -1.0;
            case 3: return 2.0*cycle-1.0;
            default: return std::sin(phase);
        }
    }

    static double randomBipolar(uint32_t seed, uint32_t lane) {
        auto bits=seed+0x9e3779b9u*(lane+1);
        bits=(bits^(bits>>16))*0x85ebca6bu;
        bits=(bits^(bits>>13))*0xc2b2ae35u;
        bits^=bits>>16;
        return (double(bits&65535u)/65535.0)*2-1;
    }

    SynthPatch randomized(uint32_t seed,int amount) const {
        if (resonator.enabled) return generateResonator(seed);
        if (category.active()) return categorySound(category.kind,category.seed,category.modifiers,category.variation+1);
        auto result=*this;
        const auto depth=std::clamp(amount,0,100)*.01;
        const auto vary=[&](Control control,int span) {
            const auto index=static_cast<std::size_t>(control);
            const auto delta=static_cast<int>(std::round(depth*span*randomBipolar(seed,uint32_t(index))));
            result.values[index]=std::clamp(values[index]+delta,minimum[index],maximum[index]);
        };
        vary(cutoff,28);
        vary(blend,32);
        vary(detune,20);
        vary(detuneC,18);
        vary(attack,std::max(2,values[attack]/2));
        vary(decay,std::max(12,values[decay]/3));
        vary(release,std::max(12,values[release]/3));
        vary(sustain,22);
        vary(levelC,24);
        for (size_t lfo=0;lfo<rateControls.size();++lfo) {
            vary(rateControls[lfo],std::max(10,values[rateControls[lfo]]/2));
            vary(depthControls[lfo],24);
        }
        if (amount>=80) {
            for (auto waveControl:waveControls) {
                const int offset=1+int((randomBipolar(seed,uint32_t(waveControl))+1)*.5*(shapeCount-2));
                result.values[waveControl]=(values[waveControl]+offset)%shapeCount;
            }
            for (auto shape:lfoShapeControls) {
                const auto offset=1+int((randomBipolar(seed,uint32_t(shape))+1)*.99);
                result.values[shape]=(values[shape]+offset)%int(lfoShapeNames.size());
            }
            for (auto target:targetControls)
                if (randomBipolar(seed,uint32_t(target))>0) result.values[target]=1-values[target];
        }
        return result;
    }

    SynthPatch contrastingVariation(uint32_t seed) const {
        if (category.active()) return categorySound(category.kind,category.seed,category.modifiers,category.variation+1);
        if (resonator.enabled) return generateResonator(seed);
        auto result=randomized(seed,90);
        const auto unit=[seed](Control c) { return (randomBipolar(seed ^ 0xb227319au,uint32_t(c))+1.0)*.5; };
        auto& v=result.values;
        const bool open=values[cutoff]<61;
        constexpr std::array<Shape,3> round{sine,triangle,wavetable};
        constexpr std::array<Shape,4> edge{saw,square,fm,phaseDistortion};
        // Choose different timbral families even when cutoff is already at an extreme.
        const auto familyIndex=[&](const auto& family) {
            auto index=std::min(family.size()-1,size_t(unit(waveA)*family.size()));
            if (family[index]==values[waveA]) index=(index+1)%family.size();
            return family[index];
        };
        v[waveA]=open ? familyIndex(edge) : familyIndex(round);
        v[cutoff]=open ? 79+int(unit(cutoff)*19) : 22+int(unit(cutoff)*20);
        v[blend]=open ? 24+int(unit(blend)*20) : 8+int(unit(blend)*12);
        const bool slow=values[attack]>=80;
        if (slow) {
            v[attack]=open ? 95+int(unit(attack)*70) : 240+int(unit(attack)*120);
            v[release]=open ? 350+int(unit(release)*110) : 630+int(unit(release)*190);
        } else {
            v[attack]=open ? 2+int(unit(attack)*7) : 20+int(unit(attack)*31);
            v[decay]=open ? 105+int(unit(decay)*95) : 230+int(unit(decay)*160);
        }
        v[lfoDepth]=open ? 35+int(unit(lfoDepth)*25) : 8+int(unit(lfoDepth)*13);
        return result;
    }

    enum SoundType { bassSound, leadSound, padSound, pluckSound, keysSound, soundTypeCount };
    inline static constexpr std::array<const char*,soundTypeCount> soundTypeNames{
        "Bass","Lead","Pad","Pluck","Keys"};

    static SynthPatch generateSound(int genre,SoundType type,uint32_t seed,const SynthPatch& previous) {
        struct Recipe {
            int first,second,third,cutoff,attack,decay,sustain,release,motion;
        };
        constexpr std::array<Recipe,soundTypeCount> recipes{{
            {triangle,saw,sine,42,6,260,68,145,14},
            {saw,phaseDistortion,triangle,78,8,220,76,205,21},
            {wavetable,supersaw,triangle,60,330,600,81,870,40},
            {triangle,fm,sine,73,3,180,18,180,12},
            {fm,sine,additive,70,7,480,37,360,14},
        }};
        enum Color { warm, dark, bright, spacious, electric };
        constexpr Color colors[]{
            warm,dark,warm,dark,warm,warm,warm,spacious,bright,warm,
            spacious,bright,warm,bright,bright,bright,warm,bright,bright,electric,
            warm,spacious,electric,dark,spacious,electric,electric,dark,warm,warm,
            warm,bright,bright,bright,dark,electric,warm,warm,spacious,spacious,
            dark,bright,
        };
        auto recipe=recipes[size_t(type)];
        switch (colors[std::clamp(genre,0,int(std::size(colors))-1)]) {
            case warm: recipe.cutoff-=12; recipe.second=type==keysSound ? additive : triangle; break;
            case dark: recipe.cutoff-=22; recipe.second=type==bassSound ? square : phaseDistortion; break;
            case bright: recipe.cutoff+=10; recipe.second=type==padSound ? supersaw : fm; break;
            case spacious: recipe.release+=125; recipe.motion+=14; recipe.second=wavetable; break;
            case electric: recipe.cutoff+=8; recipe.second=type==bassSound ? phaseDistortion : supersaw; break;
        }
        SynthPatch patch;
        patch.enabled=true;
        auto& v=patch.values;
        v[waveA]=recipe.first;
        v[waveB]=recipe.second;
        v[waveC]=recipe.third;
        v[blend]=33+int(16*randomBipolar(seed,21));
        v[levelC]=type==bassSound ? 33 : 14+int(9*randomBipolar(seed,22));
        v[detune]=type==bassSound ? 0 : 10+int(6*randomBipolar(seed,23));
        v[detuneC]=type==bassSound ? 0 : -7;
        v[cutoff]=recipe.cutoff;
        v[attack]=recipe.attack;
        v[decay]=recipe.decay;
        v[sustain]=recipe.sustain;
        v[release]=recipe.release;
        v[lfoRate]=type==padSound ? 8 : 22;
        v[lfoDepth]=recipe.motion;
        v[lfoDepth2]=type==padSound ? 12 : 4;
        v[lfoDepth3]=type==leadSound ? 8 : 0;
        patch=patch.randomized(seed,42);

        // Put the main oscillator into a different harmonic family each click.
        // Use the envelope and modulation to contrast the voicing as a whole.
        constexpr std::array<std::array<Shape,2>,soundTypeCount> roundWaves{{
            {{sine,triangle}}, {{triangle,wavetable}}, {{triangle,wavetable}},
            {{sine,triangle}}, {{sine,triangle}},
        }};
        constexpr std::array<std::array<Shape,2>,soundTypeCount> edgedWaves{{
            {{square,phaseDistortion}}, {{supersaw,square}}, {{supersaw,additive}},
            {{fm,phaseDistortion}}, {{fm,additive}},
        }};
        const auto unit=[seed](Control c) { return (randomBipolar(seed ^ 0xa511e9b3u,uint32_t(c))+1.0)*.5; };
        const auto& round=roundWaves[size_t(type)];
        const auto& edged=edgedWaves[size_t(type)];
        const auto previousWave=previous.values[waveA];
        const bool brightPatch=previousWave==round[0] || previousWave==round[1]
            || ((previousWave!=edged[0] && previousWave!=edged[1]) && previous.values[cutoff]<55);
        const auto& dominant=brightPatch ? edged : round;
        v[waveA]=dominant[unit(waveA)>.5];
        v[waveB]=brightPatch ? recipe.second : sine;
        v[waveC]=brightPatch ? square : triangle;
        if (brightPatch) {
            v[cutoff]=std::clamp(v[cutoff]+40,83,100);
            v[attack]=type==padSound ? std::clamp(v[attack],200,245) : std::clamp(v[attack],1,5);
            v[release]=type==padSound ? std::clamp(v[release],320,480) : std::clamp(v[release],45,100);
            v[blend]=std::clamp(v[blend]-19,8,24);
            v[levelC]=type==bassSound ? 24 : 7;
            v[detune]=type==bassSound ? 3 : 16;
            if (type==keysSound || type==pluckSound) {
                v[decay]=std::clamp(v[decay]/2,95,240);
                v[sustain]=std::clamp(v[sustain]/3,4,16);
            }
        } else {
            v[cutoff]=std::clamp(v[cutoff]-39,18,35);
            v[attack]=type==padSound ? std::clamp(v[attack]+115,385,480)
                : type==keysSound ? std::clamp(v[attack]+70,75,115) : std::clamp(v[attack]+12,13,36);
            v[release]=type==padSound ? std::clamp(v[release]+130,680,950)
                : type==keysSound ? std::clamp(v[release]+390,480,750) : std::clamp(v[release]+135,190,390);
            v[blend]=std::clamp(v[blend]-23,5,19);
            v[levelC]=5;
            v[detune]=1;
            v[sustain]=type==pluckSound ? 25 : std::clamp(v[sustain]+22,64,94);
        }
        // Some bright takes use a stronger asymmetric oscillator blend for audible bite.
        if (brightPatch && unit(detuneC)>.48) {
            v[waveB]=type==bassSound ? square : phaseDistortion;
            v[blend]=35+int(unit(blend)*20);
            v[detune]=type==bassSound ? 4 : 16+int(unit(detune)*16);
            v[cutoff]=90+int(unit(cutoff)*10);
        }
        // Keep coincident secondary shapes in the same harmonic family.
        if (v[waveB]==previous.values[waveB]) v[waveB]=brightPatch ? fm : triangle;
        if (v[waveC]==previous.values[waveC]) v[waveC]=brightPatch ? saw : sine;
        for (size_t i=0;i<lfoShapeControls.size();++i) {
            const auto shape=lfoShapeControls[i], target=targetControls[i];
            patch.values[shape]=(previous.values[shape]+1+std::min(2,int(unit(shape)*3.0)))%int(lfoShapeNames.size());
            patch.values[target]=1-previous.values[target];
            if (i==0) {
                v[rateControls[i]]=brightPatch ? 31+int(unit(shape)*25.0) : 5+int(unit(shape)*12.0);
                v[depthControls[i]]=brightPatch ? 46+int(unit(target)*21.0) : 10+int(unit(target)*16.0);
            } else {
                v[rateControls[i]]=i==1 ? 4+int(unit(rateControls[i])*18.0) : 22+int(unit(rateControls[i])*50.0);
                v[depthControls[i]]=5+int(unit(depthControls[i])*(brightPatch ? 29.0 : 16.0));
            }
        }
        // Rotate the lead and pad voicings through different synthesis families.
        // Each family carries its own envelope and motion so the change is audible
        // even before the effects rack.
        if (type==padSound || type==leadSound) {
            constexpr std::array<Shape,4> families{additive,supersaw,wavetable,phaseDistortion};
            const auto old=std::find(families.begin(),families.end(),previous.values[waveA]);
            const auto profile=old==families.end() ? seed%families.size()
                : (size_t(old-families.begin())+1+(seed%3))%families.size();
            const int spread=int(unit(detune)*11);
            v[waveA]=families[profile];
            if (profile==0) {
                v[waveB]=fm; v[waveC]=sine;
                v[blend]=20+int(unit(blend)*15); v[levelC]=13; v[detune]=spread+9;
                v[cutoff]=68+int(unit(cutoff)*17);
                v[attack]=type==padSound ? 230 : 45; v[decay]=610; v[sustain]=58; v[release]=720;
                v[lfoDepth2]=26; v[lfoDepth3]=14;
            } else if (profile==1) {
                v[waveB]=triangle; v[waveC]=saw;
                v[blend]=29+int(unit(blend)*15); v[levelC]=20; v[detune]=spread+21;
                v[cutoff]=79+int(unit(cutoff)*16);
                v[attack]=type==padSound ? 265 : 8; v[decay]=315; v[sustain]=75; v[release]=390;
                v[lfoDepth2]=17; v[lfoDepth3]=8;
            } else if (profile==2) {
                v[waveB]=sine; v[waveC]=triangle;
                v[blend]=30+int(unit(blend)*13); v[levelC]=16; v[detune]=spread+6;
                v[cutoff]=40+int(unit(cutoff)*17);
                v[attack]=type==padSound ? 465 : 95; v[decay]=920; v[sustain]=68; v[release]=960;
                v[lfoDepth2]=38; v[lfoDepth3]=23;
            } else {
                v[waveB]=square; v[waveC]=fm;
                v[blend]=31+int(unit(blend)*16); v[levelC]=12; v[detune]=spread+5;
                v[cutoff]=89+int(unit(cutoff)*10);
                v[attack]=type==padSound ? 205 : 3; v[decay]=205; v[sustain]=50; v[release]=205;
                v[lfoDepth2]=22; v[lfoDepth3]=17;
            }
        }
        if (type==padSound && std::abs(v[cutoff]-previous.values[cutoff])<24)
            v[cutoff]=previous.values[cutoff]<64 ? 90 : 38;
        // Integer rounding or a clamped range can otherwise leave a knob unchanged.
        for (size_t i=0;i<patch.values.size();++i)
            if (patch.values[i]==previous.values[i])
                patch.values[i]+=patch.values[i]<maximum[i] ? 1 : -1;
        return patch;
    }

    static double wave(int shape, double phase, int harmonics, double rolloff = 1e9,
                       double age=0.0,double velocity=0.8) {
        const auto partial=[&](int n,double p) {
            return n<=harmonics ? std::sin(p*n)*std::min(1.0,rolloff/(n*n)) : 0.0;
        };
        if (shape==sine) return std::sin(phase);
        const auto sawVoice=[&](double position,int count) {
            double signal=0;
            for (int n=1;n<=count;++n) signal+=partial(n,position)/n;
            return -.55*signal;
        };
        if (shape==supersaw) {
            const int limit=std::max(1,std::min(8,harmonics));
            return .50*sawVoice(phase,limit)+.25*sawVoice(phase*.99539+.37,limit)
                +.25*sawVoice(phase*1.00463-.37,limit);
        }
        if (shape==fm) {
            const double depth=(.28+1.8*velocity)*(.36+.64*std::exp(-4.2*age));
            // Limit modulation bandwidth near the top of the keyboard.
            const double headroom=std::clamp((harmonics-1)/8.0,0.0,1.0);
            return std::sin(phase+depth*headroom*std::min(1.0,rolloff/9)*std::sin(phase*2));
        }
        if (shape==wavetable) {
            // Interpolate harmonic frames of an original single-cycle bank.
            constexpr double frames[][6]{
                {1,0,.16,0,.04,0}, {.7,.28,.19,.07,.03,.01}, {.58,-.34,.20,.14,-.10,.062}
            };
            const auto motion=1+.98*std::sin(age*2.7-.45);
            const int lower=std::clamp(int(motion),0,1);
            const auto fraction=motion-lower;
            double signal=0;
            for (int n=1;n<=6;++n)
                signal+=partial(n,phase)*(frames[lower][n-1]+fraction*(frames[lower+1][n-1]-frames[lower][n-1]));
            return signal*.82;
        }
        if (shape==phaseDistortion) {
            // Fourier coefficients of a cosine with a piecewise-linear phase bend.
            // The harmonic cap and cutoff use the same limits as the other shapes.
            constexpr double real[]{-0.63079998, -0.26234771, -0.10423132, -0.01503241, 0.01112193, 0.00505744, -0.00284237, -0.00245569, 0.00085424, 0.00137345, -0.00020143, -0.00082056};
            constexpr double imaginary[]{0.71550213, 0.03314222, -0.07083553, -0.05854736, -0.02182802, -0.00200238, -0.00102332, -0.00446689, -0.00382164, -0.00099787, -0.00001904, -0.00087381};
            const auto bend=std::clamp((.32+.68*velocity)*(.55+.45*std::exp(-3*age)),0.0,1.0);
            double warped=0;
            for (int n=1;n<=std::min(12,harmonics);++n) {
                const auto gain=std::min(1.0,rolloff/(n*n));
                warped+=gain*(real[n-1]*std::cos(phase*n)+imaginary[n-1]*std::sin(phase*n));
            }
            return (1-bend)*std::sin(phase)+bend*warped;
        }
        if (shape==additive) {
            constexpr double levels[]{.57,.30,.22,.17,0,.14,0,.11};
            double signal=0;
            for (int n=1;n<=std::min(8,harmonics);++n)
                signal+=levels[n-1]*partial(n,phase);
            return .76*signal;
        }
        if (shape==saw) return sawVoice(phase,harmonics);
        double signal=0;
        for (int h=1;h<=harmonics;h+=2) {
            const double weight=shape==triangle ? ((h%4==1 ? 1.0 : -1.0)/(h*h)) : 1.0/h;
            signal+=weight*partial(h,phase);
        }
        return signal*(shape==triangle ? .81 : .90);
    }

    double tail() const { return resonator.enabled ? resonator.tail() : values[release] / 1000.0; }

    double renderCategory(double hz,double age,double released,double velocity,double rate,double phaseAge,int side) const {
        const auto cutoffHz=category.cutoff*std::exp2((values[cutoff]-50)/32.);
        return category.render(hz,age,released,velocity,rate,phaseAge,side,cutoffHz,
            values[attack],values[decay],values[sustain],values[release]);
    }

    double render(double hz, double age, double releaseAge, double velocity, double sampleRate,double phaseAge=-1,double bpm=120.) const {
        if (category.active()) return renderCategory(hz,age,releaseAge,velocity,sampleRate,phaseAge,0);
        if (resonator.enabled) return resonator.render(hz,age,releaseAge,velocity,sampleRate,bpm);
        double amp = 1.0, sweep = 0.0;
        for (size_t i=0;i<rateControls.size();++i) {
            const auto depth = values[depthControls[i]] * 0.01;
            if (depth == 0) continue;
            const auto lfo = lfoWave(values[lfoShapeControls[i]],tau * (values[rateControls[i]] * 0.1) * age);
            if (values[targetControls[i]] == 1) sweep += depth * lfo * 30;
            else amp *= 1.0 - depth * (0.5 + 0.5*lfo);
        }
        const auto colour = 100.0 * std::pow(160.0, std::clamp(values[cutoff] + sweep, 0.0, 100.0) * 0.01);
        const auto frequencyB = hz * std::exp2(values[detune] / 1200.0);
        const auto oscillator = [&](int shape, double frequency) {
            if (frequency >= sampleRate * 0.49) return 0.0;
            const auto harmonicLimit = std::clamp(int(sampleRate * 0.49 / frequency), 1, 12);
            const auto fundamentalGain = std::min(1.0, colour / frequency);
            return shape == 0 ? std::sin(tau * frequency * (phaseAge>=0 ? phaseAge : age)) * fundamentalGain
                              : wave(shape, tau * frequency * (phaseAge>=0 ? phaseAge : age), harmonicLimit, colour / frequency,age,velocity);
        };
        const auto held = std::max(0.0, age - releaseAge);
        const auto rise = values[attack] / 1000.0;
        const auto fall = values[decay] / 1000.0;
        const auto level = values[sustain] * 0.01;
        const auto envelope = held < rise ? held / rise : 1.0 - (1.0 - level) * std::min(1.0, (held - rise) / fall);
        const auto releaseGain = std::max(0.0, 1.0 - releaseAge / tail());
        const auto mix = values[blend] * 0.01;
        const auto c = values[levelC] * 0.01;
        auto signal = (1.0 - mix) * oscillator(values[waveA], hz) + mix * oscillator(values[waveB], frequencyB);
        if (c != 0)
            signal = (1.0-c)*signal + c*oscillator(values[waveC],hz*std::exp2(values[detuneC]/1200.0));
        return 0.19 * velocity * envelope * releaseGain * amp * signal;
    }
};
}

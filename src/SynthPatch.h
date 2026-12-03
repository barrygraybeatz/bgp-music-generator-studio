#pragma once
#include <algorithm>
#include <array>
#include <cmath>

namespace bgp {
struct SynthPatch {
    enum Control { waveA, waveB, blend, detune, cutoff, attack, decay, sustain, release, lfoRate, lfoDepth, lfoTarget, waveC, levelC, detuneC, lfoRate2, lfoDepth2, lfoTarget2, lfoRate3, lfoDepth3, lfoTarget3, size };
    enum Shape { sine, saw, triangle, square, supersaw, fm, wavetable, shapeCount };
    inline static constexpr std::array<const char*,shapeCount> shapeNames{
        "Sine","Saw","Triangle","Square","Supersaw","FM","Morph Wavetable"};
    inline static constexpr std::array<int, size> defaults{1,2,35,7,65,10,150,75,180,20,25,0,0,0,-12,5,0,1,70,0,0};
    inline static constexpr std::array<int, size> minimum{0,0,0,-50,0,1,1,0,5,1,0,0,0,0,-50,1,0,0,1,0,0};
    inline static constexpr std::array<int, size> maximum{shapeCount-1,shapeCount-1,100,50,100,500,1000,100,1000,200,100,1,shapeCount-1,100,50,200,100,1,200,100,1};
    std::array<int, size> values = defaults;
    bool enabled = false;
    inline static constexpr std::array<Control,3> waveControls{waveA,waveB,waveC};
    inline static constexpr std::array<Control,3> rateControls{lfoRate,lfoRate2,lfoRate3};
    inline static constexpr std::array<Control,3> depthControls{lfoDepth,lfoDepth2,lfoDepth3};
    inline static constexpr std::array<Control,3> targetControls{lfoTarget,lfoTarget2,lfoTarget3};
    static constexpr double tau = 6.283185307179586;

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
        if (shape==saw) return sawVoice(phase,harmonics);
        double signal=0;
        for (int h=1;h<=harmonics;h+=2) {
            const double weight=shape==triangle ? ((h%4==1 ? 1.0 : -1.0)/(h*h)) : 1.0/h;
            signal+=weight*partial(h,phase);
        }
        return signal*(shape==triangle ? .81 : .90);
    }

    double tail() const { return values[release] / 1000.0; }

    double render(double hz, double age, double releaseAge, double velocity, double sampleRate,double phaseAge=-1) const {
        double amp = 1.0, sweep = 0.0;
        for (size_t i=0;i<rateControls.size();++i) {
            const auto depth = values[depthControls[i]] * 0.01;
            if (depth == 0) continue;
            const auto lfo = std::sin(tau * (values[rateControls[i]] * 0.1) * age);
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

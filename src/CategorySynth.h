#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace bgp {
struct CategorySynth {
    enum Kind { none=-1, ep, bell, pluck, brass, strings, pad, lead, bass, fx, flute, count };
    inline static constexpr std::array<const char*,count> names{
        "Piano / EP","Bells / Mallets","Guitar / Harp","Brass","Strings",
        "Pads / Ambient","Synth Leads","Bass / 808","Synth FX","Flute / Woodwind"
    };

    enum Modifier : unsigned { airy=1, warm=2, loFi=4, dark=8, bright=16, gritty=32, plucky=64, lush=128 };
    Kind kind=none;
    uint32_t seed=0;
    unsigned modifiers=0,variation=0;
    int attackMs=0,decayMs=0,sustain=0,releaseMs=0;
    double cutoff=0,ratio=0,color=0,spread=0,motion=0,space=0;
    bool alternate=false;

    static CategorySynth make(Kind kind,uint32_t seed,unsigned modifiers=0,unsigned variation=0) {
        CategorySynth p;
        p.kind=kind;
        p.seed=seed;
        p.modifiers=modifiers&255u;
        p.variation=variation;
        if (kind<ep || kind>=count) return p;
        const auto unit=[seed](unsigned lane) { return (hash(seed+lane*0x9e3779b9u)&65535u)/65535.; };
        const auto range=[&](unsigned lane,double low,double high) { return low+(high-low)*unit(lane); };
        const auto ms=[&](unsigned lane,int low,int high) { return int(std::lround(range(lane,low,high))); };
        p.alternate=unit(1)>.5;
        p.color=unit(2);
        p.spread=range(3,5,13);
        p.motion=range(4,.13,.33);
        p.space=unit(5);
        switch (kind) {
            case ep:
                p.attackMs=2; p.decayMs=ms(6,1120,1330); p.sustain=42; p.releaseMs=ms(7,200,380);
                p.ratio=p.alternate ? 14 : 2; p.cutoff=range(8,2700,5300); break;
            case bell:
                p.attackMs=1; p.decayMs=ms(6,400,1500); p.sustain=0; p.releaseMs=ms(7,230,700);
                p.ratio=p.alternate ? 2.756 : 1.41421356; p.cutoff=range(8,4200,8600); break;
            case pluck:
                p.attackMs=1; p.decayMs=ms(6,460,1200); p.sustain=0; p.releaseMs=ms(7,120,300);
                p.cutoff=range(8,2500,5400); break;
            case brass:
                p.attackMs=ms(6,15,38); p.decayMs=ms(7,200,450); p.sustain=74; p.releaseMs=ms(8,100,230);
                p.cutoff=range(9,3300,4400); p.ratio=range(10,.060,.150); break;
            case strings:
                p.attackMs=ms(6,250,600); p.decayMs=900; p.sustain=83; p.releaseMs=ms(7,500,1000);
                p.cutoff=range(8,3000,3800); break;
            case pad:
                p.attackMs=ms(6,600,1500); p.decayMs=1400; p.sustain=80; p.releaseMs=ms(7,1000,2500);
                p.cutoff=range(8,1000,4200); break;
            case lead:
                p.attackMs=ms(6,3,14); p.decayMs=ms(7,220,450); p.sustain=71; p.releaseMs=ms(8,95,240);
                p.cutoff=range(9,3000,7000); break;
            case bass:
                p.attackMs=2; p.decayMs=p.alternate ? ms(6,800,1800) : ms(6,130,280);
                p.sustain=p.alternate ? 12 : 68; p.releaseMs=ms(7,90,220);
                p.cutoff=range(8,450,900); break;
            case fx:
                p.attackMs=p.alternate ? ms(6,700,1400) : 2;
                p.decayMs=ms(7,850,1600); p.sustain=0; p.releaseMs=ms(8,350,940);
                p.cutoff=range(9,1700,6800); break;
            case flute:
                p.attackMs=90; p.decayMs=ms(6,300,600); p.sustain=82; p.releaseMs=ms(7,130,280);
                p.cutoff=range(8,3100,5800); break;
            default: break;
        }
        if (p.modifiers&warm) p.cutoff*=.65;
        if (p.modifiers&bright) p.cutoff=std::max(p.cutoff,range(11,8200,11200));
        if (p.modifiers&loFi) p.cutoff=std::min(p.cutoff,4000.);
        if (p.modifiers&dark) p.cutoff=range(12,400,900);
        if (p.modifiers&plucky) {
            p.attackMs=1; p.decayMs=ms(13,120,220); p.sustain=0;
            p.releaseMs=ms(14,70,140);
        }
        if (p.modifiers&lush) p.spread=range(15,13,19);
        if (p.variation) {
            const auto nudge=[&](unsigned lane) {
                return .9+.2*(hash(seed^uint32_t(variation*17u+lane+0x8ba9u))&65535u)/65535.;
            };
            p.spread*=nudge(1);
            p.motion*=nudge(2);
            p.space=std::min(1.,p.space*nudge(3));
            p.color=std::min(1.,p.color*nudge(4));
        }
        return p;
    }

    bool active() const { return kind>=ep && kind<count; }
    bool mono() const { return kind==lead || kind==bass || kind==flute; }

    double render(double hz,double age,double released,double velocity,double rate,double phaseAge,
                  int side,double cut,int attack,int decay,int hold,int release) const {
        const double time=phaseAge>=0 ? phaseAge : age;
        const double drift=(modifiers&warm ? .00333*std::sin(tau*.43*age) : 0.)+
            (modifiers&loFi ? .011*std::sin(tau*.64*age)+.003*std::sin(tau*5.3*age) : 0.);
        const double radians=tau*hz*time+drift*hz*.32;
        const double elapsed=std::max(0.,age-released);
        const double fall=std::max(.001,decay*.001);
        const double onset=std::min(1.,elapsed/std::max(.001,attack*.001));
        const double sustainLevel=hold*.01;
        const double envelope=onset*(sustainLevel+(1.-sustainLevel)*std::exp(-2.4*std::max(0.,elapsed-attack*.001)/fall));
        const double end=std::clamp(1.-released/std::max(.005,release*.001),0.,1.);
        if (hz>=rate*.46 || envelope*end==0) return 0.;
        double sample=0.;
        switch (kind) {
            case ep: {
                const double fm=(.8+1.8*color)*std::exp(-age/.080)*std::sqrt(velocity);
                const double tine=ratio*hz<rate*.38 ? std::sin(radians+fm*std::sin(radians*ratio)) : std::sin(radians);
                const double body=.76*std::sin(radians)+.11*std::sin(radians*2)*lowPass(2*hz,cut);
                const double warm=lowPass(hz*ratio,cut*2.);
                const double tremolo=1.-(.10+.14*color)*(.5+.5*std::sin(tau*4.*age+side*1.4));
                sample=(body+(.11+.24*warm)*tine+.08*std::exp(-age/.14)*std::sin(3*radians))*tremolo;
                break;
            }
            case bell: {
                const double fm=(1.2+2.6*color)*std::exp(-age/(fall*.34));
                const double glass=ratio*hz<rate*.40 ? std::sin(radians+fm*std::sin(radians*ratio)) : std::sin(radians);
                const double upper=hz*2.756<rate*.44 ? .26*std::sin(radians*2.756+side*.48)*std::exp(-age/.22) : 0.;
                const double hp=hz/std::sqrt(hz*hz+250.*250.);
                sample=hp*(glass*.7+upper);
                break;
            }
            case pluck: {
                // Filtered-saw pluck: a fast closing spectral envelope simulates string damping.
                const double damp=320.+cut*std::exp(-age/(.10+.12*color));
                const double pick=.12*noise(age,rate,seed)*std::exp(-age/.014);
                sample=.83*partials(radians,hz,rate,damp)+pick;
                break;
            }
            case brass: {
                const double rise=std::min(age/ratio,1.);
                const double filter=400.+(cut-400.)*rise*(.84+.16*std::exp(-age/.28));
                const double lip=radians+tau*hz*.03*.0175*(1.-std::exp(-age/.03));
                sample=(partials(lip,hz,rate,filter)+.77*partials(lip*std::exp2(spread/1200.),hz,rate,filter)
                        +.77*partials(lip*std::exp2(-spread/1200.)+.33,hz,rate,filter))*.40;
                break;
            }
            case strings: {
                constexpr double detune[]{-1.30,-.43,.40,1.23};
                for (size_t i=0;i<std::size(detune);++i) {
                    const auto factor=std::exp2(detune[i]*spread/1200.);
                    const double pan=side*(double(i)-1.5)*.21;
                    sample+=(1.+pan)*partials(radians*factor+i*.36,hz*factor,rate,cut);
                }
                sample*=.24;
                break;
            }
            case pad: {
                const double lfo=std::sin(tau*motion*age);
                const double filter=cut*(.77+.23*lfo);
                const double pink=.55*noise(age,7000.,seed)+.28*noise(age,2800.,seed+1)+.17*noise(age,680.,seed+2);
                sample=(.54*partials(radians,hz,rate,filter)+.36*partials(radians*std::exp2(1.+spread/1200.)
                    +side*.55,hz*2,rate,filter)+.10*pink)*(1.+side*.19*lfo);
                break;
            }
            case lead: {
                const double vibrato=age>.25 ? std::sin(tau*5.15*(age-.25))*.65*std::min(1.,(age-.25)*5) : 0.;
                const double wave=radians+vibrato;
                const double pwm=.34+.13*std::sin(tau*(.45+color)*age);
                const auto saw=partials(wave,hz,rate,cut,.8);
                const auto pulse=partials(wave,hz,rate,cut,.8)-partials(wave+tau*pwm,hz,rate,cut,.8);
                sample=std::tanh(1.6*(.57*saw+.43*pulse))*.82;
                break;
            }
            case bass:
                if (alternate) {
                    // Exponentially falling pitch with integrated phase to avoid a discontinuity.
                    const double tauPitch=.009*(.9+.2*color);
                    const double thump=tau*hz*tauPitch*(std::exp2(18./12.)-1.)*(1.-std::exp(-age/tauPitch));
                    sample=std::tanh(1.8*std::sin(radians+thump))*.76;
                } else {
                    const double filter=310.+(cut-310.)*std::exp(-age/.14);
                    sample=.54*partials(radians,hz,rate,filter)+.38*std::sin(radians);
                }
                break;
            case fx: {
                const double sweep=alternate ? std::min(1.,age/1.55) : std::exp(-age/.34);
                const double phase=alternate ? 190.*time+cut*.30*time*time
                    : 88.*time+cut*.11*(1.-std::exp(-time/.34));
                // Narrow, continuously swept noise-driven resonances and a pitched sweep underneath.
                for (int n=0;n<5;++n) {
                    const double center=1.+(.03*n-.06);
                    sample+=std::sin(tau*center*phase+side*n*.31)*noise(age,110.+n*75.,seed+unsigned(n))*.11;
                }
                sample+=.33*std::sin(alternate ? radians*(.35+.38*sweep) : radians*.36+12.*(1.-std::exp(-age/.08)));
                break;
            }
            case flute: {
                const double vibrato=age>.24 ? (.37+.10*color)*std::sin(tau*5.*(age-.24))*std::min(1.,(age-.24)*5.) : 0.;
                const auto wave=radians+vibrato;
                sample=.83*std::sin(wave)+.095*std::sin(3*wave)*lowPass(3*hz,cut)
                    +.10*(noise(age,10000.,seed)-noise(age,4200.,seed))*(.23+.77*std::exp(-age/.11));
                break;
            }
            default: break;
        }
        if (modifiers&airy) sample=sample*.84+.19*(noise(age,12000.,seed+11)-noise(age,5100.,seed+11));
        if (modifiers&bright && !(modifiers&(dark|loFi)) && hz*5 < rate*.43)
            sample+=.08*std::sin(radians+std::sin(4.5*radians)*.65)*std::exp(-age/.42);
        if (modifiers&loFi) {
            sample*=hz/std::sqrt(hz*hz+200.*200.);
            sample=.84*sample+.16*std::round(sample*32.)/32.+.016*noise(age,2800.,seed+9);
        }
        if (modifiers&(dark|loFi)) sample*=lowPass((kind==ep || kind==bell ? 2.5 : 1.2)*hz,cut);
        if (modifiers&gritty) {
            const double accent=1.+.4/(1.+std::pow(hz*4./cut-1.,2.)*36.);
            sample=.86*std::tanh((3.5+.6*color)*(sample*accent+.14*std::sin(radians*.5)));
        } else if (modifiers&warm) sample=.85*std::tanh(1.4*sample);
        if (modifiers&lush) sample*=1.+side*.14*std::sin(tau*.29*age);
        return .46*sample*envelope*end*velocity;
    }

private:
    static constexpr double tau=6.283185307179586;
    static uint32_t hash(uint32_t x) {
        x^=x>>16; x*=0x7feb352du; x^=x>>15; x*=0x846ca68bu; return x^(x>>16);
    }
    static double noise(double time,double hz,uint32_t seed) {
        const double frame=time*hz;
        const auto first=uint32_t(std::fmod(frame,4294967296.));
        const double fraction=frame-std::floor(frame);
        const double a=(hash(first+seed)&65535u)/32767.5-1.;
        const double b=(hash(first+seed+1)&65535u)/32767.5-1.;
        return a+(b-a)*fraction;
    }
    static double lowPass(double frequency,double cutoff) {
        const double x=frequency/std::max(80.,cutoff);
        const double x2=x*x;
        return 1./(1.+x2*x2);
    }
    static double partials(double phase,double hz,double rate,double cutoff,double resonance=0) {
        const int count=std::clamp(int(rate*.45/hz),0,14);
        const double sine=std::sin(phase),cosine=std::cos(phase);
        double x=sine,y=cosine,signal=0.;
        for (int i=1;i<=count;++i) {
            const double position=hz*i/cutoff;
            const double peak=resonance/(1.+(position-1.)*(position-1.)*49.);
            signal+=x*(1.+peak)*lowPass(hz*i,cutoff)/i;
            const double next=x*cosine+y*sine;
            y=y*cosine-x*sine;
            x=next;
        }
        return signal*.64;
    }
};
}

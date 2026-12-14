#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace bgp {
struct Resonator {
    enum Control { material, strike, decay, tuning, motion, rhythm, size };
    enum Lock { toneLock=1, tuningLock=2, rhythmLock=4 };
    inline static constexpr std::array<int,size> defaults{0,28,520,0,45,1};
    inline static constexpr std::array<int,size> minimum{0,8,80,-12,0,0};
    inline static constexpr std::array<int,size> maximum{3,85,2200,12,100,4};
    inline static constexpr std::array<const char*,4> materials{"String","Wood","Glass","Metal"};
    inline static constexpr std::array<const char*,5> rhythms{"Quarter Notes","Eighth Notes","Triplet Eighths","Cross Rhythm","Staggered"};
    std::array<int,size> values=defaults;
    int locks=0;
    bool enabled=false;

    inline static constexpr double tau=6.283185307179586;

    double render(double hz,double age,double releaseAge,double velocity,double sampleRate,double bpm) const {
        constexpr double modes[][4]{{1,2,3,4},{1,1.99,3.79,5.43},{1,2.76,5.4,8.93},{1,1.48,2.22,4.38}};
        constexpr double loss[][4]{{1.0,1.7,2.8,4.3},{1.8,3.3,5.3,8.1},{.8,1.2,1.45,1.8},{.7,.95,1.3,1.65}};
        constexpr double intervals[][2]{{1,1},{.5,.5},{1./3,1./3},{.5,1./3},{.75,.5}};
        const int kind=values[material];
        const double hit=values[strike]*.01;
        const double damping=1000./values[decay];
        const double pitch=hz*std::exp2(values[tuning]/12.);
        const double movement=values[motion]*.01;
        const double held=std::max(0.,age-releaseAge);
        const double secondsPerBeat=60./std::clamp(bpm,40.,240.);
        const auto& rhythmInterval=intervals[values[rhythm]];
        const double mains=rhythmInterval[0]*secondsPerBeat;
        const double offsets=rhythmInterval[1]*secondsPerBeat;
        // Use held time to select strikes so releasing a key cannot start a new pulse.
        const double mainStart=std::floor(held/mains)*mains;
        const double pulse=age-mainStart;
        const double offset=offsets*.5;
        const double counterStart=std::floor((held-offset)/offsets)*offsets;
        const double counter=held>=offset ? age-offset-counterStart : -1.;
        const auto excite=[](double t,double frequency,double damp) {
            if (t<0.) return 0.;
            return std::min(1.,t*500.)*std::sin(tau*frequency*t)*std::exp(-damp*t);
        };
        double signal=0.;
        for (int i=0;i<4;++i) {
            const double frequency=pitch*modes[kind][i];
            if (frequency>=sampleRate*.49) break;
            const double weight=i==0 ? .84 : std::sin(3.141592653589793*(i+1)*hit)*(.72/(i+1));
            const double damp=damping*loss[kind][i]*2.6;
            double voice=excite(age,frequency,damp);
            if (movement>0.) {
                const double slow=.78+.22*std::sin(tau*held*.24+hit);
                const auto strikeTrain=[&](double time,double interval,bool previous) {
                    const double fade=std::clamp(time*500.,0.,1.);
                    const auto current=excite(time,frequency,damp);
                    return previous && fade<1. ? current+(1.-fade)*excite(time+interval,frequency,damp)
                                                : current;
                };
                voice=voice*(1.-movement)+movement*slow*(.72*strikeTrain(pulse,mains,mainStart>0.)
                    +.28*strikeTrain(counter,offsets,counterStart>0.));
            }
            signal+=weight*voice;
        }
        return .24*velocity*signal*std::max(0.,1.-releaseAge/tail());
    }

    double tail() const { return values[decay]*.001; }
};
}

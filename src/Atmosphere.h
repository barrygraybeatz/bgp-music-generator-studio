#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace bgp {
class Atmosphere {
public:
    using Stereo=std::array<double,2>;
    // Space, Motion, Color, Mix all use a normalized 0-1 range.
    void prepare(double sr) {
        rate=std::max(8000.,sr);
        buffer.assign(size_t(rate*.23)+4,{});
        reset();
    }
    void reset() { head=valid=0;phase=0;cloud={}; }
    Stereo process(Stereo dry,double space,double motion,double colour,double mix) {
        if (buffer.empty() || mix<=0) { valid=0;return dry; }
        Stereo result=dry, next{};
        constexpr double tau=6.283185307179586;
        const auto cycle=.036+space*.057;
        const auto swell=.67+.33*std::sin(tau*phase);
        for (size_t c=0;c<2;++c) {
            const auto tail=.47*read(.036+space*.031+c*.008,c)
                           +.31*read(.081+space*.039+c*.007,1-c)
                           +.22*read(.137+space*.044, c);
            double grain=0;
            for (int voice=0;voice<2;++voice) {
                const auto t=phase+.5*voice+c*.067;
                const auto offset=t-std::floor(t);
                grain+=read(.013+cycle*(1.-offset),c)*(.5-.5*std::cos(tau*offset));
            }
            cloud[c]+=(.045+.38*colour)*(tail-cloud[c]);
            const auto halo=(1.-colour)*cloud[c]+colour*tail;
            const auto wet=halo*(.73+.27*motion*swell)+grain*(.10+.36*motion*colour);
            next[c]=dry[c]+halo*(.29+.49*space);
            result[c]=dry[c]*(1.-.26*mix)+wet*mix;
        }
        buffer[head]=next;head=(head+1)%buffer.size();valid=std::min(valid+1,buffer.size()-1);
        phase+=1./(rate*cycle);
        if (phase>=1.) phase-=1.;
        return result;
    }
private:
    double read(double seconds,size_t channel) const {
        const auto delay=seconds*rate;
        const auto offset=size_t(delay);
        if (offset+1>valid) return 0;
        const auto a=(head+buffer.size()-offset)%buffer.size(), b=(a+buffer.size()-1)%buffer.size();
        return buffer[a][channel]+(delay-offset)*(buffer[b][channel]-buffer[a][channel]);
    }
    double rate=48000,phase=0;
    size_t head=0,valid=0;
    Stereo cloud{};
    std::vector<Stereo> buffer;
};
}

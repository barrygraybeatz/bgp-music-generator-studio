#pragma once
#include <algorithm>
#include <array>
#include <cmath>

namespace bgp {
inline constexpr std::array<const char*,4> stemNames{"Vocals","Drums","Bass","Other"};

class StemIsolator {
public:
    explicit StemIsolator(double rate)
        : bass(rate,150,false), vocalLow(rate,300,true), vocalHigh(rate,4500,false),
          hats{Crossover(rate,6000,true),Crossover(rate,6000,true)},
          fast(float(-std::expm1(-1/(rate*.002)))), slow(float(-std::expm1(-1/(rate*.045)))) {}

    std::array<std::array<float,2>,4> next(float left,float right) noexcept {
        const float mid=(left+right)*.5f;
        const float low=bass.next(mid);
        const float magnitude=std::max(std::abs(left),std::abs(right));
        envelope+=fast*(magnitude-envelope);
        average+=slow*(magnitude-average);
        const float attack=std::clamp((envelope-average)*1.8f/(average+.02f),0.f,1.f);
        const float vocal=vocalHigh.next(vocalLow.next(mid))*(1.f-.85f*attack);
        std::array<std::array<float,2>,4> result{};
        for (size_t channel=0;channel<2;++channel) {
            const float input=channel ? right : left;
            const float hat=hats[channel].next(input);
            const float drum=hat*.75f+(input-low-hat)*attack*.75f;
            result[0][channel]=vocal;
            result[1][channel]=drum;
            result[2][channel]=low;
            result[3][channel]=input-(vocal+drum+low);
        }
        return result;
    }

private:
    class Crossover {
    public:
        Crossover(double rate,double hz,bool high) {
            const auto w=6.283185307179586*std::min(hz,rate*.45)/rate;
            const auto cosine=std::cos(w);
            const auto alpha=std::sin(w)*.7071067811865475;
            const auto scale=1./(1.+alpha);
            b0=float((1.+(high ? cosine : -cosine))*.5*scale);
            b1=(high ? -2.f : 2.f)*b0;
            a1=float(-2.*cosine*scale);
            a2=float((1.-alpha)*scale);
        }
        float next(float input) noexcept {
            for (auto& stage:states) {
                const auto y=b0*input+stage[0];
                stage[0]=b1*input-a1*y+stage[1];
                stage[1]=b0*input-a2*y;
                input=y;
            }
            return input;
        }
    private:
        std::array<std::array<float,2>,2> states{};
        float b0,b1,a1,a2;
    };

    Crossover bass,vocalLow,vocalHigh;
    std::array<Crossover,2> hats;
    float fast,slow,envelope=0,average=0;
};
}

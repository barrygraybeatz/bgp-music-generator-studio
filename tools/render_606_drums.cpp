#include "BassDrum.hpp"
#include "Clap.hpp"
#include "HiHats.hpp"
#include "Snare.hpp"
#include "T06HiHats.hpp"
#include "Toms.hpp"
#include <iostream>

using namespace SynthDrums606;

int main() {
    constexpr float rate=44100;
    for (int kit=0;kit<3;++kit) {
        const float color=static_cast<float>(kit)-1.f;
        for (int pad=0;pad<16;++pad) {
            const auto seed=0x6060u+31u*kit+pad;
            const bool dark=kit==0;
            const auto render=[](auto& voice) {
                for (int frame=0;frame<44100;++frame) {
                    const float value=voice.process();
                    std::cout.write(reinterpret_cast<const char*>(&value),sizeof(value));
                }
            };
            switch (pad) {
            case 0: case 15: {
                BassDrumVoice kick;
                kick.init(rate);
                kick.trigger(pad==0 ? .38f+color*.14f : .18f,
                             (pad==0 ? .65f : .85f)-color*.12f,
                             (pad==0 ? 1.5f : -4.f)+color*2.f,0.f);
                render(kick);
                break;
            }
            case 1: case 8: case 12: {
                SnareVoice snare;
                snare.init(rate,seed);
                const float body=pad==1 ? .88f : pad==8 ? 1.38f : .72f;
                snare.trigger((pad==1 ? .63f : .34f)-color*.12f,body+color*.10f,
                              pad==8 ? .2f : .74f,.9f+color*.2f);
                render(snare);
                break;
            }
            case 2: case 9: case 13: {
                ClapVoice clap;
                clap.init(rate);
                const float pitch=pad==2 ? 1.f : pad==9 ? 1.39f : .73f;
                clap.trigger((pad==2 ? .73f : .43f)-color*.10f,pitch+color*.13f,
                             pad==9 ? .9f : .48f);
                render(clap);
                break;
            }
            case 3: case 4: case 5: case 14: {
                const bool open=pad==4 || pad==5;
                const float decay=pad==5 ? .93f : pad==4 ? .61f : pad==3 ? .36f : .15f;
                const float pitch=(pad==14 ? 1.5f : pad==5 ? .75f : 1.f)+color*.13f;
                if (dark) {
                    T06HiHatVoice hat;
                    hat.init(rate);
                    hat.trigger(open ? HiHatArticulation::open : HiHatArticulation::closed,decay,pitch);
                    render(hat);
                } else {
                    MetalHiHatVoice hat;
                    hat.init(rate);
                    hat.trigger(open ? kOpenHatSpec : kClosedHatSpec,decay,pitch);
                    render(hat);
                }
                break;
            }
            default: {
                TomVoice tom;
                tom.init(rate,seed);
                const float pitch=pad==6 ? .84f : pad==7 ? 1.15f : pad==10 ? 1.48f : 1.92f;
                tom.trigger(pad==6 || pad==10 ? kLowTomSpec : kHighTomSpec,
                            (pad==6 || pad==7 ? .8f : .45f)-color*.1f,pitch+color*.14f);
                render(tom);
                break;
            }
            }
        }
    }
    return std::cout.good() ? 0 : 1;
}

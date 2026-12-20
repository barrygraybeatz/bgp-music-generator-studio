#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cctype>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace bgp {
struct GeneratedFx {
    enum Control {
        filterMix,filterMode,filterLow,filterHigh,filterQ,filterSweep,midBoost,
        driveMix,drive,crushBits,crushRate,noiseLevel,
        compressionMix,threshold,ratio,makeup,attack,release,
        modulationMix,modulationType,depth,modulationRate,
        delayMix,division,feedback,damping,pingPong,
        reverbMix,room,predelay,reverbDamping,count
    };
    struct Spec { const char* label; double low,high,initial; };
    inline static constexpr std::array<Spec,count> specs{{
        {"Mix",0,100,0},{"Mode",0,2,0},{"Low cutoff Hz",25,2000,250},{"High cutoff Hz",200,18000,4500},
        {"Resonance Q",.55,7,.707},{"Sweep",0,100,0},{"Mid emphasis",0,100,0},
        {"Mix",0,100,0},{"Drive dB",0,30,4},{"Bit depth",6,24,24},{"Sample rate Hz",4000,48000,48000},
        {"Noise dB",-100,-32,-100},{"Mix",0,100,0},{"Threshold dB",-60,0,-18},{"Ratio",1,12,3},
        {"Makeup dB",0,18,0},{"Attack ms",.2,30,5},{"Release ms",15,500,90},
        {"Mix",0,100,0},{"Type",0,2,0},{"Depth",0,100,40},{"Rate Hz",.05,6,.6},
        {"Mix",0,100,0},{"Division",0,3,1},{"Feedback",0,80,35},{"Damping Hz",350,14000,5000},
        {"Ping-pong",0,1,1},{"Mix",0,100,0},{"Room size",0,100,50},{"Pre-delay ms",0,100,15},
        {"Damping",0,100,45}
    }};
    enum Module { filter,saturation,dynamics,modulation,delay,reverb,modules };
    inline static constexpr std::array<Control,modules> mixControls{
        filterMix,driveMix,compressionMix,modulationMix,delayMix,reverbMix};
    inline static constexpr std::array<const char*,modules> moduleNames{
        "Filter / EQ","Saturation","Dynamics","Modulation","Tempo Delay","Reverb"};
    inline static constexpr std::array<const char*,6> categories{
        "Lo-Fi / Vintage Tape","Ambient / Space / Wash","Distortion / Grit / Crush",
        "Drum Bus / Punch","Vocal / Lead Polish","Underwater / Filtered"};
    using Values=std::array<double,count>;
    using Bypasses=std::array<bool,modules>;
    using Stereo=std::array<double,2>;
    struct Preset { Values values; Bypasses bypass{}; };

    static Values defaults() {
        Values values{};
        for (size_t i=0;i<values.size();++i) values[i]=specs[i].initial;
        return values;
    }
    static Preset preset(int index,unsigned revision=0) {
        Preset p{defaults(),{}};
        auto& v=p.values;
        const double variation=(int(revision%5)-2)*.04;
        switch (index) {
            case 0:
                v[filterMix]=100; v[filterMode]=2; v[filterLow]=250; v[filterHigh]=4500;
                v[driveMix]=35; v[drive]=6; v[noiseLevel]=-63;
                v[modulationMix]=53; v[modulationType]=2; v[modulationRate]=.5;
                v[reverbMix]=14; v[room]=29; v[reverbDamping]=78; break;
            case 1:
                v[filterMix]=100; v[filterMode]=1; v[filterLow]=200;
                v[modulationMix]=45; v[depth]=64;
                v[delayMix]=31; v[division]=2; v[feedback]=35;
                v[reverbMix]=55; v[room]=95; v[predelay]=33; break;
            case 2:
                v[filterMix]=79; v[filterHigh]=5200; v[midBoost]=54;
                v[driveMix]=84; v[drive]=21; v[crushBits]=revision%2 ? 8 : 24;
                v[crushRate]=revision%2 ? 12000 : 48000;
                v[compressionMix]=44; v[threshold]=-20; v[ratio]=4; break;
            case 3:
                v[compressionMix]=50; v[threshold]=-22; v[ratio]=4; v[attack]=.7; v[release]=48;
                v[makeup]=2; v[driveMix]=23; v[drive]=4;
                v[reverbMix]=10; v[room]=12; v[predelay]=0; break;
            case 4:
                v[filterMix]=100; v[filterMode]=1; v[filterLow]=100;
                v[compressionMix]=68; v[ratio]=3; v[threshold]=-18; v[attack]=7; v[release]=110;
                v[modulationMix]=12; v[depth]=22; v[delayMix]=11; v[division]=0; v[feedback]=20;
                v[reverbMix]=24; v[room]=68; v[predelay]=30; break;
            case 5:
                v[filterMix]=100; v[filterHigh]=610; v[filterQ]=.83; v[filterSweep]=24;
                v[reverbMix]=56; v[room]=74; v[reverbDamping]=83; break;
            default: break;
        }
        v[filterHigh]*=1.+variation;
        v[depth]*=1.+variation;
        v[room]*=1.+variation*.5;
        return p;
    }
    static Preset parse(std::string_view prompt) {
        std::string words=" ";
        for (const unsigned char c:prompt) {
            if (std::isalnum(c)) words+=char(std::tolower(c));
            else if (words.back()!=' ') words+=' ';
        }
        if (words.back()!=' ') words+=' ';
        const auto matches=[&](std::initializer_list<const char*> tokens) {
            for (const auto* token:tokens) if (words.find(" "+std::string(token)+" ")!=std::string::npos) return true;
            return false;
        };
        const bool loFi=matches({"lo fi","lofi","telephone","radio","vintage","tape"});
        const bool lessHigh=matches({"underwater","muffled","dark"});
        const bool crush=matches({"crushed","bitcrush","bitcrusher","8 bit","digital"});
        const bool grit=matches({"gritty","warm","saturated","distorted","crunchy","grit"});
        const bool wide=matches({"wide","lush","chorus","stereo"});
        const bool space=matches({"spacey","stadium","huge","wash","dreamy","shimmering","space","hall"});
        const bool punch=matches({"punchy","tight","slam","drum bus"});
        const bool voice=matches({"vocal","lead","plate"});
        const bool echo=matches({"delay","echo","ping pong"});
        auto p=preset(voice ? 4 : punch ? 3 : lessHigh ? 5 : loFi ? 0 : space ? 1 : -1,2);
        auto& v=p.values;
        if (loFi) {
            v[filterMix]=100; v[filterMode]=2; v[filterLow]=300; v[filterHigh]=3500;
            v[modulationMix]=40; v[modulationType]=2; v[noiseLevel]=-63; v[driveMix]=38; v[drive]=5;
        }
        if (lessHigh) {
            v[filterMix]=100; v[filterMode]=0; v[filterHigh]=loFi ? 610 : 740;
            v[filterSweep]=24; v[reverbMix]=57; v[room]=77; v[reverbDamping]=81;
        }
        if (grit) {
            v[driveMix]=70; v[drive]=matches({"warm"}) ? 7 : 17;
            v[compressionMix]=55; v[threshold]=-23; v[ratio]=4;
        }
        if (crush) { v[driveMix]=82; v[crushBits]=8; v[crushRate]=12000; }
        if (wide) {
            v[modulationMix]=48; v[modulationType]=0; v[depth]=73;
            v[delayMix]=25; v[pingPong]=1;
        }
        if (space || echo) {
            v[delayMix]=space ? 34 : 28; v[division]=voice ? 0 : 2; v[feedback]=35;
            if (space) { v[room]=95; v[reverbMix]=56; v[predelay]=voice ? 30 : 39; }
        }
        if (punch) {
            v[compressionMix]=52; v[ratio]=7; v[attack]=.6; v[release]=42;
            v[threshold]=-24; v[makeup]=2; v[room]=16; v[reverbMix]=9;
        }
        if (!loFi && !lessHigh && !crush && !grit && !wide && !space && !punch && !voice && !echo)
            v[reverbMix]=12;
        return p;
    }

    void prepare(double newRate) {
        rate=newRate;
        smoothing=coefficient(.018);
        modLine.prepare(size_t(rate*.06)+4);
        delayLine.prepare(size_t(rate*3.)+4);
        preLine.prepare(size_t(rate*.110)+4);
        constexpr double lengths[]{.0297,.0371,.0411,.0479};
        for (size_t i=0;i<4;++i) roomLines[i].prepare(size_t(rate*lengths[i])+4);
        state=defaults();
        for (auto c:mixControls) state[c]=0;
        desired=state;
        filterState={}; delayLow={}; roomLow={}; phase=0; latched={}; crushClock=1;
        envelope=0; compressorGain=1; filterInput=filterOutput=0;
        delaySamples=rate*.25; sweepPhase=0.; random=781u;
    }

    void configure(const Preset& p,double bpm) {
        desired=p.values;
        for (size_t i=0;i<desired.size();++i)
            desired[i]=std::isfinite(desired[i]) ? std::clamp(desired[i],specs[i].low,specs[i].high) : specs[i].initial;
        for (size_t i=0;i<modules;++i) if (p.bypass[i]) desired[mixControls[i]]=0;
        tempo=bpm>0 && std::isfinite(bpm) ? std::clamp(bpm,24.,480.) : 120.;
    }

    Stereo process(Stereo audio) {
        for (size_t i=0;i<state.size();++i) state[i]+=smoothing*(desired[i]-state[i]);
        filterBlock(audio);
        driveBlock(audio);
        dynamicsBlock(audio);
        modulationBlock(audio);
        delayBlock(audio);
        reverbBlock(audio);
        return audio;
    }
    static double limit(double sample) {
        if (!std::isfinite(sample)) return 0.;
        const double magnitude=std::abs(sample);
        return magnitude<=.86 ? sample : std::copysign(.86+.14*std::tanh((magnitude-.86)/.14),sample);
    }

private:
    static constexpr double tau=6.2831853071795864769;
    struct Line {
        std::vector<Stereo> data;
        size_t head=0;
        void prepare(size_t size) { data.assign(size,{}); head=0; }
        double read(double offset,size_t channel) const {
            offset=std::clamp(offset,1.,double(data.size()-2));
            const auto whole=size_t(offset);
            const auto first=(head+data.size()-whole)%data.size();
            const auto second=(first+data.size()-1)%data.size();
            const double fraction=offset-double(whole);
            return data[first][channel]+fraction*(data[second][channel]-data[first][channel]);
        }
        void push(Stereo sample) { data[head]=sample; if (++head==data.size()) head=0; }
    };
    struct StateVariable {
        double low=0,band=0;
        Stereo process(double x,double g,double q) {
            const double r=1./q;
            const double v=(band+g*(x-low))/(1.+g*(g+r));
            const double l=low+g*v;
            band=2*v-band; low=2*l-low;
            return {l,x-r*v-l};
        }
    };
    double coefficient(double seconds) const { return 1.-std::exp(-1./(seconds*rate)); }
    double pole(double hz) const { return 1.-std::exp(-tau*std::min(hz,rate*.44)/rate); }
    double filterG(double hz) const { return std::tan(tau*.5*std::min(hz,rate*.44)/rate); }
    static double amplitude(double db) { return std::pow(10.,db*.05); }
    static void blend(Stereo& signal,const Stereo& wet,double mix) {
        for (size_t i=0;i<2;++i) signal[i]+=mix*.01*(wet[i]-signal[i]);
    }
    void filterBlock(Stereo& audio) {
        if (state[filterMix]<.0001) return;
        sweepPhase+=tau*.17/rate;
        if (sweepPhase>=tau) sweepPhase-=tau;
        const double high=std::max(210.,state[filterHigh]*(1.+.24*state[filterSweep]*.01*std::sin(sweepPhase)));
        const double highG=filterG(high), lowG=filterG(state[filterLow]);
        const double mode=state[filterMode];
        const double lpWeight=std::max(0.,1.-mode), bpWeight=std::max(0.,mode-1.);
        const double hpWeight=1.-lpWeight-bpWeight;
        Stereo result{};
        double in=0,out=0;
        for (size_t c=0;c<2;++c) {
            const auto hp=filterState[c][2].process(audio[c],lowG,.707)[1];
            const auto lp=filterState[c][0].process(audio[c],highG,state[filterQ])[0];
            const auto lp24=filterState[c][1].process(lp,highG,.707)[0];
            const auto bp=filterState[c][3].process(hp,highG,.707)[0];
            const auto mid=filterState[c][4].process(audio[c],filterG(1250),1.2);
            result[c]=lpWeight*lp24+hpWeight*hp+bpWeight*bp+
                state[midBoost]*.006*(audio[c]-mid[0]-mid[1]);
            in+=audio[c]*audio[c]; out+=result[c]*result[c];
        }
        filterInput+=smoothing*.3*(in-filterInput);
        filterOutput+=smoothing*.3*(out-filterOutput);
        const double compensation=std::clamp(std::sqrt((filterInput+.0001)/(filterOutput+.0001)),.58,1.22);
        for (auto& sample:result) sample*=compensation;
        blend(audio,result,state[filterMix]);
    }
    void driveBlock(Stereo& audio) {
        if (state[driveMix]<.0001) return;
        const double gain=amplitude(state[drive]);
        const double compensate=std::sqrt(gain);
        const double quantize=std::exp2(state[crushBits]-1.);
        crushClock+=state[crushBits]>23.9 && state[crushRate]>47990. ? 1. : std::min(1.,state[crushRate]/rate);
        if (crushClock>=1.) {
            crushClock-=std::floor(crushClock);
            for (size_t c=0;c<2;++c)
                latched[c]=std::round(std::tanh(audio[c]*gain)*quantize)/quantize/compensate;
        }
        Stereo wet=latched;
        const double noise=state[noiseLevel]<-97. ? 0. : amplitude(state[noiseLevel]);
        if (noise>0) for (auto& sample:wet) {
            random^=random<<13; random^=random>>17; random^=random<<5;
            const auto draw=double(random)/4294967295.;
            sample+=noise*((draw-.5)*.12+(draw>.996 ? (draw-.998)*130 : 0.));
        }
        blend(audio,wet,state[driveMix]);
    }
    void dynamicsBlock(Stereo& audio) {
        if (state[compressionMix]<.0001) return;
        const double peak=std::max(std::abs(audio[0]),std::abs(audio[1]));
        const double reaction=coefficient((peak>envelope ? state[attack] : state[release])*.001);
        envelope+=reaction*(peak-envelope);
        const double level=20.*std::log10(std::max(envelope,1e-8));
        const double gain=amplitude(state[makeup]-std::max(0.,level-state[threshold])*(1.-1./state[ratio]));
        compressorGain+=smoothing*(gain-compressorGain);
        blend(audio,{audio[0]*compressorGain,audio[1]*compressorGain},state[compressionMix]);
    }
    void modulationBlock(Stereo& audio) {
        phase+=tau*state[modulationRate]/rate;
        if (phase>tau*16) phase-=tau*16;
        const double type=state[modulationType], width=state[depth]*.01;
        Stereo wet{},feed=audio;
        for (size_t c=0;c<2;++c) {
            const auto lfo=std::sin(phase+c*1.45);
            const double chorus=.018+width*.006*lfo;
            const double flange=.0035+width*.0027*lfo;
            const double tape=.010+width*(.0035*lfo+.00036*std::sin(phase*12.0+c*.55));
            const double time=type<=1 ? chorus+(flange-chorus)*type : flange+(tape-flange)*(type-1.);
            const double delayed=modLine.read(rate*time,c);
            wet[c]=type<=1.5 ? (audio[c]+delayed)*.5 : delayed;
            feed[c]+=.39*std::max(0.,1.-std::abs(type-1.))*delayed*state[modulationMix]*.01;
        }
        modLine.push(feed);
        blend(audio,wet,state[modulationMix]);
    }
    void delayBlock(Stereo& audio) {
        constexpr double divisions[]{1.,.5,.75,.25};
        const int divisionIndex=std::clamp(int(std::lround(desired[division])),0,3);
        delaySamples+=smoothing*.2*(rate*60./tempo*divisions[divisionIndex]-delaySamples);
        const double damp=pole(state[damping]);
        Stereo wet{},feed{};
        for (size_t c=0;c<2;++c) {
            wet[c]=delayLine.read(delaySamples,c);
            delayLow[c]+=damp*(wet[c]-delayLow[c]);
        }
        const double cross=state[pingPong];
        for (size_t c=0;c<2;++c)
            feed[c]=audio[c]+state[feedback]*.01*(delayLow[c]+cross*(delayLow[1-c]-delayLow[c]));
        delayLine.push(feed);
        blend(audio,wet,state[delayMix]);
    }
    void reverbBlock(Stereo& audio) {
        Stereo source=audio;
        for (size_t c=0;c<2;++c) if (state[predelay]>.05) source[c]=preLine.read(rate*state[predelay]*.001,c);
        preLine.push(audio);
        const double damp=pole(9000.-state[reverbDamping]*82.);
        for (size_t i=0;i<4;++i) {
            const auto wet=roomLines[i].read(double(roomLines[i].data.size()-3),0);
            roomLow[i]+=damp*(wet-roomLow[i]);
        }
        const auto& r=roomLow;
        const std::array<double,4> mixed{r[0]+r[1]+r[2]+r[3],r[0]-r[1]+r[2]-r[3],
            r[0]+r[1]-r[2]-r[3],r[0]-r[1]-r[2]+r[3]};
        const double decay=.22+.0074*state[room];
        for (size_t i=0;i<4;++i)
            roomLines[i].push({.42*source[i%2]+.5*decay*mixed[i],0.});
        blend(audio,{.42*(r[0]+r[2]-r[1]),.42*(r[1]+r[3]-r[2])},state[reverbMix]);
    }
    double rate=44100.,tempo=120.,smoothing=.001,phase=0,sweepPhase=0,crushClock=1,delaySamples=11025.;
    double envelope=0,compressorGain=1,filterInput=0,filterOutput=0;
    Values state{},desired{};
    uint32_t random=781u;
    Stereo latched{},delayLow{};
    std::array<double,4> roomLow{};
    std::array<std::array<StateVariable,5>,2> filterState{};
    Line modLine,delayLine,preLine;
    std::array<Line,4> roomLines;
};
}

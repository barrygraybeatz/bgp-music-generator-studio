#include "SampleAnalysis.h"
#include <algorithm>
#include <cmath>
#include <complex>
#include <numeric>

namespace bgp {
void estimateKey(SampleAnalysis& result,const std::array<double,12>& chroma) {
    constexpr std::array<double,12> major{6.35,2.23,3.48,2.33,4.38,4.09,2.52,5.19,2.39,3.66,2.29,2.88};
    constexpr std::array<double,12> minor{6.33,2.68,3.52,5.38,2.60,3.53,2.54,4.75,3.98,2.69,3.34,3.17};
    const auto peak=*std::max_element(chroma.begin(),chroma.end());
    if (peak<=0 || std::count_if(chroma.begin(),chroma.end(),[&](double weight) {
            return weight>peak*0.16;
        })<3) return;
    const auto mean=std::accumulate(chroma.begin(),chroma.end(),0.0)/12.0;
    double best=-1.0, runnerUp=-1.0;
    int bestKey=-1,bestMode=-1;
    for (int mode=0;mode<2;++mode) {
        const auto& profile=mode==0 ? major : minor;
        const auto profileMean=std::accumulate(profile.begin(),profile.end(),0.0)/12.0;
        for (int root=0;root<12;++root) {
            double covariance=0,profileEnergy=0,sampleEnergy=0;
            for (int semitone=0;semitone<12;++semitone) {
                const auto a=chroma[(root+semitone)%12]-mean;
                const auto b=profile[semitone]-profileMean;
                covariance+=a*b;
                profileEnergy+=b*b;
                sampleEnergy+=a*a;
            }
            const auto score=covariance/std::sqrt(std::max(profileEnergy*sampleEnergy,1e-12));
            if (score>best) {
                runnerUp=best;
                best=score;
                bestKey=root;
                bestMode=mode;
            } else {
                runnerUp=std::max(runnerUp,score);
            }
        }
    }
    if (best>=0.48 && best-runnerUp>=0.045) {
        result.key=bestKey;
        result.scale=bestMode;
    }
}
namespace {
std::array<double,12> sampleChroma(const Sample& sample) {
    constexpr int size=2048, rate=8000;
    constexpr double pi=3.14159265358979323846;
    std::array<double,12> chroma{};
    std::array<std::complex<double>,size> spectrum{};
    std::array<double,size> window{};
    for (int i=0;i<size;++i) window[i]=0.5-0.5*std::cos(2*pi*i/(size-1));
    const auto duration=double(sample.mono.size())/sample.rate;
    const auto hop=std::max(0.096,duration/180.0);
    for (double start=0;start<duration;start+=hop) {
        double energy=0;
        for (int i=0;i<size;++i) {
            const double time=start+double(i)/rate;
            const auto value=time<duration ? double(sample.at(time))*window[i] : 0.0;
            spectrum[i]=value;
            energy+=value*value;
        }
        if (energy<0.025) continue;
        for (int i=1,j=0;i<size;++i) {
            int bit=size>>1;
            while (j&bit) { j^=bit; bit>>=1; }
            j^=bit;
            if (i<j) std::swap(spectrum[i],spectrum[j]);
        }
        for (int length=2;length<=size;length<<=1) {
            const auto stride=std::polar(1.0,-2*pi/length);
            for (int first=0;first<size;first+=length) {
                std::complex<double> phase=1;
                for (int i=0;i<length/2;++i) {
                    const auto even=spectrum[first+i];
                    const auto odd=spectrum[first+i+length/2]*phase;
                    spectrum[first+i]=even+odd;
                    spectrum[first+i+length/2]=even-odd;
                    phase*=stride;
                }
            }
        }
        std::array<double,size/2> magnitude{};
        for (int i=0;i<size/2;++i) magnitude[i]=std::abs(spectrum[i]);
        const auto peak=*std::max_element(magnitude.begin()+12,magnitude.begin()+390);
        if (peak<=0) continue;
        std::vector<double> fundamentals;
        for (int i=12;i<390;++i) {
            const auto left=magnitude[i-1],center=magnitude[i],right=magnitude[i+1];
            if (center<peak*.10 || center<=left || center<right) continue;
            const auto fraction=0.5*(left-right)/(left-2*center+right);
            const auto hz=(i+fraction)*rate/size;
            const auto note=69+12*std::log2(hz/440.0);
            const auto midi=int(std::lround(note));
            if (std::abs(note-midi)>0.38) continue;
            const bool overtone=std::any_of(fundamentals.begin(),fundamentals.end(),[&](double fundamental) {
                const auto ratio=hz/fundamental;
                const auto harmonic=std::lround(ratio);
                return harmonic>=2 && harmonic<=8 && std::abs(ratio-harmonic)<.025*harmonic;
            });
            chroma[midi%12]+=(overtone ? .13 : 1.0)*center/peak;
            if (!overtone) fundamentals.push_back(hz);
        }
    }
    return chroma;
}
}
int estimateChordRoot(const Sample& sample,int fallback) {
    if (sample.mono.empty() || sample.rate<8000) return fallback;
    const auto chroma=sampleChroma(sample);
    const auto peak=std::max_element(chroma.begin(),chroma.end());
    if (*peak<=0) return fallback;
    double best=0;
    int chosen=int(peak-chroma.begin());
    for (int root=0;root<12;++root) {
        const auto third=std::max(chroma[(root+3)%12],chroma[(root+4)%12]);
        const auto fifth=chroma[(root+7)%12];
        if (third<*peak*.18 || fifth<*peak*.18) continue;
        const auto score=chroma[root]*1.3+third+fifth;
        if (score>best) { best=score; chosen=root; }
    }
    return chosen;
}
SampleAnalysis analyseSample(const Sample& sample) {
    SampleAnalysis result;
    if (sample.rate < 8000 || sample.mono.empty()) return result;
    constexpr int envelopeRate = 100;
    const int frames = int(sample.mono.size() * envelopeRate / sample.rate);
    std::vector<double> envelope(frames);
    for (int i = 0; i < frames; ++i) {
        const auto first = size_t(i * sample.rate / envelopeRate);
        const auto last = std::min(sample.mono.size(),size_t((i+1) * sample.rate / envelopeRate));
        double energy = 0;
        for (auto j = first; j < last; ++j) energy += sample.mono[j] * sample.mono[j];
        envelope[i] = std::sqrt(energy / std::max<size_t>(1,last-first));
    }
    std::vector<double> onset(frames);
    for (int i = 1; i < frames; ++i)
        onset[i] = std::max(0.0,envelope[i]-envelope[i-1]);
    const double energy = std::inner_product(onset.begin(),onset.end(),onset.begin(),0.0);
    auto correlation = [&](int lag) {
        if (lag <= 0 || lag * 3 > frames) return 0.0;
        return std::inner_product(onset.begin()+lag,onset.end(),onset.begin(),0.0) / std::max(energy,1e-8);
    };
    if (envelope.empty()) return result;
    const auto peak = std::max_element(envelope.begin(),envelope.end());
    const bool transient = *std::max_element(onset.begin(),onset.end()) > 0.12 * *peak;
    double best = 0.25;
    for (int lag = 25; transient && lag <= 150 && lag*3 <= frames; ++lag) {
        const auto score = correlation(lag) + 0.3 * correlation(lag*2);
        if (score <= best) continue;
        best = score;
        result.tempo = int(std::lround(6000.0/lag));
    }
    if (*peak < 0.01) return result;
    estimateKey(result,sampleChroma(sample));
    if (envelope.front()>.15 * *peak) result.onsets.push_back(0);
    int lastOnset=result.onsets.empty() ? -6 : 0;
    for (int frame=1;frame+1<frames;++frame) {
        if (frame-lastOnset<6 || onset[frame]<std::max(.09 * *peak,.16 * envelope[frame-1]) ||
            onset[frame]<onset[frame-1] || onset[frame]<=onset[frame+1]) continue;
        result.onsets.push_back(double(frame)/envelopeRate);
        lastOnset=frame;
    }
    constexpr int pitchRate = 8000;
    const double first = double(peak-envelope.begin()) / envelopeRate;
    const int count = std::min(1200,int((sample.mono.size()/sample.rate-first)*pitchRate));
    if (count < 320) return result;
    std::vector<double> values(count);
    for (int i = 0; i < count; ++i) values[i] = sample.at(first + double(i)/pitchRate);
    const auto mean = std::accumulate(values.begin(),values.end(),0.0)/count;
    for (auto& v : values) v -= mean;
    auto pitchCorrelation = [&](int lag) {
        double aa=0,bb=0,ab=0;
        for (int j=lag;j<count;++j) {
            aa+=values[j]*values[j]; bb+=values[j-lag]*values[j-lag]; ab+=values[j]*values[j-lag];
        }
        return ab/std::sqrt(std::max(aa*bb,1e-12));
    };
    for (int lag=8;lag<200;++lag) {
        const auto score=pitchCorrelation(lag);
        if (score>0.82 && score>=pitchCorrelation(lag-1) && score>pitchCorrelation(lag+1)) {
            result.pitch=int(std::lround(69+12*std::log2((double(pitchRate)/lag)/440)));
            break;
        }
    }
    return result;
}
}

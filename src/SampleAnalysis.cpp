#include "SampleAnalysis.h"
#include <algorithm>
#include <cmath>
#include <numeric>

namespace bgp {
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
    if (envelope.front()>.15 * *peak) result.onsets.push_back(0);
    int lastOnset=result.onsets.empty() ? -6 : 0;
    for (int frame=1;frame+1<frames;++frame) {
        if (frame-lastOnset<6 || onset[frame]<.065 * *peak ||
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

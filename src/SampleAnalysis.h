#pragma once
#include "Sampler.h"
#include <array>

namespace bgp {
struct SampleAnalysis {
    int tempo = 0;
    int pitch = -1;
    int key = -1;
    int scale = -1;
    std::vector<double> onsets;
};
void estimateKey(SampleAnalysis&,const std::array<double,12>& chroma);
int estimateChordRoot(const Sample&,int fallback);
SampleAnalysis analyseSample(const Sample&);
}

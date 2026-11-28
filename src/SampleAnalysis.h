#pragma once
#include "Sampler.h"

namespace bgp {
struct SampleAnalysis {
    int tempo = 0;
    int pitch = -1;
};
SampleAnalysis analyseSample(const Sample&);
}

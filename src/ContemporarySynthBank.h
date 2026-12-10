#pragma once
#include "SynthPatch.h"

namespace bgp {
struct ContemporarySynthPreset {
    const char* name;
    const char* tags;
    int lowNote, highNote;
    std::array<int, SynthPatch::size> values;

    SynthPatch patch() const {
        SynthPatch result;
        result.enabled=true;
        result.values=values;
        return result;
    }
};

inline constexpr const char* contemporarySynthBankName="Urban / Essentials";
inline constexpr std::array<ContemporarySynthPreset,20> contemporarySynthBank{{
    {"Concrete Sub", "hip hop trap 808 bass sub", 28, 52,
     {0,7,30,0,52,2,720,54,130,6,0,1,0,18,0,5,0,1,70,0,0,0,0,0}},
    {"Drill Edge", "drill trap 808 bass", 28, 52,
     {7,3,28,0,61,3,540,62,95,9,3,1,0,24,0,5,0,1,70,0,0,0,0,0}},
    {"Nightglass", "drill trap bell melody", 60, 84,
     {5,8,25,-7,76,1,430,0,460,9,4,1,2,9,3,5,0,1,70,0,0,0,0,0}},
    {"Nightwood Tine", "amapiano keys soft percussive", 48, 76,
     {5,0,42,1,54,4,480,12,270,7,3,1,2,12,0,5,0,1,70,0,0,0,0,0}},
    {"Low Step", "amapiano bass short sub", 33, 52,
     {0,3,10,0,30,2,360,0,100,8,0,0,2,8,0,5,0,1,70,0,0,0,0,0}},
    {"Copper Mote", "amapiano bell high counter", 60, 84,
     {5,7,30,-4,81,1,270,0,420,12,5,1,0,8,0,5,0,1,70,0,0,0,0,0}},
    {"Palm Grain", "afrobeats pluck mallet syncopation", 55, 79,
     {5,2,34,3,68,2,190,4,135,13,7,1,0,14,0,6,0,1,70,0,0,0,0,0}},
    {"Red Clay", "afrobeats chord stab comp", 48, 72,
     {8,2,38,7,57,9,230,10,165,11,8,1,0,12,-4,5,0,1,70,0,0,0,0,0}},
    {"Cloud Formant", "melodic rap pluggnb vocal texture pad", 48, 76,
     {8,6,29,8,48,220,650,77,680,8,12,1,5,15,-5,9,5,1,70,0,0,0,0,0}},
    {"Elastic Hook", "jerk melodic rap lead", 57, 81,
     {7,3,24,6,77,4,260,72,130,21,7,1,2,10,-4,8,2,0,70,0,0,0,0,0}},
    {"Asphalt Bite", "phonk bass gritty midrange", 36, 57,
     {3,5,31,3,75,3,220,68,110,15,7,1,0,20,0,5,0,1,70,0,0,0,0,0}},
    {"Alloy Knock", "phonk bell metallic accent", 60, 84,
     {5,3,26,5,90,1,115,0,180,17,4,1,7,14,-3,5,0,1,70,0,0,0,0,0}},
    {"Heatline", "latin urban reggaeton lead pulse hook", 57, 81,
     {3,5,31,-6,72,6,260,70,145,26,10,1,0,12,0,9,4,0,70,0,0,0,0,0}},
    {"Sand Circuit", "latin urban dembow pluck dry offbeat", 55, 79,
     {7,2,32,2,62,2,145,0,85,12,5,1,5,12,0,5,0,1,70,0,0,0,0,0}},
    {"Velour Keys", "rnb keys mellow chord", 48, 76,
     {5,2,44,2,48,14,570,38,380,8,5,1,0,17,0,5,0,1,70,0,0,0,0,0}},
    {"Soft Halo", "rnb pad airy sustained", 48, 76,
     {2,6,35,12,52,290,620,85,760,6,12,1,0,16,-6,9,5,0,70,0,0,0,0,0}},
    {"Rose Wire", "pluggnb melodic rap pluck intimate melody", 55, 79,
     {2,5,29,-3,58,5,330,8,260,9,4,1,8,12,4,5,0,1,70,0,0,0,0,0}},
    {"Ember Hook", "latin trap lead melody", 55, 81,
     {6,5,30,8,67,12,340,70,220,16,8,1,2,12,-5,8,3,0,70,0,0,0,0,0}},
    {"Paper Moon", "hip hop melodic rap keys", 48, 76,
     {2,5,36,-4,55,12,520,26,310,7,5,1,8,11,3,5,0,1,70,0,0,0,0,0}},
    {"Hollow Current", "rnb chord organ comp", 48, 76,
     {8,3,23,4,50,24,390,64,210,10,10,1,2,14,-5,15,5,0,70,0,0,0,0,0}},
}};
}

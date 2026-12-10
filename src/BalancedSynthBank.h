#pragma once
#include "SynthPatch.h"

namespace bgp {
struct BalancedSynthPreset {
    const char* name;
    const char* bank;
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

inline constexpr std::array<const char*,7> balancedSynthCategories{
    "Balanced / Urban Trap & Drill", "Balanced / Melodic Rap & R&B", "Balanced / Afrobeats & Amapiano",
    "Balanced / Pop", "Balanced / K-pop", "Balanced / House", "Balanced / Dubstep"
};
inline constexpr std::array<BalancedSynthPreset,28> balancedSynthBank{{
    {"Slate Sub", balancedSynthCategories[0], "trap drill 808 bass", 28, 52, {0,3,12,0,35,2,670,48,130,8,2,1,2,9,0,5,0,1,70,0,0,0,0,0}},
    {"Carbon Bell", balancedSynthCategories[0], "drill bell melody", 60, 84, {5,8,28,-6,77,1,410,0,430,10,5,1,2,10,3,5,0,1,70,0,0,0,0,0}},
    {"Shadow Pluck", balancedSynthCategories[0], "trap pluck dark", 55, 79, {7,2,31,3,50,3,220,4,150,12,7,1,5,12,-2,6,0,1,70,0,0,0,0,0}},
    {"Iron Line", balancedSynthCategories[0], "drill lead pulse", 48, 76, {3,7,24,5,69,6,290,70,140,17,7,1,0,12,0,8,3,0,70,0,0,0,0,0}},
    {"Quiet Tines", balancedSynthCategories[1], "rnb keys soft", 48, 76, {5,2,39,2,48,14,560,35,370,8,5,1,0,16,0,5,0,1,70,0,0,0,0,0}},
    {"Lilac Air", balancedSynthCategories[1], "melodic rap pad vocal texture", 48, 76, {8,2,34,11,45,245,700,80,720,7,10,1,6,18,-7,11,4,1,70,0,0,0,0,0}},
    {"Silk Thread", balancedSynthCategories[1], "rnb pluck melody", 55, 79, {2,5,27,-3,57,5,330,8,260,9,4,1,8,12,4,5,0,1,70,0,0,0,0,0}},
    {"Moonlit Comp", balancedSynthCategories[1], "rnb chord organ", 48, 76, {8,2,28,5,47,30,420,60,240,11,8,1,5,13,-4,14,4,0,70,0,0,0,0,0}},
    {"Sun Clay", balancedSynthCategories[2], "afrobeats mallet pluck", 55, 79, {5,8,29,4,71,2,205,3,150,14,6,1,2,12,0,6,0,1,70,0,0,0,0,0}},
    {"Root Step", balancedSynthCategories[2], "amapiano bass short low", 33, 52, {8,5,38,1,62,2,310,0,120,9,2,1,0,12,0,5,0,1,70,0,0,0,0,0}},
    {"Palm Chord", balancedSynthCategories[2], "afrobeats chord stab", 48, 72, {8,1,34,9,60,8,205,12,150,12,7,1,2,14,-6,6,0,1,70,0,0,0,0,0}},
    {"Copper Dew", balancedSynthCategories[2], "amapiano bell counter melody", 60, 84, {6,5,41,-5,85,1,240,0,390,13,6,1,2,9,1,5,0,1,70,0,0,0,0,0}},
    {"Daylight Keys", balancedSynthCategories[3], "pop keys chord", 48, 76, {5,1,35,4,67,8,470,28,300,9,6,1,2,13,-2,6,0,1,70,0,0,0,0,0}},
    {"Bright Avenue", balancedSynthCategories[3], "pop lead hook", 57, 81, {1,6,30,10,76,10,290,73,190,19,10,1,2,13,-6,9,3,0,70,0,0,0,0,0}},
    {"Petal Pulse", balancedSynthCategories[3], "pop pluck rhythm", 55, 79, {6,2,25,5,69,3,220,8,180,15,7,1,5,14,0,5,0,1,70,0,0,0,0,0}},
    {"Open Horizon", balancedSynthCategories[3], "pop pad sustained", 48, 72, {2,4,36,13,57,280,620,82,800,7,11,1,6,16,-7,9,4,0,70,0,0,0,0,0}},
    {"Neon Confetti", balancedSynthCategories[4], "k-pop pluck bright", 55, 84, {6,5,37,8,83,2,170,3,160,20,11,1,2,14,-5,8,2,1,70,0,0,0,0,0}},
    {"Pixel Chorus", balancedSynthCategories[4], "k-pop chord stack", 48, 76, {4,8,33,14,71,16,360,62,220,12,9,1,2,18,-9,12,4,0,70,0,0,0,0,0}},
    {"Mirror Hook", balancedSynthCategories[4], "k-pop lead hybrid", 57, 81, {7,1,29,-8,79,6,260,71,175,25,13,1,5,13,6,8,4,0,70,0,0,1,0,0}},
    {"Prism Bounce", balancedSynthCategories[4], "k-pop bass pulse", 36, 57, {3,6,26,2,61,3,250,57,115,22,10,1,0,20,0,7,0,1,70,0,0,0,0,0}},
    {"Floor Relay", balancedSynthCategories[5], "house bass rolling", 36, 57, {7,3,28,3,52,4,280,56,130,29,16,1,0,20,0,6,0,1,70,0,0,1,0,0}},
    {"Amber Stab", balancedSynthCategories[5], "house chord stab", 48, 72, {1,8,42,8,64,5,180,6,120,11,8,1,2,15,-5,7,0,1,70,0,0,0,0,0}},
    {"Glass Orbit", balancedSynthCategories[5], "house pluck sequence", 55, 79, {6,3,27,9,74,3,230,5,210,23,12,1,2,13,-7,8,3,1,70,0,0,0,0,0}},
    {"Night Current", balancedSynthCategories[5], "house pad moving", 48, 72, {6,1,36,16,56,320,680,81,850,8,14,1,4,18,-10,10,7,0,70,0,0,0,1,0}},
    {"Fracture Bass", balancedSynthCategories[6], "dubstep bass motion", 36, 57, {7,3,39,-7,75,3,310,72,125,38,38,1,5,22,5,8,6,0,70,0,0,1,0,0}},
    {"Voltage Growl", balancedSynthCategories[6], "dubstep mid bass modulation", 36, 60, {6,7,42,11,70,5,340,66,160,25,42,1,3,18,-8,12,10,0,70,0,0,2,0,0}},
    {"Shard Signal", balancedSynthCategories[6], "dubstep lead metallic", 55, 79, {5,7,34,6,86,4,230,65,180,30,21,1,1,12,-4,9,4,0,70,0,0,0,0,0}},
    {"Rift Wash", balancedSynthCategories[6], "dubstep texture transition", 48, 72, {6,3,45,-12,72,160,590,70,610,26,30,0,7,17,8,8,11,1,70,0,0,2,1,0}},
}};
}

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

inline constexpr const char* contemporarySynthBankName="Contemporary / Essentials";
inline constexpr std::array<ContemporarySynthPreset,20> contemporarySynthBank{{
    {"Earth Pulse", "afro house bass round low", 36, 55,
     {2,0,24,0,38,5,280,72,115,8,4,1,0,22,0,5,0,1,70,0,0,0,0,0}},
    {"Palm Signal", "afro house pluck mallet syncopation", 55, 79,
     {5,2,34,3,68,2,190,4,135,13,7,1,0,14,0,6,0,1,70,0,0,0,0,0}},
    {"Terracotta Chord", "afro house chord stab comp", 48, 72,
     {8,2,38,7,57,9,230,10,165,11,8,1,0,12,-4,5,0,1,70,0,0,0,0,0}},
    {"Nightwood Tine", "amapiano keys soft percussive", 48, 76,
     {5,0,42,1,54,4,480,12,270,7,3,1,2,12,0,5,0,1,70,0,0,0,0,0}},
    {"Low Step", "amapiano bass short sub", 33, 52,
     {0,3,10,0,30,2,360,0,100,8,0,0,2,8,0,5,0,1,70,0,0,0,0,0}},
    {"Copper Mote", "amapiano bell high counter", 60, 84,
     {5,7,30,-4,81,1,270,0,420,12,5,1,0,8,0,5,0,1,70,0,0,0,0,0}},
    {"Glass Meridian", "melodic house pluck sequence", 55, 79,
     {6,1,24,11,78,3,250,6,230,21,14,1,2,15,-9,7,3,1,70,0,0,0,0,0}},
    {"Orbit Fold", "melodic techno bass rolling", 36, 57,
     {7,2,24,2,48,4,300,58,125,32,14,1,0,24,0,5,0,1,70,0,0,1,0,0}},
    {"Distant Arc", "melodic house pad evolving wide", 48, 72,
     {6,4,38,18,59,350,710,79,890,7,16,1,2,20,-11,11,8,0,70,0,0,0,1,0}},
    {"Prism Relay", "melodic techno lead bright hook", 60, 84,
     {1,7,27,9,82,8,280,72,190,24,12,1,2,10,-7,8,4,0,70,0,0,0,0,0}},
    {"Asphalt Bite", "phonk bass gritty midrange", 36, 57,
     {3,5,31,3,75,3,220,68,110,15,7,1,0,20,0,5,0,1,70,0,0,0,0,0}},
    {"Alloy Knock", "phonk bell metallic accent", 60, 84,
     {5,3,26,5,90,1,115,0,180,17,4,1,7,14,-3,5,0,1,70,0,0,0,0,0}},
    {"Heatline", "latin urban lead pulse hook", 57, 81,
     {3,5,31,-6,72,6,260,70,145,26,10,1,0,12,0,9,4,0,70,0,0,0,0,0}},
    {"Sand Circuit", "latin urban pluck dry offbeat", 55, 79,
     {7,2,32,2,62,2,145,0,85,12,5,1,5,12,0,5,0,1,70,0,0,0,0,0}},
    {"Velour Keys", "rnb pop keys mellow chord", 48, 76,
     {5,2,44,2,48,14,570,38,380,8,5,1,0,17,0,5,0,1,70,0,0,0,0,0}},
    {"Soft Halo", "rnb pop pad airy sustained", 48, 76,
     {2,6,35,12,52,290,620,85,760,6,12,1,0,16,-6,9,5,0,70,0,0,0,0,0}},
    {"Rose Wire", "rnb pop pluck intimate melody", 55, 79,
     {2,5,29,-3,58,5,330,8,260,9,4,1,8,12,4,5,0,1,70,0,0,0,0,0}},
    {"Signal Bloom", "hybrid pop lead evolving", 55, 81,
     {6,7,43,14,67,35,380,70,300,18,20,1,5,18,-8,13,6,0,70,0,0,1,0,0}},
    {"Broken Lantern", "left field texture tremolo", 48, 72,
     {8,6,46,-15,63,180,550,74,650,23,27,0,7,19,10,7,13,1,70,0,0,2,1,0}},
    {"Hollow Current", "hybrid chord organ comp", 48, 76,
     {8,3,23,4,50,24,390,64,210,10,10,1,2,14,-5,15,5,0,70,0,0,0,0,0}},
}};
}

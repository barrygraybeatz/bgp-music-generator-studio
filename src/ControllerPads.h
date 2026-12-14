#pragma once

#include <algorithm>
#include <array>

namespace bgp {
struct ControllerProfile {
    const char* name;
    bool chromaticPads;
};

inline constexpr std::array<ControllerProfile,7> controllerProfiles{{
    {"Generic MIDI / GM Drums",false},
    {"Native Instruments Maschine Series / MIDI Mode",true},
    {"Akai MPC Series / Chromatic Pads",true},
    {"Akai MPD and MPK Series / Chromatic Pads",true},
    {"Novation Launchpad and Launchkey / Drum Rack",true},
    {"Ableton Push / User Mode",true},
    {"Native Instruments Komplete Kontrol / Keys",true}
}};

inline constexpr int kompleteKontrolProfile=6;
inline constexpr int defaultFirstControllerPad(int profile) { return profile==kompleteKontrolProfile ? 60 : 36; }

inline int controllerPadForNote(int note,int profile,int firstPad,const std::array<int,16>& kitNotes) {
    if (profile>0 && profile<int(controllerProfiles.size()) && controllerProfiles[profile].chromaticPads) {
        const int pad=note-firstPad;
        return pad>=0 && pad<int(kitNotes.size()) ? pad : -1;
    }
    const auto drum=std::find(kitNotes.begin(),kitNotes.end(),note);
    if (drum!=kitNotes.end()) return int(drum-kitNotes.begin());
    const int pad=note-36;
    return pad>=0 && pad<int(kitNotes.size()) ? pad : -1;
}
}

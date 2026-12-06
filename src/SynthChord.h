#pragma once

#include <algorithm>
#include <array>
#include <cstdint>

namespace bgp {
inline constexpr int chordVoiceLimit=8;

inline uint64_t learnChordNote(uint64_t notes,int pitch)
{
    for (int shift=0;shift<56;shift+=7) {
        const auto slot=(notes>>shift)&127;
        // Occupancy bits allow every MIDI pitch, including zero.
        if (slot==uint64_t(pitch) && ((notes>>(56+shift/7))&1)) return notes;
        if (((notes>>(56+shift/7))&1)==0)
            return notes|(uint64_t(pitch)<<shift)|(uint64_t(1)<<(56+shift/7));
    }
    return notes;
}

struct ChordVoicing {
    std::array<int,chordVoiceLimit> pitches{};
    int count=0;
};

inline ChordVoicing makeChord(int trigger,bool minor,uint64_t learned)
{
    const std::array<int,7> scale=minor ? std::array<int,7>{0,2,3,5,7,8,10}
                                        : std::array<int,7>{0,2,4,5,7,9,11};
    const auto pitchAt=[&](int degree) { return 12*(degree/7)+scale[degree%7]; };
    const auto degreeFor=[&](int pitch) {
        int degree=0;
        while (degree<74 && pitchAt(degree+1)<=pitch) ++degree;
        return degree;
    };
    ChordVoicing result;
    const int root=degreeFor(trigger);
    const auto add=[&](int offset) {
        int pitch=pitchAt(root+offset);
        while (pitch>127) pitch-=12;
        const auto end=result.pitches.begin()+result.count;
        if (std::find(result.pitches.begin(),end,pitch)==end)
            result.pitches[result.count++]=pitch;
    };
    if (learned==0) {
        add(0); add(2); add(4);
    } else {
        std::array<int,chordVoiceLimit> degrees{};
        int count=0;
        for (int slot=0;slot<chordVoiceLimit;++slot)
            if ((learned>>(56+slot))&1)
                degrees[count++]=degreeFor(int((learned>>(7*slot))&127));
        std::sort(degrees.begin(),degrees.begin()+count);
        for (int i=0;i<count;++i) add(degrees[i]-degrees[0]);
    }
    return result;
}
}

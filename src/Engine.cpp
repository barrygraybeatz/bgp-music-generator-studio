#include <map>
#include "Engine.h"
#include "DrumVoiceBank.h"
#include "FactoryDrumCharts.h"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <random>
#include <sstream>
#include <tuple>

namespace bgp {
const std::array<const char*, 28> scaleNames{
    "Major","Minor (Natural)","Harmonic Minor","Melodic Minor","Major Pentatonic",
    "Minor Pentatonic","Blues","Dorian","Phrygian","Lydian","Mixolydian","Locrian",
    "Chromatic","Whole Tone","Diminished","Harmonic Major","Double Harmonic",
    "Hungarian Minor","Persian","Arabic","Japanese","Hirajoshi","In Sen",
    "Neapolitan Major","Neapolitan Minor","Enigmatic","Prometheus","Pelog"};
const std::array<std::vector<int>, 28> scales{{
    {0,2,4,5,7,9,11},{0,2,3,5,7,8,10},{0,2,3,5,7,8,11},{0,2,3,5,7,9,11},
    {0,2,4,7,9},{0,3,5,7,10},{0,3,5,6,7,10},{0,2,3,5,7,9,10},
    {0,1,3,5,7,8,10},{0,2,4,6,7,9,11},{0,2,4,5,7,9,10},{0,1,3,5,6,8,10},
    {0,1,2,3,4,5,6,7,8,9,10,11},{0,2,4,6,8,10},{0,2,3,5,6,8,9,11},
    {0,2,4,5,7,8,11},{0,1,4,5,7,8,11},{0,2,3,6,7,8,11},{0,1,4,5,6,8,11},
    {0,2,4,5,6,8,10},{0,1,5,7,8},{0,2,3,7,8},{0,1,5,7,10},
    {0,1,3,5,7,9,11},{0,1,3,5,7,8,11},{0,1,4,6,8,10,11},{0,2,4,6,9,10},{0,1,3,7,8}}};
const std::array<const char*, genreCount> genreNames{
    "Hip-Hop","Trap","Boom Bap","Drill","R&B","Neo Soul","Soul","Gospel",
    "Afrobeats","Amapiano","Afro House","Dancehall","Reggae","Reggaeton","Latin",
    "Salsa","Bachata","Pop","K-Pop","EDM","House","Deep House","Tech House",
    "Techno","Trance","Dubstep","Drum and Bass","Jungle","Lo-Fi","Jazz","Blues",
    "Funk","Disco","Rock","Metal","Punk","Country","Folk","Classical","Cinematic",
    "Detroit","Bay Area Hyphy"};
namespace {
struct DrumPhrase {
    unsigned kick, backbeat, closedHat, openHat, rim, tom;
};
struct DrumGroove {
    DrumPhrase first, second;
    bool defined = false;
    int backbeatPitch = 38;
};
constexpr DrumGroove drumGrooves[] {
    {{0x0441, 0x1010, 0x5555, 0x0000, 0x0000, 0x0000},
     {0x4181, 0x1010, 0x4555, 0x0000, 0x0000, 0x0000}, true}, // Hip-Hop
    {{0x1081, 0x0100, 0x5555, 0x0000, 0x0000, 0x0000}, {0x0401, 0x0100, 0x5555, 0x0000, 0x0000, 0x0000}, true}, // Trap
    {{0x0241, 0x1010, 0x5555, 0x0000, 0x0800, 0x0000}, {0x4089, 0x1010, 0x4555, 0x0800, 0x0020, 0x0000}, true}, // Boom Bap
    {{0x0841, 0x4100, 0x4949, 0x0000, 0x0000, 0x0000}, {0x2084, 0x2100, 0xe949, 0x0400, 0x0020, 0x0000}, true}, // Drill
    {{0x0401, 0x0100, 0x1115, 0x0040, 0x0000, 0x0000}, {0x4081, 0x0100, 0x4551, 0x0000, 0x2000, 0x0000}, true, 39}, // R&B
    {{0x0221, 0x1010, 0x5155, 0x0000, 0x0800, 0x0000}, {0x4281, 0x1010, 0x4551, 0x0800, 0x0004, 0x0000}, true}, // Neo Soul
    {{0x5111, 0x1010, 0x5555, 0x0000, 0x0000, 0x0000}, {0x1519, 0x1010, 0x5555, 0x0000, 0x0000, 0x8000}, true}, // Soul
    {{0x4941, 0x1010, 0x5555, 0x0080, 0x0800, 0x0000}, {0x2501, 0x1010, 0x0555, 0x0100, 0x0020, 0xe000}, true}, // Gospel
    {{0x4441, 0x0000, 0x0000, 0x0000, 0x1088, 0x0000}, {0x2121, 0x0000, 0x0000, 0x0000, 0x1108, 0x0000}, true}, // Afrobeats
    {{0x1111, 0x0000, 0x0000, 0x0000, 0x1010, 0x0000}, {0x1111, 0x0000, 0x0000, 0x0000, 0x1010, 0x0000}, true}, // Amapiano
    {{0x1111, 0x0000, 0x2222, 0x4444, 0x0808, 0x2080}, {0x1111, 0x0000, 0x2822, 0x4444, 0x8208, 0x0480}, true}, // Afro House
    {{0x0401, 0x4848, 0x1454, 0x0000, 0x0000, 0x0000}, {0x0421, 0x4848, 0x4454, 0x8000, 0x0080, 0x0000}, true, 39}, // Dancehall
    {{0x0100, 0x0000, 0x4454, 0x0400, 0x0100, 0x0000}, {0x0100, 0x0000, 0x5454, 0x4000, 0x0100, 0x0000}, true}, // Reggae
    {{0x1111, 0x4848, 0x8484, 0x0000, 0x0000, 0x0000},
     {0x1111, 0x4848, 0x8484, 0x0000, 0x0000, 0x0000}, true}, // Reggaeton
    {}, // Latin
    {{0x0000, 0x0000, 0x0000, 0x0000, 0x1511, 0xa549}, {0x0000, 0x0000, 0x0000, 0x0000, 0x1511, 0xa9a5}, true}, // Salsa
    {{0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000}, {0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0000}, true}, // Bachata
    {{0x0501, 0x1010, 0x1111, 0x0000, 0x0000, 0x0000}, {0x0541, 0x1010, 0x5555, 0x4000, 0x0000, 0x0000}, true, 39}, // Pop
    {{0x1281, 0x1010, 0x1155, 0x4000, 0x0008, 0x0000}, {0x4541, 0x1010, 0x5755, 0x0080, 0x2000, 0x0000}, true, 39}, // K-Pop
    {{0x1111, 0x1010, 0x1111, 0x4444, 0x0000, 0x0000}, {0x1111, 0x1010, 0x5555, 0x4444, 0x0000, 0x0000}, true, 39}, // EDM
    {}, // House
    {{0x1111, 0x1010, 0x6666, 0x4040, 0x0000, 0x0000}, {0x1111, 0x1010, 0x6666, 0x4040, 0x0000, 0x0000}, true, 39}, // Deep House
    {{0x1111, 0x1010, 0x2222, 0x4444, 0x2080, 0x0000}, {0x1111, 0x1010, 0x8a22, 0x4444, 0x0408, 0x2000}, true, 39}, // Tech House
    {{0x1111, 0x0000, 0xffff, 0x4444, 0x0000, 0x0808}, {0x1111, 0x0000, 0xffff, 0x4040, 0x0000, 0x0404}, true}, // Techno
    {{0x1111, 0x1010, 0x8888, 0x4444, 0x0000, 0x0000}, {0x1111, 0xf510, 0x8888, 0x4444, 0x0000, 0x0000}, true}, // Trance
    {{0x0441, 0x0100, 0x4111, 0x0040, 0x0000, 0x0000}, {0x2001, 0x0100, 0x8451, 0x0400, 0x0000, 0x0000}, true}, // Dubstep
    {{0x0401, 0x1010, 0x5555, 0x0040, 0x0000, 0x0000}, {0x4401, 0x1010, 0x5555, 0x4000, 0x0000, 0x0000}, true}, // Drum and Bass
    {{0x0485, 0x1010, 0x5555, 0x0080, 0x0000, 0x0000}, {0x2211, 0x0908, 0x5555, 0x2000, 0x0000, 0x0000}, true}, // Jungle
    {{0x0241, 0x1010, 0x6565, 0x0000, 0x0000, 0x0000}, {0x4441, 0x1010, 0x6565, 0x0000, 0x8000, 0x0000}, true}, // Lo-Fi
    {}, // Jazz
    {{0x0191, 0x1010, 0x9999, 0x0000, 0x0000, 0x0000}, {0x0909, 0x1010, 0x9999, 0x0000, 0x0000, 0x8000}, true}, // Blues
    {{0x2289, 0x1010, 0xffff, 0x0080, 0x0000, 0x0000}, {0x8541, 0x1010, 0xffff, 0x2000, 0x0000, 0x0000}, true}, // Funk
    {{0x1111, 0x1010, 0x1111, 0x4444, 0x0000, 0x0000}, {0x1111, 0x1010, 0x1111, 0x4444, 0x0000, 0x8000}, true}, // Disco
    {{0x0549, 0x1010, 0x5555, 0x0000, 0x0000, 0x0000}, {0x0941, 0x1010, 0x0555, 0x4000, 0x0000, 0xa000}, true}, // Rock
    {{0xefef, 0x1010, 0x0000, 0x0000, 0x0000, 0x0000}, {0xffff, 0x1010, 0x0000, 0x0000, 0x0000, 0xb000}, true}, // Metal
    {{0x4545, 0x1010, 0x5555, 0x0000, 0x0000, 0x0000}, {0x4921, 0x1010, 0x1555, 0x0000, 0x0000, 0xc000}, true}, // Punk
    {{0x0101, 0x5010, 0x4444, 0x0000, 0x0000, 0x0000}, {0x0101, 0x5010, 0x4444, 0x4000, 0x0000, 0x0000}, true}, // Country
    {}, // Folk
    {{0x0000, 0x0000, 0x0000, 0x0000, 0x0000, 0x0141}, {0x0100, 0x0000, 0x0000, 0x0000, 0x0000, 0x4481}, true}, // Classical
    {{0x0241, 0x0000, 0x0000, 0x0000, 0x0000, 0x4124}, {0x1121, 0x0000, 0x0000, 0x0000, 0x0000, 0xe444}, true}, // Cinematic
    {{0x0889, 0x1010, 0x4545, 0x0000, 0x0080, 0x0000},
     {0x4145, 0x1010, 0x1515, 0x0000, 0x2000, 0x0000}, true, 39}, // Detroit
    {{0x1429, 0x1010, 0x1111, 0x0000, 0x4044, 0x0200},
     {0x4221, 0x1010, 0x4511, 0x0000, 0x0844, 0x2000}, true, 39}, // Bay Area Hyphy
};
constexpr DrumGroove regionalAlternate[]{
    {{0x4205, 0x1010, 0x4145, 0x0000, 0x0800, 0x0000},
     {0x0909, 0x1010, 0x1545, 0x0000, 0x4000, 0x0000}, true, 39},
    {{0x4881, 0x1010, 0x1115, 0x0000, 0x0444, 0x0020},
     {0x2249, 0x1010, 0x5111, 0x0000, 0x4404, 0x0080}, true, 39}
};
static_assert(std::size(regionalAlternate)==genreCount-originalGenreCount);
static_assert(std::size(drumGrooves)==std::tuple_size_v<decltype(genreNames)>);
struct Genre {
    int tempo, progression, subdivision, melodyBias;
    unsigned kick, snare, percussion;
};
constexpr Genre genres[] = {
    {94,0,2,0,0x0481,0x1010,0x8208}, {130,1,1,-16,0x4241,0x0100,0x4022},
    {89,2,2,-10,0x0241,0x1010,0x8008}, {140,1,1,-21,0x2881,0x0808,0x8022},
    {76,2,2,6,0x0901,0x1010,0x4200}, {83,3,2,12,0x0209,0x1010,0x4008},
    {102,3,2,8,0x0881,0x1010,0x2208}, {110,0,2,14,0x0441,0x1010,0x8088},
    {105,1,1,6,0x0921,0x1040,0x8888}, {112,2,2,-8,0x1111,0x1010,0x2248},
    {120,0,2,0,0x1111,0x1010,0x8488}, {101,2,2,1,0x0441,0x2010,0x8882},
    {76,0,2,-10,0x0100,0x1000,0x2222}, {96,1,2,-5,0x1111,0x4848,0x8882},
    {110,3,1,8,0x0101,0x0820,0x9248}, {184,3,1,12,0x0480,0x2104,0x8849},
    {128,1,2,2,0x1111,0x1000,0x9249}, {114,2,2,7,0x1101,0x1010,0x4408},
    {126,1,1,10,0x1109,0x1010,0x880a}, {130,2,1,9,0x1111,0x1010,0x4444},
    {124,3,2,-5,0x1111,0x1010,0x4444}, {119,2,2,-8,0x1111,0x1010,0x4448},
    {127,0,1,-15,0x1111,0x1010,0x8422}, {135,0,1,-20,0x1111,0x1010,0x8888},
    {138,1,1,22,0x1111,0x1010,0x4444}, {140,1,1,-14,0x0241,0x0100,0x8088},
    {174,2,1,4,0x0401,0x1010,0xaaaa}, {167,3,1,-4,0x0481,0x1410,0xa8aa},
    {72,3,2,-14,0x0821,0x1010,0x0208}, {136,3,2,13,0x0101,0x1010,0x4848},
    {97,0,2,9,0x1101,0x1010,0x4408}, {108,3,1,16,0x0449,0x1010,0x2222},
    {118,2,2,4,0x1111,0x1010,0x4444}, {123,0,2,3,0x0901,0x1010,0x4000},
    {156,1,1,12,0x55d5,0x1010,0x4040}, {175,2,2,-2,0x4545,0x1010,0x0000},
    {106,0,2,2,0x0101,0x1010,0x0400}, {94,0,2,-9,0x0101,0x1000,0x0200},
    {84,3,1,15,0x0000,0x0000,0x0000}, {72,1,2,-12,0x0001,0x1000,0x8000},
    {102,1,2,-5,0x0889,0x1010,0x4084}, {107,0,2,-14,0x1429,0x1010,0x2084}
};
static_assert(std::size(genres) == genreCount);
}
int genreTempo(int genre) { return genres[std::clamp(genre,0,genreCount-1)].tempo; }
const std::array<const char*,10> styleNames{
    "Sparse Pocket","Swing Session","Late Night","Double Time","Offbeat Keys",
    "Heavy Accent","Open Atmosphere","Broken Rhythm","Tight Groove","Wide Harmony"
};
void applyTypeBeatStyle(Settings& s) {
    struct Style { int bpm, density, complexity, swing, groove, humanize, randomness; };
    constexpr Style styles[]{
        {-6,33,36,20,65,24,18},{-3,57,55,76,68,42,25},{-11,43,72,58,32,36,38},
        {12,88,46,12,80,14,32},{4,62,64,55,42,23,60},{6,66,48,34,100,12,43},
        {-8,47,83,16,26,18,52},{1,74,61,68,56,39,84},{3,70,53,8,75,5,17},
        {-4,54,94,44,46,31,66}
    };
    const auto& a=styles[std::clamp(s.primaryStyle,0,9)];
    const auto& b=styles[std::clamp(s.secondaryStyle,0,9)];
    auto blend=[&](int x,int y) { return x+(y-x)*s.styleBlend/100; };
    s.tempo=std::clamp(genreTempo(s.genre)+blend(a.bpm,b.bpm),40,240);
    s.density=blend(a.density,b.density);
    s.complexity=blend(a.complexity,b.complexity);
    s.swing=blend(a.swing,b.swing);
    s.groove=blend(a.groove,b.groove);
    s.humanize=blend(a.humanize,b.humanize);
    s.randomness=blend(a.randomness,b.randomness);
}
bool valid(const Settings& s) {
    return s.key >= 0 && s.key < 12 && s.scale >= 0 && s.scale < int(scales.size())
        && s.bars >= 4 && s.bars <= 32 && s.tempo >= 40 && s.tempo <= 240
        && s.flexMask<=allRoles && s.primaryStyle>=0 && s.primaryStyle<10
        && s.secondaryStyle>=0 && s.secondaryStyle<10 && s.styleBlend>=0 && s.styleBlend<=100
        && s.density >= 0 && s.density <= 100 && s.mask <= allRoles && s.genre >= 0 && s.genre < genreCount
        && s.complexity >= -1 && s.complexity <= 100 && s.octave >= 2 && s.octave <= 6
        && s.velocity >= 1 && s.velocity <= 100 && s.length >= 25 && s.length <= 100
        && s.sound >= -1 && s.sound <= 3
        && (s.drumGridSteps==0 || s.drumGridSteps==12 || s.drumGridSteps==16 || s.drumGridSteps==24 || s.drumGridSteps==32)
        && s.kick808Lock>=0 && s.kick808Lock<=2 && s.drumTimeMode>=0 && s.drumTimeMode<=2 && s.hatFillMode>=0 && s.hatFillMode<=4
        && s.hatFillRamp>=0 && s.hatFillRamp<=2 && (s.hatFillTune==0 || (s.hatFillTune>=-5 && s.hatFillTune<=-2))
        && s.swing >= 0 && s.swing <= 100 && s.groove >= 0 && s.groove <= 100
        && s.humanize >= 0 && s.humanize <= 100 && s.randomness >= 0 && s.randomness <= 100
        && s.muted <= allRoles && s.solo <= allRoles
        && s.synthSound >= 0 && s.synthSound < int(synthPresetNames.size()) && s.synthVariation>=0 && s.synthVariation<16 && s.drive >= 0 && s.drive <= 100
        && s.tone >= 0 && s.tone <= 100
        && hatVoicePitch(s.hatVoice)>=0
        && s.hatKey>=0 && s.hatKey<12 && s.hatScale>=0 && s.hatScale<int(scales.size())
        && s.drumSound>=0 && s.drumSound<10 && s.bassVoicing>=automaticGenreBass && s.bassVoicing<bassChoiceCount
        && s.strumDirection>=0 && s.strumDirection<=2 && s.strumMs>=0 && s.strumMs<=45
        && s.bassSlideMode>=0 && s.bassSlideMode<=2 && s.bassSlideMs>=40 && s.bassSlideMs<=240
        && s.bassTune>=-100 && s.bassTune<=100 && s.bassDecay>=10 && s.bassDecay<=100
        && s.bassDrive>=0 && s.bassDrive<=100 && s.bassLevel>=0 && s.bassLevel<=150
        && s.drumDrive >= 0 && s.drumDrive <= 100 && s.drumTone >= 0 && s.drumTone <= 100
        && std::all_of(s.gain.begin(),s.gain.end(),[](int n) { return n >= 0 && n <= 150; })
        && std::all_of(s.pan.begin(),s.pan.end(),[](int n) { return n >= -100 && n <= 100; });
}
bool valid(const Settings& s, const Note& n) {
    return n.step >= 0 && n.step < s.bars * 16 && n.length > 0
        && n.length <= s.bars * 16 - n.step && n.tickOffset>=0 && n.tickOffset<ticksPerStep
        && (n.slideFrom==-1 || (n.role==bass && n.slideFrom>=0 && n.slideFrom<128))
        && (n.hatMidiPitch==-1 || (n.role==drums && hatSoundLane(n.pitch)>=0
            && n.hatMidiPitch>=hatRootMidiPitch && n.hatMidiPitch<hatRootMidiPitch+hatPianoRollNotes))
        && (n.drumTune==0 || (n.role==drums && hatSoundLane(n.pitch)>=0 && n.drumTune>=-5 && n.drumTune<=-2))
        && (n.chordRoot==-1 || (n.role==chords && n.chordRoot>=0 && n.chordRoot<12))
        && n.gateTicks>=0 && n.gateTicks<=s.bars*ticksPerBar
        && n.endTick()<=s.bars*ticksPerBar
        && n.pitch >= 0 && n.pitch <= 127
        && n.velocity >= 1 && n.velocity <= 127 && n.role >= 0 && n.role < tracks;
}
namespace {
constexpr int firstPadPreset=96, firstSequencePreset=106, initPreset=114;
struct Sequence {
    std::array<int,8> steps, degrees;
    int count, gate;
};
constexpr Sequence sequences[]{
    {{0,2,4,6,8,10,12,14},{0,2,4,7,0,2,4,7},8,1},
    {{0,2,4,6,8,10,12,14},{7,4,2,0,7,4,2,0},8,1},
    {{0,2,4,6,8,10,12,14},{0,2,4,7,4,2,0,2},8,1},
    {{0,2,4,6,8,10,12,14},{0,7,0,7,0,7,0,7},8,1},
    {{0,3,7,10,14},{0,2,4,0,4},5,2},
    {{0,3,6,8,11,14},{0,4,2,7,4,2},6,2},
    {{0,1,4,6,9,11,13,15},{0,2,4,2,6,4,7,4},8,1},
    {{0,3,5,8,11,13},{0,2,4,7,4,2},6,1},
};
}
bool matchesHatVoice(int pitch,HatVoice voice) {
    constexpr int pitches[]{42,46,44};
    if (voice==HatVoice::alternating)
        return std::find(std::begin(pitches),std::end(pitches),pitch)!=std::end(pitches);
    return pitch>=0 && pitch==hatVoicePitch(voice);
}

Pattern generateHats(const Settings& s,HatVoice voice,HatRhythm rhythm) {
    if (!valid(s) || int(voice)<0 || int(voice)>3 || int(rhythm)<0 || int(rhythm)>int(HatRhythm::triplets)) return {};
    constexpr int pitches[]{42,46,44};
    constexpr unsigned masks[][4]{
        {0x5555,0x5555,0x5555,0x5555},
        {0xffff,0xffff,0xffff,0xffff},
        {0x4444,0x4444,0x4444,0x4444},
        {0x4951,0x5251,0x4529,0x54a1},
        {0xe555,0x5755,0x55d5,0x55f1}
    };
    Pattern result;
    result.reserve(size_t(s.bars*stepsPerBar));
    if (rhythm==HatRhythm::triplets) {
        for (int bar=0;bar<s.bars;++bar)
            for (int hit=0;hit<12;++hit) {
                const int tick=bar*ticksPerBar+hit*ticksPerTriplet;
                const int kind=voice==HatVoice::alternating ? hit%3 : int(voice);
                const int velocity=std::clamp((hit%3==0 ? 88 : hit%3==1 ? 58 : 70)*s.velocity/100,1,127);
                result.push_back({tick/ticksPerStep,1,pitches[kind],velocity,drums,tick%ticksPerStep});
            }
        return result;
    }
    if (rhythm==HatRhythm::rolls) {
        const int rollBeat=int(s.seed%3)+1;
        constexpr int spacing=ticksPerTriplet/2;
        for (int bar=0;bar<s.bars;++bar) {
            for (int beat=0;beat<4;++beat) {
                const bool roll=beat==rollBeat || (bar%4==3 && beat==3);
                const int hits=roll ? 6 : 2;
                for (int hit=0;hit<hits;++hit) {
                    const int tick=bar*ticksPerBar+beat*ticksPerQuarter+hit*(roll ? spacing : ticksPerQuarter/2);
                    const auto kind=voice==HatVoice::alternating ? (hit==0 ? 0 : hit==hits-1 ? 1 : 2) : int(voice);
                    const auto velocity=std::clamp((hit==0 ? 91 : hit%2==0 ? 68 : 53)*s.velocity/100,1,127);
                    result.push_back({tick/ticksPerStep,1,pitches[kind],velocity,drums,tick%ticksPerStep,roll ? 58 : 100});
                }
            }
        }
        return result;
    }
    for (int bar=0;bar<s.bars;++bar) {
        const auto pulse=masks[int(rhythm)][(s.seed+unsigned(bar))%4];
        int previous=-1, hit=0;
        for (int step=0;step<stepsPerBar;++step) {
            if (!(pulse & (1u<<step))) continue;
            const auto shifted=step+(s.swing>=50 && step%4==2 && !(pulse & (1u<<(step+1))) ? 1 : 0);
            auto kind=int(voice);
            if (voice==HatVoice::alternating)
                kind=hit%4==3 ? 1 : hit%4==1 ? 2 : 0;
            const int pitch=pitches[kind];
            const int accent=(step%4==0 ? 88 : step%2==0 ? 72 : 54);
            const int velocity=std::clamp((accent+(previous>=0 && step-previous==1 ? -6 : 0))*s.velocity/100,1,127);
            result.push_back({bar*stepsPerBar+shifted,1,pitch,velocity,drums});
            previous=step;
            ++hit;
        }
    }
    return result;
}

namespace {
void appendHatFill(Pattern& pattern,const Settings& s,int bar,int pitch,bool triplet,int subdivision=0) {
    constexpr int beat=ticksPerQuarter;
    const int spacing=subdivision>0 ? subdivision : triplet ? beat/12 : beat/8;
    const int hits=triplet ? 3 : 4;
    const int end=(bar+1)*ticksPerBar;
    const int start=end-hits*spacing;
    const bool rising=s.hatFillRamp==1 || (s.hatFillRamp==0 && (s.seed+unsigned(bar/2))%2==0);
    pattern.erase(std::remove_if(pattern.begin(),pattern.end(),[=](const auto& hit) {
        return hit.role==drums && hit.pitch==pitch && hit.startTick()>=start && hit.startTick()<end;
    }),pattern.end());
    for (int i=0;i<hits;++i) {
        const int tick=start+i*spacing;
        const int ramp=rising ? i : hits-i-1;
        const int velocity=std::clamp((48+ramp*36/(hits-1))*s.velocity/100,1,127);
        pattern.push_back({tick/ticksPerStep,1,pitch,velocity,drums,tick%ticksPerStep,
            spacing*2/3,-1,-1,s.hatFillTune});
    }
}

struct DrumAccentRules {
    int kickLow=116,kickHigh=124;
    int backbeatLow=105,backbeatHigh=120;
    int hatLow=60,hatHigh=85;
    int ghostLow=30,ghostHigh=50;
};
struct GenreDrumProfile {
    DrumGroove groove;
    int feel=0, swing=50, hatSubdivision=4, rollProbability=0, gridSteps=32;
    int lateSnareMin=0,lateSnareMax=0;
    DrumAccentRules accents;
    uint32_t kicks=0, backbeats=0, hats=0, openHats=0, rides=0, rims=0;
    int fill=0;
};
const std::array<GenreDrumProfile,genreCount>& drumProfiles() {
    static const auto profiles=[] {
        std::array<GenreDrumProfile,genreCount> values{};
        for (size_t i=0;i<values.size();++i) {
            auto& profile=values[i];
            profile.groove=drumGrooves[i];
            if (!profile.groove.defined) {
                const auto kick=genres[i].kick ? genres[i].kick : 0x0101u;
                const auto snare=genres[i].snare ? genres[i].snare : 0x1000u;
                const DrumPhrase phrase{kick,snare,0x5555,0,0,0};
                profile.groove={phrase,phrase,true,38};
            }
            profile.hatSubdivision=2;
        }
        const auto steps=[](std::initializer_list<int> slots) {
            uint32_t mask=0;
            for (const int slot:slots) mask|=uint32_t{1}<<(slot-1);
            return mask;
        };
        const auto four=steps({1,9,17,25}), off=steps({5,13,21,29});
        const auto eighths=four|off, sixteenths=uint32_t{0x55555555}, back=steps({9,25});
        const auto recipe=[&](int genre,uint32_t kick,uint32_t snare,uint32_t hats,uint32_t open,int fill) {
            auto& profile=values[size_t(genre)];
            profile.kicks=kick; profile.backbeats=snare; profile.hats=hats; profile.openHats=open;
            profile.fill=fill;
        };
        recipe(1,steps({1,8,15,21,28}),steps({17}),sixteenths,0,1);
        values[1].feel=1;
        recipe(3,steps({1,7,15,21,25,29}),steps({17}),steps({1,3,7,9,11,15,17,19,23,25,27,31}),0,2);
        values[3].feel=1;
        for (int genre:{2,28}) {
            recipe(genre,steps({1,7,17,21}),back,eighths,steps({13,29}),3);
            auto& profile=values[size_t(genre)];
            profile.swing=58; profile.lateSnareMin=10; profile.lateSnareMax=20; profile.feel=2;
        }
        for (int genre:{4,5}) {
            recipe(genre,steps({1,15,21}),genre==4 ? steps({17}) : back,sixteenths,steps({13,29}),3);
            auto& profile=values[size_t(genre)];
            profile.feel=genre==4 ? 1 : 2; profile.swing=54; profile.groove.backbeatPitch=37;
            profile.lateSnareMin=10; profile.lateSnareMax=25;
        }
        for (int genre:{8,11}) {
            recipe(genre,steps({1,7,17,23}),back,steps({5,11,19,27}),0,4);
            values[size_t(genre)].rims=steps({9,15,25,31});
            values[size_t(genre)].accents.kickLow=105; values[size_t(genre)].accents.kickHigh=112;
        }
        for (int genre:{19,20,21,22,23,24,32}) {
            recipe(genre,four,back,sixteenths & ~off,off,3);
            values[size_t(genre)].groove.backbeatPitch=39;
        }
        for (int genre:{26,27}) {
            recipe(genre,steps({1,21}),back,sixteenths,0,5);
            values[size_t(genre)].rides=sixteenths;
        }
        recipe(25,steps({1,13,23}),steps({17}),eighths,0,6);
        values[25].feel=1;
        recipe(31,steps({1,7,11,17,23,31}),back,sixteenths,0,3);
        for (int genre:{17,18,33}) recipe(genre,steps({1,5,15,17,21,29}),back,eighths,0,6);
        for (int genre:{34,35}) {
            recipe(genre,sixteenths,back,0,0,7);
            values[size_t(genre)].rides=eighths;
        }
        for (int genre:{29,30}) {
            recipe(genre,steps({1,7,13,19}),0,steps({7,19}),0,8);
            values[size_t(genre)].gridSteps=24;
            values[size_t(genre)].rides=steps({1,5,7,11,13,17,19,23});
        }
        recipe(7,steps({1,10,13,17}),steps({7,19}),steps({3,5,9,11,15,21}),0,9);
        values[7].gridSteps=24;
        return values;
    }();
    return profiles;
}


}

Pattern generateHatPhrase(const Settings& s,HatVoice voice,HatRhythm rhythm,bool variation) {
    if (!valid(s) || hatVoicePitch(voice)<0 || int(rhythm)<0 || rhythm>HatRhythm::spaces) return {};
    using Figure=std::array<int,8>;
    constexpr int q=ticksPerQuarter;
    constexpr Figure eighths{0,q/2,-1};
    constexpr Figure sixteenths{0,q/4,q/2,3*q/4,-1};
    constexpr Figure offbeat{q/2,-1};
    constexpr Figure syncopated[][2]{
        {{0,3*q/4,-1},{q/4,q/2,-1}},
        {{0,q/4,3*q/4,-1},{q/2,3*q/4,-1}},
        {{0,q/2,q*3/4,-1},{q/4,-1}}
    };
    constexpr Figure triplets{0,q/3,2*q/3,-1};
    constexpr Figure tripletRun{0,q/3,q/2,2*q/3,5*q/6,-1};
    constexpr Figure lateTriplet{q/2,2*q/3,5*q/6,-1};
    constexpr Figure doubleHits[][2]{
        {{0,q/2,5*q/8,-1},{q/4,q/4+q/16,-1}},
        {{0,3*q/4,7*q/8,-1},{q/2,9*q/16,-1}}
    };
    constexpr Figure rolls[][2]{
        {{0,q/2,5*q/8,6*q/8,7*q/8,-1},{0,q/2,2*q/3,5*q/6,-1}},
        {{0,3*q/4,13*q/16,14*q/16,15*q/16,-1},{q/2,5*q/8,6*q/8,7*q/8,-1}}
    };
    constexpr Figure stutters[][2]{
        {{0,q/2,9*q/16,-1},{q/4,5*q/16,6*q/16,-1}},
        {{0,3*q/4,13*q/16,-1},{0,q/2,10*q/16,11*q/16,-1}}
    };
    constexpr Figure spaceChoices[]{{0,-1},{q/2,-1},{3*q/4,-1},{-1}};
    constexpr Figure rest{-1};

    std::mt19937 random(s.seed);
    auto pick=[&](int count) { return int(random()%unsigned(count)); };
    Pattern result;
    result.reserve(size_t(s.bars)*stepsPerBar);
    const int pitch=hatVoicePitch(voice);
    const int take=int(s.seed%4);
    for (int bar=0;bar<s.bars;++bar) {
        const int fillBeat=bar%4==3 ? 3 : 1+pick(3);
        const int gapBeat=1+(fillBeat-1+1+pick(2))%3;
        const int accentBeat=pick(4);
        const int phraseAccent=pick(3);
        for (int beat=0;beat<4;++beat) {
            const bool fill=beat==fillBeat;
            const bool gap=beat==gapBeat;
            const Figure* figure=&eighths;
            switch (rhythm) {
                case HatRhythm::eighths: figure=variation && gap ? &spaceChoices[pick(4)] : &eighths; break;
                case HatRhythm::sixteenths: figure=variation && gap ? &eighths : &sixteenths; break;
                case HatRhythm::offbeats: figure=variation && gap ? &rest : &offbeat; break;
                case HatRhythm::syncopated: figure=variation && gap ? &rest : &syncopated[pick(3)][pick(2)]; break;
                case HatRhythm::rolls:
                    figure=fill ? &rolls[pick(2)][pick(2)] : variation && gap ? &offbeat : &eighths;
                    break;
                case HatRhythm::triplets: figure=fill && (variation || pick(3)==0) ? &tripletRun : &triplets; break;
                case HatRhythm::trapMix:
                    if (fill) {
                        const int fillType=(take+bar)%4;
                        if (fillType==0) figure=&tripletRun;
                        else if (fillType==1) figure=&lateTriplet;
                        else if (fillType==2) figure=&rolls[pick(2)][pick(2)];
                        else figure=&doubleHits[pick(2)][pick(2)];
                    } else if (gap) {
                        figure=variation || take==0 || take==2 ? &rest : &spaceChoices[pick(3)];
                    } else if (variation || pick(3)==0) {
                        figure=pick(2) ? &doubleHits[pick(2)][pick(2)] : &stutters[pick(2)][pick(2)];
                    } else figure=pick(3)==0 ? &sixteenths : &eighths;
                    break;
                case HatRhythm::stutters: figure=fill || beat==accentBeat ? &stutters[pick(2)][pick(2)] : &eighths; break;
                case HatRhythm::spaces: figure=gap ? &rest : &spaceChoices[pick(beat==0 ? 3 : 4)]; break;
            }
            const int base=bar*ticksPerBar+beat*q;
            const int lift=beat==accentBeat ? 9 : 0;
            const auto offset=[&](int hit) {
                const int at=(*figure)[hit];
                const int swing=at%ticksPerStep==0 && (at/ticksPerStep)%2!=0 ? s.swing*ticksPerStep/300 : 0;
                const int next=(*figure)[hit+1]<0 ? q : (*figure)[hit+1];
                return std::min(at+swing,next-1);
            };
            for (int hit=0;(*figure)[hit]>=0;++hit) {
                const int at=offset(hit);
                const int next=(*figure)[hit+1]<0 ? q : offset(hit+1);
                const bool fast=hit>0 && (*figure)[hit]-(*figure)[hit-1]<q/4;
                const int accent=hit==0 ? 88+lift+phraseAccent*4
                    : fast ? 39+(phraseAccent==1 ? (4-hit)*6 : hit*7) : 59+lift/2+phraseAccent*5;
                const int ghost=hit>0 && (variation || rhythm==HatRhythm::trapMix) && pick(4)==0 ? 16 : 0;
                // Alternate accent and gate shapes as well as fill rhythm so adjacent takes
                // sound different even when the user selects a straight subdivision.
                const int phrasePush=take==0 ? (hit==0 ? 17 : -12)
                    : take==1 ? (beat%2==0 ? -9 : 17)
                    : take==2 ? (fast ? -16 : 8)
                    : (hit==0 ? -3 : 12);
                const int velocity=std::clamp((accent+phrasePush+pick(21)-10-ghost)*s.velocity/100,1,127);
                constexpr int gatePercent[]{45,68,36,80};
                const int gate=std::clamp((next-at)*gatePercent[take]/100,1,ticksPerStep);
                const int tick=base+at;
                result.push_back({tick/ticksPerStep,1,pitch,velocity,drums,tick%ticksPerStep,gate});
            }
        }
    }
    if (s.hatFillMode>0) {
        const int every=s.hatFillMode%2 ? 2 : 4;
        for (int bar=every-1;bar<s.bars;bar+=every)
            appendHatFill(result,s,bar,pitch,s.hatFillMode>=3);
        std::stable_sort(result.begin(),result.end(),[](auto a,auto b) { return a.startTick()<b.startTick(); });
    }
    return result;
}

void pitchHatPhrase(Pattern& phrase,const Settings& settings) {
    if (!valid(settings)) return;
    const auto& intervals=scales[size_t(settings.hatScale)];
    if (intervals.empty()) return;
    const int root=hatRootMidiPitch+settings.hatKey;
    std::mt19937 random(settings.seed ^ 0xbdd8a925u);
    constexpr int contours[][4]{{0,2,4,1},{0,4,2,5},{0,1,3,5},{0,5,3,1},{0,3,1,4},{0,2,0,4}};
    const int count=int(intervals.size());
    int currentBeat=-1,previous=-1,degree=0,figure=0;
    const int registerTake=int(settings.seed%4);
    for (auto& hit:phrase) {
        if (hit.role!=drums || hatSoundLane(hit.pitch)<0) continue;
        const int beat=hit.startTick()/ticksPerQuarter;
        if (beat/4!=currentBeat/4 || currentBeat<0)
            figure=int(random()%std::size(contours));
        if (beat!=currentBeat) {
            currentBeat=beat;
            degree=(contours[figure][beat%4]+(registerTake==3 ? 2 : 0))%count;
        } else if (hit.startTick()-previous<=ticksPerStep/2) {
            // Tight doubles and rolls can climb or fall without moving the main beat.
            degree=(degree+(figure%2==0 ? 1 : count-1))%count;
        }
        const int tuned=root+intervals[size_t(degree)];
        const bool lift=(registerTake==1 && beat%4==3) ||
                        (registerTake==2 && previous>=0 && hit.startTick()-previous<=ticksPerStep/2);
        const int octave=tuned+12<hatRootMidiPitch+hatPianoRollNotes ? 12 : -12;
        hit.hatMidiPitch=lift ? tuned+octave : tuned;
        previous=hit.startTick();
    }
}

void applyFactoryDrumChart(Pattern& pattern,const DrumChart& chart,const Settings& settings) {
    pattern.erase(std::remove_if(pattern.begin(),pattern.end(),[](const auto& note) {
        return note.role==drums;
    }),pattern.end());
    const int end=settings.bars*ticksPerBar;
    for (int repeat=0;repeat<end;repeat+=chart.bars*ticksPerBar) {
        for (size_t i=0;i<chart.hits.size();i+=5) {
            const auto hit=decodeDrumChartHit(chart.hits.substr(i,5));
            const int tick=repeat+hit.tick;
            if (tick>=end) break;
            if (settings.drumTriplets && (hit.pitch==42 || hit.pitch==44 || hit.pitch==46)) continue;
            const int velocity=std::clamp(hit.velocity*settings.velocity/100,1,127);
            pattern.push_back({tick/ticksPerStep,1,hit.pitch,velocity,drums,
                tick%ticksPerStep,std::min(60,end-tick)});
        }
    }
    if (settings.drumTriplets) {
        const auto hats=generateHats(settings,HatVoice::closed,HatRhythm::triplets);
        pattern.insert(pattern.end(),hats.begin(),hats.end());
    }
}

namespace {
enum ChordShape {
    major,minor,diminished,augmented,sus2,sus4,major7,minor7,dominant7,halfDim,
    minor9,major9,minor11,add9,minorMajor7,augMajor7,dim7,power,dominant13
};
struct ChordIntervals { int count; std::array<int,6> semitones; };
constexpr ChordIntervals chordDictionary[]{
    {3,{0,4,7}}, {3,{0,3,7}}, {3,{0,3,6}}, {3,{0,4,8}}, {3,{0,2,7}}, {3,{0,5,7}},
    {4,{0,4,7,11}}, {4,{0,3,7,10}}, {4,{0,4,7,10}}, {4,{0,3,6,10}},
    {5,{0,3,7,10,14}}, {5,{0,4,7,11,14}}, {6,{0,3,7,10,14,17}}, {4,{0,4,7,14}},
    {4,{0,3,7,11}}, {4,{0,4,8,11}}, {4,{0,3,6,9}}, {2,{0,7}}, {6,{0,4,7,10,14,21}}
};
constexpr ChordShape diatonicSevenths[5][7]{
    {major7,minor7,minor7,major7,dominant7,minor7,halfDim},
    {minor7,halfDim,major7,minor7,minor7,major7,dominant7},
    {minorMajor7,halfDim,augMajor7,minor7,dominant7,major7,dim7},
    {minor7,minor7,major7,dominant7,minor7,halfDim,major7},
    {dominant7,minor7,halfDim,major7,minor7,minor7,major7}
};
constexpr ChordShape basicShape(ChordShape chord) {
    switch (chord) {
        case major7: case dominant7: return major;
        case minorMajor7: case minor7: return minor;
        case halfDim: case dim7: return diminished;
        case augMajor7: return augmented;
        default: return chord;
    }
}
bool lushChords(int genre) { return genre==4 || genre==5 || genre==7 || genre==28 || genre==29; }
bool darkChords(int genre) { return genre==1 || genre==3; }
bool powerChords(int genre) { return genre==33 || genre==34 || genre==35; }
}

Pattern generateChordProgression(const Settings& s) {
    if (!valid(s) || !isChordScale(s.scale)) return {};
    const int mode=s.scale<=2 ? s.scale : s.scale==7 ? 3 : 4;
    const bool minorMode=mode==1 || mode==2 || mode==3;
    const auto& scale=scales[size_t(s.scale)];
    const int extension=s.complexity<0 ? s.density : s.complexity;
    using Progression=std::array<int,4>;
    constexpr Progression majorTemplates[]{{0,4,5,3},{1,4,0,5},{0,5,1,4},{0,3,4,0},{5,3,0,4}};
    constexpr Progression minorTemplates[]{{0,5,2,6},{0,6,5,6},{0,3,5,6},{0,3,4,0},{5,6,0,0}};
    const auto templateFor=[&](int phrase) -> Progression {
        const auto take=(s.seed+unsigned(phrase)*3u)%5;
        if (darkChords(s.genre)) return take%2 ? Progression{0,4,5,3} : Progression{0,0,5,5};
        if (lushChords(s.genre) || s.genre==2) {
            if (minorMode) return take%2 ? Progression{0,3,0,3} : Progression{3,6,0,0};
            return take%2 ? Progression{1,4,0,5} : Progression{0,5,1,4};
        }
        if (s.genre==8 || s.genre==11)
            return minorMode ? Progression{0,3,5,4} : Progression{5,3,0,4};
        if (powerChords(s.genre))
            return minorMode ? Progression{0,6,5,6} : Progression{0,6,3,0};
        return minorMode ? minorTemplates[take] : majorTemplates[take];
    };
    const auto fits=[&](ChordShape chord,int degree) {
        const auto& shape=chordDictionary[chord];
        return std::all_of(shape.semitones.begin(),shape.semitones.begin()+shape.count,[&](int semitones) {
            return std::find(scale.begin(),scale.end(),(degree+semitones)%12)!=scale.end();
        });
    };
    std::vector<int> previous;
    Pattern result;
    const auto voice=[&](ChordShape chord,int rootPitchClass,int start,int duration) {
        const auto& shape=chordDictionary[chord];
        std::vector<int> tones;
        for (int i=0;i<shape.count;++i)
            tones.push_back(48+(rootPitchClass+shape.semitones[size_t(i)])%12);
        std::sort(tones.begin(),tones.end());
        std::vector<int> best;
        int bestCost=1000000;
        for (int inversion=0;inversion<shape.count;++inversion) {
            if (inversion>0) { const auto low=tones.front(); tones.erase(tones.begin()); tones.push_back(low+12); }
            for (int octave:{-12,0,12}) {
                auto candidate=tones;
                int cost=0;
                for (size_t i=0;i<candidate.size();++i) {
                    auto& pitch=candidate[i];
                    pitch+=octave;
                    cost+=4*(std::max(52-pitch,0)+std::max(pitch-72,0));
                    const auto previousIndex=i*(previous.empty() ? 0 : previous.size()-1)/std::max<size_t>(1,candidate.size()-1);
                    cost+=previous.empty() ? std::abs(pitch-62)/2 : std::abs(pitch-previous[previousIndex]);
                }
                if (cost<bestCost) { bestCost=cost; best=std::move(candidate); }
            }
        }
        if (s.chordBassRoot) {
            const int bassPitch=rootPitchClass==0 ? 48 : 36+rootPitchClass;
            result.push_back({start/ticksPerStep,1,bassPitch,85,chords,start%ticksPerStep,duration,-1,-1,0,rootPitchClass});
        }
        for (size_t i=0;i<best.size();++i) {
            const int velocity=std::clamp((92-int(i)*2)*s.velocity/100,1,127);
            result.push_back({start/ticksPerStep,1,best[i],velocity,chords,start%ticksPerStep,duration,-1,-1,0,rootPitchClass});
        }
        previous=std::move(best);
    };
    for (int bar=0;bar<s.bars;++bar) {
        const auto degrees=templateFor(bar/4);
        const int degreeIndex=degrees[size_t(bar%4)];
        const int degree=scale[size_t(degreeIndex)];
        const auto seventh=diatonicSevenths[mode][degreeIndex];
        auto quality=extension<50 ? basicShape(seventh) : seventh;
        if (darkChords(s.genre) && extension<50) {
            const auto suspended=(s.seed+unsigned(bar))%2 ? sus2 : sus4;
            if (fits(suspended,degree)) quality=suspended;
        } else if (powerChords(s.genre) && extension<50 && fits(power,degree)) quality=power;
        else if (!lushChords(s.genre) && extension>=25 && extension<50 && quality==major && fits(add9,degree))
            quality=add9;
        if (extension>=75) {
            const auto extended=seventh==major7 ? major9 : seventh==minor7 ? (extension>=90 ? minor11 : minor9)
                : seventh==dominant7 ? dominant13 : seventh;
            if (fits(extended,degree)) quality=extended;
            else if (seventh==minor7 && fits(minor9,degree)) quality=minor9;
        }
        // Advanced Jazz, Gospel and R&B profiles write a short chromatic approach to the next root.
        const bool passing=extension>=95 && lushChords(s.genre) && bar%4==1 && bar+1<s.bars;
        const int start=bar*ticksPerBar;
        const int duration=passing ? 3*ticksPerQuarter : std::max(ticksPerStep,stepsPerBar*ticksPerStep*s.length/100);
        voice(quality,(s.key+degree)%12,start,duration);
        if (passing) {
            const int next=(s.key+scale[size_t(degrees[size_t(bar%4+1)])])%12;
            const bool dominant=s.genre==7 || s.genre==29;
            const int approach=dominant ? (s.seed%2 ? 1 : 7) : 11;
            voice(dominant ? dominant7 : dim7,(next+approach)%12,start+3*ticksPerQuarter,ticksPerQuarter);
        }
    }
    return result;
}

Pattern performChordProgression(const Pattern& source,const Settings& settings) {
    std::map<int,Pattern> attacks;
    Pattern result;
    for (const auto& note:source) {
        if (note.role==chords) attacks[note.step].push_back(note);
        else result.push_back(note);
    }
    const int style=settings.chordPerformance==7
        ? (settings.genre==8 || settings.genre==11 ? 6 : settings.genre>=19 && settings.genre<=23 ? 5
           : settings.genre==2 || settings.genre==29 ? 1 : 0) : settings.chordPerformance;
    const int spread=int(std::lround(std::clamp(settings.strumMs,0,40)*settings.tempo*ticksPerQuarter/60000.0));
    const auto add=[&](Note note,int tick,int end,int velocity,int delay=0) {
        if (tick>=end) return;
        const unsigned variation=(settings.seed*13u+unsigned(tick)*7u+unsigned(note.pitch)*11u)%21u;
        tick+=std::min(end-tick-1,delay);
        if (spread>0) velocity+=int(variation)-10;
        note.step=tick/ticksPerStep;
        note.tickOffset=tick%ticksPerStep;
        note.gateTicks=end-tick;
        note.length=(note.gateTicks+ticksPerStep-1)/ticksPerStep;
        note.velocity=std::clamp(velocity,1,127);
        result.push_back(note);
    };
    constexpr int stabSteps[][4]{{0,6,11,15},{0,4,10,14},{0,3,8,13},{0,5,10,14}};
    for (auto attack=attacks.begin();attack!=attacks.end();++attack) {
        auto& tones=attack->second;
        const int start=std::min_element(tones.begin(),tones.end(),[](auto a,auto b) {
            return a.startTick()<b.startTick();
        })->startTick();
        int end=std::max_element(tones.begin(),tones.end(),[](auto a,auto b) {
            return a.endTick()<b.endTick();
        })->endTick();
        const auto next=std::next(attack);
        if (next!=attacks.end()) {
            const auto firstNote=std::min_element(next->second.begin(),next->second.end(),[](auto a,auto b) {
                return a.startTick()<b.startTick();
            });
            end=std::min(end,firstNote->startTick()-5);
        }
        std::sort(tones.begin(),tones.end(),[&](auto a,auto b) {
            return style==2 && settings.strumDirection==2 ? a.pitch>b.pitch : a.pitch<b.pitch;
        });
        const auto strum=[&](int tick,int finish,int velocityDrop,bool original) {
            for (size_t i=0;i<tones.size();++i) {
                const auto& tone=tones[i];
                const int onset=original ? tone.startTick() : tick;
                const int delay=spread*int(i)/std::max(1,int(tones.size())-1);
                add(tone,onset,std::min(finish,tone.endTick()),tone.velocity-velocityDrop,delay);
            }
        };
        if (style==0 || style==2) {
            strum(start,end,0,style==0);
        } else if (style!=3) {
            std::vector<int> hits;
            if (style==4) hits={0,2,4,6,8,10,12,14};
            else if (style==5) hits={2,6,10,14};
            else if (style==6) hits={0,3,6,8,11,14};
            else {
                const auto& stabs=stabSteps[(settings.genre+start/ticksPerBar)%4];
                hits.assign(std::begin(stabs),std::end(stabs));
            }
            for (size_t i=0;i<hits.size();++i) {
                const int tick=start+hits[i]*ticksPerStep;
                const int nextHit=i+1<hits.size() ? start+hits[i+1]*ticksPerStep-5 : end;
                strum(tick,std::min({end,nextHit,tick+2*ticksPerStep}),i ? 8 : 0,false);
            }
        } else {
            const int spacing=2*ticksPerStep;
            for (int tick=start,index=0;tick<end;tick+=spacing,++index) {
                const auto tone=tones[size_t(index)%tones.size()];
                add(tone,tick,std::min({end,tone.endTick(),tick+spacing*3/4}),tone.velocity-(index%2 ? 8 : 0));
            }
        }
    }
    std::stable_sort(result.begin(),result.end(),[](auto a,auto b) { return a.startTick()<b.startTick(); });
    // Imported clips can contain duplicate or overlapping notes on one pitch.
    std::array<int,128> last;
    last.fill(-1);
    for (size_t i=0;i<result.size();++i) {
        auto& note=result[i];
        if (note.role!=chords) continue;
        auto& index=last[size_t(note.pitch)];
        if (index>=0) {
            auto& prior=result[size_t(index)];
            const int separation=note.startTick()-prior.startTick();
            if (separation==0) {
                note.velocity=std::max(note.velocity,prior.velocity);
                note.gateTicks=std::max(note.durationTicks(),prior.durationTicks());
                note.length=(note.gateTicks+ticksPerStep-1)/ticksPerStep;
                prior.velocity=0;
            } else if (prior.endTick()>=note.startTick()) {
                prior.gateTicks=std::max(1,separation-5);
                prior.length=(prior.gateTicks+ticksPerStep-1)/ticksPerStep;
            }
        }
        index=int(i);
    }
    result.erase(std::remove_if(result.begin(),result.end(),[](const auto& note) {
        return note.velocity==0;
    }),result.end());
    return result;
}

int drumProfileSwing(int genre) {
    return drumProfiles()[size_t(std::clamp(genre,0,genreCount-1))].swing;
}

int drumGridStepsFor(const Settings& settings) {
    if (settings.drumGridSteps>0) return settings.drumGridSteps;
    return drumProfiles()[size_t(std::clamp(settings.genre,0,genreCount-1))].gridSteps;
}

void shapeDrumGridHit(Note& note,const Settings& settings) {
    const auto& profile=drumProfiles()[size_t(settings.genre)];
    const auto& accents=profile.accents;
    const int pitch=gmDrumNote(note.pitch);
    const int grid=note.startTick()/ticksPerDrumStep;
    const unsigned jitter=(settings.seed*13u+unsigned(grid)*11u+unsigned(note.pitch)*7u)%21u;
    const auto accent=[jitter](int low,int high) { return low+int(jitter)% (high-low+1); };
    const bool offbeat=grid%8!=0;
    const bool backbeat=(pitch==38 || pitch==39 || pitch==37) && note.velocity>=90;
    if (pitch==36) note.velocity=accent(accents.kickLow,accents.kickHigh);
    else if (backbeat) note.velocity=accent(accents.backbeatLow,accents.backbeatHigh);
    else if (note.velocity<=58 && (pitch==37 || pitch==38 || pitch==39))
        note.velocity=accent(accents.ghostLow,accents.ghostHigh);
    else if ((pitch==42 || pitch==44 || pitch==46) && offbeat)
        note.velocity=accent(accents.hatLow,accents.hatHigh);
    else note.velocity=std::clamp(note.velocity*settings.velocity/100,1,127);

    const int steps=drumGridStepsFor(settings);
    const int spacing=ticksPerBar/steps;
    const bool ternary=steps==12 || steps==24;
    const int sourceTick=note.startTick();
    const int bar=sourceTick/ticksPerBar;
    const int end=(bar+1)*ticksPerBar;
    const int onset=std::min(end-spacing,((sourceTick+spacing/2)/spacing)*spacing);
    int delay=0;
    if (!ternary && (onset/ticksPerDrumStep)%4>=2)
        delay=settings.swing>0 ? drumSwingTicks(settings.swing) : (profile.swing-50)*24/10;
    if (backbeat && profile.lateSnareMax>0) {
        const int milliseconds=accent(profile.lateSnareMin,profile.lateSnareMax);
        delay+=int(std::lround(milliseconds*settings.tempo*ticksPerQuarter/60000.0));
    }
    const int duration=std::max(1,std::min(note.durationTicks()-delay,end-onset-delay));
    const int start=onset+delay;
    note.step=start/ticksPerStep;
    note.tickOffset=start%ticksPerStep;
    note.gateTicks=duration;
    note.length=(duration+ticksPerStep-1)/ticksPerStep;

}

void limitDrumGridVoices(Pattern& notes) {
    std::map<int,std::vector<size_t>> byStep;
    for (size_t i=0;i<notes.size();++i)
        if (rhythmic(notes[i].role)) byStep[notes[i].step].push_back(i);
    for (auto& [step,indices]:byStep) {
        (void)step;
        const auto priority=[&](size_t index) {
            const auto& hit=notes[index];
            const int pitch=gmDrumNote(hit.pitch);
            const int accent=(pitch==36 || pitch==38 || pitch==39) && hit.velocity>=105 ? 256
                : pitch==42 ? 128 : 0;
            return accent+hit.velocity;
        };
        std::stable_sort(indices.begin(),indices.end(),[&](size_t a,size_t b) { return priority(a)>priority(b); });
        std::array<bool,128> used{};
        std::vector<std::pair<int,int>> events;
        int count=0;
        for (const auto index:indices) {
            auto& hit=notes[index];
            const int pitch=gmDrumNote(hit.pitch);
            const auto event=std::make_pair(hit.startTick(),pitch);
            const bool duplicate=std::find(events.begin(),events.end(),event)!=events.end();
            const bool choked=pitch==46 && std::find(events.begin(),events.end(),
                std::make_pair(hit.startTick(),42))!=events.end();
            if (pitch<0 || duplicate || choked || (!used[size_t(pitch)] && count==3)) {
                hit.velocity=0;
                continue;
            }
            if (!used[size_t(pitch)]) ++count;
            used[size_t(pitch)]=true;
            events.push_back(event);
        }
    }
    notes.erase(std::remove_if(notes.begin(),notes.end(),[](const Note& note) {
        return note.velocity==0;
    }),notes.end());
}

void applyDrumLinearMode(Pattern& notes,const Settings& settings) {
    if (!settings.drumLinear) return;
    const int spacing=ticksPerBar/drumGridStepsFor(settings);
    const auto slot=[spacing](const Note& note) {
        return note.startTick()/spacing;
    };
    const auto group=[](int pitch) {
        switch (gmDrumNote(pitch)) {
            case 36: return 1;
            case 37: case 38: case 39: return 2;
            case 42: case 44: case 46: return 3;
            default: return 0;
        }
    };
    std::map<int,std::pair<int,int>> preferred;
    for (const auto& note:notes) {
        if (!rhythmic(note.role)) continue;
        const int voice=group(note.pitch);
        if (voice==0) continue;
        const int priority=voice==2 && note.velocity>=90 ? 400+note.velocity
            : voice==1 ? 300+note.velocity : voice==2 ? 150+note.velocity : note.velocity;
        auto& winner=preferred[slot(note)];
        if (priority>winner.first) winner={priority,gmDrumNote(note.pitch)};
    }
    notes.erase(std::remove_if(notes.begin(),notes.end(),[&](const Note& note) {
        if (!rhythmic(note.role)) return false;
        const int voice=group(note.pitch);
        return voice!=0 && preferred.at(slot(note)).second!=gmDrumNote(note.pitch);
    }),notes.end());
}

namespace {
Pattern generateRuleDrums(const Settings& s) {
    const auto& profile=drumProfiles()[size_t(s.genre)];
    const int grid=drumGridStepsFor(s);
    const int spacing=ticksPerBar/grid;
    const int nativeSpacing=ticksPerBar/profile.gridSteps;
    const int swing=s.swing>0 ? drumSwingPercent(s.swing) : profile.swing;
    const int take=int(s.seed%4);
    Pattern result;
    const auto add=[&](int bar,int position,int pitch,int velocity,int late=0,int tune=0,int gate=60) {
        if (gmDrumNote(pitch)!=pitch) return;
        const int end=(bar+1)*ticksPerBar;
        const int start=std::min(end-1,bar*ticksPerBar+position+late);
        result.push_back({start/ticksPerStep,1,pitch,velocity,drums,start%ticksPerStep,
                          std::min(gate,end-start),-1,-1,tune});
    };
    const auto swingAt=[&](int tick) {
        const int step=std::min(grid-1,(tick+spacing/2)/spacing);
        return step*spacing+(step%2 ? spacing*(swing-50)/50 : 0);
    };
    const auto holes=[](unsigned sixteenthMask) {
        uint32_t mask=0;
        for (int i=0;i<16;++i) if (sixteenthMask & (1u<<i)) mask|=uint32_t{1}<<(i*2);
        return mask;
    };
    for (int bar=0;bar<s.bars;++bar) {
        const auto& phrase=bar%2 ? profile.groove.second : profile.groove.first;
        const bool ending=bar%4==3;
        auto kicks=profile.fill ? profile.kicks : holes(phrase.kick);
        auto back=profile.fill ? profile.backbeats : holes(phrase.backbeat);
        int backPitch=profile.groove.backbeatPitch;
        if (s.drumTimeMode==1) back=uint32_t{1}<<(2*ticksPerQuarter/nativeSpacing);
        if (s.drumTimeMode==2) {
            back=(uint32_t{1}<<(ticksPerQuarter/nativeSpacing)) | (uint32_t{1}<<(3*ticksPerQuarter/nativeSpacing));
            backPitch=38;
        } else if (s.drumTimeMode==1 && backPitch==37) backPitch=39;
        if (s.genre==3 && s.drumTimeMode==0 && ending && take%2) back=uint32_t{1}<<24;
        if ((s.genre==4 || s.genre==5) && bar%4==1 && take%2) kicks&=~uint32_t{1};
        if ((s.genre==34 || s.genre==35) && s.density>=75 && ending) kicks=0xffffffffu;
        const auto hats=profile.fill ? profile.hats : holes(phrase.closedHat);
        const auto open=profile.fill ? profile.openHats : holes(phrase.openHat);
        const auto rims=profile.fill ? profile.rims : holes(phrase.rim);
        for (int step=0;step<profile.gridSteps;++step) {
            const uint32_t bit=uint32_t{1}<<step;
            const int position=swingAt(step*nativeSpacing);
            const int accent=(bar+step+take)%5;
            if (kicks&bit) {
                const int velocity=profile.fill==8 ? 48+accent : (s.genre==8 || s.genre==11 ? 105 : 115)+accent*2;
                add(bar,position,36,velocity);
            }
            if (back&bit) {
                const int ms=profile.lateSnareMin+(profile.lateSnareMax-profile.lateSnareMin)*accent/4;
                const int delay=int(std::lround(ms*s.tempo*ticksPerQuarter/60000.0));
                add(bar,position,backPitch,105+accent*4,delay);
            }
            if (open&bit) add(bar,position,46,73+accent*2,0,0,240);
            else if (hats&bit) add(bar,position,42,
                (s.genre==4 || s.genre==5) && step%8==0 ? 51+accent : 65+accent*4);
            if (profile.rides&bit)
                add(bar,position,51,profile.fill==7 ? 110+accent*4 : 74+accent*4);
            if (rims&bit) add(bar,position,37,70+accent*2);
            if (!profile.fill && (holes(phrase.tom)&bit)) add(bar,position,45,80+accent*2);
        }
        if (bar%4==0 && (s.genre==17 || s.genre==18 || s.genre==33)) add(bar,0,49,110);
        if (s.genre==25 && take>=2)
            for (int beat=0;beat<4;++beat) add(bar,beat*ticksPerQuarter,49,106);
        if (s.density>=25 && (profile.fill==3 || profile.fill==5 || profile.fill==8 || profile.fill==9))
            add(bar,swingAt(ticksPerQuarter+spacing*(1+take%2)),38,profile.fill==5 ? 54 : 35+take*4);
        if (s.density>=50 && profile.fill!=8 && s.genre!=reggaetonGenre) {
            const int tick=swingAt(ticksPerQuarter-spacing);
            if (s.genre==2 || s.genre==28) add(bar,tick,36,35+take*4);
            else if (profile.fill==4) add(bar,tick,47,75);
            else if ((bar+take)%2==0 && profile.fill!=7) add(bar,tick,36,116);
        }
        if (s.genre>=originalGenreCount && s.density>=25)
            add(bar,swingAt((take%2 ? 6 : 2)*nativeSpacing+take/2*ticksPerQuarter),37,48);
        if (profile.fill==4) {
            const auto tomBeat=bar%2 ? 1 : 2;
            add(bar,swingAt(tomBeat*ticksPerQuarter+3*nativeSpacing),45,73);
            add(bar,swingAt((tomBeat+1)*ticksPerQuarter-nativeSpacing),47,70);
        }
        if (s.genre==7 && s.density>=35 && bar%4!=3)
            add(bar,ticksPerBar-spacing,36,106); // Pickup into the following downbeat.
        if (!ending) continue;
        // Each four-bar phrase has a written turnaround, with extra strokes at higher density.
        const int beat4=3*ticksPerQuarter;
        if (profile.fill==1 || profile.fill==2) {
            const int stride=profile.fill==1 && take%2 ? ticksPerQuarter/12 : ticksPerQuarter/8;
            const int count=2+s.density/34;
            for (int i=0;i<count;++i)
                add(bar,ticksPerBar-(count-i)*stride,42,65+(take%2 ? count-i-1 : i)*6,0,
                    profile.fill==2 ? -2-take : 0,stride/2);
        } else if (profile.fill==8 || profile.fill==9) {
            const int stride=ticksPerQuarter/6;
            add(bar,beat4+stride,38,45);
            add(bar,beat4+2*stride,42,78);
            if (s.density>=50) add(bar,beat4+3*stride,38,49);
            if (s.density>=75) add(bar,beat4+4*stride,42,83);
        } else {
            add(bar,swingAt(beat4+(2+take%2)*spacing),profile.fill==4 ? 37 : 47,75);
            if (s.density>=40) add(bar,swingAt(beat4+3*spacing),45,86);
            if (s.density>=75) add(bar,swingAt(beat4+5*spacing),38,50);
        }
    }
    auto timing=s;
    if (s.genre==7) timing.drumLinear=true;
    applyDrumLinearMode(result,timing);
    limitDrumGridVoices(result);
    std::stable_sort(result.begin(),result.end(),[](auto a,auto b) { return a.startTick()<b.startTick(); });
    return result;
}
}

Pattern generate(const Settings& s,bool midiVariation) {
    Pattern out;
    if (!valid(s)) return out;
    if (s.mask==roleBit(drums)) return generateRuleDrums(s);
    std::mt19937 random(s.seed);
    const auto& scale = scales[s.scale];
    const int scaleSize=int(scale.size());
    auto degree = [&](int d) { return s.key + scale[size_t(d%scaleSize)] + 12*(d/scaleSize); };
    std::mt19937 rhythm(s.seed ^ 0x7e32f4a1u);
    std::mt19937 drumRandom(s.seed ^ 0x327fa931u);
    std::mt19937 expression(s.seed ^ 0xe5e0b611u);
    const auto shiftedStep=[&](int role,int step) {
        return step+(role!=chords && role!=drums && step%4==2 && s.swing>=50 ? 1 : 0);
    };
    auto note = [&](int role, int step, int length, int pitch, int velocity) {
        const int lastStep = (step / stepsPerBar + 1)*stepsPerBar-1;
        const bool swingThisHit=role==drums && step%4==2
            && (s.genre!=0 || pitch==42 || pitch==44 || pitch==46);
        const int drumSwing=swingThisHit && s.mask!=roleBit(drums) ? s.swing*ticksPerStep/200 : 0;
        step=shiftedStep(role,step);
        if (!rhythmic(role)) {
            pitch += 12*(s.octave-4);
            // Fold out-of-range pitches by octaves so their pitch classes stay in key.
            if (midiVariation) {
                while (pitch<0) pitch+=12;
                while (pitch>127) pitch-=12;
            }
            pitch=std::clamp(pitch,0,127);
            length = std::max(1,length*s.length/100);
        } else if (step % 4 == 0) {
            velocity += s.groove/8;
        }
        const bool drumGrid=s.mask==roleBit(drums) && role==drums;
        const int spread = s.humanize/5;
        if (!drumGrid && spread && (!rhythmic(role) || drumOffbeat(step))) velocity += int(expression() % (2*spread+1))-spread;
        if (!(s.mask & roleBit(role))) return;
        Note hit{step,std::min(length,lastStep-step+1),pitch,
                 std::clamp(drumGrid ? velocity : velocity*s.velocity/100,1,127),role,
                 drumSwing,drumSwing ? ticksPerStep-drumSwing : 0};
        if (drumGrid) shapeDrumGridHit(hit,s);
        out.push_back(hit);
    };
    // Pair harmonic phrases with independent rhythmic motifs so changing a seed
    // can change roots, voicings and timing even with humanization turned off.
    constexpr int progressions[][4]{
        {0,3,4,0},{0,5,3,4},{0,4,5,3},{0,2,3,4},
        {0,2,5,4},{0,3,1,4},{0,5,1,3},{0,6,3,4},
        {0,4,1,5},{0,5,2,4},{0,1,4,0},{0,6,5,6},
        {0,2,4,5},{0,3,5,1},{0,4,6,3},{0,1,5,4}
    };
    constexpr unsigned melodyRhythms[]{0x4141,0x2444,0x5082,0x8901,0x2922,0x4224,0x9408,0x4841};
    constexpr int melodicContours[][4]{{0,2,4,2},{4,2,0,2},{0,4,2,6},{2,0,4,0},
                                        {4,6,2,0},{2,4,6,4},{0,0,2,4},{2,6,4,2}};
    constexpr int chordStarts[]{0,0,1,2,0,0,3,0};
    constexpr int chordGates[]{15,10,12,8,13,7,12,11};
    constexpr unsigned bassRhythms[]{0x0101,0x1041,0x0411,0x1201,0x4401,0x0021,0x0841,0x4101};
    // Original rhythmic palettes informed by the analyzed arrangement parts.
    // A seed still selects the phrase, while each style emphasizes its own pocket.
    struct ArrangementPocket {
        std::array<unsigned,4> lead, bass;
        std::array<int,4> chordStart, chordGate;
    };
    constexpr ArrangementPocket westCoast{{0x4121,0x1450,0x4520,0x9410},
        {0x0101,0x1001,0x0421,0x4101},{0,0,2,0},{13,8,11,12}};
    constexpr ArrangementPocket soul{{0x5420,0x2481,0x4920,0xa401},
        {0x0541,0x1441,0x1141,0x4501},{0,2,0,2},{10,12,7,11}};
    constexpr ArrangementPocket rock{{0x5081,0x6161,0x3481,0xc141},
        {0x0505,0x4505,0x0551,0x4145},{0,0,0,0},{15,12,10,14}};
    constexpr ArrangementPocket country{{0x4110,0x5440,0x4821,0xa110},
        {0x1111,0x9101,0x1151,0x1411},{0,2,0,2},{12,10,14,8}};
    const ArrangementPocket* pocket=nullptr;
    switch (s.genre) {
        case 0: pocket=&westCoast; break; // Hip-Hop
        case 6: case 32: pocket=&soul; break; // Soul and Disco
        case 33: pocket=&rock; break;
        case 36: pocket=&country; break;
        default: break;
    }
    // Accent patterns for the Variation button, from sparse pickups to denser
    // syncopation. A take pairs one of these with a separate contour.
    constexpr unsigned variedLeads[]{0x4109,0x8492,0x5005,0x2288,0x9204,0x4091,0x2842,0x1498,
                                      0x8025,0x4520,0x0903,0x2241,0x8461,0x3048,0x0815,0x6220};
    constexpr unsigned variedBass[]{0x0001,0x0401,0x0081,0x1201,0x4811,0x8401,0x4141,0x0025,
                                     0x9001,0x4109,0x1801,0x8041,0x0501,0x8881,0x4209,0x1101};
    constexpr int variedContour[][4]{{0,0,4,2},{4,2,4,0},{0,6,4,2},{2,4,0,0},
                                     {4,4,2,6},{2,0,6,4},{0,4,6,0},{6,2,0,4}};
    constexpr int variedChordStart[]{0,1,0,2,0,3,0,1};
    constexpr int variedChordGate[]{15,6,12,8,10,7,9,12};
    constexpr int alternateProgressions[][4]{{0,4,2,5},{0,1,3,4},{0,5,4,1},{0,3,2,5},
                                               {0,4,3,1},{0,6,1,4},{0,2,5,3},{0,5,6,4}};
    std::mt19937 variationRandom(s.seed ^ 0x9fb21c65u);
    const auto take=midiVariation ? variationRandom() : 0u;
    const auto& genre = genres[s.genre];
    const unsigned phrase=(s.seed+3*(s.seed/16))%8;
    const auto& progression = progressions[(genre.progression+ s.seed%16)%16];
    const int complexity=s.complexity<0 ? s.density : s.complexity;
    const int density=std::clamp(s.density+genre.melodyBias,0,100);
    const bool drumTriplets=s.drumTriplets && s.mask!=roleBit(drums);
    if (drumTriplets && (s.mask & roleBit(drums))
        && (genre.kick || genre.snare || s.mask==roleBit(drums))) {
        auto triplets=generateHats(s,HatVoice::closed,HatRhythm::triplets);
        out.insert(out.end(),triplets.begin(),triplets.end());
    }
    for (int bar = 0; bar < s.bars; ++bar) {
        const int start=bar*stepsPerBar;
        const unsigned phraseBar=(phrase+(bar%4==3 ? 3u : 0u))%8;
        const int pocketIndex=int(phraseBar%4);
        const auto rhythmIndex=(take+unsigned(bar%2)*3u+unsigned(bar%4==3)*5u)%16u;
        const auto chordIndex=(rhythmIndex+unsigned(bar/2))%8u;
        const int chordStart=midiVariation ? variedChordStart[chordIndex] : pocket ? pocket->chordStart[pocketIndex] : chordStarts[phraseBar];
        const int chordGate=midiVariation ? variedChordGate[chordIndex] : pocket ? pocket->chordGate[pocketIndex] : chordGates[phraseBar];
        const unsigned bassMask=midiVariation ? variedBass[rhythmIndex] : pocket && !s.bass808 ? pocket->bass[pocketIndex] : bassRhythms[phraseBar];
        const bool alternate=midiVariation && ((take>>8)&1u);
        const int root=alternate ? alternateProgressions[(take>>12)%8u][bar%4] : progression[bar%4];
        const int inversion=int(((midiVariation ? take>>16 : phrase)+unsigned(bar/2))%3);
        const auto chordNotes=out.size();
        constexpr int chordRhythms[][3]{{0,6,11},{0,4,13},{1,8,14},{0,7,12}};
        const auto& stabs=chordRhythms[(bar+phraseBar)%4];
        for (int tone=0;tone<(complexity>=66 ? 4 : 3);++tone) {
            const int pitch=48+degree(root+tone*2)+(tone<inversion ? 12 : 0);
            if (s.rhythmicChords) {
                for (int hit=0;hit<3;++hit)
                    note(chords,start+stabs[hit],hit==0 ? 3 : 2,pitch,80-hit*7+tone*3);
            } else {
                note(chords,start+chordStart,chordGate,pitch,70+tone*3);
                if (complexity>=74 && (phraseBar==1 || phraseBar==5))
                    note(chords,start+12,3,pitch,64+tone*3);
            }
        }
        if (s.strumDirection!=0 && out.size()>chordNotes) {
            const auto strum=[&](int step) {
                std::array<Note*,4> tones{};
                int count=0;
                for (auto n=chordNotes;n<out.size();++n)
                    if (out[n].step==step) tones[size_t(count++)]=&out[n];
                if (count<2) return;
                std::sort(tones.begin(),tones.begin()+count,[&](const Note* a,const Note* b) {
                    return s.strumDirection==1 ? a->pitch<b->pitch : a->pitch>b->pitch;
                });
                const int spacing=std::min((ticksPerStep-1)/(count-1),
                    std::max(1,int(std::lround(s.strumMs*s.tempo*ticksPerQuarter/60000.0))));
                for (int i=1;i<count;++i) {
                    auto& tone=*tones[size_t(i)];
                    tone.tickOffset=i*spacing;
                    tone.gateTicks=tone.length*ticksPerStep-tone.tickOffset;
                }
            };
            if (s.rhythmicChords) {
                for (int step : stabs) strum(start+step);
            } else {
                strum(start+chordStart);
                if (chordStart!=12) strum(start+12);
            }
        }
        unsigned melodyMask=midiVariation ? variedLeads[rhythmIndex] : pocket ? pocket->lead[pocketIndex] : melodyRhythms[phraseBar];
        if (s.pluckMelody) {
            constexpr unsigned pluckRhythms[]{0x1249,0x444a,0x2944,0x8942,0x2229,0x4912,0x8425,0x144a};
            melodyMask=pluckRhythms[(rhythmIndex+phraseBar)%8];
        }
        if (density>=68) melodyMask|=melodyRhythms[(phraseBar+3)%8];
        const auto& contour=midiVariation ? variedContour[((take>>4)+unsigned(bar%2)*3)%8]
                                         : melodicContours[(phrase+unsigned(bar%2)*3)%8];
        int event=0;
        Note pending{-1,0,0,0,melody};
        const auto emitMelody=[&](int next) {
            if (pending.step<0) return;
            const int available=next-shiftedStep(melody,pending.step);
            const auto oldSize=out.size();
            note(melody,pending.step,std::min(pending.length,available),pending.pitch,pending.velocity);
            if (s.pluckMelody && out.size()>oldSize) {
                auto& pluck=out.back();
                pluck.gateTicks=std::min(pluck.durationTicks()*2/5,ticksPerStep*3/4);
                pluck.length=1;
            }
        };
        const int pulseChance=density<30 ? 0 : (density-30)/3;
        for (int step=0;step<stepsPerBar;++step) {
            const auto choice=random();
            const bool accent=(melodyMask & (1u<<step))!=0;
            if (!accent && (step%genre.subdivision!=0 || int(choice%100)>=pulseChance)) continue;
            const int position=shiftedStep(melody,start+step);
            if (pending.step>=0 && shiftedStep(melody,pending.step)==position) continue;
            emitMelody(position);
            int offset=contour[event++%4];
            if (!accent || (s.randomness>0 && int(choice%100)<s.randomness))
                offset+=int((choice>>8)%3);
            const int gate=1+int((choice>>16)%unsigned(accent ? 5 : 2));
            pending={start+step,gate,60+degree(root+offset),accent ? 83+int(choice%12) : 66+int(choice%12),melody};
        }
        emitMelody(start+stepsPerBar);
        const int answer=(phraseBar%2==0 ? 6 : 7)+int(phraseBar%3);
        note(counter,start+answer,2+int(phraseBar%2),72+degree(root+contour[2]),64);
        if (density>50)
            note(counter,start+14,2,72+degree(root+contour[3]),59);
        for (int step=0;step<stepsPerBar;++step) {
            if (!(bassMask & (1u<<step))) continue;
            const int movement=step==0 ? 0 : step>=12 ? (phraseBar%2==0 ? 2 : 4) : int(phraseBar%3);
            int next=step+1;
            while (next<stepsPerBar && !(bassMask & (1u<<next))) ++next;
            const int available=shiftedStep(bass,start+next)-shiftedStep(bass,start+step);
            const int variantGate=1+int(((take>>20)+unsigned(phraseBar))%6);
            const int gate=midiVariation ? (step==0 && s.bass808 ? variantGate+5 : variantGate) : s.bass808 ? (step==0 ? 10 : 5)+int(phraseBar%3) : (step==0 ? 5 : 2)+int(phraseBar%3);
            note(bass,start+step,std::min(gate,available),24+degree(root+movement),step==0 ? 100 : 84);
        }
        if (s.synthSound>=firstSequencePreset && s.synthSound<initPreset) {
            const auto& sequence=sequences[s.synthSound-firstSequencePreset];
            for (int i=0;i<sequence.count;++i)
                note(synth,start+sequence.steps[i],sequence.gate,60+degree(root+sequence.degrees[i]),i%4==0 ? 83 : 66);
        } else {
            for (int step : {0,4,8,12})
                note(synth,start+step,3,60+degree(root+(step/4)%3*2),64);
        }
        const unsigned kick=genre.kick ? genre.kick : s.mask==roleBit(drums) ? 0x0101u : 0u;
        const unsigned snare=genre.snare ? genre.snare : s.mask==roleBit(drums) ? 0x1000u : 0u;
        const auto& groove=s.genre>=originalGenreCount && (bar/2)%2
            ? regionalAlternate[s.genre-originalGenreCount] : drumGrooves[s.genre];
        if (groove.defined) {
            auto phrase=bar%2==0 ? groove.first : groove.second;
            const int backbeatPitch=groove.backbeatPitch;
            if (s.genre>=originalGenreCount && ((s.seed>>1)&1u)) {
                const auto& alternate=regionalAlternate[s.genre-originalGenreCount];
                const auto& fill=bar%2==0 ? alternate.first : alternate.second;
                phrase.closedHat|=fill.closedHat & ~drumBeatMask;
                phrase.rim|=fill.rim & ~drumBeatMask;
                phrase.tom|=fill.tom & ~drumBeatMask;
            }
            // Keep each groove's backbeat and downbeat in place. Vary pickups,
            // hat gaps and the last bar of a phrase independently of velocities.
            const unsigned variation=(s.seed/2u)%8u;
            const auto kickAnchors=phrase.kick;
            if (variation && s.genre!=reggaetonGenre && s.genre!=detroitGenre) {
                if ((variation&1u) && (phrase.kick&0x1111u) && phrase.kick!=0x1111u)
                    phrase.kick|=(groove.first.kick|groove.second.kick)&0x8048u;
                if (variation&2u)
                    phrase.closedHat&=~(bar%2==0 ? 0x2080u : 0x8200u);
                if ((variation&4u) && bar%4==3 && complexity>=55) {
                    if (phrase.tom) phrase.tom|=0x8000u;
                    else if (phrase.openHat) phrase.openHat|=0x4000u;
                    else if (phrase.rim) phrase.rim|=0x8000u;
                    else if (phrase.closedHat && s.genre!=1) phrase.closedHat|=0x8000u;
                }
            }
            if (s.genre==19 && bar%8==7 && complexity>=65)
                phrase.backbeat|=0xe000u & ~drumBeatMask;
            for (int step=0;step<stepsPerBar;++step) {
                const unsigned bit=1u<<step;
                if (phrase.kick & bit) note(drums,start+step,1,36,(kickAnchors & bit) ? 112 : 43);
                if (phrase.backbeat & bit) note(drums,start+step,1,backbeatPitch,step%4==0 ? 106 : 92);
                if (!drumTriplets && (phrase.closedHat & bit) && !(phrase.openHat & bit))
                    note(drums,start+step,1,42,step%4==0 ? 79 : step%2==0 ? 63 : 52);
                if (!drumTriplets && ((phrase.openHat & bit) ||
                    (s.genre==reggaetonGenre && bar%4==3 && step==14)))
                    note(drums,start+step,1,46,69);
                if (phrase.rim & bit) note(drums,start+step,1,37,58);
                if (phrase.tom & bit) note(drums,start+step,1,45,72);
            }
            if (complexity>=70 && s.density>=65 && bar%4==3 && s.genre!=0 && s.genre!=1 && s.genre!=reggaetonGenre) {
                const unsigned ghost=13u+2u*(drumRandom()&1u);
                if (!((phrase.backbeat | phrase.rim) & (1u<<ghost)))
                    note(drums,start+int(ghost),1,37,48);
            }
        } else {
            const unsigned variant=(s.seed+(bar%4==3 ? 1u : 0u))%4;
            if (kick || snare) {
                if (!drumTriplets) {
                    constexpr std::array<unsigned,4> hats{0x5555,0x1515,0x5511,0x2525};
                    for (int step=0;step<stepsPerBar;++step)
                        if ((hats[variant] | drumBeatMask) & (1u<<step))
                            note(drums,start+step,1,42,step%4==0 ? 76 : 60);
                    if (bar%4==3 && (variant==0 || variant==2))
                        note(drums,start+(variant==0 ? 11 : 15),1,46,71);
                }
                if (variant==1 && !(snare & 0x0080u))
                    note(drums,start+7,1,39,69);
                if (variant==2 && !(kick & 0x0800u))
                    note(drums,start+11,1,36,43);
                if (bar%4==3 && variant>=2)
                    note(drums,start+13,1,variant==2 ? 37 : 45,67);
                const int ghost=1+2*int(drumRandom()%8);
                if (s.density>=50 && bar%2==1 && ghost!=11 && ((kick | snare) & (1u<<ghost))==0)
                    note(drums,start+ghost,1,s.complexity>=66 ? 37 : 36,36+int(drumRandom()%15));
            }
        }
        (void)rhythm(); // Preserve the percussion engine's seeded sequence.
        constexpr std::array<std::array<int,2>,genreCount> percussionVoice{{
            {82,75},{37,82},{76,82},{37,75},{82,60},{60,82},{82,56},{56,82},
            {64,82},{45,75},{64,56},{76,60},{60,82},{64,75},{60,76},{64,56},
            {60,82},{82,75},{76,82},{56,75},{82,56},{64,82},{75,76},{37,76},
            {82,75},{76,37},{82,37},{60,82},{82,76},{76,37},{37,82},{56,64},
            {56,82},{56,37},{45,56},{37,56},{76,82},{75,82},{76,60},{45,76},{37,82},{56,75}
        }};
        const auto& voices=percussionVoice[s.genre];
        // Bachata's factory groove uses hand percussion. Keep those voices
        // audible in the drum-only generator as well.
        const int percussionRole=s.genre==16 && s.mask==roleBit(drums) ? drums : percussion;
        const auto percussionSteps=genre.percussion ? genre.percussion
            : (s.mask & roleBit(percussion)) ? 0x0101u : 0u;
        const int percussionAccent=1+2*int(rhythm()%8);
        if (percussionSteps && !(percussionSteps & (1u << percussionAccent)))
            note(percussionRole,start+percussionAccent,1,voices[1],58);
        for (int step = 0; step < 16; ++step) {
            const unsigned bit = 1u << step;
            if (!groove.defined && (kick & bit)) note(drums, start + step, 1, 36, 107);
            if (!groove.defined && (snare & bit)) note(drums, start + step, 1, 38, 100);
            if (percussionSteps & bit) note(percussionRole,start+step,1,voices[(step%4!=0 && (step+bar)%3==0) ? 1 : 0],
                pocket ? (step%4==0 ? 87 : step%2==0 ? 71 : 57) : 67+step);
        }
    }
    return out;
}
Pattern generateDrumLane(const Settings& s,int pitch,HatRhythm hatRhythm) {
    if (!valid(s) || pitch<0 || pitch>127) return {};
    for (const auto voice:{HatVoice::closed,HatVoice::open,HatVoice::pedal})
        if (matchesHatVoice(pitch,voice)) return generateHats(s,voice,hatRhythm);
    auto drumsOnly=s;
    drumsOnly.mask=roleBit(drums);
    auto pattern=generate(drumsOnly);
    pattern.erase(std::remove_if(pattern.begin(),pattern.end(),[pitch](const auto& hit) {
        return hit.pitch!=pitch;
    }),pattern.end());
    if (!pattern.empty() && (pitch==36 || pitch==38)) {
        constexpr int offbeats[]{3,7,11,15};
        for (int bar=0;bar<s.bars;++bar) {
            const int step=bar*stepsPerBar+offbeats[(s.seed+(bar%4==3 ? 1u : 0u))%4];
            if ((s.seed+unsigned(bar)*31u)%100u<unsigned(s.density) &&
                std::none_of(pattern.begin(),pattern.end(),[step](const auto& hit) { return hit.step==step; }))
                {
                    Note ghost{step,1,pitch,45,drums};
                    shapeDrumGridHit(ghost,s);
                    pattern.push_back(ghost);
                }
        }
        return pattern;
    }
    // Sparse accents complement the anchored kick and snare patterns.
    constexpr unsigned accents[]{0x2000,0x0040,0x4000,0x0800};
    for (int bar=0;bar<s.bars;++bar) {
        const unsigned variation=(s.seed+unsigned(pitch)+(bar%4==3 ? 1u : 0u))%4;
        const unsigned rhythm=accents[variation] | (bar%4==3 ? 0x2000u : 0u);
        for (int step=0;step<stepsPerBar;++step) {
            if (!(rhythm & (1u<<step))) continue;
            if (std::any_of(pattern.begin(),pattern.end(),[&](const auto& hit) { return hit.step==bar*stepsPerBar+step; }))
                continue;
            Note accent{bar*stepsPerBar+step,1,pitch,67,drums};
            shapeDrumGridHit(accent,s);
            pattern.push_back(accent);
        }
    }
    return pattern;
}
bool rearrangeMidi(Pattern& pattern,int bars,unsigned mask) {
    const int duration=bars*stepsPerBar;
    bool changed=false;
    for (auto& note : pattern) {
        if (!(mask & midiRoles & roleBit(note.role))) continue;
        const int original=note.step;
        int next=(original+stepsPerBar)%duration;
        if (next+note.length>duration) next=0;
        note.step=next;
        changed |= next!=original;
    }
    return changed;
}
void ChannelEffects::configure(bool active,int drive,int tone,double sampleRate) {
    if (enabled != active) reset();
    enabled=active;
    blend=drive/100.0;
    const double cutoff=180*std::pow(80.0,tone/100.0);
    coefficient=tone==100 ? 1.0 : 1-std::exp(-6.283185307179586*cutoff/sampleRate);
}

std::array<double,2> ChannelEffects::process(std::array<double,2> input) {
    if (!enabled) return input;
    for (size_t i=0;i<input.size();++i) {
        const double shaped=input[i]*(1-blend)+std::tanh(input[i]*5.5)*blend;
        memory[i]+=(shaped-memory[i])*coefficient;
        input[i]=memory[i];
    }
    return input;
}
int genreSound(int genre) {
    constexpr int patches[] = {
        0,1,0,1,0,0,2,2,1,1,3,1,2,1,2,2,2,0,3,3,
        3,3,3,1,3,1,1,1,0,0,2,2,3,2,1,2,2,2,0,3,1,0
    };
    static_assert(std::size(patches)==genreCount);
    return patches[std::clamp(genre,0,genreCount-1)];
}
namespace {
enum SynthCategory { piano, keys, strings, brass, guitar, bassPreset, eightOhEight, woodwind, synthLead, textures };
constexpr std::array<int,9> extendedStart{12,22,29,38,47,57,66,76,86};
}
int synthPresetCategory(int preset) {
    constexpr int originalCategories[]{keys,keys,textures,textures,textures,textures,brass,textures,strings,keys,bassPreset,textures};
    if (preset<0 || preset>=int(synthPresetNames.size())) return textures;
    if (preset<12) return originalCategories[preset];
    if (preset==recordedTubaPreset) return 3;
    if (preset>=firstWaveEditPreset) {
        constexpr int categories[]{8,8,10,10,5,5,9,8,10};
        return categories[preset-firstWaveEditPreset];
    }
    if (preset>=firstUnitraPreset) return 9;
    if (preset>=drillPresetStart) return 15;
    if (preset>=beatPresetStart) return 14;
    if (preset>=tapePresetStart) return 13;
    if (preset>=genreBassStart) return preset>=genre808Start ? eightOhEight : bassPreset;
    if (preset>=firstPadPreset) return preset<firstSequencePreset ? 10 : preset<initPreset ? 11 : 12;
    return int(std::upper_bound(extendedStart.begin(),extendedStart.end(),preset)-extendedStart.begin())-1;
}
int bassPresetFor(const Settings& s) {
    constexpr int core[]{60,61,66,68};
    if (s.bassVoicing<0) {
        const int genre=s.genre==detroitGenre ? 1 : s.genre==hyphyGenre ? 0
            : std::clamp(s.genre,0,originalGenreCount-1);
        return (s.bass808 ? genre808Start : genreBassStart)+genre;
    }
    if (s.bassVoicing<4) return core[s.bassVoicing];
    return genreBassStart+s.bassVoicing-4;
}
int genreSynthPreset(int genre) {
    constexpr int defaults[]{
        22,66,13,drillPresetStart,24,23,25,26,48,60,8,80,2,61,76,17,47,18,88,89,
        19,59,62,94,91,69,61,65,20,83,49,64,34,51,56,54,48,79,13,37,66,22
    };
    static_assert(std::size(defaults)==genreCount);
    return defaults[std::clamp(genre,0,genreCount-1)];
}
namespace {
struct TapePreset {
    double attack,decay,sustain,brightness,wow,flutter,hiss,drive,wear,delay,echo,ratio;
};
constexpr TapePreset tapePresets[]{
    {.009,3.7,.30,.24,.55,.08,.022,.52,.05,.145,.17,1.0},
    {.012,1.8,.43,.52,.39,.18,.014,.65,.09,.183,.20,1.5},
    {.29,.6,.82,.35,.75,.22,.025,.74,.10,.231,.30,1.0},
    {.16,.9,.69,.29,1.32,.33,.040,.60,.23,.195,.26,.5},
    {.004,8.5,.10,.38,.29,.14,.018,.42,.09,.116,.23,1.0},
    {.006,4.8,.16,.85,.46,.12,.013,.30,.07,.167,.33,2.0},
    {.019,2.9,.33,.58,.37,.24,.027,.45,.12,.208,.41,2.0},
    {.34,1.2,.61,.21,1.08,.29,.032,.70,.18,.262,.37,.5},
    {.008,2.1,.34,.72,.19,.07,.008,.37,.03,.148,.16,1.5},
    {.22,.95,.80,.44,.27,.08,.010,.29,.04,.174,.21,1},
    {.005,5.5,.18,.93,.13,.09,.004,.21,.02,.165,.32,2},
    {.013,2.7,.48,.61,.23,.08,.009,.61,.04,.137,.18,1},
    {.005,7.8,.15,.55,.11,.06,.005,.42,.05,.125,.28,1.5},
    {.014,1.7,.66,.18,.08,.03,.003,.78,.01,.125,.05,.5},
};
static_assert(tapePresetStart+sizeof(tapePresets)/sizeof(tapePresets[0])==drillPresetStart);
constexpr double tapeRelease=.095;

double tapeVoice(int patch,double frequency,double age,double release,double velocity,int variation,double rate,double phaseAge) {
    constexpr double tau=6.283185307179586;
    const auto& p=tapePresets[patch-tapePresetStart];
    const auto sourceRelease=[&](double offset) {
        return std::max(0.0,1.0-std::max(0.0,release-offset)/tapeRelease);
    };
    const auto layer=[&](double at,double ratio,double phaseOffset) {
        const auto hz=frequency*ratio;
        if (hz>=rate*.46) return 0.0;
        const auto phase=tau*hz*(at+(phaseAge-age))+phaseOffset+
            p.wow*std::sin(tau*(.43+variation*.018)*at)+p.flutter*std::sin(tau*6.7*at);
        const auto brightness=p.brightness*(.45+.55*velocity)*(.45+.55*std::exp(-3*at));
        const auto partial=[&](int harmonic) { return hz*harmonic<rate*.46 ? std::sin(harmonic*phase) : 0.0; };
        const double sound=.75*std::sin(phase)+brightness*(.43*partial(2)-.25*partial(3)+.14*partial(5));
        const auto dropout=.5+.5*std::sin(tau*2.43*at);
        const auto squared=dropout*dropout;
        const auto fourth=squared*squared;
        const auto wear=1-p.wear*fourth*fourth;
        const auto envelope=std::min(1.0,at/p.attack)*(p.sustain+(1-p.sustain)*std::exp(-p.decay*at));
        return envelope*wear*sound*(1+p.drive)/(1+p.drive*std::abs(sound));
    };
    const auto dry=sourceRelease(0);
    const auto clock=uint64_t(age*rate);
    auto noise=uint32_t(clock)^uint32_t(patch*7919);
    noise^=noise<<13; noise^=noise>>17; noise^=noise<<5;
    const auto hiss=(double(noise&65535)/32767.5-1)*p.hiss*std::min(1.0,age/p.attack);
    double sample=dry*(layer(age,1,0)+hiss);
    for (int tap=1;tap<=2;++tap) {
        const auto delay=p.delay*tap;
        const auto gain=sourceRelease(delay);
        if (age<=delay || gain<=0) continue;
        const auto at=age-delay;
        const auto grain=.62+.38*std::cos(tau*(12.0+3*tap)*at);
        sample+=gain*(p.echo/tap)*grain*layer(at,p.ratio,.3*tap);
    }
    return .085*velocity*sample;
}
}
double voice(int role, int pitch, double age, double releaseAge, double velocity, int genre, int sound, int variation, const SynthPatch* designer,double sampleRate,double phaseAge,bool forgeVoicing) {
    constexpr double tau = 6.283185307179586;
    if (rhythmic(role)) {
        const int tone=role==drums ? std::clamp(sound,0,3) : 0;
        const int style=std::clamp(genre,0,genreCount-1);
        const bool kick=pitch==36;
        const bool sub=pitch==35;
        constexpr double kickPitch[]{48,40,58,51}, decayScale[]{1,.76,1.49,1.11};
        const double tuning=.92+((style*7)%19)*.009;
        const double color=.72+((style*11)%17)*.035;
        const double airLimit=sampleRate<32000. ? sampleRate*.44 : 50000.;
        const double carrier=std::min(7133.+tone*899+style*59,airLimit*.56);
        const double modulation=std::min(1199.+tone*137+style*7,airLimit*.055);
        const double noise=std::sin(tau*carrier*age+6*std::sin(tau*modulation*age));
        double decay,oscillator;
        if (kick || sub) {
            const auto sweep=(sub ? 2.9 : 3.6)*(1-std::exp(-(sub ? 35 : 81)*age));
            const auto body=std::sin(tau*(kickPitch[tone]*tuning*age+sweep));
            decay=(sub ? 5.1 : 19)*decayScale[tone]*color;
            oscillator=(sub ? std::tanh(body*(1.1+tone*.3+style*.025)) : body)
                +.11*color*noise*std::exp(-170*age);
        } else {
            // Ratio and decay vary by instrument, independently of the genre's tuning and color.
            double freq=361, inharmonic=1.57, air=.23, length=31;
            switch (pitch) {
                case 38: freq=186; air=.66; length=32; break;
                case 39: freq=670; air=.94; length=25; break;
                case 42: freq=6200; air=.89; length=75; break;
                case 46: freq=5300; air=.86; length=15; break;
                case 49: freq=4300; air=.74; length=9; break;
                case 51: freq=4750; air=.57; length=7; inharmonic=1.42; break;
                case 45: freq=96; air=.13; length=17; break;
                case 47: case 50: freq=157; air=.17; length=21; break;
                case 37: freq=824; air=.31; length=55; inharmonic=2.16; break;
                case 82: freq=7700; air=.95; length=31; break;
                case 54: freq=3790; air=.73; length=21; inharmonic=1.91; break;
                case 64: freq=210; air=.13; length=22; break;
                case 60: freq=332; air=.16; length=29; inharmonic=1.83; break;
                case 56: freq=553; air=.12; length=17; inharmonic=1.51; break;
                case 75: freq=1920; air=.08; length=62; inharmonic=2.35; break;
                case 76: freq=1010; air=.15; length=43; inharmonic=2.73; break;
                case 44: freq=5700; air=.89; length=62; break;
            }
            const double fundamental=std::min(freq*tuning,airLimit*.83);
            const double phase=tau*fundamental*age;
            const double partial=std::min(fundamental*inharmonic,airLimit);
            const double body=.75*std::sin(phase)+.25*std::sin(tau*partial*age)*std::exp(-12*age);
            decay=length*decayScale[tone]*color;
            oscillator=(1-air)*body+air*noise;
        }
        if (role==drums && tone>0 && style!=4 && style!=reggaetonGenre) {
            const auto noiseAt=[](uint32_t position) {
                position=(position^(position>>16))*0x7feb352du;
                position=(position^(position>>15))*0x846ca68bu;
                return double((position^(position>>16))&65535u)/32768.-1.;
            };
            const auto frame=uint32_t(age*sampleRate);
            const double raw=noiseAt(frame);
            const double air=.58*(raw-noiseAt(frame-1))+.20*noiseAt(frame-2);
            if (kick || sub) {
                constexpr double root[]{48.,39.,47.,53.};
                constexpr double envelope[]{19.,11.,7.5,24.};
                const double bend=(tone==3 ? 3.9 : 2.7)*(1.-std::exp(-age*(tone==3 ? 82. : 53.)));
                const double bass=std::sin(tau*(root[tone]*age+bend));
                const double body=std::tanh(bass*(tone==2 ? 1.85 : 1.35));
                const double click=(tone==3 ? .24 : .10)*air*std::exp(-age*135.);
                return .23*velocity*(body*std::exp(-age*envelope[tone])+click);
            }
            if (pitch==38) {
                const double shell=.40*std::sin(tau*(tone==1 ? 162. : 189.)*age)*std::exp(-age*61.);
                return .23*velocity*(shell+.72*air*std::exp(-age*(tone==3 ? 34. : 27.)));
            }
            if (pitch==39) {
                const double chatter=std::exp(-age*115.)+
                    (age>.011 ? .72*std::exp(-(age-.011)*135.) : 0.)+
                    (age>.024 ? .66*std::exp(-(age-.024)*32.) : 0.);
                return .19*velocity*chatter*(.72*air+.28*noise);
            }
        }
        return 0.19 * velocity * std::exp(-decay * age) * oscillator;
    }
    static const auto frequencies = [] {
        std::array<double, 128> table{};
        for (int p = 0; p < 128; ++p) table[p] = 440 * std::pow(2.0, (p - 69) / 12.0);
        return table;
    }();
    if (designer && designer->enabled)
        return designer->render(frequencies[pitch], age, releaseAge, velocity, sampleRate,phaseAge);
    const int patch = role == bass ? 1 : sound >= 0 ? sound : genreSound(genre);
    if (role==synth && patch>=recordedTubaPreset) return 0;
    if (role==synth && patch>=tapePresetStart && patch<drillPresetStart)
        return tapeVoice(patch,frequencies[pitch],age,releaseAge,velocity,variation,sampleRate,phaseAge>=0 ? phaseAge : age);
    const double phase = tau * frequencies[pitch] * (phaseAge>=0 ? phaseAge : age);
    const auto fundamental = std::sin(phase);
    double sample = fundamental;
    double envelope = std::min(1.0, age * 180);
    if (role==synth && patch>=drillPresetStart && patch<int(synthPresetNames.size())) {
        const double hz=frequencies[pitch];
        const auto partial=[&](double harmonic,double mod=0.0) {
            return hz*harmonic<sampleRate*.46 ? std::sin(harmonic*phase+mod) : 0.0;
        };
        const double color=variation*.035;
        if (patch==drillPresetStart) {
            const double bow=.22*std::sin(tau*4.6*age)+color;
            const double swell=std::min(1.0,age*6);
            sample=.39*partial(1,bow)+.23*partial(1.005,-bow)+.18*partial(2,bow)
                   +.1*partial(3)+.08*partial(4.02);
            envelope=swell*swell*(.88+.12*std::sin(tau*.91*age));
        } else if (patch==drillPresetStart+1) {
            const double hammer=std::exp(-age*19);
            sample=.64*partial(1)+(.21+color)*partial(2.003)*std::exp(-age*4)
                   +.13*partial(3.021)*hammer+.08*partial(5.18)*hammer;
            envelope=std::min(1.0,age*220)*std::exp(-age*2.7);
        } else {
            sample=.54*partial(1)+(.28+color)*partial(2.71)*std::exp(-age*4.2)
                   +.18*partial(4.14)*std::exp(-age*9)+.09*partial(7.32)*std::exp(-age*22);
            envelope=std::min(1.0,age*350)*std::exp(-age*2.1);
        }
        return .085*velocity*sample*envelope*std::max(0.0,1-releaseAge*16);
    }
    switch (patch) {
        case 0:
            sample += 0.42 * std::sin(2 * phase) * std::exp(-4 * age);
            envelope *= 0.55 + 0.45 * std::exp(-2 * age);
            break;
        case 1:
            sample += 0.12 * std::sin(3 * phase);
            break;
        case 2: {
            if (role!=synth) {
                sample += .30*std::sin(3*phase)+.08*std::sin(5*phase);
                break;
            }
            constexpr double ratios[]{.5,1.5,1,2,3,4,5,6,8};
            constexpr double drawbars[]{.39,.15,.70,.38,.23,.12,.08,.06,.035};
            const double speed=variation%2==0 ? .92 : 4.8;
            const double rotary=.10*std::sin(tau*speed*age);
            sample=0;
            for (size_t i=0;i<std::size(ratios);++i) {
                if (ratios[i]*frequencies[pitch]>=sampleRate*.47) continue;
                const auto registration=variation==0 ? 1.0 : .48+.15*((variation+int(i)*3)%7);
                sample+=drawbars[i]*registration*std::sin(ratios[i]*(phase+rotary));
            }
            const auto click=.072*std::exp(-age*390)*std::sin(tau*1710*age);
            sample=.69*std::tanh(sample)+click;
            envelope=std::min(1.0,age*430)*(.92+.08*std::cos(tau*speed*age));
            break;
        }
        case 3:
            envelope = std::min(1.0, age * 30);
            sample += 0.35 * std::sin(phase * 1.005) + 0.17 * std::sin(2 * phase);
            break;
    }
    if (role==synth && patch>=4) {
        switch (patch) {
            case 4:
                sample=std::sin(phase+1.65*std::exp(-7*age)*std::sin(phase*2.71));
                envelope*=std::exp(-3*age);
                break;
            case 5:
                sample+=0.32*std::sin(2*phase)+0.19*std::sin(3*phase);
                envelope*=std::exp(-8*age);
                break;
            case 6:
                sample=std::tanh(2.1*(fundamental+0.35*std::sin(2*phase)));
                envelope=std::min(1.0,age*42);
                break;
            case 7:
                sample+=0.34*std::sin(3*phase)-0.24*std::sin(5*phase);
                envelope=std::min(1.0,age*73);
                break;
            case 8:
                sample=0.52*fundamental+0.31*std::sin(phase*1.008)+0.25*std::sin(2*phase);
                envelope=std::min(1.0,age*12);
                break;
            case 9:
                sample=std::sin(phase+0.62*std::exp(-3*age)*std::sin(phase*2));
                envelope*=0.64+0.36*std::exp(-2*age);
                break;
            case 10:
                sample=0.77*fundamental+0.38*std::sin(phase*0.5);
                break;
            case 11:
                sample=std::sin(phase+2.25*std::exp(-13*age)*std::sin(phase*3.39));
                envelope*=std::exp(-7*age);
                break;
        }
    }
    if (role==synth && patch>=12 && patch<firstPadPreset) {
        const int category=synthPresetCategory(patch);
        const int character=patch-extendedStart[size_t(category)];
        struct Character { double brightness, damping, velocityShape, width; };
        constexpr Character characters[]{
            {.40,1.2,1.0,0.4},{.24,2.8,0.8,0.2},{.67,1.3,1.1,0.35},{.32,1.0,0.9,0.75},
            {.47,3.2,0.7,0.82},{.57,2.3,1.3,0.65},{.21,4.4,0.65,0.33},
            {.71,1.8,1.4,0.17},{.84,4.7,1.2,0.5},{.38,.6,0.6,1.0}
        };
        const auto c=characters[character];
        const double bright=c.brightness*(0.72+0.28*velocity);
        const double decay=std::exp(-c.damping*age);
        const auto partial=[&](double ratio,double position) {
            const auto margin=std::clamp((sampleRate*.48-frequencies[pitch]*ratio)/(sampleRate*.07),0.0,1.0);
            return margin>0 ? std::sin(position*ratio)*margin : 0.0;
        };
        switch (category) {
            case piano:
                sample=.81*fundamental+.14*partial(1.001+.0014*c.width,phase);
                sample+=bright*(.53*partial(2.003,phase)*decay+.28*partial(3.015,phase)*std::exp(-5*age)
                        +.18*partial(5.042,phase)*std::exp(-12*age));
                envelope*=.32+.68*std::exp(-(1.4+c.damping)*age);
                break;
            case keys:
                sample=std::sin(phase+bright*2.8*decay*std::sin(phase*(2+character%3)));
                envelope*=0.48+0.52*decay;
                break;
            case strings: {
                const auto onset=1-std::exp(-age*(9+11*c.velocityShape));
                const auto vibrato=.45*(1-std::exp(-4*age))*std::sin(tau*(4.6+c.width)*age);
                const auto bow=phase+vibrato;
                sample=0;
                for (int harmonic=1;harmonic<=10;++harmonic) {
                    const double hz=harmonic*frequencies[pitch];
                    const double body=1+.85*std::exp(-std::pow((hz-580)/265,2));
                    const double slope=1+harmonic*(.22+.35*(1-bright));
                    sample+=body*partial(harmonic,bow)/slope;
                }
                const double ensemble=character==0 ? 0.0 : .13+.17*c.width;
                sample=.39*sample+ensemble*partial(1.005+.002*c.width,phase-vibrato);
                envelope=onset*(.91+.09*std::sin(tau*(4+c.width)*age));
                break;
            }
            case brass:
                {
                const auto bloom=bright*(.38+.62*(1-std::exp(-(11+9*velocity)*age)));
                sample=(.77+.14*bloom)*fundamental+bloom*(.50*partial(2,phase)+.33*partial(3,phase)
                    +.16*partial(4,phase)+.105*partial(5,phase));
                envelope=std::min(1.0,age*(21+45*c.velocityShape));
                }
                break;
            case guitar: {
                const double pickPosition=.10+.018*character;
                const double palmMute=character==2 || character==7 ? 2.25 : 1.0;
                sample=0;
                for (int harmonic=1;harmonic<=12;++harmonic) {
                    const double n=harmonic;
                    const double stiffness=1+.00018*n*n;
                    const double pluck=std::sin(3.141592653589793*pickPosition*n)/(n*pickPosition*3.141592653589793);
                    const double ring=std::exp(-age*palmMute*(1.5+c.damping+.44*n*n));
                    sample+=pluck*ring*partial(n*stiffness,phase);
                }
                const double pick=.11*velocity*std::exp(-age*(180+character*12));
                sample=.80*sample+pick*std::sin(tau*(1850+91*character)*age);
                if (character==9) sample=std::tanh(2.8*sample)*.68;
                envelope=std::min(1.0,age*780);
                break;
            }
            case bassPreset:
                sample=std::tanh((1+2*bright)*(fundamental+0.25*bright*std::sin(3*phase)))
                    +0.16*c.width*std::sin(2*phase)*decay;
                envelope*=0.71+0.29*decay;
                break;
            case woodwind:
                sample=0.78*fundamental+bright*0.33*std::sin(phase*(character<6 ? 2 : 3))
                    +0.032*std::sin(tau*1337*age+4.0*std::sin(tau*719*age))*std::exp(-6*age);
                envelope=std::min(1.0,age*(19+32*c.velocityShape))*(0.96+0.04*std::sin(tau*(4.5+c.width)*age));
                break;
            case synthLead:
                sample=0.72*fundamental+bright*(0.58*std::sin(phase*(2+character%2))
                    -0.22*std::sin(3*phase)+0.17*std::sin(4*phase));
                sample+=0.14*c.width*std::sin(phase*(1.003+0.004*c.width));
                envelope=std::min(1.0,age*(45+100*c.velocityShape))*(0.8+0.2*decay);
                break;
            case eightOhEight: {
                const double drop=(2.6+4*bright)*(1-std::exp(-(38+2*character)*age));
                sample=std::tanh((1+5*bright)*std::sin(phase+drop));
                envelope*=std::exp(-(0.35+c.damping)*age);
                break;
            }
        }
    }
    if (role==synth && patch>=firstPadPreset && patch<firstSequencePreset) {
        const int color=patch-firstPadPreset;
        const double motion=0.5+0.5*std::sin(tau*(0.12+0.05*color)*age);
        const double spread=0.0015*(color+2);
        const auto drift=.13*std::sin(tau*(.17+.026*color)*age);
        const auto overtone=2+color%3;
        const auto high=frequencies[pitch]*overtone<sampleRate*.45 ? std::sin(overtone*phase+drift) : 0.0;
        sample=.53*fundamental+(.17+.06*motion)*std::sin(phase*(1+spread)+drift)
            +(.23-.06*motion)*std::sin(phase*(1-spread)-drift)+(.04+.18*motion)*high;
        envelope=std::min(1.0,age*(3.4+0.5*color))*(0.75+0.25*motion);
    }
    if (role==synth && patch>=firstSequencePreset && patch<initPreset) {
        const int color=patch-firstSequencePreset;
        sample=std::sin(phase+(0.35+0.19*color)*std::exp(-8*age)*std::sin((2+color%3)*phase));
        envelope*=std::exp(-(2.0+0.7*color)*age);
    }
    if (role==synth && patch>=genreBassStart && patch<tapePresetStart) {
        const bool sub=patch>=genre808Start;
        const int style=patch-(sub ? genre808Start : genreBassStart);
        // Played/plucked, rounded, driven and detuned low-end articulations.
        constexpr int voices[]{
            0,2,0,2,1,1,0,1,0,2,3,2,1,2,0,0,0,1,3,3,
            2,1,2,3,3,3,3,3,1,0,0,0,2,0,3,0,0,0,1,3
        };
        const auto character=voices[style];
        const double touch=(.44+.56*velocity);
        const double brightness=.16+.032*((style*7)%17);
        const double harmonicSafe=frequencies[pitch]*4<sampleRate*.46 ? 1.0 : 0.0;
        if (sub) {
            const double speed=32+3*((style*5)%13);
            const double drop=(1.2+.17*((style*7)%19))*(1-std::exp(-speed*age));
            const double sustain=.48+.11*((style*9)%11);
            const double drive=1+.27*character+brightness;
            const double body=std::sin(phase+drop);
            sample=std::tanh(drive*body)/std::tanh(drive)+harmonicSafe*.11*brightness*std::sin(2*(phase+drop))*std::exp(-8*age);
            envelope=std::min(1.0,age*(125+style*4))*std::exp(-age/sustain);
        } else {
            const double snap=std::exp(-(7+((style*11)%17))*age);
            const double swell=(1-std::exp(-(7+style%7)*age));
            sample=.73*fundamental+harmonicSafe*brightness*touch*
                ((.36+.17*snap)*std::sin(2*phase)-(.1+.13*snap)*std::sin(3*phase));
            if (character==0) sample+=harmonicSafe*.17*touch*snap*std::sin(phase*4.03);
            if (character==1) sample=.87*sample+.12*std::sin(phase*(1-.001-.00024*style));
            if (character==2) sample+=harmonicSafe*.15*swell*std::sin(3*phase);
            if (character==3) sample=.68*sample+.20*std::sin(phase*(1+.0012+style*.00021));
            envelope=std::min(1.0,age*(69+style%13*8))*(.38+.62*std::exp(-(2+.13*style)*age));
        }
    }
    if (role==synth && forgeVoicing && ((patch>=57 && patch<=65) ||
                                      (patch>=genreBassStart && patch<tapePresetStart))) {
        const bool sub=patch>=genre808Start;
        const int style=patch>=genreBassStart ? patch-(sub ? genre808Start : genreBassStart) : patch-57;
        // Keep the root intact while assigning distinct attacks, overtones and decay contours.
        const double timeScale=(sub ? .70 : .85)+.075*((style*17)%13);
        const double articulation=age*timeScale;
        const double hit=std::exp(-articulation*(9+3*(style%6)));
        const double sustain=std::exp(-articulation*(.4+.5*((style*3)%7)));
        const auto overtone=[&](int harmonic,double offset=0.) {
            return frequencies[pitch]*harmonic<sampleRate*.46 ? std::sin(harmonic*phase+offset) : 0.;
        };
        const double accent=.09+.024*((style*7)%11+style/5);
        switch (style%5) {
            case 0: sample+=accent*hit*(overtone(2)+.7*overtone(5)); break;
            case 1: sample+=accent*sustain*(overtone(3)-.45*overtone(7)); break;
            case 2: sample+=accent*(.35+hit)*(overtone(4)+.65*overtone(6)); break;
            case 3: sample+=accent*(1-hit)*(.7*overtone(2)+overtone(6)); break;
            case 4: sample+=accent*(.25+.75*sustain)*(overtone(5)-.6*overtone(8)); break;
        }
        const double body=.48+.105*((style*7)%5);
        if (sub) {
            envelope=std::min(1.,age*(160+12*(style%4)))*
                (body*std::exp(-articulation*(1.+.55*(style/5)))+
                 (1-body)*std::exp(-articulation*(5.+2.1*(style%7))));
        } else {
            envelope*=body+(1-body)*std::exp(-articulation*(4.+1.3*(style%8)));
        }
    }
    if (role==synth && forgeVoicing) {
        const auto partial=[&](double harmonic) {
            return frequencies[pitch]*harmonic<sampleRate*.46 ? std::sin(phase*harmonic) : 0.;
        };
        switch (patch) {
            case 15: // Soft grand: slower hammer and a cleaner, longer sounding board.
                sample=.90*fundamental+.12*partial(2.003)*std::exp(-3*age);
                envelope=(1-std::exp(-95*age))*(.40+.60*std::exp(-1.6*age));
                break;
            case 18: // Muted upright: felt knocks followed by a short string decay.
                sample=.71*sample+.20*partial(4.07)*std::exp(-125*age);
                envelope*=std::exp(-5.8*age);
                break;
            case 19:
                sample=.81*fundamental+.13*partial(1.004)+.21*partial(2.03)*std::exp(-16*age)
                      -.14*partial(4.07)*std::exp(-31*age);
                envelope=(1-std::exp(-210*age))*(.12+.88*std::exp(-5.3*age));
                break;
            case 25: sample=.76*sample+.24*partial(2.006); envelope*=1-std::exp(-19*age); break;
            case 33: envelope*=.78+.22*std::sin(tau*8.2*age); break;
            case 44: sample=.73*sample+.23*partial(2.006); envelope*=1-std::exp(-13*age); break;
            case 45: sample+=.27*(partial(5)-.4*partial(8)); envelope*=.24+.76*std::exp(-8*age); break;
            case 69: envelope*=std::exp(-7.5*age); break;
            case 73: sample=std::clamp(sample*1.8,-.77,.77); break;
            case 75: envelope*=1-std::exp(-30*age); break;
            case 79: sample=.74*sample+.24*partial(3); envelope*=1-std::exp(-39*age); break;
            case 80: sample=.90*fundamental+.09*partial(2); envelope*=1-std::exp(-11*age); break;
            case 81: sample=.62*sample+.34*partial(3)+.14*partial(5)*std::exp(-3*age); break;
            case 87: sample=.60*sample+.32*partial(7)+.20*partial(11); break;
        }
    }
    if (role==synth && variation>0 && patch!=2) {
        const double blend=0.26+0.045*(variation%5);
        const double phaseMultiplier=1.002+0.004*(variation%4);
        const int harmonic=2+variation%5;
        sample=(1-blend)*sample+blend*(0.64*std::sin(phase*phaseMultiplier)
             +0.36*std::sin(phase*harmonic)*std::exp(-(2+variation%5)*age));
        envelope*=0.83+0.17*std::exp(-(1+variation%4)*age);
    }
    return 0.085 * velocity * envelope * std::max(0.0, 1.0 - releaseAge * 16) * sample;
}
namespace {
void writeInt(std::ostream& out, uint32_t value, int bytes, bool little) {
    for (int i = 0; i < bytes; ++i)
        out.put(char((value >> (8 * (little ? i : bytes - 1 - i))) & 255));
}
void vlq(std::ostream& out, unsigned value) {
    if (value >= 128) {
        unsigned shift = 7;
        while ((value >> shift) >= 128) shift += 7;
        for (; shift > 0; shift -= 7) out.put(char(128 | ((value >> shift) & 127)));
    }
    out.put(char(value & 127));
}
bool validPattern(const Settings& s, const Pattern& p) {
    return valid(s) && std::all_of(p.begin(), p.end(), [&](auto n){ return valid(s,n); });
}
}
bool exportMidi(const std::filesystem::path& path, const Settings& s, const Pattern& pattern) {
    if (!validPattern(s, pattern)) return false;
    auto output=pattern;
    limitDrumGridVoices(output);
    std::stable_sort(output.begin(),output.end(),[](auto a,auto b) {
        return a.startTick()<b.startTick();
    });
    std::array<Note*,128> sounding{};
    for (auto& note:output) {
        if (!rhythmic(note.role)) continue;
        const int pitch=gmDrumNote(note.pitch);
        const auto stop=[&](int previous) {
            if (auto* held=sounding[size_t(previous)]; held && held->endTick()>note.startTick())
                held->gateTicks=note.startTick()-held->startTick();
        };
        if (pitch==42) stop(46);
        stop(pitch);
        sounding[size_t(pitch)]=&note;
    }
    std::ofstream out(path, std::ios::binary);
    out.write("MThd", 4); writeInt(out, 6, 4, false);
    writeInt(out, 1, 2, false); writeInt(out, tracks + 1, 2, false); writeInt(out,ticksPerQuarter,2,false);
    for (int role = -1; role < tracks; ++role) {
        std::ostringstream track;
        if (role == -1) {
            track.write("\0\xff\x51\x03", 4);
            writeInt(track, 60000000 / s.tempo, 3, false);
        }
        std::vector<std::tuple<int, int, int, int>> events;
        for (const auto& n:output) if ((rhythmic(n.role) ? drums : n.role)==role) {
            const int channel=role==drums ? gmDrumChannel-1 : role;
            const int pitch=role==drums ? gmDrumNote(n.pitch) : n.pitch;
            if (pitch<0) continue;
            events.emplace_back(n.startTick(), n.velocity, pitch, channel);
            events.emplace_back(n.endTick(), 0, pitch, channel);
        }
        std::sort(events.begin(), events.end());
        int previous = 0;
        for (auto [tick, velocity, pitch, channel] : events) {
            vlq(track, tick - previous);
            track.put(char((velocity ? 0x90 : 0x80) | channel));
            track.put(char(pitch)); track.put(char(velocity));
            previous = tick;
        }
        vlq(track, s.bars*ticksPerBar - previous);
        track.write("\xff\x2f\0", 3);
        const auto bytes = track.str();
        out.write("MTrk", 4); writeInt(out, uint32_t(bytes.size()), 4, false);
        out.write(bytes.data(), bytes.size());
    }
    out.close();
    return bool(out);
}
Mix mixFor(const Settings& s) {
    Mix result{};
    for (int role = 0; role < tracks; ++role) {
        unsigned bit = 1u << role;
        if ((s.muted & bit) || (s.solo && !(s.solo & bit))) continue;
        double angle = (s.pan[role] + 100) * 0.007853981633974483;
        double gain = s.gain[role] / 100.0;
        result[role] = {gain * std::cos(angle), gain * std::sin(angle)};
    }
    return result;
}
void addBassSlides(const Settings& s,Pattern& notes) {
    const bool enabled=s.bass808 && (s.bassSlideMode==1 || (s.bassSlideMode==0 && s.genre==3));
    Note* previous=nullptr;
    unsigned accent=0;
    for (auto& note : notes) {
        if (note.role!=bass) continue;
        note.slideFrom=-1;
        if (enabled && previous && ((accent+s.seed)%3!=0)) {
            if (previous->pitch!=note.pitch) note.slideFrom=previous->pitch;
        }
        previous=&note;
        ++accent;
    }
}
void applyKick808Lock(Pattern& pattern,const Settings& settings,const std::vector<int>& kicks,int mode) {
    if (kicks.empty() || mode==0) return;
    Pattern bassNotes;
    for (auto note:pattern) if (note.role==bass) bassNotes.push_back(note);
    if (bassNotes.empty()) return;
    std::stable_sort(bassNotes.begin(),bassNotes.end(),[](auto a,auto b) { return a.startTick()<b.startTick(); });
    pattern.erase(std::remove_if(pattern.begin(),pattern.end(),[](auto note) { return note.role==bass; }),pattern.end());
    const int end=settings.bars*ticksPerBar;
    const auto append=[&](Note note,int start,int stop) {
        if (start>=stop) return;
        if (note.startTick()!=start) note.slideFrom=-1;
        note.step=start/ticksPerStep;
        note.tickOffset=start%ticksPerStep;
        note.gateTicks=stop-start;
        note.length=(note.gateTicks+ticksPerStep-1)/ticksPerStep;
        pattern.push_back(note);
    };
    if (mode==1) {
        auto voice=bassNotes.begin();
        for (auto kick=kicks.begin();kick!=kicks.end() && *kick<end;++kick) {
            while (std::next(voice)!=bassNotes.end() && std::next(voice)->startTick()<=*kick) ++voice;
            const int limit=std::next(kick)==kicks.end() ? end : std::min(end,*std::next(kick));
            append(*voice,*kick,std::min(limit,*kick+voice->durationTicks()));
        }
    } else if (mode==2) {
        for (const auto& note:bassNotes) {
            int start=note.startTick();
            const int stop=std::min(note.endTick(),end);
            for (const int kick:kicks) {
                const int slot=kick/ticksPerDrumStep*ticksPerDrumStep;
                if (slot>=stop) break;
                if (slot+ticksPerDrumStep<=start) continue;
                append(note,start,slot);
                start=std::max(start,slot+ticksPerDrumStep);
            }
            append(note,start,stop);
        }
    }
    std::stable_sort(pattern.begin(),pattern.end(),[](auto a,auto b) { return a.startTick()<b.startTick(); });
}

void fitBassToChords(Pattern& bassNotes,const Pattern& harmony) {
    for (auto& bassNote : bassNotes) {
        if (bassNote.role!=bass) continue;
        const Note* root=nullptr;
        for (const auto& chord : harmony) {
            if (chord.role!=chords || chord.startTick()>bassNote.startTick()) continue;
            if (!root || chord.startTick()>root->startTick() ||
                (chord.startTick()==root->startTick() && chord.pitch<root->pitch)) root=&chord;
        }
        if (!root) continue;
        const auto onset=root->startTick();
        for (const auto& chord:harmony)
            if (chord.role==chords && chord.startTick()<=bassNote.startTick() &&
                chord.startTick()>=onset-ticksPerStep/2 && chord.endTick()>onset && chord.pitch<root->pitch)
                root=&chord;
        const int difference=(root->pitch-bassNote.pitch+132)%12;
        bassNote.pitch=std::clamp(bassNote.pitch+(difference>6 ? difference-12 : difference),0,127);
    }
}
namespace {
std::vector<int> scaleRegister(const Settings& s,int low,int high) {
    std::vector<int> notes;
    for (int pitch=low;pitch<=high;++pitch) {
        const auto& active=scales[size_t(s.scale)];
        if (std::find(active.begin(),active.end(),(pitch-s.key+12)%12)!=active.end()) notes.push_back(pitch);
    }
    return notes;
}
int activeChordRoot(const Pattern& harmony,int tick,int fallback) {
    const Note* root=nullptr;
    for (const auto& note:harmony) {
        if (note.role!=chords || note.startTick()>tick) continue;
        if (!root || note.startTick()>root->startTick() ||
            (note.startTick()==root->startTick() && note.pitch<root->pitch)) root=&note;
    }
    return root ? (root->chordRoot>=0 ? root->chordRoot : root->pitch%12) : fallback;
}
void addSingleVoice(Pattern& notes,int role,int tick,int end,int pitch,int velocity) {
    if (end<=tick) return;
    if (!notes.empty() && notes.back().endTick()>tick)
        notes.back().gateTicks=std::max(1,tick-notes.back().startTick());
    notes.push_back({tick/ticksPerStep,1,pitch,velocity,role,tick%ticksPerStep,end-tick});
}
}

Pattern generateTopLine(const Settings& s,const Pattern& harmony) {
    Pattern result;
    if (!valid(s)) return result;
    const auto pitches=scaleRegister(s,64,88);
    if (pitches.empty()) return result;
    using Motif=std::array<int,8>;
    constexpr Motif motifs[][2]{
        {{0,3,6,8,11,13,-1,-1},{0,2,5,8,11,-1,-1,-1}},
        {{0,3,8,11,-1,-1,-1,-1},{0,4,8,-1,-1,-1,-1,-1}}, // bells
        {{0,3,6,8,10,13,-1,-1},{0,2,5,7,10,12,-1,-1}}, // vocal phrasing
        {{0,4,7,10,-1,-1,-1,-1},{0,3,7,10,-1,-1,-1,-1}}, // chopped sample phrasing
        {{0,3,6,8,11,14,-1,-1},{0,3,6,8,11,-1,-1,-1}} // tresillo
    };
    const bool dark=s.genre==1 || s.genre==3;
    const bool soul=s.genre==4 || s.genre==5;
    const bool boom=s.genre==2 || s.genre==28;
    const bool bounce=s.genre==8 || s.genre==11 || s.genre==13 || s.genre==14;
    const int profile=dark ? 1 : soul ? 2 : boom ? 3 : bounce ? 4 : 0;
    const int take=int(s.seed%4);
    int voice=int(pitches.size()/2),resolve=0;
    const int humanTicks=int(std::lround(10*s.tempo*ticksPerQuarter/60000.0));
    for (int bar=0;bar<s.bars;++bar) {
        const auto& motif=motifs[profile][bar%2];
        const int count=int(std::find(motif.begin(),motif.end(),-1)-motif.begin());
        auto phrasing=motif;
        if (bar%4>=2 && count>3 && take%2==0) --phrasing[size_t(count-1)];
        for (int i=0;i<count;++i) {
            const int step=phrasing[size_t(i)];
            const int barStart=bar*ticksPerBar;
            const int gridTick=barStart+step*ticksPerStep;
            const int root=activeChordRoot(harmony,gridTick,s.key);
            std::array<bool,12> chordTones{};
            chordTones[size_t(root)]=true;
            for (const auto& note:harmony)
                if (note.role==chords && note.startTick()<=gridTick && note.endTick()>gridTick)
                    chordTones[size_t(note.pitch%12)]=true;
            const int delta=(i+bar+take)%4<2 ? 1 : -1;
            const int previous=voice;
            const int desiredStep=std::clamp(voice+delta,0,int(pitches.size())-1);
            const bool anchor=i==0 && bar%2==0;
            const bool cadence=bar%4==3 && i==count-1;
            const int contour=(i*3+bar*7+take)%20;
            if (resolve && !cadence) {
                voice=std::clamp(voice+resolve,0,int(pitches.size())-1);
                resolve=0;
            } else if (anchor || cadence || (contour<5 && (step%4==0 || i>1))) {
                int bestCost=1000;
                voice=desiredStep;
                const int proposed=pitches[size_t(previous)] + delta*(5+take%3);
                for (size_t p=0;p<pitches.size();++p) {
                    const auto pc=size_t(pitches[p]%12);
                    const int distance=std::abs(pitches[p]-pitches[size_t(previous)]);
                    const int chordDegree=(int(pc)-root+12)%12;
                    if ((cadence && chordDegree!=0) ||
                        (!cadence && !chordTones[pc]) ||
                        (anchor && chordDegree!=0 && chordDegree!=3 && chordDegree!=4 && chordDegree!=7) ||
                        (!anchor && !cadence && (distance<3 || distance>7))) continue;
                    const int cost=std::abs(pitches[p]-proposed)+std::abs(pitches[p]-76)/3;
                    if (cost<bestCost) { bestCost=cost; voice=int(p); }
                }
            } else if (contour<18) voice=desiredStep;
            const int leap=pitches[size_t(voice)]-pitches[size_t(previous)];
            if (std::abs(leap)>=4) resolve=leap>0 ? -1 : 1;
            const int displacement=i==0 ? 0 : (boom && step%2 ? humanTicks : ((bar+i+take)%3-1)*humanTicks);
            const int start=gridTick+displacement;
            const int next=i+1<count ? phrasing[size_t(i+1)] : (bar%2 ? 14 : 15);
            const int gap=std::max(1,next-step)*ticksPerStep;
            const int gate=std::min(gap*3/4,i==count-1 ? ticksPerQuarter : (dark ? 3 : 2)*ticksPerStep);
            const int shape=82+(step%4==0 ? 9 : 0)+std::clamp(leap,-7,7);
            if (soul && s.density>=65 && i==2 && !result.empty() &&
                start-result.back().endTick()>=ticksPerDrumStep+1) {
                addSingleVoice(result,melody,start-ticksPerDrumStep,start-3,
                    pitches[size_t(std::max(0,voice-1))],67);
            }
            addSingleVoice(result,melody,start,start+gate,pitches[size_t(voice)],
                std::clamp(shape*s.velocity/100,1,127));
        }
    }
    return result;
}

Pattern generateRootBass(const Settings& s,const Pattern& harmony,const std::vector<int>& kicks) {
    Pattern result;
    if (!valid(s)) return result;
    const auto pitches=scaleRegister(s,28,48);
    if (pitches.empty()) return result;
    enum Feel { sustained,trap,boom,soul,house,rolling,funk,pump,tresillo };
    const auto feel=[&] {
        switch (s.genre) {
            case 1: case 3: return trap;
            case 2: case 28: return boom;
            case 4: case 5: return soul;
            case 19: case 20: case 21: case 22: return house;
            case 23: case 24: return rolling;
            case 31: case 32: return funk;
            case 17: case 18: case 33: case 34: case 35: return pump;
            case 8: case 9: case 11: case 13: return tresillo;
            default: return sustained;
        }
    }();
    const auto lowerRoot=[](int root) { return root<4 ? 36+root : 24+root; };
    const int density=std::clamp(s.bassRhythmDensity,0,2);
    for (int bar=0;bar<s.bars;++bar) {
        const int start=bar*ticksPerBar,end=start+ticksPerBar;
        const int root=activeChordRoot(harmony,start,s.key);
        std::vector<int> attacks;
        const auto hit=[&](int step,int delay=0) { attacks.push_back(start+step*ticksPerStep+delay); };
        switch (feel) {
            case house: for (const int step:{2,6,10,14}) hit(step); break;
            case pump: case boom:
                for (int step=0;step<16;step+=density==0 ? 4 : 2)
                    hit(step,feel==boom && step%4==2 ? 20 : 0);
                break;
            case rolling: case funk:
                for (int step=0;step<16;++step)
                    if (step%(density==0 ? 4 : density==1 ? 2 : 1)==0)
                        hit(step);
                break;
            case tresillo:
                hit(0); hit(6); hit(12);
                if (density==2) { hit(3); hit(10); }
                break;
            case trap:
                hit(0);
                for (const int kick:kicks) if (kick>start && kick<end) attacks.push_back(kick);
                if (attacks.size()==1 && density>0) { hit(s.genre==3 ? 10 : 7); hit(14); }
                if (density==2) hit(11);
                break;
            default:
                hit(0); if (density>0) hit(8);
                if (density==2) hit(14);
                break;
        }
        if (feel==pump && !kicks.empty())
            for (const int kick:kicks) if (kick>start && kick<end) attacks.push_back(kick);
        // A half-bar chord change receives a new root on its own strong beat.
        if (feel!=house) for (const auto& chord:harmony)
            if (chord.role==chords && chord.startTick()>start && chord.startTick()<end &&
                chord.startTick()%ticksPerQuarter==0) attacks.push_back(chord.startTick());
        const int glideTick=feel!=house && s.bassRuleGlide && bar%2==1
            ? end-(s.genre==3 ? 2*ticksPerStep : ticksPerStep) : -1;
        if (glideTick>=0) attacks.push_back(glideTick);
        std::sort(attacks.begin(),attacks.end());
        attacks.erase(std::unique(attacks.begin(),attacks.end()),attacks.end());
        for (size_t i=0;i<attacks.size();++i) {
            const int tick=attacks[i], next=i+1<attacks.size() ? attacks[i+1] : end;
            const int activeRoot=activeChordRoot(harmony,tick,root);
            const bool chordAttack=std::any_of(harmony.begin(),harmony.end(),[tick](const auto& chord) {
                return chord.role==chords && chord.startTick()==tick;
            });
            int pitch=lowerRoot(activeRoot);
            const bool glide=tick==glideTick && !chordAttack;
            const bool ghost=feel==funk && density>0 && (tick-start)/ticksPerStep%4==3;
            if (glide) {
                const int shift=feel==trap && density==2 && pitch+19<=48 ? 19 : 12;
                if (pitch+shift<=60) pitch+=shift;
                else if (pitch-12>=28) pitch-=12;
            } else if (i>0 && !chordAttack && feel!=house && !ghost) {
                const auto variant=(s.seed+unsigned(bar)+unsigned(i))%3;
                const bool finalBeat=tick>=end-ticksPerQuarter;
                if ((feel==rolling || feel==funk || variant==0) && pitch+12<=48 && i%2==1) pitch+=12;
                else if (feel==funk && density==2 && pitch+10<=48 &&
                         std::binary_search(pitches.begin(),pitches.end(),pitch+10)) pitch+=10;
                else if ((feel==boom || variant==1) && pitch+7<=48 &&
                    std::binary_search(pitches.begin(),pitches.end(),pitch+7)) pitch+=7;
                else if (finalBeat && density>0) {
                    const int target=lowerRoot(activeChordRoot(harmony,end,s.key));
                    const auto candidate=std::lower_bound(pitches.begin(),pitches.end(),target);
                    if ((feel==boom || feel==soul) && density==2 && target>28)
                        pitch=target-1; // Written chromatic approach in these two genre profiles.
                    else if (candidate!=pitches.begin()) pitch=*std::prev(candidate);
                    else if (candidate!=pitches.end()) pitch=*candidate;
                }
            }
            const int maxGate=ghost || glide ? ticksPerDrumStep : feel==house || feel==funk || feel==rolling
                ? ticksPerStep : feel==trap || feel==soul ? ticksPerQuarter*2 : ticksPerQuarter/2;
            const int hold=std::max(1,std::min(next-tick-4,maxGate));
            const int velocity=feel==trap ? 118+int((i+bar)%5)*2
                : ghost ? 49+int(i%7) : i==0 ? 107 : 91;
            const int previous=result.empty() ? pitch : result.back().pitch;
            addSingleVoice(result,bass,tick,tick+hold,pitch,velocity);
            if (glide && previous!=pitch) result.back().slideFrom=previous;
        }
    }
    return result;
}

int expandArpPool(std::array<int,128>& notes,int count,int octaves,bool playedOrder) {
    std::array<int,128> base{};
    std::array<bool,128> added{};
    for (int i=0;i<count;++i) {
        int pitch=notes[size_t(i)];
        while (pitch<55) pitch+=12;
        while (pitch>84) pitch-=12;
        base[size_t(i)]=pitch;
    }
    int size=0;
    for (int octave=0;octave<std::clamp(octaves,1,4);++octave)
        for (int i=0;i<count;++i) {
            const int pitch=base[size_t(i)]+12*octave;
            if (pitch>127 || added[size_t(pitch)]) continue;
            added[size_t(pitch)]=true;
            notes[size_t(size++)]=pitch;
        }
    if (!playedOrder) std::sort(notes.begin(),notes.begin()+size);
    return size;
}

int arpVoiceIndex(ArpDirection direction,int count,int index,int previous,unsigned choice) {
    int position=index%count;
    if (direction==ArpDirection::down) return count-1-position;
    if (direction==ArpDirection::bounce && count>1) {
        position=index%(2*count-2);
        return position>=count ? 2*count-2-position : position;
    }
    if (direction==ArpDirection::bounceInclusive) {
        position=index%(2*count);
        return position>=count ? 2*count-1-position : position;
    }
    if (direction==ArpDirection::converge)
        return position%2 ? count-1-position/2 : position/2;
    if (direction==ArpDirection::pedal)
        return count>1 && index%2 ? 1+(index/2)%(count-1) : 0;
    if (direction==ArpDirection::insideOut || direction==ArpDirection::diverge) {
        const int middle=(count-1)/2;
        return middle+(position%2 ? (position+1)/2 : -position/2);
    }
    if (direction==ArpDirection::random && count>1) {
        position=int(choice%unsigned(count-(previous>=0)));
        if (previous>=0 && position>=previous) ++position;
    }
    return position;
}

Pattern makeArpeggio(const Settings& settings,const Pattern& progression,ArpDirection direction,int spacingTicks,int startTone,bool varyPhrase,ArpRhythm rhythm) {
    if (!valid(settings) || spacingTicks<1) return {};
    Pattern result;
    int octaveCount=settings.arpOctaves;
    int gateValue=settings.arpGate;
    bool harp=false;
    const bool dark=settings.genre==1 || settings.genre==3;
    if (settings.arpGenreProfile) {
        if (dark) { direction=ArpDirection::down; spacingTicks=settings.genre==3 ? 120 : 240; gateValue=45; }
        else if (settings.genre>=19 && settings.genre<=24) {
            direction=ArpDirection::bounce; octaveCount=2+int(settings.seed%2); spacingTicks=120; gateValue=80;
        } else if (settings.genre==4 || settings.genre==5 || settings.genre==28) {
            harp=true; direction=ArpDirection::up; spacingTicks=60; gateValue=55;
        } else if (settings.genre==17 || settings.genre==18) {
            direction=settings.seed%2 ? ArpDirection::down : ArpDirection::pedal; spacingTicks=120; gateValue=45;
        }
    }
    const int total=settings.bars*stepsPerBar*ticksPerStep;
    std::vector<int> tones;
    int index=std::max(0,startTone);
    constexpr unsigned variationRests[]{0x24,0x88,0x40,0x12,0x10,0x42,0x28,0xa0};
    const auto restPattern=variationRests[settings.seed%8];
    std::mt19937 random(settings.seed);
    int previous=-1;
    for (int tick=0, slot=0;tick<total;tick+=spacingTicks,++slot) {
        std::vector<int> next;
        for (const auto& note:progression)
            if (note.role==chords && note.startTick()<=tick && tick<note.endTick() &&
                std::find(next.begin(),next.end(),note.pitch)==next.end())
                next.push_back(note.pitch);
        std::array<int,128> pool{};
        std::copy(next.begin(),next.end(),pool.begin());
        const int poolSize=expandArpPool(pool,int(next.size()),octaveCount,direction==ArpDirection::orderPlayed);
        next.assign(pool.begin(),pool.begin()+poolSize);
        if (next!=tones) {
            tones=std::move(next);
            index=std::max(0,startTone);
            previous=-1;
        }
        if (tones.empty()) continue;
        const int count=int(tones.size());
        const int position=arpVoiceIndex(direction,count,index,previous,random());
        // The note order and rhythm are independent. Rests do not consume a
        // chord tone, and a ratchet repeats the current tone in its grid cell.
        if (harp && index>=count) continue;
        const unsigned restMask=(rhythm==ArpRhythm::syncopated || (settings.arpGenreProfile && dark)) ? 0x44u : 0u;
        const unsigned extraRests=varyPhrase ? restPattern : 0u;
        if ((restMask | extraRests) & (1u<<unsigned(slot%8))) continue;
        const int swing=spacingTicks*(std::clamp(settings.arpSwingPercent,50,65)-50)/50;
        const int attack=tick+(slot%2 ? swing : 0);
        if (attack>=total) break;
        const int cell=std::min(total,tick+spacingTicks+(slot%2==0 ? swing : 0))-attack;
        const int emphasis=slot%4==0 || tick%ticksPerQuarter==0 ? 110 : 73+slot%5*3;
        const auto velocity=std::clamp(emphasis*settings.velocity/100,1,127);
        const int repeats=(rhythm==ArpRhythm::stutter || (settings.arpGenreProfile && dark)) &&
            slot%8==7 && cell>=12 ? (settings.arpGenreProfile && dark ? 3 : 2) : 1;
        for (int hit=0;hit<repeats;++hit) {
            const int interval=cell/repeats;
            const int start=attack+hit*interval;
            int gate=std::max(1,std::min(interval,interval*std::clamp(gateValue,10,120)/100));
            if (harp && index==count-1) {
                for (const auto& note:progression)
                    if (note.role==chords && note.startTick()<=start && start<note.endTick())
                        gate=std::max(gate,std::min(total,note.endTick())-start);
            }
            addSingleVoice(result,melody,start,start+gate,tones[size_t(position)],
                hit==0 ? velocity : std::max(1,velocity*4/5));
        }
        previous=position;
        ++index;
    }
    return result;
}

namespace {
double matchBuiltInVoice(int role,int preset,int pitch,double target) {
    constexpr double rate=12000.;
    constexpr int frames=2400;
    double power=0,peak=0;
    for (int i=0;i<frames;++i) {
        const double sample=voice(role,pitch,i/rate,0,1,0,preset,0,nullptr,rate,-1,false);
        power+=sample*sample;
        peak=std::max(peak,std::abs(sample));
    }
    if (peak<.001 || power==0.) return 1.;
    return std::min(.22/peak,std::clamp(target/std::sqrt(power/frames),.4,2.5));
}
}

double midiPreviewTrim(int preset) {
    static const auto trim=[] {
        std::array<double,4> gain{};
        for (size_t i=0;i<gain.size();++i) gain[i]=matchBuiltInVoice(melody,int(i),60,.062);
        return gain;
    }();
    return trim[size_t(std::clamp(preset,0,int(trim.size())-1))];
}

double bassPresetTrim(int preset) {
    static const auto trim=[] {
        std::array<double,tapePresetStart> gain{};
        gain.fill(1.);
        for (const int index : {60,61,66,68}) gain[size_t(index)]=matchBuiltInVoice(synth,index,36,.058);
        for (int index=genreBassStart;index<tapePresetStart;++index)
            gain[size_t(index)]=matchBuiltInVoice(synth,index,36,.058);
        return gain;
    }();
    return preset>=0 && preset<int(trim.size()) ? trim[size_t(preset)] : 1.;
}

double renderVoice(const Settings& s,int role,int pitch,double age,double release,double velocity,double rate,int slideFrom,double phaseAge,const SynthPatch* perNotePatch) {
    const auto& patch=s.promptPatch;
    if (role==synth && patch.active()) {
        const auto first=voice(role,pitch,age,release,velocity,s.genre,patch.first,patch.variation,nullptr,rate,phaseAge);
        if (patch.second<0) return first;
        const auto second=voice(role,pitch,age,release,velocity,s.genre,patch.second,patch.variation,nullptr,rate,phaseAge);
        return first+(second-first)*(patch.blend*0.01);
    }
    if (role==bass && (s.bassVoicing>=0 || s.bassVoicing==automaticGenreBass || s.bass808)) {
        double phaseAge=age;
        const bool glide=s.bass808 && slideFrom>=0 &&
            (s.bassSlideMode==1 || (s.bassSlideMode==0 && s.genre==3));
        if (glide) {
            const double duration=s.bassSlideMs*.001;
            const double position=std::min(age/duration,1.0);
            const double integrated=position-position*position*position*(1-.5*position);
            phaseAge+=duration*integrated*(std::exp2((slideFrom-pitch)/12.0)-1.0);
        }
        if (s.bassTune!=0) phaseAge*=std::exp2(s.bassTune/1200.0);
        const int preset=bassPresetFor(s);
        auto value=voice(synth,pitch,age,release,velocity,s.genre,preset,0,nullptr,rate,phaseAge,false)*bassPresetTrim(preset);
        if (s.bassDecay!=100) value*=std::exp(-age*(100-s.bassDecay)*.12);
        if (s.bassDrive>0) value=std::tanh(value*(1.0+s.bassDrive*.05));
        return value*(s.bassLevel/100.0);
    }
    const auto& designer=perNotePatch ? *perNotePatch : s.synthPatch;
    if (role==synth && designer.enabled && (designer.category.active() || designer.resonator.enabled))
        return designer.render(440.*std::exp2((pitch-69)/12.),age,release,velocity,rate,phaseAge,s.tempo);
    const int preset=role==synth ? s.synthSound : role==drums ? s.drumSound : s.sound;
    const bool previewInstrument=role==chords || role==melody || role==counter;
    const double gain=previewInstrument ? midiPreviewTrim(preset>=0 ? preset : genreSound(s.genre)) : 1.;
    return gain*voice(role,pitch,age,release,velocity,s.genre,preset,s.synthVariation,
                      perNotePatch ? perNotePatch : &s.synthPatch,rate,phaseAge);
}

double renderVoiceTail(const Settings& s,int role,double fallback) {
    if (role==synth) {
        const auto tail=[&](int patch) {
            return patch>=tapePresetStart && patch<drillPresetStart
                ? 2*tapePresets[patch-tapePresetStart].delay+tapeRelease : fallback;
        };
        if (s.promptPatch.active()) return std::max(tail(s.promptPatch.first),tail(s.promptPatch.second));
        if (!s.synthPatch.enabled) return tail(s.synthSound);
    }
    if (!rhythmic(role) && s.synthPatch.enabled) return s.synthPatch.tail();
    return fallback;
}

double drumNoteDuration(const Settings& s,const Note& note,const Sample* pad,double held) {
    const double duration=pad ? pad->mono.size()/pad->rate : held+renderVoiceTail(s,note.role,0.21);
    const auto lane=hatLane(note);
    if (lane<0) return duration;
    const auto& shape=s.hatSounds[size_t(lane)];
    const int semitones=note.drumTune+(note.hatMidiPitch<0 ? 0 : note.hatMidiPitch-hatRootMidiPitch);
    const double pitchRatio=semitones ? std::exp2(semitones/12.0) : 1.0;
    return duration/(shape.ratio()*pitchRatio)+shape.tail(s.tempo);
}

double renderDrumNote(const Settings& s,const Note& note,const Sample* pad,double age,double held,double rate) {
    const int lane=hatLane(note);
    const auto* shape=lane<0 ? nullptr : &s.hatSounds[size_t(lane)];
    const int semitones=note.drumTune+(note.hatMidiPitch<0 ? 0 : note.hatMidiPitch-hatRootMidiPitch);
    const double pitchRatio=semitones ? std::exp2(semitones/12.0) : 1.0;
    const double ratio=shape ? shape->ratio()*pitchRatio : 1.0;
    const auto sampleAt=[&](double time) {
        if (time<0) return 0.0;
        const double velocity=note.velocity/127.0;
        return pad ? 0.25*pad->at(time)*velocity
             : renderVoice(s,note.role,note.pitch,time,std::max(0.0,time-held),velocity,rate/ratio,note.slideFrom);
    };
    if (!shape) return sampleAt(age);
    double value=sampleAt(age*ratio);
    if (shape->reverb) {
        const double early=0.36*sampleAt((age-0.027)*ratio)+0.29*sampleAt((age-0.051)*ratio)
                          +0.22*sampleAt((age-0.083)*ratio)+0.16*sampleAt((age-0.119)*ratio)
                          +0.10*sampleAt((age-0.173)*ratio);
        value += early*shape->reverb*0.006;
    }
    if (shape->delay) {
        const double step=60.0/s.tempo*0.24;
        for(int repeat=1;repeat<=3;++repeat)
            value+=sampleAt((age-step*repeat)*ratio)*shape->delay*0.005/repeat;
    }
    return value*shape->level*0.01;
}

bool exportWave(const std::filesystem::path& path, const Settings& s, const Pattern& pattern, const Kit* kit,float masterGain,const Sample* hatOneShot) {
    if (!validPattern(s, pattern)) return false;
    constexpr int rate = 44100;
    const bool drumOnly=s.mask==roleBit(drums);
    DrumVoiceBank voiceBank;
    if (drumOnly) voiceBank.prepare(rate);
    const auto padIndex=[](int pitch) {
        if (pitch==47) pitch=50;
        const auto pad=std::find(Kit::notes.begin(),Kit::notes.end(),pitch);
        return pad==Kit::notes.end() ? (pitch==51 ? 5 : 3) : int(pad-Kit::notes.begin());
    };
    const auto sourceFor=[&](const Note& note) -> const Sample* {
        if (hatOneShot && hatLane(note)>=0) return hatOneShot;
        if (!kit || !rhythmic(note.role) || (note.role==drums && s.drumSound!=0)) return nullptr;
        return kit->forNote(note.pitch);
    };
    const double step = rate * 15.0 / s.tempo;
    const auto tail=std::max(renderVoiceTail(s,synth,0.25),renderVoiceTail(s,melody,0.25));
    int frames = int(step * s.bars * 16) + int(rate * std::max(0.25,tail));
    if (s.synthRack.wet[SynthRackSettings::delay] || s.synthRack.wet[SynthRackSettings::reverb]) frames+=2*rate;
    for (const auto& n : pattern) {
        if (!rhythmic(n.role)) continue;
        const auto* pad=sourceFor(n);
        const double held=n.durationTicks()*step/(ticksPerStep*rate);
        double duration=drumNoteDuration(s,n,pad,held);
        if (drumOnly) {
            const auto hit=DrumVoiceBank::fromPattern(s,n,padIndex(n.pitch),0,pad);
            duration=pad ? pad->mono.size()/(pad->rate*std::exp2(hit.tune/12.0)) : 1.5;
        }
        frames=std::max(frames,int(n.startTick()*step/ticksPerStep+duration*rate)+1);
    }
    const auto mix=mixFor(s);
    const bool rackEnabled=s.synthRack.enabled();
    SynthRack synthRack;
    if (rackEnabled) {
        synthRack.prepare(rate);
        synthRack.configure(s.synthRack);
        synthRack.setEighthDelay(s.synthPatch.enabled && s.synthPatch.category.kind==CategorySynth::lead,s.tempo);
    }
    std::array<MixerRack,masterChannel+1> inserts;
    for (int channel=0;channel<=masterChannel;++channel) {
        const auto& config=s.channelFx[channel];
        if (std::any_of(config.inserts.begin(),config.inserts.end(),[](int id) { return id>0; })) {
            inserts[channel].prepare(rate);
            inserts[channel].configure(config);
        }
    }
    struct RenderNote {
        Note note;
        int start,end,channel;
        double held;
        const Sample* sample;
    };
    std::vector<RenderNote> ordered;
    ordered.reserve(pattern.size());
    for (auto note : pattern) {
        int channel=note.role;
        if (note.role==drums) {
            const auto pad=std::find(Kit::notes.begin(),Kit::notes.end(),note.pitch);
            if (pad!=Kit::notes.end()) {
                const auto route=s.drumOutput[size_t(pad-Kit::notes.begin())];
                if (route>0 && route<=padChannels) channel=tracks+route-1;
            }
        }
        const auto* sample=sourceFor(note);
        const int start=int(note.startTick()*step/ticksPerStep);
        const double held=note.durationTicks()*step/(ticksPerStep*rate);
        const double duration=rhythmic(note.role) ? drumNoteDuration(s,note,sample,held)
            : held+renderVoiceTail(s,note.role,0.21);
        ordered.push_back({note,start,start+int(duration*rate)+1,channel,held,sample});
    }
    std::stable_sort(ordered.begin(),ordered.end(),[](const auto& a,const auto& b) { return a.start<b.start; });
    if (std::any_of(s.channelFx.begin(),s.channelFx.end(),[](const auto& channel) {
        return std::find_if(channel.inserts.begin(),channel.inserts.end(),[](int id) {
            return id==SynthRackSettings::delay+1 || id==SynthRackSettings::reverb+1;
        })!=channel.inserts.end();
    })) frames+=rate*2;
    std::ofstream out(path, std::ios::binary);
    out.write("RIFF",4); writeInt(out, 36 + frames * 4, 4, true); out.write("WAVEfmt ",8);
    writeInt(out,16,4,true); writeInt(out,1,2,true); writeInt(out,2,2,true);
    writeInt(out,rate,4,true); writeInt(out,rate*4,4,true);
    writeInt(out,4,2,true); writeInt(out,16,2,true);
    out.write("data",4); writeInt(out,frames*4,4,true);
    ChannelEffects synthEffects;
    std::array<ChannelEffects,padChannels+1> drumEffects;
    synthEffects.configure(s.effects,s.drive,s.tone,rate);
    for (auto& effect : drumEffects) effect.configure(s.drumEffects,s.drumDrive,s.drumTone,rate);
    std::array<MixerRack::Stereo,padChannels> padBalances{};
    for (int pad=0;pad<padChannels;++pad) padBalances[pad]=padOutputBalance(s,pad);
    const auto groupMix=groupBalance(s);
    std::vector<const RenderNote*> sounding;
    sounding.reserve(ordered.size());
    size_t next=0;
    for (int frame=0;frame<frames;++frame) {
        while (next<ordered.size() && ordered[next].start<=frame) {
            const auto& event=ordered[next++];
            if (drumOnly && rhythmic(event.note.role))
                voiceBank.trigger(DrumVoiceBank::fromPattern(s,event.note,padIndex(event.note.pitch),event.channel,event.sample));
            else sounding.push_back(&event);
        }
        std::array<MixerRack::Stereo,groupChannel> channels{};
        if (drumOnly) voiceBank.render([&](int channel,double l,double r) {
            channels[size_t(channel)][0]+=l*mix[drums][0]*std::sqrt(2.);
            channels[size_t(channel)][1]+=r*mix[drums][1]*std::sqrt(2.);
        });
        for (auto it=sounding.begin();it!=sounding.end();) {
            const auto& event=**it;
            if (event.end<=frame) {
                *it=sounding.back();
                sounding.pop_back();
                continue;
            }
            const auto& note=event.note;
            const double age=double(frame-event.start)/rate;
            if (note.role==synth && s.synthPatch.enabled && s.synthPatch.category.active()) {
                const double hz=440.*std::exp2((note.pitch-69)/12.);
                for (int side=0;side<2;++side)
                    channels[event.channel][size_t(side)]+=s.synthPatch.renderCategory(hz,age,
                        std::max(0.,age-event.held),note.velocity/127.,rate,-1,side*2-1)*mix[synth][size_t(side)];
                ++it;
                continue;
            }
            const double sample=rhythmic(note.role) ? renderDrumNote(s,note,event.sample,age,event.held,rate)
                : renderVoice(s,note.role,note.pitch,age,std::max(0.0,age-event.held),note.velocity/127.0,rate,note.slideFrom);
            for (size_t c=0;c<2;++c) channels[event.channel][c]+=sample*mix[note.role][c];
            ++it;
        }
        channels[synth]=synthRack.process(synthEffects.process(channels[synth]));
        channels[drums]=drumEffects[0].process(channels[drums]);
        for (int pad=0;pad<padChannels;++pad) {
            auto& signal=channels[tracks+pad];
            signal=drumEffects[pad+1].process(signal);
            for (size_t c=0;c<2;++c) signal[c]*=padBalances[pad][c];
        }
        MixerRack::Stereo master{},group{};
        for (int channel=0;channel<groupChannel;++channel) {
            const auto signal=inserts[channel].process(channels[channel]);
            auto& output=s.channelFx[channel].group ? group : master;
            for (size_t c=0;c<2;++c) output[c]+=signal[c];
        }
        group=inserts[groupChannel].process(group);
        for (size_t c=0;c<2;++c) master[c]+=group[c]*groupMix[c];
        master=inserts[masterChannel].process(master);
        for (auto sample : master)
            writeInt(out,uint16_t(int((drumOnly ? DrumVoiceBank::limit(sample*masterGain)
                : std::clamp(sample*masterGain,-1.0,1.0))*32767)),2,true);
    }
    out.close();
    return bool(out);
}
}

#pragma once
#include "SynthPatch.h"
#include "MixerRack.h"
#include "Sampler.h"
#include <array>
#include <cstdint>
#include <filesystem>
#include <vector>

namespace bgp {
constexpr int tracks = 7;
constexpr int padChannels=16;
constexpr int groupChannel=tracks+padChannels;
constexpr int masterChannel=groupChannel+1;
constexpr int stepsPerBar = 16;
constexpr int ticksPerQuarter = 480;
constexpr int ticksPerStep = ticksPerQuarter / 4;
constexpr int ticksPerBar = ticksPerStep * stepsPerBar;
constexpr int ticksPerTriplet = ticksPerQuarter / 3;
enum Role { chords, melody, counter, bass, drums, percussion, synth };
constexpr unsigned roleBit(int role) { return 1u << role; }
constexpr unsigned midiRoles = roleBit(chords)|roleBit(melody)|roleBit(counter)|roleBit(bass);
constexpr unsigned allRoles = (1u << tracks)-1;
constexpr bool rhythmic(int role) { return role == drums || role == percussion; }
struct Note {
    int step, length, pitch, velocity, role;
    int tickOffset=0, gateTicks=0;
    int startTick() const { return step*ticksPerStep+tickOffset; }
    int durationTicks() const { return gateTicks>0 ? gateTicks : length*ticksPerStep; }
    int endTick() const { return startTick()+durationTicks(); }
};
struct PromptPatch {
    int first=-1,second=-1,blend=30,variation=0;
    bool active() const { return first>=0; }
};
struct Settings {
    bool keyLocked=false;
    int key = 0, scale = 0, bars = 4, tempo = 96, density = 55, genre = 0;
    int complexity = -1, octave = 4, velocity = 100, length = 100, sound = -1;
    int swing = 0, groove = 0, humanize = 0, randomness = 0;
    uint32_t seed = 1;
    unsigned mask = allRoles, flexMask = midiRoles;
    int primaryStyle=0, secondaryStyle=1, styleBlend=0;
    int synthSound = 0, synthVariation = 0, drive = 35, tone = 58;
    SynthPatch synthPatch;
    PromptPatch promptPatch;
    SynthRackSettings synthRack;
    bool effects = false;
    int drumSound=0, bassVoicing=-1;
    std::array<int,16> drumOutput{}, chopOutput{};
    std::array<int,16> padGain{100,100,100,100,100,100,100,100,100,100,100,100,100,100,100,100};
    std::array<int,16> padPan{};
    unsigned padMute=0,padSolo=0;
    int mixerPadChannels=9;
    std::array<MixerChannelSettings,masterChannel+1> channelFx{};
    int groupGain=100,groupPan=0;
    bool groupMute=false;
    int drumDrive = 35, drumTone = 75;
    bool drumEffects = false, drumTriplets = false;
    std::array<int, tracks> gain{100,100,100,100,100,100,75};
    std::array<int, tracks> pan{};
    unsigned muted = 0, solo = 0;
};
inline std::array<double,2> groupBalance(const Settings& s) {
    const double gain=s.groupMute ? 0.0 : s.groupGain*0.01;
    const double pan=s.groupPan*0.01;
    return {gain*(1.0-std::max(0.0,pan)),gain*(1.0+std::min(0.0,pan))};
}
inline std::array<double,2> padOutputBalance(const Settings& s,int index) {
    const unsigned bit=1u<<index;
    if ((s.padMute&bit) || (s.padSolo && !(s.padSolo&bit))) return {};
    const double level=s.padGain[index]*0.01,pan=s.padPan[index]*0.01;
    return {level*(1.0-std::max(0.0,pan)),level*(1.0+std::min(0.0,pan))};
}
using Pattern = std::vector<Note>;
void fitBassToChords(Pattern& bass,const Pattern& chords);
enum class ArpDirection { up, down, bounce };
Pattern makeArpeggio(const Settings&,const Pattern&,ArpDirection,int spacingTicks,int startTone=0);
extern const std::array<const char*, 28> scaleNames;
extern const std::array<std::vector<int>, 28> scales;
extern const std::array<const char*, 40> genreNames;
int genreTempo(int genre);
int genreSound(int genre);
inline constexpr std::array<const char*,115> synthPresetNames{
    "Warm Keys", "Dark Keys", "Vintage Organ", "Wide Pad", "Glass Bell",
    "Soft Pluck", "Brass Lead", "Hollow Reed", "Slow Strings", "Electric Keys",
    "Sub Pulse", "Metallic Hit", "Studio Grand", "Felt Upright", "Bright Concert",
    "Soft Grand", "Tape Piano", "Pop Grand", "Muted Upright", "Dark Room Piano",
    "Hard Hammer", "Air Piano", "Rhodes Velvet", "Reed Electric", "Clav Snap",
    "Dream Keys", "FM Chime Keys", "Worn EP", "Gospel Electric", "Solo Cello",
    "Chamber Violins", "Viola Section", "Low Ensemble", "Tremolo Strings", "Silk Ensemble",
    "Bright Violins", "Warm Quartet", "Swelling Strings", "Soft Trumpet", "Big Horns",
    "Muted Trumpet", "Low Trombone", "Round Flugel", "Bright Section", "Soft Ensemble",
    "Stab Brass", "Air Horn", "Nylon Fingerstyle", "Steel Pick", "Muted Electric",
    "Clean Jazz Guitar", "Twang Guitar", "Bright Strum", "Warm Hollowbody", "Palm Pick",
    "Chorus Guitar", "Overdrive Guitar", "Round Finger Bass", "Picked Bass", "Soft Fretless",
    "Deep Sub", "Reese Bass", "Analog Square Bass", "Mellow Triangle Bass", "Funk Slap",
    "Grit Bass", "Clean 808", "Deep 808", "Punch 808", "Short 808",
    "Long 808", "Drive 808", "Rounded 808", "Clipped 808", "Knock 808",
    "Soft Attack 808",
    "Concert Flute","Breathy Flute","Piccolo","Folk Flute","Low Flute",
    "Overblown Flute","Soft Clarinet","Warm Oboe","Reed Sax","Air Recorder",
    "Analog Lead","Digital Lead","Soft Square","Wide Saw","Pulse Lead",
    "Sync Lead","FM Lead","Retro Triangle","Acid Lead","Octave Lead",
    "Analog Blanket","Glass Horizon","Choir Mist","Evolving Tape","Dark Nebula",
    "Air Choir","Velvet Wash","Orbit Pad","Dawn Strings","Granular Haze",
    "Rising Arpeggio","Falling Arpeggio","Pendulum Plucks","Octave Pulse",
    "Syncopated Stabs","Broken Chords","Shifting Sequence","Triplet Steps",
    "Init Sine",
};
inline constexpr std::array<const char*,13> synthCategoryNames{
    "Pianos","Keys","Strings","Brass","Guitars","Basses","808s","Woodwinds and Flutes","Synth Leads","Organs, Bells and Plucks","Pads and Atmospheres","Arpeggios and Sequences","Init"
};
int synthPresetCategory(int preset);
int genreSynthPreset(int genre);
bool valid(const Settings&);
bool valid(const Settings&, const Note&);
enum class HatVoice { closed, open, pedal, alternating };
enum class HatRhythm { eighths, sixteenths, offbeats, syncopated, rolls, triplets };
bool matchesHatVoice(int pitch,HatVoice);
Pattern generateHats(const Settings&,HatVoice,HatRhythm);
Pattern generateDrumLane(const Settings&,int pitch,HatRhythm);
Pattern generate(const Settings&);
bool rearrangeMidi(Pattern&, int bars, unsigned mask=midiRoles);
extern const std::array<const char*,10> styleNames;
void applyTypeBeatStyle(Settings&);

class ChannelEffects {
public:
    void reset() { memory = {}; }
    void configure(bool active,int drive,int tone,double sampleRate);
    std::array<double,2> process(std::array<double,2>);
private:
    bool enabled = false;
    double blend = 0, coefficient = 1;
    std::array<double,2> memory{};
};
using Mix = std::array<std::array<double,2>,tracks>;
Mix mixFor(const Settings&);
bool exportMidi(const std::filesystem::path&, const Settings&, const Pattern&);
bool exportWave(const std::filesystem::path&, const Settings&, const Pattern&, const Kit* = nullptr, float masterGain = 1.0f);
double voice(int role, int pitch, double age, double releaseAge, double velocity, int genre = 0, int sound = -1, int variation = 0, const SynthPatch* designer = nullptr, double sampleRate = 44100);
double renderVoice(const Settings& settings,int role,int pitch,double age,double release,double velocity,double rate);
}

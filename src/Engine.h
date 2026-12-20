#pragma once
#include "PitchMotion.h"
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
constexpr int drumStepsPerBar=32;
constexpr int ticksPerDrumStep=ticksPerBar/drumStepsPerBar;
constexpr int ticksPerTriplet = ticksPerQuarter / 3;
constexpr unsigned drumBeatMask=0x1111u; // 1, 5, 9, 13 in a one-based step grid
constexpr bool drumOffbeat(int step) { return (step%4)!=0; }
constexpr int drumSwingPercent(int amount) { return 50+std::max(0,amount-1)*15/99; }
constexpr int drumSwingTicks(int amount) { return amount>1 ? 10+(amount-2)*20/98 : 0; }
constexpr int hatRootMidiPitch = 48, hatPianoRollNotes = 24;
enum class HatVoice { closed, open, pedal, alternating, shaker, cowbell, tambourine, rim, crash, ride, lowTom, highTom };
inline constexpr std::array<int,12> hatVoicePitches{42,46,44,-1,82,56,54,37,49,51,45,50};
inline int hatVoicePitch(HatVoice voice) {
    const int index=int(voice);
    return index>=0 && index<int(hatVoicePitches.size()) ? hatVoicePitches[size_t(index)] : -1;
}
inline int hatSoundLane(int pitch) {
    if (pitch==47) pitch=50;
    for (size_t i=0;i<hatVoicePitches.size();++i)
        if (hatVoicePitches[i]==pitch && pitch>=0) return int(i);
    return -1;
}
enum Role { chords, melody, counter, bass, drums, percussion, synth };
constexpr unsigned roleBit(int role) { return 1u << role; }
constexpr unsigned midiRoles = roleBit(chords)|roleBit(melody)|roleBit(counter)|roleBit(bass);
constexpr unsigned allRoles = (1u << tracks)-1;
constexpr bool rhythmic(int role) { return role == drums || role == percussion; }
// Translate internal drum voices to the GM Level 1 percussion map.
constexpr int gmDrumNote(int pitch) {
    switch (pitch) {
        case 35: return 36; // Alternate kick and 808
        case 40: return 38; // Alternate snare
        case 41: case 43: return 45; // Floor and low toms
        case 57: return 49; // Crash 2
        case 59: return 51; // Ride 2
        case 44: return 42; // Pedal articulation uses the permitted closed-hat voice.
        case 48: case 50: return 47;
        case 36: case 37: case 38: case 39: case 42: case 45: case 46: case 47: case 49: case 51:
            return pitch;
        default: return -1;
    }
}
constexpr int gmDrumChannel=10;
struct Note {
    int step, length, pitch, velocity, role;
    int tickOffset=0, gateTicks=0, slideFrom=-1, hatMidiPitch=-1, drumTune=0, chordRoot=-1;
    int startTick() const { return step*ticksPerStep+tickOffset; }
    int durationTicks() const { return gateTicks>0 ? gateTicks : length*ticksPerStep; }
    int endTick() const { return startTick()+durationTicks(); }
};
struct PromptPatch {
    int first=-1,second=-1,blend=30,variation=0;
    bool active() const { return first>=0; }
};
struct HatSound {
    int tune=0, reverb=0, delay=0, level=100;
    double ratio() const { return tune ? std::exp2(tune/12.0) : 1.0; }
    double tail(int tempo) const { return std::max(delay ? 43.2/tempo : 0.0,reverb ? 0.173 : 0.0); }
};

struct Settings {
    bool keyLocked=false, scaleLocked=false;
    bool rhythmicChords=false, pluckMelody=false;
    int key = 0, scale = 0, bars = 4, tempo = 96, density = 55, genre = 0;
    int complexity = -1, octave = 4, velocity = 100, length = 100, sound = -1;
    PitchMotion pitchMotion;
    int polyRandom=0;
    int synthVoiceMode=0;
    int strumDirection=0,strumMs=18;
    int chordPerformance=0;
    bool chordBassRoot=false;
    int arpOctaves=1, arpGate=75, arpSwingPercent=50;
    bool arpGenreProfile=false;
    int swing = 0, groove = 0, humanize = 0, randomness = 0;
    uint32_t seed = 1;
    unsigned mask = allRoles, flexMask = midiRoles;
    int primaryStyle=0, secondaryStyle=1, styleBlend=0;
    int synthSound = 0, synthVariation = 0, drive = 35, tone = 58;
    int synthLevel=1000;
    SynthPatch synthPatch;
    PromptPatch promptPatch;
    SynthRackSettings synthRack;
    bool effects = false;
    int drumSound=0, bassVoicing=-1;
    uint32_t drumKitTake=0;
    std::array<int,16> drumPadVolume{100,100,100,100,100,100,100,100,100,100,100,100,100,100,100,100};
    std::array<int,16> drumPadPitch{},drumPadPan{};
    std::array<int,16> drumPadDecay{100,100,100,100,100,100,100,100,100,100,100,100,100,100,100,100};
    std::array<HatSound,hatVoicePitches.size()> hatSounds{};
    int hatKey=0, hatScale=0;
    HatVoice hatVoice=HatVoice::closed;
    bool bass808=false, bassRuleGlide=false;
    int bassRhythmDensity=1;
    int bassSlideMode=0,bassSlideMs=125;
    int bassTune=0,bassDecay=100,bassDrive=0,bassLevel=100;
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
    bool drumLinear=false;
    int drumGridSteps=0; // 0 follows the genre profile
    int kick808Lock=0; // Off, Layer, Leave Space
    int drumTimeMode=0; // Genre, Half-Time, Standard Time
    int hatFillMode=0, hatFillTune=0, hatFillRamp=0;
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
int drumProfileSwing(int genre);
int drumGridStepsFor(const Settings&);
inline double samplesPerSequencerTick(double sampleRate,double bpm) {
    return sampleRate*60.0/(bpm*ticksPerQuarter);
}
void shapeDrumGridHit(Note&,const Settings&);
void applyKick808Lock(Pattern&,const Settings&,const std::vector<int>& kicks,int mode);
void limitDrumGridVoices(Pattern&);
void applyDrumLinearMode(Pattern&,const Settings&);
void fitBassToChords(Pattern& bass,const Pattern& chords);
void addBassSlides(const Settings&,Pattern&);
enum class ArpDirection { up, down, bounce, insideOut, random, orderPlayed, bounceInclusive, converge, diverge, pedal };
enum class ArpRhythm { straight, syncopated, stutter };
int arpVoiceIndex(ArpDirection,int count,int index,int previous,unsigned choice);
int expandArpPool(std::array<int,128>& notes,int count,int octaves,bool playedOrder);
Pattern generateTopLine(const Settings&,const Pattern& harmony);
Pattern generateRootBass(const Settings&,const Pattern& harmony,const std::vector<int>& kicks={});
Pattern makeArpeggio(const Settings&,const Pattern&,ArpDirection,int spacingTicks,int startTone=0,bool varyPhrase=false,ArpRhythm rhythm=ArpRhythm::straight);
extern const std::array<const char*, 28> scaleNames;
extern const std::array<std::vector<int>, 28> scales;
inline constexpr int reggaetonGenre=13;
inline constexpr int originalGenreCount=40;
inline constexpr int detroitGenre=originalGenreCount;
inline constexpr int hyphyGenre=detroitGenre+1;
inline constexpr int genreCount=hyphyGenre+1;
extern const std::array<const char*, genreCount> genreNames;
int genreTempo(int genre);
int genreSound(int genre);
inline constexpr int genreBassStart=115,genre808Start=155,tapePresetStart=195,beatPresetStart=203,drillPresetStart=209,bassChoiceCount=84,automaticGenreBass=-2;
inline constexpr int concertFlutePreset=76;
inline constexpr int recordedTubaPreset=212, firstUnitraPreset=213, firstWaveEditPreset=216;
inline constexpr std::array<const char*,225> synthPresetNames{
    "Warm Keys", "Dark Keys", "Vintage Organ", "Wide Pad", "Glass Bell",
    "Soft Pluck", "Brass Lead", "Hollow Reed", "Slow Strings", "Electric Keys",
    "Sub Pulse", "Metallic Hit", "Studio Grand", "Felt Upright", "Bright Concert",
    "Soft Grand", "Tape Piano", "Pop Grand", "Muted Upright", "Dark Room Piano",
    "Hard Hammer", "Air Piano", "Warm Tine Electric Piano", "Reed Electric", "Clav Snap",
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
    "Pocket Finger Bass","Trap Muted Bass","Dusty Pick Bass","Drill Pluck Bass",
    "Velvet Fretless","Neo Soul Thumb Bass","Vintage Finger Bass","Gospel Round Bass",
    "Afro Guitar Bass","Log Groove Bass","Afro House Pulse","Dancehall Bubble Bass",
    "Dub Hollow Bass","Dembow Rubber Bass","Latin Nylon Bass","Salsa Tumbao Bass",
    "Bachata Pick Bass","Pop Chorus Bass","K-Pop Snap Bass","Festival Saw Bass",
    "House Jack Bass","Deep House Velvet Bass","Tech House Knock Bass","Techno Drive Bass",
    "Trance Pulse Bass","Dubstep Motion Bass","DnB Reese Bass","Jungle Break Bass",
    "Lo-Fi Tape Bass","Jazz Upright Bass","Blues Finger Bass","Funk Slap Riff",
    "Disco Octave Bass","Rock Pick Riff","Metal Grit Riff","Punk Fast Pick",
    "Country Upright Bass","Folk Acoustic Bass","Chamber Contrabass","Cinematic Low Strings",
    "Pocket 808","Trap Long 808","Boom Bap Short 808","Drill Slide 808",
    "R&B Silk 808","Neo Soul Warm 808","Soul Soft 808","Gospel Round 808",
    "Afrobeats Spring 808","Amapiano Log 808","Afro House Deep 808","Dancehall Pop 808",
    "Reggae Dub 808","Reggaeton Snap 808","Latin Short 808","Salsa Tight 808",
    "Bachata Warm 808","Pop Bright 808","K-Pop Layered 808","EDM Punch 808",
    "House Quarter 808","Deep House Sub 808","Tech House Knuck 808","Techno Rumble 808",
    "Trance Sustain 808","Dubstep Saturated 808","DnB Fast 808","Jungle Break 808",
    "Lo-Fi Soft Clip 808","Jazz Tucked 808","Blues Thump 808","Funk Accent 808",
    "Disco Pulse 808","Rock Attack 808","Metal Transient 808","Punk Short 808",
    "Country Low Thud 808","Folk Soft 808","Classical Low Accent 808","Cinematic Impact 808",
    "Dust Felt Keys","Mothlight EP","Oxide Chord Pad","Violet Cassette",
    "Pocket Tape Pluck","Flicker Bell","Silver Grain Keys","Half-Speed Haze",
    "Late Night EP","Velour Chord Pad","Smoke Bell","Amber Soul Keys","Afterhours Pluck","Low Room Sub",
    "Shadow Bow Ensemble","Night Stair Piano","Cold Iron Chime","Recorded Tuba",
    "Full Electronic Organ","Tremolo Electronic Organ","Bass Electronic Organ",
    "Additive Signal Lead","Asymmetric Circuit Lead","Analog Horizon Pad",
    "AM Sine Cloud Pad","Acid Ring Bass","FM Pulse Bass",
    "Additive Bell","Modulated Pulse Lead","Animated Saw Pad",
};
inline constexpr std::array<const char*,16> synthCategoryNames{
    "Pianos","Keys","Strings","Brass","Guitars","Basses","808s","Woodwinds and Flutes","Synth Leads","Organs, Bells and Plucks","Pads and Atmospheres","Arpeggios and Sequences","Init","Tape and Grain","Beatmaker Essentials","Brooklyn Drill"
};
int synthPresetCategory(int preset);
int genreSynthPreset(int genre);
int bassPresetFor(const Settings&);
double midiPreviewTrim(int preset);
double bassPresetTrim(int preset);
bool valid(const Settings&);
bool valid(const Settings&, const Note&);
enum class HatRhythm { eighths, sixteenths, offbeats, syncopated, rolls, triplets, trapMix, stutters, spaces };
bool matchesHatVoice(int pitch,HatVoice);
inline int hatLane(int pitch) { return pitch==42 ? 0 : pitch==46 ? 1 : pitch==44 ? 2 : -1; }
inline int hatLane(const Note& note) {
    if (note.role!=drums) return -1;
    return note.hatMidiPitch>=0 ? hatSoundLane(note.pitch) : hatLane(note.pitch);
}
inline bool matchesHatVoice(const Note& note,HatVoice voice) {
    return hatLane(note)>=0 && matchesHatVoice(note.pitch,voice);
}
double drumNoteDuration(const Settings&,const Note&,const Sample*,double held);
double renderDrumNote(const Settings&,const Note&,const Sample*,double age,double held,double rate);
Pattern generateHats(const Settings&,HatVoice,HatRhythm);
Pattern generateHatPhrase(const Settings&,HatVoice,HatRhythm,bool variation=false);
void pitchHatPhrase(Pattern&,const Settings&);
Pattern generateDrumLane(const Settings&,int pitch,HatRhythm);
Pattern generate(const Settings&, bool midiVariation=false);
constexpr bool isChordScale(int scale) { return scale==0 || scale==1 || scale==2 || scale==7 || scale==10; }
Pattern generateChordProgression(const Settings&);
Pattern performChordProgression(const Pattern&,const Settings&);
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
bool exportWave(const std::filesystem::path&, const Settings&, const Pattern&, const Kit* = nullptr, float masterGain = 1.0f, const Sample* hatOneShot = nullptr);
double voice(int role, int pitch, double age, double releaseAge, double velocity, int genre = 0, int sound = -1, int variation = 0, const SynthPatch* designer = nullptr, double sampleRate = 44100,double phaseAge = -1,bool forgeVoicing = true);
double renderVoiceTail(const Settings&,int role,double fallback);
double renderVoice(const Settings& settings,int role,int pitch,double age,double release,double velocity,double rate,int slideFrom=-1,double phaseAge=-1,const SynthPatch* perNotePatch=nullptr);
}

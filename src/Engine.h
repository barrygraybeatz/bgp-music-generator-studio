#pragma once
#include "Sampler.h"
#include <array>
#include <cstdint>
#include <filesystem>
#include <vector>

namespace bgp {
constexpr int tracks = 7;
constexpr int stepsPerBar = 16;
enum Role { chords, melody, counter, bass, drums, percussion, synth };
constexpr unsigned roleBit(int role) { return 1u << role; }
constexpr unsigned midiRoles = roleBit(chords)|roleBit(melody)|roleBit(counter)|roleBit(bass);
constexpr unsigned allRoles = (1u << tracks)-1;
constexpr bool rhythmic(int role) { return role == drums || role == percussion; }
struct Note {
    int step, length, pitch, velocity, role;
};
struct Settings {
    int key = 0, scale = 0, bars = 4, tempo = 96, density = 55, genre = 0;
    int complexity = -1, octave = 4, velocity = 100, length = 100, sound = -1;
    int swing = 0, groove = 0, humanize = 0, randomness = 0;
    uint32_t seed = 1;
    unsigned mask = allRoles, flexMask = midiRoles;
    int primaryStyle=0, secondaryStyle=1, styleBlend=0;
    int synthSound = 0, drive = 35, tone = 58;
    bool effects = false;
    int drumDrive = 35, drumTone = 75;
    bool drumEffects = false;
    std::array<int, tracks> gain{100,100,100,100,100,100,75};
    std::array<int, tracks> pan{};
    unsigned muted = 0, solo = 0;
};
using Pattern = std::vector<Note>;
extern const std::array<const char*, 28> scaleNames;
extern const std::array<std::vector<int>, 28> scales;
extern const std::array<const char*, 40> genreNames;
int genreTempo(int genre);
int genreSound(int genre);
bool valid(const Settings&);
bool valid(const Settings&, const Note&);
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
double voice(int role, int pitch, double age, double releaseAge, double velocity, int genre = 0, int sound = -1);
}

#pragma once
#include "Sampler.h"
#include <array>
#include <cstdint>
#include <filesystem>
#include <vector>

namespace bgp {
constexpr int tracks = 6;
constexpr int stepsPerBar = 16;
enum Role { chords, melody, counter, bass, drums, percussion };
struct Note {
    int step, length, pitch, velocity, role;
};
struct Settings {
    int key = 0, scale = 0, bars = 4, tempo = 96, density = 55, genre = 0;
    int complexity = -1, octave = 4, velocity = 100, length = 100, sound = -1;
    int swing = 0, groove = 0, humanize = 0, randomness = 0;
    uint32_t seed = 1;
    unsigned mask = 63;
    std::array<int, tracks> gain{100,100,100,100,100,100};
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
using Mix = std::array<std::array<double,2>,tracks>;
Mix mixFor(const Settings&);
bool exportMidi(const std::filesystem::path&, const Settings&, const Pattern&);
bool exportWave(const std::filesystem::path&, const Settings&, const Pattern&, const Kit* = nullptr, float masterGain = 1.0f);
double voice(int role, int pitch, double age, double releaseAge, double velocity, int genre = 0, int sound = -1);
}

#pragma once

#include "SynthPatch.h"
#include "SynthRack.h"
#include <juce_core/juce_core.h>

namespace bgp {
struct AiSynthResult {
    SynthPatch patch;
    SynthRackSettings rack;
    juce::String error;
};

inline AiSynthResult parseAiSynth(const juce::var& data) {
    AiSynthResult result;
    const auto values = data.getProperty("oscillatorPatch", {});
    const auto read = [](const juce::var& value, int minimum, int maximum, int& destination) {
        if (!value.isInt() || int(value) < minimum || int(value) > maximum) return false;
        destination = int(value);
        return true;
    };
    const auto invalid = [] { return AiSynthResult{{}, {}, "AI returned an invalid synth patch. Try again."}; };
    if (!values.isArray() || values.size() != SynthPatch::size) return invalid();
    for (int i = 0; i < SynthPatch::size; ++i)
        if (!read(values[i], SynthPatch::minimum[i], SynthPatch::maximum[i], result.patch.values[i])) return invalid();

    using Rack = SynthRackSettings;
    if (!read(data.getProperty("grainMix", {}), 0, 85, result.rack.wet[Rack::granular]) ||
        !read(data.getProperty("grainAmount", {}), 0, 100, result.rack.amount[Rack::granular]))
        return invalid();
    result.patch.enabled = true;
    return result;
}

inline std::shared_ptr<juce::WebInputStream> makeAiSynthRequest(const juce::String& key, const juce::String& description,
                                   const SynthPatch& previous) {
    using namespace juce;
    const auto message = [](const char* role, const String& text) {
        auto item = std::make_unique<DynamicObject>();
        item->setProperty("role", role);
        item->setProperty("content", text);
        return var(item.release());
    };
    const String prompt =
        "Design an original playable synth patch from any description, including imagined sounds and textures. "
        "Approximate acoustic descriptions using synthesis. Return JSON with oscillatorPatch (24 integers in exact order), "
        "grainMix (0-85), grainAmount (0-100). Change timbre, envelope and modulation distinctly on repeated requests. "
        "The ordered controls and ranges are: wave A/B (0-8 each), blend (0-100), B detune cents (-50 to 50), "
        "cutoff (0-100), attack ms (1-500), decay ms (1-1000), sustain (0-100), release ms (5-1000), "
        "LFO1 rate tenths of Hz (1-200), depth (0-100), target (0-1), wave C (0-8), C mix (0-100), C detune (-50 to 50), "
        "LFO2 rate, depth, target; LFO3 rate, depth, target; LFO1, LFO2, LFO3 shape (0-3 each). "
        "Wave IDs: sine, saw, triangle, square, supersaw, FM, morph wavetable, phase distortion, additive organ. "
        "LFO targets: amplitude or cutoff. LFO shapes: sine, triangle, square, saw. "
        "Granular processes the shaped oscillator signal. Low mix is subtle, high mix is textured. "
        "Use musically usable cutoff and envelope levels, sustain cannot always be zero.";
    StringArray lastValues;
    for (int value : previous.values) lastValues.add(String(value));
    Array<var> messages;
    messages.add(message("system", prompt));
    messages.add(message("user", description + "\nPrevious patch controls to vary from: " + lastValues.joinIntoString(", ")));
    auto body = std::make_unique<DynamicObject>();
    body->setProperty("model", "gpt-4.1-mini");
    body->setProperty("response_format", JSON::parse(R"({"type":"json_object"})"));
    body->setProperty("max_completion_tokens", 480);
    body->setProperty("messages", messages);
    const auto url = URL("https://api.openai.com/v1/chat/completions")
        .withPOSTData(JSON::toString(var(body.release()), true));
    auto stream = std::make_shared<WebInputStream>(url, true);
    stream->withExtraHeaders("Content-Type: application/json\r\nAuthorization: Bearer " + key + "\r\n")
        .withConnectionTimeout(10000).withNumRedirectsToFollow(0);
    return stream;
}

inline AiSynthResult readAiSynth(juce::WebInputStream& stream) {
    using namespace juce;
    const bool connected = stream.connect(nullptr);
    const int status = stream.getStatusCode();
    if (!connected || status != 200)
        return {{}, {}, status == 401 ? "OpenAI rejected the API key."
            : status == 429 ? "OpenAI quota or rate limit reached." : "AI request failed. Check your connection and API account."};
    MemoryOutputStream output;
    if (output.writeFromInputStream(stream, 64 * 1024) >= 64 * 1024)
        return {{}, {}, "AI response was too large."};
    const auto choices = JSON::parse(output.toString()).getProperty("choices", {});
    if (!choices.isArray() || choices.size() != 1) return {{}, {}, "AI returned no patch."};
    return parseAiSynth(JSON::parse(choices[0].getProperty("message", {}).getProperty("content", {}).toString()));
}
}

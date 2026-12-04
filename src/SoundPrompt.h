#pragma once
#include "Engine.h"
#include <juce_core/juce_core.h>

namespace bgp {
inline PromptPatch interpretSoundPrompt(const juce::String& text) {
    auto words=juce::StringArray::fromTokens(text.toLowerCase(), " ,.-+/:;!?()\t\r\n", "");
    words.removeEmptyStrings();
    const auto has=[&](const char* word) { return words.contains(word); };
    const bool trap=has("trap") || has("drill");
    const bool hipHop=has("hiphop") || (has("hip") && has("hop"));
    const bool dark=has("dark") || has("moody");
    const bool soft=has("soft") || has("warm") || has("ambient");
    const bool bright=has("bright") || has("shimmering");
    const auto preset=[](juce::StringRef name) {
        for (size_t i=0;i<synthPresetNames.size();++i)
            if (juce::StringRef(synthPresetNames[i])==name) return int(i);
        return -1;
    };
    PromptPatch result;
    const auto add=[&](juce::StringRef name) {
        const int index=preset(name);
        if (result.first<0) result.first=index;
        else if (result.second<0 && index!=result.first) result.second=index;
    };
    for (const auto& word : words) {
        if (word=="flute" || word=="flutes" || word=="woodwind")
            add(trap || soft || has("breathy") ? "Breathy Flute" : dark && !hipHop ? "Low Flute" : "Concert Flute");
        else if (word=="bell" || word=="bells" || word=="chimes" || word=="chime")
            add(soft ? "FM Chime Keys" : "Glass Bell");
        else if (word=="piano" || word=="pianos")
            add(dark ? "Dark Room Piano" : soft ? "Felt Upright" : bright ? "Bright Concert" : "Studio Grand");
        else if (word=="keys" || word=="rhodes") add(dark ? "Dark Keys" : "Warm Tine Electric Piano");
        else if (word=="pad" || word=="pads" || word=="atmosphere" || word=="texture")
            add(dark ? "Dark Nebula" : bright ? "Glass Horizon" : "Velvet Wash");
        else if (word=="808" || word=="808s") add(dark || trap ? "Deep 808" : "Clean 808");
        else if (word=="bass") add(trap || dark ? "Deep Sub" : "Round Finger Bass");
        else if (word=="string" || word=="strings" || word=="violin" || word=="violins")
            add(bright ? "Bright Violins" : "Chamber Violins");
        else if (word=="guitar" || word=="guitars") add(soft ? "Nylon Fingerstyle" : "Clean Jazz Guitar");
        else if (word=="brass" || word=="horns") add(soft ? "Soft Trumpet" : "Big Horns");
        else if (word=="pluck" || word=="plucks") add("Soft Pluck");
        else if (word=="lead" || word=="synth") add(bright ? "Wide Saw" : "Analog Lead");
        else if (word=="organ") add("Vintage Organ");
        else if (word=="choir") add("Choir Mist");
    }
    if (result.first<0) {
        if (trap || dark) add("Dark Keys");
        else if (has("ambient")) add("Velvet Wash");
    }
    result.blend=has("subtle") ? 18 : bright ? 42 : 30;
    result.variation=dark ? 4 : bright ? 8 : 0;
    return result;
}
}

#pragma once
#include "Engine.h"
#include <juce_core/juce_core.h>
#include <set>

namespace bgp {
struct AiDrumResult {
    Pattern notes;
    std::vector<std::pair<int, Sample>> sounds;
    juce::String error;
};

inline AiDrumResult parseAiDrums(const juce::var& score, int bars, bool makeSounds) {
    AiDrumResult result;
    const auto fail=[] { return AiDrumResult{{}, {}, "AI returned an invalid drum pattern. Try a simpler prompt."}; };
    const auto integer=[](const juce::var& row, int column, int min, int max) {
        if (!row.isArray() || column>=row.size() || !row[column].isInt()) return min-1;
        const int value=int(row[column]);
        return value>=min && value<=max ? value : min-1;
    };
    const auto hitRows=score.getProperty("hits",{});
    const auto* hits=hitRows.getArray();
    if (!hits || hits->isEmpty() || hits->size()>1024 || bars<1 || bars>32) return fail();
    std::set<std::pair<int,int>> seen;
    std::set<int> used;
    for (const auto& row:*hits) {
        const int tick=integer(row,0,0,bars*ticksPerBar-1);
        const int pad=integer(row,1,1,16)-1;
        const int velocity=integer(row,2,1,127);
        if (tick<0 || pad<0 || velocity<1 || !seen.emplace(tick,pad).second) return fail();
        used.insert(pad);
        result.notes.push_back({tick/ticksPerStep,1,Kit::notes[size_t(pad)],velocity,drums,
            tick%ticksPerStep,std::min(60,bars*ticksPerBar-tick)});
    }
    if (!makeSounds) return result;
    const auto recipes=score.getProperty("sounds",{});
    const auto* rows=recipes.getArray();
    if (!rows || rows->size()!=int(used.size())) return fail();
    for (const auto& row:*rows) {
        const int pad=integer(row,0,1,16)-1;
        const int frequency=integer(row,1,35,2400);
        const int decay=integer(row,2,18,450);
        const int noise=integer(row,3,0,100);
        const int sweep=integer(row,4,0,100);
        if (frequency<35 || decay<18 || noise<0 || sweep<0 || used.erase(pad)!=1) return fail();
        Sample sample;
        const int count=int(sample.rate*std::min(.85,.010+decay*.003));
        sample.mono.resize(size_t(count));
        constexpr double tau=6.283185307179586;
        const double noiseMix=noise*.01;
        const double decaySec=decay*.001;
        uint32_t state=0x91745f03u+uint32_t(pad)*7937u+uint32_t(frequency);
        double phase=0, filtered=0, peak=.001;
        for (int i=0;i<count;++i) {
            const double t=i/sample.rate;
            phase+=tau*frequency*(1+.032*sweep*std::exp(-t/.012))/sample.rate;
            state=1664525u*state+1013904223u;
            const double white=double(state>>8)/8388608.0-1.0;
            filtered+=(white-filtered)*.18;
            const double air=white-filtered;
            const double body=std::sin(phase)+.20*std::sin(phase*1.57)*noiseMix;
            const double env=std::min(1.0,t/.001)*std::exp(-t/decaySec)
                *std::min(1.0,(count-i-1)/(sample.rate*.010));
            const auto value=std::tanh((body*(1-noiseMix)+air*noiseMix)*1.4)*env;
            sample.mono[size_t(i)]=float(value);
            peak=std::max(peak,std::abs(value));
        }
        const double level=pad==0 ? .88 : pad==1 || pad==2 ? .70 : .42;
        for (auto& value:sample.mono) value=float(value*level/peak);
        result.sounds.emplace_back(pad,std::move(sample));
    }
    return result;
}

inline AiDrumResult requestAiDrums(const juce::String& secret, const juce::String& prompt,
                                  const juce::String& genre, int tempo, int bars, bool sounds) {
    using namespace juce;
    const auto message=[](const char* role,const String& content) {
        auto object=std::make_unique<DynamicObject>();
        object->setProperty("role",role);
        object->setProperty("content",content);
        return var(object.release());
    };
    auto body=std::make_unique<DynamicObject>();
    body->setProperty("model","gpt-4.1-mini");
    body->setProperty("response_format",JSON::parse(R"({"type":"json_object"})"));
    const String system="Compose a playable original drum groove. Output JSON only: "
        "{\"hits\":[[absoluteTick,pad,velocity]],\"sounds\":[[pad,frequencyHz,decayMs,noisePercent,pitchSweepPercent]]}. "
        "480 ticks per quarter, 1920 per 4/4 bar. Tick range 0 to bar count * 1920 minus 1. "
        "Use different hit timings, accents and breathing room appropriate to the genre. "
        "No duplicate tick+pad. Maximum 1024 hits. Pads 1 kick, 2 snare, 3 clap, 4 closed hat, "
        "5 open hat, 6 cymbal, 7 low tom, 8 high tom, 9 rim, 10 shaker, 11 conga, 12 bongo, "
        "13 cowbell, 14 clave, 15 woodblock, 16 sub kick. "
        "If asked for synthesized sounds, give exactly one recipe per used pad: "
        "frequency 35–2400 Hz, decay 18–450 ms, noise and sweep 0–100. "
        "For kicks use a low clean body; for hats use high noise with short tails. "
        "If preserving the current kit, return an empty sounds array.";
    Array<var> messages;
    messages.add(message("system",system));
    messages.add(message("user", "Genre: "+genre+"\nBPM: "+String(tempo)+"\nBars: "+String(bars)
        +"\n"+(sounds ? "Create synthesized drum sounds.\n" : "Preserve the current kit.\n")+prompt));
    body->setProperty("messages",messages);
    int status=0;
    const auto url=URL("https://api.openai.com/v1/chat/completions")
        .withPOSTData(JSON::toString(var(body.release()),true));
    const auto options=URL::InputStreamOptions(URL::ParameterHandling::inPostData)
        .withExtraHeaders("Content-Type: application/json\r\nAuthorization: Bearer "+secret+"\r\n")
        .withConnectionTimeoutMs(20000).withNumRedirectsToFollow(0).withStatusCode(&status);
    auto stream=url.createInputStream(options);
    if (!stream || status!=200)
        return {{},{}, status==401 ? "OpenAI rejected the API key."
            : status==429 ? "OpenAI quota or rate limit reached."
            : "AI request failed. Check the connection and API account."};
    MemoryOutputStream output;
    const auto count=output.writeFromInputStream(*stream,256*1024);
    if (count>=256*1024) return {{},{},"AI response was too large."};
    const auto response=JSON::parse(output.toString());
    const auto choices=response.getProperty("choices",{});
    if (!choices.isArray() || choices.size()!=1) return {{},{},"AI returned no drum pattern."};
    auto score=JSON::parse(choices[0].getProperty("message",{}).getProperty("content",{}).toString());
    return parseAiDrums(score,bars,sounds);
}
}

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
        const bool metallic=pad==3 || pad==4 || pad==5;
        const bool backbeat=pad==1 || pad==2;
        double phase=0, filtered=0, noiseBody=0, peak=.001;
        for (int i=0;i<count;++i) {
            const double t=i/sample.rate;
            phase+=tau*frequency*(1+.032*sweep*std::exp(-t/.012))/sample.rate;
            state=1664525u*state+1013904223u;
            const double white=double(state>>8)/8388608.0-1.0;
            filtered+=(white-filtered)*.18;
            const double air=white-filtered;
            noiseBody+=(white-noiseBody)*.047;
            const double body=metallic
                ? .32*std::sin(phase*2.13)+.27*std::sin(phase*3.78)+.24*std::sin(phase*5.42)
                : std::sin(phase)+.20*std::sin(phase*1.57)*noiseMix;
            const double noiseSignal=backbeat ? .65*air+1.4*(filtered-noiseBody) : air;
            const double attack=std::min(1.0,t/(metallic ? .00035 : .001));
            const double env=attack*std::exp(-t/decaySec)*std::min(1.0,(count-i-1)/(sample.rate*.010));
            const double clap=pad==2 ? 1.0+.65*std::exp(-std::pow((t-.013)/.0025,2))
                +.45*std::exp(-std::pow((t-.026)/.003,2)) : 1.;
            const auto value=std::tanh((body*(1-noiseMix)+noiseSignal*noiseMix*clap)*1.4)*env;
            sample.mono[size_t(i)]=float(value);
            peak=std::max(peak,std::abs(value));
        }
        const double level=pad==0 ? .88 : pad==1 || pad==2 ? .70 : .42;
        for (auto& value:sample.mono) value=float(value*level/peak);
        result.sounds.emplace_back(pad,std::move(sample));
    }
    return result;
}

inline std::shared_ptr<juce::WebInputStream> openDrumResearch(const juce::String& secret,const juce::String& prompt,
                                                             const juce::String& genre,int tempo,int bars,bool sounds,bool research=true) {
    using namespace juce;
    auto body=std::make_unique<DynamicObject>();
    body->setProperty("model","gpt-4.1");
    body->setProperty("store",false);
    if (research) {
        body->setProperty("tools",JSON::parse(R"([{"type":"web_search"}])"));
        body->setProperty("tool_choice","required");
    }
    body->setProperty("max_output_tokens",12288);
    body->setProperty("instructions",
        String(research ? "Research the requested artist, era, or genre with web search. Use only musical observations from sources. " : "")
        +"Compose a new playable groove with genre-appropriate instrument choices, accents, and fill placement. Use swing, rests, ghost notes and phrase changes where appropriate. "
        "in that style and vary the arrangement across the requested bars. Output JSON only, without citations inside the JSON: "
        "{\"hits\":[[absoluteTick,pad,velocity]],\"sounds\":[[pad,frequencyHz,decayMs,noisePercent,pitchSweepPercent]]}. "
        "480 ticks per quarter, 1920 per 4/4 bar. Do not duplicate tick and pad. Maximum 1024 hits. "
        "Pads 1 kick, 2 snare, 3 clap, 4 closed hat, 5 open hat, 6 cymbal, 7 low tom, 8 high tom, 9 rim, "
        "10 shaker, 11 conga, 12 bongo, 13 cowbell, 14 clave, 15 woodblock, 16 sub kick. "
        "For synthesized sounds give exactly one recipe per used pad: frequency 35–2400 Hz, decay 18–450 ms, noise and sweep 0–100. "
        "For the current kit return an empty sounds array.");
    body->setProperty("input","Style reference: "+prompt+"\nGenre fallback: "+genre+"\nBPM: "+String(tempo)+"\nBars: "+String(bars)
        +"\n"+(sounds ? "Create synthesized drum sounds." : "Preserve the current kit."));
    auto stream=std::make_shared<WebInputStream>(
        URL("https://api.openai.com/v1/responses").withPOSTData(JSON::toString(var(body.release()),true)),true);
    stream->withExtraHeaders("Content-Type: application/json\r\nAuthorization: Bearer "+secret+"\r\n")
        .withConnectionTimeout(20000).withNumRedirectsToFollow(0);
    return stream;
}

inline AiDrumResult readDrumResearch(juce::WebInputStream& stream,int bars,bool sounds,bool research=true) {
    using namespace juce;
    if (!stream.connect(nullptr) || stream.getStatusCode()!=200) {
        const int status=stream.getStatusCode();
        return {{},{},status==401 ? "Cloud AI connection was rejected."
            : status==429 ? "Cloud AI quota or rate limit reached."
            : "Online drum research failed. Check the Cloud AI connection or use local generation."};
    }
    MemoryOutputStream output;
    if (output.writeFromInputStream(stream,256*1024)>=256*1024)
        return {{},{},"Cloud AI response was too large."};
    const auto response=JSON::parse(output.toString());
    const auto items=response.getProperty("output",{});
    const auto* list=items.getArray();
    if (!list) return {{},{},"Cloud AI returned no drum pattern."};
    String text;
    bool researched=false;
    for (const auto& item:*list) {
        const auto type=item.getProperty("type",{}).toString();
        if (type=="web_search_call" && item.getProperty("status",{}).toString()=="completed") researched=true;
        if (type!="message") continue;
        const auto content=item.getProperty("content",{});
        if (const auto* parts=content.getArray())
            for (const auto& part:*parts)
                if (part.getProperty("type",{}).toString()=="output_text") text+=part.getProperty("text",{}).toString();
    }
    if (research && !researched) return {{},{},"Cloud AI returned without completing its web research."};
    const auto start=text.indexOfChar('{'),end=text.lastIndexOfChar('}');
    if (start<0 || end<=start) return {{},{},"Cloud AI returned no usable drum pattern."};
    return parseAiDrums(JSON::parse(text.substring(start,end+1)),bars,sounds);
}
}

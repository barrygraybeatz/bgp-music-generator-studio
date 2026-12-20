#pragma once
#include "Engine.h"
#include <juce_core/juce_core.h>
#include <set>
#include <tuple>

namespace bgp {
struct AiMidiResult {
    Pattern notes;
    juce::String error;
};

struct AiMidiContext {
    unsigned roles=0;
    int bars=0,grid=0;
    std::array<int,32> keys{},scales{};
    std::array<bool,32> editable{};
};

inline AiMidiResult parseAiMidi(const juce::var& score,const AiMidiContext& context) {
    const auto rows=score.getProperty("notes",{});
    const auto fail=[] { return AiMidiResult{{},"AI returned notes outside the requested key, grid, or bar range. Try again."}; };
    if (context.bars<1 || context.bars>32 || context.grid<=0 || !rows.isArray() ||
        rows.size()<1 || rows.size()>2048) return fail();
    AiMidiResult result;
    std::set<std::tuple<int,int,int>> seen;
    unsigned covered=0;
    for (const auto& row:*rows.getArray()) {
        if (!row.isArray() || row.size()!=5) return fail();
        for (const auto& v:*row.getArray()) if (!v.isInt()) return fail();
        const int start=int(row[0]),length=int(row[1]),pitch=int(row[2]),
                  velocity=int(row[3]),role=int(row[4]);
        if (start<0 || start>=context.bars*ticksPerBar || length<1 ||
            length>context.bars*ticksPerBar-start || pitch<0 || pitch>127 ||
            velocity<1 || velocity>127 || role<chords || role>bass ||
            !(context.roles & roleBit(role))) return fail();
        const auto bar=size_t(start/ticksPerBar);
        if (!context.editable[bar] || (start%ticksPerBar)%context.grid!=0 ||
            context.keys[bar]<0 || context.keys[bar]>11 ||
            context.scales[bar]<0 || context.scales[bar]>=int(scales.size())) return fail();
        auto& scale=scales[size_t(context.scales[bar])];
        if (std::find(scale.begin(),scale.end(),(pitch+12-context.keys[bar])%12)==scale.end() ||
            !seen.emplace(start,pitch,role).second) return fail();
        covered|=roleBit(role);
        const int gate=std::min(length,ticksPerBar-start%ticksPerBar);
        result.notes.push_back({start/ticksPerStep,1,pitch,velocity,role,start%ticksPerStep,gate});
    }
    if (covered!=context.roles) return fail();
    std::stable_sort(result.notes.begin(),result.notes.end(),[](const Note& a,const Note& b) {
        return std::make_pair(a.role,a.startTick())<std::make_pair(b.role,b.startTick());
    });
    for (size_t i=1;i<result.notes.size();++i) {
        auto& previous=result.notes[i-1];
        const auto& next=result.notes[i];
        if (previous.role==chords || previous.role!=next.role) continue;
        const int distance=next.startTick()-previous.startTick();
        if (distance==0) return fail();
        previous.gateTicks=std::min(previous.gateTicks,distance);
    }
    return result;
}

inline std::shared_ptr<juce::WebInputStream> openAiMidi(const juce::String& key,const juce::String& request) {
    using namespace juce;
    auto body=std::make_unique<DynamicObject>();
    body->setProperty("model","gpt-4.1");
    body->setProperty("store",false);
    body->setProperty("max_completion_tokens",12000);
    body->setProperty("response_format",JSON::parse(R"({"type":"json_object"})"));
    auto message=std::make_unique<DynamicObject>();
    message->setProperty("role","user");
    message->setProperty("content",request);
    Array<var> messages;
    messages.add(var(message.release()));
    body->setProperty("messages",var(messages));
    auto stream=std::make_shared<WebInputStream>(
        URL("https://api.openai.com/v1/chat/completions").withPOSTData(JSON::toString(var(body.release()),true)),true);
    stream->withExtraHeaders("Content-Type: application/json\r\nAuthorization: Bearer "+key+"\r\n")
        .withConnectionTimeout(20000).withNumRedirectsToFollow(0);
    return stream;
}

inline AiMidiResult readAiMidi(juce::WebInputStream& stream,const AiMidiContext& context) {
    using namespace juce;
    if (!stream.connect(nullptr) || stream.getStatusCode()!=200)
        return {{},stream.getStatusCode()==401 ? "Cloud AI rejected the connection."
                 : stream.getStatusCode()==429 ? "Cloud AI quota or rate limit reached."
                 : "Cloud AI could not generate MIDI. Check the connection and try again."};
    MemoryOutputStream output;
    if (output.writeFromInputStream(stream,256*1024)>=256*1024) return {{},"Cloud AI response was too large."};
    const auto data=JSON::parse(output.toString()).getProperty("choices",{});
    if (!data.isArray() || data.size()==0 || data[0].getProperty("finish_reason",{}).toString()!="stop")
        return {{},"Cloud AI returned an incomplete MIDI phrase."};
    return parseAiMidi(JSON::parse(data[0].getProperty("message",{}).getProperty("content",{}).toString()),context);
}
}

#pragma once

#include "Engine.h"
#include <juce_core/juce_core.h>
#include <optional>
#include <tuple>
#if JUCE_WINDOWS
 #include <process.h>
#else
 #include <unistd.h>
#endif

namespace bgp {
struct SuiteLink {
    Settings settings;
    Pattern chords;

    static juce::File location(const juce::String& group) {
        return juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
            .getChildFile("HITMAKER").getChildFile("Suite Link").getChildFile(group+".xml");
    }
    static juce::File automaticLocation() {
       #if JUCE_WINDOWS
        const auto process=::_getpid();
       #else
        const auto process=::getpid();
       #endif
        const auto user=juce::String::toHexString(juce::SystemStats::getLogonName().hashCode64());
        return juce::File::getSpecialLocation(juce::File::tempDirectory)
            .getChildFile("HITMAKER Live Link "+user)
            .getChildFile(juce::String(process)+".xml");
    }

    bool matches(const SuiteLink& other) const {
        const auto context=[](const Settings& s) { return std::tie(s.key,s.scale,s.tempo,s.genre,s.bars); };
        const auto note=[](const Note& n) {
            return std::tie(n.step,n.length,n.pitch,n.velocity,n.tickOffset,n.gateTicks,n.chordRoot);
        };
        return context(settings)==context(other.settings) && chords.size()==other.chords.size()
            && std::equal(chords.begin(),chords.end(),other.chords.begin(),
                [&](const Note& first,const Note& second) { return note(first)==note(second); });
    }

    void applyContext(Settings& target) const {
        target.key=settings.key;
        target.scale=settings.scale;
        target.tempo=settings.tempo;
        target.genre=settings.genre;
        target.bars=settings.bars;
    }

    void fitPattern(Pattern& notes) const {
        fitBassToChords(notes,chords);
        for (auto& note:notes) {
            if (note.role!=melody && note.role!=counter) continue;
            if (note.step%(stepsPerBar/4)!=0) continue;
            int correction=12;
            for (const auto& chord:chords) {
                if (chord.startTick()>note.startTick() || chord.endTick()<=note.startTick()) continue;
                int delta=(chord.pitch-note.pitch+132)%12;
                if (delta>6) delta-=12;
                if (std::abs(delta)<std::abs(correction) && note.pitch+delta>=0 && note.pitch+delta<=127)
                    correction=delta;
            }
            if (correction!=12) note.pitch+=correction;
        }
    }

    static bool send(const juce::File& file,const Settings& context,const Pattern& notes) {
        if (!file.getParentDirectory().createDirectory()) return false;
        juce::XmlElement message("HitmakerSuiteLink");
        message.setAttribute("key",context.key);
        message.setAttribute("scale",context.scale);
        message.setAttribute("tempo",context.tempo);
        message.setAttribute("genre",context.genre);
        message.setAttribute("bars",context.bars);
        for (const auto& note : notes) {
            if (note.role!=bgp::chords || !valid(context,note)) continue;
            auto* child=message.createNewChildElement("Chord");
            child->setAttribute("step",note.step);
            child->setAttribute("length",note.length);
            child->setAttribute("pitch",note.pitch);
            child->setAttribute("velocity",note.velocity);
            child->setAttribute("offset",note.tickOffset);
            child->setAttribute("gate",note.gateTicks);
            child->setAttribute("root",note.chordRoot);
        }
        juce::TemporaryFile temporary(file);
        return message.writeTo(temporary.getFile()) && temporary.overwriteTargetFileWithTemporary();
    }
    static std::optional<SuiteLink> receive(const juce::File& file) {
        if (!file.existsAsFile() || file.getSize()>512000) return {};
        const auto message=juce::parseXML(file);
        if (!message || !message->hasTagName("HitmakerSuiteLink")) return {};
        SuiteLink link;
        auto& s=link.settings;
        s.key=message->getIntAttribute("key",-1);
        s.scale=message->getIntAttribute("scale",-1);
        s.tempo=message->getIntAttribute("tempo",-1);
        s.genre=message->getIntAttribute("genre",-1);
        s.bars=message->getIntAttribute("bars",-1);
        if (!valid(s) || message->getNumChildElements()>2048) return {};
        for (const auto* child : message->getChildWithTagNameIterator("Chord")) {
            Note note{child->getIntAttribute("step"),child->getIntAttribute("length"),
                child->getIntAttribute("pitch"),child->getIntAttribute("velocity"),bgp::chords,
                child->getIntAttribute("offset"),child->getIntAttribute("gate"),-1,-1,0,
                child->getIntAttribute("root",-1)};
            if (!valid(s,note)) return {};
            link.chords.push_back(note);
        }
        return link;
    }
};
struct Kick808Link {
    juce::String owner;
    int bars=0, mode=0;
    std::vector<int> kicks;

    static juce::File location() {
        return SuiteLink::automaticLocation().withFileExtension(".kick.xml");
    }
    bool operator==(const Kick808Link& other) const {
        return owner==other.owner && bars==other.bars && mode==other.mode && kicks==other.kicks;
    }
    bool send() const {
        const auto file=location();
        if (!file.getParentDirectory().createDirectory()) return false;
        juce::XmlElement xml("HitmakerKick808");
        xml.setAttribute("owner",owner);
        xml.setAttribute("bars",bars);
        xml.setAttribute("mode",mode);
        for (const auto tick:kicks) xml.createNewChildElement("Kick")->setAttribute("tick",tick);
        juce::TemporaryFile temp(file);
        return xml.writeTo(temp.getFile()) && temp.overwriteTargetFileWithTemporary();
    }
    static std::optional<Kick808Link> receive() {
        const auto file=location();
        if (!file.existsAsFile() || file.getSize()>64000) return {};
        const auto xml=juce::parseXML(file);
        if (!xml || !xml->hasTagName("HitmakerKick808")) return {};
        Kick808Link link;
        link.owner=xml->getStringAttribute("owner");
        link.bars=xml->getIntAttribute("bars");
        link.mode=xml->getIntAttribute("mode");
        if (link.owner.isEmpty() || link.bars<1 || link.bars>32 || link.mode<0 || link.mode>2
            || xml->getNumChildElements()>2048) return {};
        for (const auto* item:xml->getChildWithTagNameIterator("Kick")) {
            const int tick=item->getIntAttribute("tick",-1);
            if (tick<0 || tick>=link.bars*ticksPerBar || (!link.kicks.empty() && tick<=link.kicks.back())) return {};
            link.kicks.push_back(tick);
        }
        return link;
    }
};

}

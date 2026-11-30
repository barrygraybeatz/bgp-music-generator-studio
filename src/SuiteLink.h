#pragma once

#include "Engine.h"
#include <juce_core/juce_core.h>
#include <optional>

namespace bgp {
struct SuiteLink {
    Settings settings;
    Pattern chords;

    static juce::File location(const juce::String& group) {
        return juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
            .getChildFile("HITMAKER").getChildFile("Suite Link").getChildFile(group+".xml");
    }
    static bool send(const juce::String& group,const Settings& context,const Pattern& notes) {
        const auto file=location(group);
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
        }
        juce::TemporaryFile temporary(file);
        return message.writeTo(temporary.getFile()) && temporary.overwriteTargetFileWithTemporary();
    }
    static std::optional<SuiteLink> receive(const juce::String& group) {
        const auto file=location(group);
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
                child->getIntAttribute("offset"),child->getIntAttribute("gate")};
            if (!valid(s,note)) return {};
            link.chords.push_back(note);
        }
        return link;
    }
};
}

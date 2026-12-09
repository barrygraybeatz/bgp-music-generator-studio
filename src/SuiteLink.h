#pragma once

#include "Engine.h"
#include <juce_core/juce_core.h>
#include <optional>

namespace bgp {
struct SuiteLink {
    Settings settings;
    Pattern chords;
    int version=1;

    // Copies shared context into a module while honouring its key and scale locks.
    // Returns whether the shared chords still belong to the resulting key and scale.
    bool applyContext(Settings& target) const {
        if (!target.keyLocked) target.key=settings.key;
        if (!target.scaleLocked) target.scale=settings.scale;
        target.tempo=settings.tempo;
        target.genre=settings.genre;
        target.bars=settings.bars;
        return target.key==settings.key && target.scale==settings.scale;
    }

    static juce::File location(const juce::String& group) {
        return juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
            .getChildFile("HITMAKER").getChildFile("Suite Link").getChildFile(group+".xml");
    }
    static bool send(const juce::File& file,const Settings& context,const Pattern& notes) {
        if (!file.getParentDirectory().createDirectory()) return false;
        juce::XmlElement message("HitmakerSuiteLink");
        message.setAttribute("version",2);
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
    static std::optional<SuiteLink> receive(const juce::File& file) {
        if (!file.existsAsFile() || file.getSize()>512000) return {};
        const auto message=juce::parseXML(file);
        if (!message || !message->hasTagName("HitmakerSuiteLink")) return {};
        SuiteLink link;
        link.version=message->getIntAttribute("version",1);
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

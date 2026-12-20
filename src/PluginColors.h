#pragma once

#include <juce_gui_extra/juce_gui_extra.h>
#include <functional>

namespace bgp {
class PluginColors final : public juce::TextButton {
public:
    PluginColors() : juce::TextButton("Colors") {
        setTooltip("Choose an accent color and apply it to this plugin.");
        onClick=[this] { open(); };
    }

    void setContext(juce::String name,juce::Colour fallback) {
        using namespace juce;
        defaultColor=fallback;
        file=File::getSpecialLocation(File::userApplicationDataDirectory)
            .getChildFile("HITMAKER MIDI Generator Studio").getChildFile("Plugin Colors")
            .getChildFile(File::createLegalFileName(name)+".txt");
        const auto saved=file.loadFileAsString().trim();
        color=saved.length()==8 ? Colour::fromString(saved).withAlpha(1.f) : defaultColor;
    }

    juce::Colour accent() const { return color; }
    std::function<void(juce::Colour)> changed;

private:
    struct Picker final : juce::Component {
        juce::ColourSelector selector{juce::ColourSelector::showColourAtTop
            | juce::ColourSelector::showSliders | juce::ColourSelector::showColourspace};
        juce::TextButton reset{"Default"}, apply{"Apply"};
        Picker(juce::Colour current,juce::Colour fallback) {
            addAndMakeVisible(selector);
            addAndMakeVisible(reset);
            addAndMakeVisible(apply);
            selector.setName("Plugin accent color");
            selector.setCurrentColour(current);
            reset.onClick=[this,fallback] { selector.setCurrentColour(fallback); };
            setSize(280,310);
        }
        void resized() override {
            auto area=getLocalBounds().reduced(8);
            auto buttons=area.removeFromBottom(30);
            reset.setBounds(buttons.removeFromLeft(buttons.getWidth()/2).reduced(2));
            apply.setBounds(buttons.reduced(2));
            selector.setBounds(area);
        }
    };

    void open() {
        auto picker=std::make_unique<Picker>(color,defaultColor);
        const juce::Component::SafePointer<PluginColors> safe(this);
        const auto currentFile=file;
        auto* panel=picker.get();
        panel->apply.onClick=[safe,panel,currentFile] {
            if (!safe || safe->file!=currentFile) return;
            safe->color=panel->selector.getCurrentColour().withAlpha(1.f);
            if (currentFile.getParentDirectory().createDirectory().wasOk())
                currentFile.replaceWithText(safe->color.toString());
            if (safe->changed) safe->changed(safe->color);
            if (auto* callout=panel->findParentComponentOfClass<juce::CallOutBox>()) callout->dismiss();
        };
        juce::CallOutBox::launchAsynchronously(std::move(picker),getScreenBounds(),nullptr);
    }

    juce::File file;
    juce::Colour defaultColor,color;
};
}

#pragma once

#include <array>
#include <juce_audio_utils/juce_audio_utils.h>

namespace bgp {
using MidiVisualKeys = std::array<bool,128>;

// External MIDI changes the display only. Local mouse and typing-keyboard
// input continues through MidiKeyboardState and its existing listeners.
class MidiFeedbackKeyboard final : public juce::MidiKeyboardComponent {
public:
    explicit MidiFeedbackKeyboard(juce::MidiKeyboardState& state)
        : MidiKeyboardComponent(state,horizontalKeyboard) {}

    bool isIncomingKeyDown(int pitch) const { return incoming.at(size_t(pitch)); }

    void showIncomingKeys(const MidiVisualKeys& keys) {
        if (incoming==keys) return;
        incoming=keys;
        repaint();
    }

private:
    void drawWhiteNote(int pitch,juce::Graphics& g,juce::Rectangle<float> area,
                       bool down,bool over,juce::Colour line,juce::Colour text) override {
        down=down || incoming[size_t(pitch)];
        if (down) area=pressed(g,area);
        MidiKeyboardComponent::drawWhiteNote(pitch,g,area,down,over,line,text);
    }

    void drawBlackNote(int pitch,juce::Graphics& g,juce::Rectangle<float> area,
                       bool down,bool over,juce::Colour fill) override {
        down=down || incoming[size_t(pitch)];
        if (down) area=pressed(g,area);
        MidiKeyboardComponent::drawBlackNote(pitch,g,area,down,over,fill);
    }

    static juce::Rectangle<float> pressed(juce::Graphics& g,juce::Rectangle<float> area) {
        const auto offset=juce::jlimit(1.f,4.f,area.getHeight()*.07f);
        g.setColour(juce::Colour(0xff211811));
        g.fillRect(area.removeFromTop(offset));
        return area;
    }

    MidiVisualKeys incoming{};
};
}

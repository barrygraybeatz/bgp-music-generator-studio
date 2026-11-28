#include <juce_audio_utils/juce_audio_utils.h>
#include <cmath>
#include <iostream>

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter();

int main() {
    juce::ScopedJuceInitialiser_GUI init;
    std::unique_ptr<juce::AudioProcessor> plugin(createPluginFilter());
    plugin->prepareToPlay(48000, 256);
    juce::AudioBuffer<float> audio(2, 256);
    juce::MidiBuffer midi;
    midi.addEvent(juce::MidiMessage::noteOn(1, 69, juce::uint8(108)), 83);
    plugin->processBlock(audio, midi);
    if (audio.getMagnitude(0, 83) != 0 || audio.getMagnitude(83, 173) < 0.001f) return 1;
    midi.clear();
    midi.addEvent(juce::MidiMessage::noteOff(1, 69), 0);
    plugin->processBlock(audio, midi);
    midi.clear();
    for (int i = 0; i < 20; ++i) plugin->processBlock(audio, midi);
    if (audio.getMagnitude(0, 256) != 0) return 2;
    juce::MemoryBlock state, restored;
    plugin->getStateInformation(state);
    auto xml = juce::AudioProcessor::getXmlFromBinary(state.getData(), int(state.getSize()));
    if (!xml || !xml->hasTagName("BGPProject") || xml->getNumChildElements() < 10) return 3;
    xml->setAttribute("genre", 7);
    xml->setAttribute("gain1", 81);
    juce::AudioProcessor::copyXmlToBinary(*xml, restored);
    plugin->setStateInformation(restored.getData(), int(restored.getSize()));
    plugin->getStateInformation(state);
    xml = juce::AudioProcessor::getXmlFromBinary(state.getData(), int(state.getSize()));
    if (!xml || xml->getIntAttribute("genre") != 7 || xml->getIntAttribute("gain1") != 81) return 4;
    std::unique_ptr<juce::AudioProcessorEditor> editor(plugin->createEditor());
    auto click = [&](const char* label) {
        for (auto* member : editor->getChildren())
            if (auto* button = dynamic_cast<juce::TextButton*>(member);
                button && button->getButtonText() == label) {
                button->onClick();
                return true;
            }
        return false;
    };
    if (!click("GENERATE MIDI") || !click("Play")) return 5;
    plugin->processBlock(audio, midi);
    if (audio.getMagnitude(0, 256) < 0.001f) return 6;
    if (!click("Stop")) return 7;
    plugin->processBlock(audio, midi);
    if (audio.getMagnitude(0, 256) != 0) return 8;
    std::cout << "Processor MIDI onset, release, project state, and pattern playback verified\n";
}

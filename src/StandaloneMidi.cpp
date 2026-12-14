#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_gui_extra/juce_gui_extra.h>
#include <juce_audio_plugin_client/Standalone/juce_StandaloneFilterWindow.h>

void setHitmakerStandaloneAudioDeviceLookup(juce::AudioDeviceManager* (*)());

namespace {
struct RegisterStandaloneMidi {
    RegisterStandaloneMidi() {
        setHitmakerStandaloneAudioDeviceLookup([]() -> juce::AudioDeviceManager* {
            if (auto* holder=juce::StandalonePluginHolder::getInstance()) return &holder->deviceManager;
            return nullptr;
        });
    }
};
const RegisterStandaloneMidi registerStandaloneMidi;
}

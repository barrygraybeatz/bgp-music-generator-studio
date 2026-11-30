#include <juce_audio_processors/juce_audio_processors.h>

juce::AudioProcessor* createHitmakerStudio(int workspace, const char* productName);

#ifndef HITMAKER_WORKSPACE
#define HITMAKER_WORKSPACE -1
#define HITMAKER_PRODUCT "HITMAKER Music Generator Suite"
#endif

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() {
    return createHitmakerStudio(HITMAKER_WORKSPACE, HITMAKER_PRODUCT);
}

#include "PedalboardView.h"

namespace {
using namespace juce;
class PedalProcessor final : public AudioProcessor {
public:
    PedalProcessor() : AudioProcessor(BusesProperties()
        .withInput("Input",AudioChannelSet::stereo(),true)
        .withOutput("Output",AudioChannelSet::stereo(),true)) {}
    const String getName() const override { return "HITMAKER Pedalboard"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 8.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const String getProgramName(int) override { return {}; }
    void changeProgramName(int,const String&) override {}
    bool isBusesLayoutSupported(const BusesLayout& layout) const override {
        const auto input=layout.getMainInputChannelSet(), output=layout.getMainOutputChannelSet();
        return input==output && (input==AudioChannelSet::mono() || input==AudioChannelSet::stereo());
    }
    void prepareToPlay(double rate,int) override { board.prepare(rate); }
    void releaseResources() override {}
    void processBlock(AudioBuffer<float>& audio,MidiBuffer&) override {
        ScopedNoDenormals noDenormals;
        if (audio.getNumChannels()==0) return;
        auto* head=getPlayHead();
        board.beginBlock(head ? bgp::dawTempo(head->getPosition()) : 0.0);
        auto* left=audio.getWritePointer(0);
        auto* right=audio.getNumChannels()>1 ? audio.getWritePointer(1) : nullptr;
        for (int i=0;i<audio.getNumSamples();++i) {
            const auto signal=board.process({left[i],right ? right[i] : left[i]});
            left[i]=float(right ? signal[0] : (signal[0]+signal[1])*0.5);
            if (right) right[i]=float(signal[1]);
        }
    }
    bool hasEditor() const override { return true; }
    AudioProcessorEditor* createEditor() override {
        struct Editor final : AudioProcessorEditor {
            explicit Editor(PedalProcessor& owner) : AudioProcessorEditor(owner),view(owner.board,false) {
                addAndMakeVisible(view);
                setResizable(true,true);
                setResizeLimits(720,420,2400,1400);
               #if JUCE_MAC
                if (const auto* display=Desktop::getInstance().getDisplays().getPrimaryDisplay()) {
                    const auto area=display->userArea;
                    const auto scale=std::clamp(std::min(area.getWidth()/1600.0,(area.getHeight()-72)/830.0),.51,1.);
                    setSize(roundToInt(1600*scale),roundToInt(830*scale));
                } else
               #endif
                setSize(1600,830);
            }
            void resized() override { view.setBounds(getLocalBounds()); }
            bgp::PedalboardView view;
        };
        return new Editor(*this);
    }
    void getStateInformation(MemoryBlock& data) override {
        XmlElement xml("HitmakerPedalboard");
        board.save(xml);
        copyXmlToBinary(xml,data);
    }
    void setStateInformation(const void* data,int size) override {
        if (const auto xml=getXmlFromBinary(data,size); xml && xml->hasTagName("HitmakerPedalboard")) board.restore(*xml);
    }
private:
    bgp::Pedalboard board{*this};
};
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new PedalProcessor(); }

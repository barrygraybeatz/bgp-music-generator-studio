#include "PedalboardView.h"

namespace {
using namespace juce;
class PedalProcessor final : public AudioProcessor {
public:
    PedalProcessor() : AudioProcessor(BusesProperties()
        .withInput("Input",AudioChannelSet::stereo(),true)
        .withOutput("Output",AudioChannelSet::stereo(),true)) {}
    const String getName() const override { return "HITMAKR Tone Vault"; }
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
    void prepareToPlay(double rate,int) override { sampleRate=rate; board.prepare(rate); }
    void releaseResources() override {}
    void processBlock(AudioBuffer<float>& audio,MidiBuffer&) override {
        ScopedNoDenormals noDenormals;
        if (audio.getNumChannels()==0) return;
        auto* head=getPlayHead();
        const auto tempo=head ? bgp::dawTempo(head->getPosition()) : 0.0;
        hostTempo.store(tempo);
        board.beginBlock(tempo);
        const bool generated=board.generatedChainEnabled().get();
        const auto outputSample=[generated](double signal) {
            return float(generated ? bgp::GeneratedFx::limit(signal) : std::clamp(signal,-1.,1.));
        };
        {
            const SpinLock::ScopedTryLockType lock(previewLock);
            if (lock.isLocked() && previewChanged) {
                activePreview.swap(pendingPreview);
                previewPosition=0;
                previewChanged=false;
            }
        }
        auto* left=audio.getWritePointer(0);
        auto* right=audio.getNumChannels()>1 ? audio.getWritePointer(1) : nullptr;
        std::array<float,2> peaks{};
        for (int i=0;i<audio.getNumSamples();++i) {
            const auto signal=board.process({left[i],right ? right[i] : left[i]});
            float previewLeft=0,previewRight=0;
            if (activePreview && previewPosition<activePreview->audio.getNumSamples()) {
                const auto& source=activePreview->audio;
                const auto frame=int(previewPosition);
                const auto next=std::min(frame+1,source.getNumSamples()-1);
                const float fraction=float(previewPosition-frame);
                const auto sample=[&](int channel) {
                    const auto a=source.getSample(channel,frame);
                    return a+(source.getSample(channel,next)-a)*fraction;
                };
                previewLeft=sample(0);
                previewRight=sample(source.getNumChannels()-1);
                previewPosition+=activePreview->rate/sampleRate;
            }
            const auto gain=board.nextOutputGain();
            const auto leftSignal=right ? signal[0]+previewLeft : (signal[0]+signal[1]+previewLeft+previewRight)*.5;
            left[i]=outputSample(leftSignal*gain);
            if (right) right[i]=outputSample((signal[1]+previewRight)*gain);
            peaks[0]=std::max(peaks[0],std::abs(left[i]));
            peaks[1]=std::max(peaks[1],std::abs(right ? right[i] : left[i]));
        }
        board.publishOutputPeaks(peaks);
    }
    bool hasEditor() const override { return true; }
    AudioProcessorEditor* createEditor() override {
        struct Editor final : AudioProcessorEditor {
            explicit Editor(PedalProcessor& owner) : AudioProcessorEditor(owner),view(owner.board,false) {
                addAndMakeVisible(view);
                auto token=std::weak_ptr<int>(owner.lifetime);
                view.enableLoopTools([token,&owner](std::unique_ptr<bgp::PedalLoopAudio> preview) {
                    if (token.lock()) owner.setPreview(std::move(preview));
                },[&owner] { return owner.hostTempo.load(); });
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
    void setPreview(std::unique_ptr<bgp::PedalLoopAudio> preview) {
        const SpinLock::ScopedLockType lock(previewLock);
        pendingPreview.swap(preview);
        previewChanged=true;
    }
    bgp::Pedalboard board{*this};
    std::shared_ptr<int> lifetime=std::make_shared<int>(0);
    SpinLock previewLock;
    std::unique_ptr<bgp::PedalLoopAudio> pendingPreview,activePreview;
    double sampleRate=44100,previewPosition=0;
    std::atomic<double> hostTempo{0};
    bool previewChanged=false;
};
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new PedalProcessor(); }

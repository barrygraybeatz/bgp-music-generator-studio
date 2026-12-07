#include <juce_audio_utils/juce_audio_utils.h>
#include <android/log.h>
#include <array>

juce::AudioProcessor* createHitmakerStudio(int workspace, const char* name);
juce::AudioProcessor* createHitmakerPedalboard();
void openHitmakerHiHats(juce::AudioProcessorEditor& editor);
void playHitmakerPedalFile(juce::AudioProcessor&, const juce::File&);

namespace {
struct Workspace {
    const char* name;
    int editor;
};
constexpr std::array<Workspace, 9> workspaces{{
    {"Synthesizer",17}, {"Drums",8}, {"Hi-Hats",2}, {"MIDI",2}, {"Melody",102},
    {"Chords",1}, {"Arp",11}, {"808",6}, {"Sampler",19}
}};
constexpr int pedalboard = int(workspaces.size());

class InstrumentPlayer final : public juce::AudioProcessorPlayer {
public:
    void audioDeviceIOCallbackWithContext(const float* const* inputs, int inputCount,
        float* const* outputs, int outputCount, int frames,
        const juce::AudioIODeviceCallbackContext& context) override {
        juce::AudioProcessorPlayer::audioDeviceIOCallbackWithContext(inputs,inputCount,
            outputs,outputCount,frames,context);
        if (heard.load(std::memory_order_relaxed) || outputCount==0 || outputs[0]==nullptr) return;
        if (juce::FloatVectorOperations::findMinAndMax(outputs[0],frames).getLength()>0.001f)
            heard.store(true,std::memory_order_relaxed);
    }
    std::atomic<bool> heard{false};
};

class Handheld final : public juce::Component, private juce::Timer, private juce::ComponentListener {
public:
    Handheld() {
        setOpaque(true);
        for (int i=0; i<=pedalboard; ++i) {
            auto& button=tabs[size_t(i)];
            button.setButtonText(i==pedalboard ? "Pedalboard" : workspaces[size_t(i)].name);
            button.setClickingTogglesState(false);
            button.onClick=[this,i] { open(i); };
            button.setEnabled(false);
            addAndMakeVisible(button);
        }
        info.setText("Installing factory sounds, presets and MIDI…",juce::dontSendNotification);
        info.setJustificationType(juce::Justification::centred);
        info.setFont(juce::FontOptions(21.0f));
        addAndMakeVisible(info);
        addChildComponent(editorArea);
        pedalPreview.setButtonText("Play factory WAV");
        pedalPreview.onClick=[this] { playPedalPreview(); };
        addChildComponent(pedalPreview);
        pedalImport.setButtonText("Open WAV");
        pedalImport.onClick=[this] {
            chooser=std::make_unique<juce::FileChooser>("Open a WAV for the Pedalboard",juce::File{},"*.wav");
            chooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                [safe=juce::Component::SafePointer<Handheld>(this)](const juce::FileChooser& dialog) {
                    if (safe && safe->active==pedalboard)
                        safe->playPedalPreview(dialog.getURLResult());
                });
        };
        addChildComponent(pedalImport);
        startTimerHz(4);
    }

    ~Handheld() override {
        audio.removeAudioCallback(&player);
        audio.removeMidiInputDeviceCallback({}, &player);
        player.setProcessor(nullptr);
        if (editor) editor->removeComponentListener(this);
        editor.reset();
    }

    void paint(juce::Graphics& graphics) override { graphics.fillAll(juce::Colour(0xff16171a)); }

    void resized() override {
        auto area=getLocalBounds().reduced(4);
        auto row=area.removeFromTop(44);
        for (size_t i=0;i<tabs.size();++i)
            tabs[i].setBounds(row.removeFromLeft(row.getWidth()/int(tabs.size()-i)).reduced(2));
        if (active==pedalboard) {
            auto controls=area.removeFromTop(38);
            pedalPreview.setBounds(controls.removeFromLeft(170).reduced(2));
            pedalImport.setBounds(controls.removeFromLeft(125).reduced(2));
        }
        info.setBounds(area.reduced(24));
        editorArea.setBounds(area);
        fitEditor();
    }

private:
    static juce::File dataFiles() {
        return juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory).getChildFile("files");
    }

    void fitEditor() {
        if (!editor || editorArea.getWidth()<=0 || editorArea.getHeight()<=0) return;
        const auto width=editor->getWidth(), height=editor->getHeight();
        if (width<=0 || height<=0) return;
        const float scale=std::min(float(editorArea.getWidth())/width,float(editorArea.getHeight())/height);
        editor->setTransform(juce::AffineTransform::scale(scale).translated(
            (editorArea.getWidth()-width*scale)*0.5f,(editorArea.getHeight()-height*scale)*0.5f));
    }

    void componentMovedOrResized(juce::Component&,bool,bool resizedComponent) override {
        if (resizedComponent) fitEditor();
    }

    void timerCallback() override {
        if (active>=0) {
            if (!loggedOutput && player.heard.load(std::memory_order_relaxed)) {
                __android_log_print(ANDROID_LOG_INFO,"HITMAKER","Nonzero audio output from %s",
                    tabs[size_t(active)].getButtonText().toRawUTF8());
                loggedOutput=true;
            }
            return;
        }
        const auto storage=dataFiles();
        const auto failure=storage.getChildFile("factory-install-error.txt");
        if (failure.existsAsFile()) {
            info.setText("Factory sounds could not install. "+failure.loadFileAsString(),juce::dontSendNotification);
            return;
        }
        if (!storage.getChildFile("Factory Content/.complete").existsAsFile()) return;
        const auto error=audio.initialise(0,2,nullptr,true);
        if (error.isNotEmpty()) {
            info.setText("Audio could not open. "+error,juce::dontSendNotification);
            stopTimer();
            return;
        }
        for (const auto& input : juce::MidiInput::getAvailableDevices())
            audio.setMidiInputDeviceEnabled(input.identifier,true);
        audio.addMidiInputDeviceCallback({}, &player);
        audio.addAudioCallback(&player);
        info.setVisible(false);
        editorArea.setVisible(true);
        for (auto& tab : tabs) tab.setEnabled(true);
        open(0);
    }

    void open(int index) {
        if (index==active) return;
        chooser.reset();
        player.setProcessor(nullptr);
        if (editor) editor->removeComponentListener(this);
        editor.reset();
        if (active==pedalboard) playHitmakerPedalFile(*processors[size_t(active)],{});
        auto& processor=processors[size_t(index)];
        if (!processor) {
            if (index==pedalboard) processor.reset(createHitmakerPedalboard());
            else {
                const auto item=workspaces[size_t(index)];
                processor.reset(createHitmakerStudio(item.editor,item.name));
            }
        }
        editor.reset(processor->createEditorIfNeeded());
        if (!editor) return;
        if (index==2) openHitmakerHiHats(*editor);
        editorArea.addAndMakeVisible(*editor);
        editor->addComponentListener(this);
        active=index;
        player.heard.store(false,std::memory_order_relaxed);
        loggedOutput=false;
        player.setProcessor(processor.get());
        pedalPreview.setVisible(index==pedalboard);
        pedalImport.setVisible(index==pedalboard);
        for (size_t i=0;i<tabs.size();++i) tabs[i].setToggleState(int(i)==index,juce::dontSendNotification);
        resized();
        __android_log_print(ANDROID_LOG_INFO,"HITMAKER","Opened desktop editor: %s",
            tabs[size_t(index)].getButtonText().toRawUTF8());
    }

    void playPedalPreview(juce::URL source={}) {
        auto file=source.isLocalFile() ? source.getLocalFile() : juce::File{};
        if (source.isEmpty()) {
            for (const auto& entry : juce::RangedDirectoryIterator(
                     dataFiles().getChildFile("Factory Content/Sounds"),true,"*.wav")) {
                file=entry.getFile();
                break;
            }
        } else if (file==juce::File{}) {
            auto stream=juce::AndroidDocument::fromDocument(source).createInputStream();
            file=dataFiles().getChildFile("pedal-preview.wav");
            playHitmakerPedalFile(*processors[size_t(pedalboard)],{});
            if (!stream || (file.exists() && !file.deleteFile())) return;
            juce::FileOutputStream output(file);
            if (!output.openedOk() || output.writeFromInputStream(*stream,256*1024*1024+1)>256*1024*1024
                || !stream->isExhausted()) return;
            output.flush();
        }
        if (file.existsAsFile()) playHitmakerPedalFile(*processors[size_t(pedalboard)],file);
    }

    juce::AudioDeviceManager audio;
    InstrumentPlayer player;
    std::array<std::unique_ptr<juce::AudioProcessor>,pedalboard+1> processors;
    std::array<juce::TextButton,pedalboard+1> tabs;
    juce::Component editorArea;
    std::unique_ptr<juce::AudioProcessorEditor> editor;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::Label info;
    juce::TextButton pedalPreview, pedalImport;
    int active=-1;
    bool loggedOutput=false;
};

class Application final : public juce::JUCEApplication {
public:
    const juce::String getApplicationName() override { return "HITMAKER G Cloud"; }
    const juce::String getApplicationVersion() override { return "1.0 QA"; }
    void initialise(const juce::String&) override {
        window=std::make_unique<juce::DocumentWindow>(getApplicationName(),juce::Colours::black,0);
        window->setContentOwned(new Handheld(),false);
        window->setFullScreen(true);
        window->setVisible(true);
        juce::Desktop::getInstance().setKioskModeComponent(window.get(),false);
    }
    void shutdown() override {
        juce::Desktop::getInstance().setKioskModeComponent(nullptr);
        window.reset();
    }
private:
    std::unique_ptr<juce::DocumentWindow> window;
};
}
START_JUCE_APPLICATION(Application)

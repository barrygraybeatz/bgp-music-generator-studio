#include "Engine.h"
#include <juce_audio_utils/juce_audio_utils.h>
#include <algorithm>
#include <atomic>

namespace {
using namespace juce;
constexpr int maxNotes = 2048;

class Studio final : public AudioProcessor {
public:
    Studio() : AudioProcessor(BusesProperties().withOutput("Stereo", AudioChannelSet::stereo(), true)) {
        pattern = bgp::generate(settings);
        publish();
    }
    bgp::Settings settings;
    bgp::Pattern pattern;
    std::atomic<bool> playing{false}, loop{true};
    std::atomic<int> cursor{-1};

    void publish(bool restart = true) {
        const SpinLock::ScopedLockType guard(exchange);
        snapshot = settings;
        count = std::min(int(pattern.size()), maxNotes);
        std::copy_n(pattern.begin(), count, pending.begin());
        std::sort(pending.begin(), pending.begin() + count, [](auto a, auto b) { return a.step < b.step; });
        ++revision;
        if (restart) ++patternRevision;
    }

    const String getName() const override { return "B-G-P Music Generator Studio"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.21; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const String getProgramName(int) override { return {}; }
    void changeProgramName(int, const String&) override {}
    bool isBusesLayoutSupported(const BusesLayout& layout) const override {
        return layout.getMainOutputChannelSet() == AudioChannelSet::stereo();
    }
    void prepareToPlay(double sampleRate, int) override {
        rate = sampleRate;
        (void) bgp::voice(bgp::melody, 60, 0, 0, 0);
        resetPlayback();
        keys = {};
    }
    void releaseResources() override {}
    bool hasEditor() const override { return true; }
    AudioProcessorEditor* createEditor() override;

    void processBlock(AudioBuffer<float>& buffer, MidiBuffer& midi) override {
        ScopedNoDenormals noDenormals;
        {
            const SpinLock::ScopedTryLockType guard(exchange);
            if (guard.isLocked() && applied != revision) {
                activeSettings = snapshot;
                activeCount = count;
                std::copy_n(pending.begin(), count, active.begin());
                mix = bgp::mixFor(activeSettings);
                if (appliedPattern != patternRevision) {
                    resetPlayback();
                    appliedPattern = patternRevision;
                }
                applied = revision;
            }
        }
        const double stepSize = rate * 15.0 / activeSettings.tempo;
        const int64_t total = int64_t(stepSize * activeSettings.bars * 16);
        bool run = playing.load();
        if (!run) resetPlayback();
        auto event = midi.begin();
        const auto finish = midi.end();
        auto* left = buffer.getWritePointer(0);
        auto* right = buffer.getWritePointer(1);
        for (int i = 0; i < buffer.getNumSamples(); ++i) {
            while (event != finish && (*event).samplePosition <= i) {
                auto m = *event++;
                if (m.numBytes >= 3) {
                    int kind = m.data[0] & 240;
                    int pitch = m.data[1] & 127;
                    if (kind == 144 && m.data[2]) keys[pitch] = {0, 0, m.data[2] / 127.0, true};
                    if (kind == 128 || (kind == 144 && !m.data[2])) keys[pitch].held = false;
                    if (kind == 176 && (m.data[1] == 120 || m.data[1] == 123)) keys = {};
                }
            }
            std::array<double, 2> value{};
            if (run) {
                while (first < activeCount) {
                    auto n = active[first];
                    if (frame < int64_t((n.step + n.length) * stepSize + 0.21 * rate)) break;
                    ++first;
                }
                for (int j = first; j < activeCount; ++j) {
                    auto n = active[j];
                    double age = ((frame - int64_t(n.step * stepSize)) / rate);
                    double released = std::max(0.0, age - n.length * stepSize / rate);
                    if (age < 0) break;
                    if (released < 0.21 && (mix[n.role][0] || mix[n.role][1])) {
                        auto sample = bgp::voice(n.role, n.pitch, age, released,
                                                 n.velocity / 127.0, activeSettings.genre);
                        value[0] += sample * mix[n.role][0];
                        value[1] += sample * mix[n.role][1];
                    }
                }
                if (++frame >= total) {
                    resetPlayback();
                    if (!loop.load()) { run = false; playing.store(false); }
                }
            }
            for (int pitch = 0; pitch < 128; ++pitch) {
                auto& key = keys[pitch];
                if (key.velocity == 0) continue;
                auto sample = bgp::voice(bgp::melody, pitch, key.age, key.release,
                                         key.velocity, activeSettings.genre);
                value[0] += sample * mix[bgp::melody][0];
                value[1] += sample * mix[bgp::melody][1];
                key.age += 1 / rate;
                if (!key.held && (key.release += 1 / rate) >= 0.0625) key.velocity = 0;
            }
            left[i] = float(std::clamp(value[0], -1.0, 1.0));
            right[i] = float(std::clamp(value[1], -1.0, 1.0));
        }
        cursor.store(run ? int(frame / stepSize) : -1);
    }

    void getStateInformation(MemoryBlock& data) override {
        bgp::Settings saved;
        bgp::Pattern notes;
        notes.reserve(maxNotes);
        {
            const SpinLock::ScopedLockType guard(exchange);
            saved = snapshot;
            notes.assign(pending.begin(), pending.begin() + count);
        }
        XmlElement xml("BGPProject");
        xml.setAttribute("version", 1);
        xml.setAttribute("key", saved.key); xml.setAttribute("scale", saved.scale);
        xml.setAttribute("bars", saved.bars); xml.setAttribute("tempo", saved.tempo);
        xml.setAttribute("density", saved.density);
        xml.setAttribute("genre", saved.genre);
        xml.setAttribute("muted", int(saved.muted));
        xml.setAttribute("solo", int(saved.solo));
        for (int i = 0; i < bgp::tracks; ++i) {
            xml.setAttribute("gain" + String(i), saved.gain[i]);
            xml.setAttribute("pan" + String(i), saved.pan[i]);
        }
        xml.setAttribute("seed", String(int64(saved.seed))); xml.setAttribute("mask", int(saved.mask));
        for (auto n : notes) {
            auto* child = xml.createNewChildElement("Note");
            child->setAttribute("step", n.step); child->setAttribute("length", n.length);
            child->setAttribute("pitch", n.pitch); child->setAttribute("velocity", n.velocity);
            child->setAttribute("role", n.role);
        }
        copyXmlToBinary(xml, data);
    }
    void setStateInformation(const void* data, int size) override { restore(data, size); }
    bool restore(const void* data, int size) {
        auto xml = getXmlFromBinary(data, size);
        if (!xml || !xml->hasTagName("BGPProject") || xml->getIntAttribute("version") != 1) return false;
        bgp::Settings restored;
        restored.key = xml->getIntAttribute("key"); restored.scale = xml->getIntAttribute("scale");
        restored.bars = xml->getIntAttribute("bars"); restored.tempo = xml->getIntAttribute("tempo");
        restored.density = xml->getIntAttribute("density");
        restored.genre = xml->getIntAttribute("genre", 0);
        restored.muted = unsigned(xml->getIntAttribute("muted", 0));
        restored.solo = unsigned(xml->getIntAttribute("solo", 0));
        for (int i = 0; i < bgp::tracks; ++i) {
            restored.gain[i] = xml->getIntAttribute("gain" + String(i), 100);
            restored.pan[i] = xml->getIntAttribute("pan" + String(i), 0);
        }
        restored.seed = uint32_t(xml->getStringAttribute("seed").getLargeIntValue());
        restored.mask = unsigned(xml->getIntAttribute("mask"));
        if (!bgp::valid(restored) || xml->getNumChildElements() > maxNotes) return false;
        bgp::Pattern notes;
        for (auto* child : xml->getChildIterator()) {
            bgp::Note n{child->getIntAttribute("step"), child->getIntAttribute("length"),
                        child->getIntAttribute("pitch"), child->getIntAttribute("velocity"),
                        child->getIntAttribute("role")};
            if (!child->hasTagName("Note") || !bgp::valid(restored,n)) return false;
            notes.push_back(n);
        }
        settings = restored;
        pattern = std::move(notes);
        publish();
        return true;
    }
private:
    struct Key { double age, release, velocity; bool held; };
    std::array<Key, 128> keys{};
    SpinLock exchange;
    std::array<bgp::Note, maxNotes> pending{}, active{};
    bgp::Settings snapshot, activeSettings;
    int count = 0, activeCount = 0;
    uint64_t revision = 0, applied = 0, patternRevision = 0, appliedPattern = 0;
    bgp::Mix mix{};
    int64_t frame = 0;
    double rate = 44100;
    int first = 0;
    void resetPlayback() { frame = 0; first = 0; }
};

class Roll final : public Component, private Timer {
public:
    explicit Roll(Studio& p) : studio(p) { startTimerHz(24); }
    void paint(Graphics& g) override {
        auto bounds = getLocalBounds().toFloat();
        g.fillAll(Colour(0xff151515));
        float width = bounds.getWidth() / (studio.settings.bars * 16);
        float row = bounds.getHeight() / 128;
        for (int p = 0; p < 128; ++p) {
            if (p % 12 == 0) {
                g.setColour(Colour(0xff393023));
                g.drawHorizontalLine(int((127 - p) * row), 0, bounds.getWidth());
            }
        }
        for (int bar = 0; bar < studio.settings.bars; ++bar) {
            g.setColour(Colour(0xff806020));
            g.drawVerticalLine(int(bar * 16 * width), 0, bounds.getHeight());
        }
        const uint32_t colors[] = {0xffd71920,0xfff5d77b,0xffee963a,0xff4599fa,0xffaf72dd,0xffc99bf0};
        for (auto n : studio.pattern) {
            g.setColour(Colour(colors[n.role]));
            g.fillRoundedRectangle(n.step * width, (127 - n.pitch) * row,
                                   std::max(1.0f,n.length * width - 1), std::max(2.0f,row - 0.5f), 1);
        }
        const int position = studio.cursor.load();
        if (position >= 0) {
            g.setColour(Colours::white);
            g.drawVerticalLine(int(position * width), 0, bounds.getHeight());
        }
    }
    std::function<void()> beforeEdit;
    void mouseDown(const MouseEvent& event) override {
        originStep = stepAt(event.x);
        originPitch = pitchAt(event.y);
        selected = -1;
        edited = false;
        auto& notes = studio.pattern;
        auto found = std::find_if(notes.begin(),notes.end(), [&](auto n) {
            return n.pitch == originPitch && originStep >= n.step && originStep < n.step + n.length;
        });
        if (event.mods.isRightButtonDown()) {
            if (found != notes.end()) {
                beforeEdit();
                notes.erase(found);
                studio.publish();
            }
        } else if (found != notes.end()) {
            selected = int(found - notes.begin());
            original = *found;
            resizing = event.mods.isShiftDown();
        } else if (notes.size() < maxNotes) {
            beforeEdit();
            notes.push_back({originStep,1,originPitch,96,bgp::melody});
            studio.publish();
        }
        repaint();
    }
    void mouseDrag(const MouseEvent& event) override {
        if (selected < 0 || selected >= int(studio.pattern.size())) return;
        const int delta = stepAt(event.x) - originStep;
        const int pitchDelta = pitchAt(event.y) - originPitch;
        if (!edited) {
            if (!delta && !pitchDelta) return;
            beforeEdit();
            edited = true;
        }
        auto& note = studio.pattern[size_t(selected)];
        note = original;
        if (resizing) {
            note.length = jlimit(1, studio.settings.bars * 16 - note.step, original.length + delta);
        } else {
            note.step = jlimit(0,studio.settings.bars * 16 - note.length,original.step + delta);
            note.pitch = jlimit(0,127,original.pitch + pitchDelta);
        }
        studio.publish();
        repaint();
    }
private:
    Studio& studio;
    int selected = -1, originStep = 0, originPitch = 0;
    bgp::Note original{};
    bool edited = false, resizing = false;
    int pitchAt(int y) const { return jlimit(0,127,127 - y * 128 / std::max(1,getHeight())); }
    int stepAt(int x) const {
        const int steps = studio.settings.bars * 16;
        return jlimit(0,steps - 1,x * steps / std::max(1,getWidth()));
    }
    void timerCallback() override { repaint(); }
};

class Editor final : public AudioProcessorEditor {
public:
    explicit Editor(Studio& p) : AudioProcessorEditor(p), studio(p), roll(p) {
        getLookAndFeel().setColour(TextButton::buttonColourId, Colour(0xff202020));
        getLookAndFeel().setColour(TextButton::textColourOffId, Colour(0xfff2f2f2));
        for (auto* component : std::initializer_list<Component*>{&roll,&generate,&play,&stop,&loop,&key,
             &scale,&bars,&tempo,&mode,&genre,&undo,&redo,&save,&load,&midi,&wave,&status}) addAndMakeVisible(component);
        StringArray keys{"C","C♯","D","E♭","E","F","F♯","G","A♭","A","B♭","B"};
        key.addItemList(keys, 1);
        for (auto* name : bgp::scaleNames) scale.addItem(name, scale.getNumItems() + 1);
        mode.addItemList({"Full Beat","Chords","Melody","Hybrid","Bass and 808","Drum Generator",
                          "Percussion Generator"}, 1);
        mode.setSelectedId(1);
        for (auto* name : bgp::genreNames) genre.addItem(name, genre.getNumItems() + 1);
        genre.onChange = [this] { tempo.setValue(bgp::genreTempo(genre.getSelectedId() - 1)); };
        const char* trackNames[] = {"Chords","Melody","Counter","Bass","Drums","Percussion"};
        for (int i = 0; i < bgp::tracks; ++i) {
            auto& strip = mixer[i];
            for (auto* component : std::initializer_list<Component*>{&strip.name,&strip.gain,&strip.pan,
                 &strip.mute,&strip.solo}) addAndMakeVisible(component);
            strip.name.setText(trackNames[i],dontSendNotification);
            strip.gain.setRange(0,150,1);
            strip.gain.setTextBoxStyle(Slider::TextBoxRight,false,44,20);
            strip.gain.setTextValueSuffix("%");
            strip.gain.setName("Volume");
            strip.pan.setRange(-100,100,1);
            strip.pan.setTextBoxStyle(Slider::TextBoxRight,false,44,20);
            strip.pan.setName("Pan");
            auto update = [this,i] {
                const auto& controls = mixer[i];
                auto& s = studio.settings;
                s.gain[i] = int(controls.gain.getValue());
                s.pan[i] = int(controls.pan.getValue());
                unsigned bit = 1u << i;
                s.muted = (s.muted & ~bit) | (controls.mute.getToggleState() ? bit : 0);
                s.solo = (s.solo & ~bit) | (controls.solo.getToggleState() ? bit : 0);
                studio.publish(false);
            };
            strip.gain.onValueChange = update;
            strip.pan.onValueChange = update;
            strip.mute.onClick = update;
            strip.solo.onClick = update;
        }
        bars.setRange(4,32,1); bars.setTextValueSuffix(" bars");
        tempo.setRange(40,240,1); tempo.setTextValueSuffix(" BPM");
        syncSettings();
        loop.setToggleState(true,dontSendNotification);
        loop.onClick = [this] { studio.loop.store(loop.getToggleState()); };
        generate.setColour(TextButton::buttonColourId,Colour(0xff8b0000));
        roll.beforeEdit = [this] { checkpoint(); };
        undo.onClick = [this] { restoreHistory(history, future); };
        redo.onClick = [this] { restoreHistory(future, history); };
        generate.onClick = [this] {
            checkpoint();
            auto& s = studio.settings;
            s.key = key.getSelectedId() - 1; s.scale = scale.getSelectedId() - 1;
            s.bars = int(bars.getValue()); s.tempo = int(tempo.getValue());
            const unsigned masks[] = {63,1,2,7,8,16,32};
            s.mask = masks[mode.getSelectedId() - 1];
            s.genre = genre.getSelectedId() - 1;
            ++s.seed;
            studio.pattern = bgp::generate(s);
            studio.publish();
        };
        play.onClick = [this] { studio.playing.store(true); };
        stop.onClick = [this] { studio.playing.store(false); };
        for (auto* button : {&save,&load,&midi,&wave})
            button->onClick = [this,button] { selectFile(button); };
        setResizable(true,true);
        setResizeLimits(800,500,3200,2000);
        setSize(1600,1000);
    }
    void paint(Graphics& g) override {
        g.fillAll(Colour(0xff080808));
        g.setGradientFill(ColourGradient(Colour(0xfff5d77b),0,20,Colour(0xff806020),0,85,false));
        g.setFont(Font(FontOptions(56).withStyle("Bold")));
        g.drawText("B-G-P",20,12,getWidth()-40,66,Justification::centred);
        g.setColour(Colour(0xffd4af37));
        g.setFont(Font(FontOptions(17).withStyle("Bold")));
        g.drawText("MUSIC GENERATOR STUDIO",20,80,getWidth()-40,28,Justification::centred);
    }
    void resized() override {
        auto area = getLocalBounds().reduced(20);
        area.removeFromTop(96);
        auto settings = area.removeFromTop(38);
        int columns = 6;
        for (auto* component : std::initializer_list<Component*>{&mode,&genre,&key,&scale,&bars,&tempo})
            component->setBounds(settings.removeFromLeft(settings.getWidth() / columns--).reduced(3));
        auto tools = area.removeFromTop(60);
        generate.setBounds(tools.withSizeKeepingCentre(200,48));
        for (auto* component : std::initializer_list<Component*>{&play,&stop,&loop,&undo,&redo})
            component->setBounds(tools.removeFromLeft(50).reduced(1,9));
        for (auto* component : {&wave,&midi,&load,&save})
            component->setBounds(tools.removeFromRight(68).reduced(2,9));
        status.setBounds(area.removeFromBottom(25));
        auto console = area.removeFromBottom(110);
        for (int i = 0; i < bgp::tracks; ++i) {
            auto stripBounds = console.removeFromLeft(console.getWidth() / (bgp::tracks - i)).reduced(4,1);
            auto& strip = mixer[i];
            strip.name.setBounds(stripBounds.removeFromTop(20));
            strip.gain.setBounds(stripBounds.removeFromTop(25));
            strip.pan.setBounds(stripBounds.removeFromTop(25));
            auto toggles = stripBounds.removeFromTop(26);
            strip.mute.setBounds(toggles.removeFromLeft(toggles.getWidth() / 2));
            strip.solo.setBounds(toggles);
        }
        roll.setBounds(area.reduced(3));
    }
private:
    struct Strip {
        Label name;
        Slider gain, pan;
        ToggleButton mute{"Mute"}, solo{"Solo"};
    };
    std::array<Strip, bgp::tracks> mixer;
    struct Edit { bgp::Settings settings; bgp::Pattern pattern; };
    std::vector<Edit> history, future;
    void checkpoint() {
        if (history.size() == 64) history.erase(history.begin());
        history.push_back({studio.settings,studio.pattern});
        future.clear();
    }
    void restoreHistory(std::vector<Edit>& from, std::vector<Edit>& to) {
        if (from.empty()) return;
        to.push_back({studio.settings,studio.pattern});
        studio.settings = from.back().settings;
        studio.pattern = std::move(from.back().pattern);
        from.pop_back();
        studio.publish();
        syncSettings();
    }
    void syncSettings() {
        genre.setSelectedId(studio.settings.genre + 1,dontSendNotification);
        key.setSelectedId(studio.settings.key + 1,dontSendNotification);
        scale.setSelectedId(studio.settings.scale + 1,dontSendNotification);
        const unsigned masks[] = {63,1,2,7,8,16,32};
        auto found = std::find(std::begin(masks),std::end(masks),studio.settings.mask);
        mode.setSelectedId(found == std::end(masks) ? 1 : int(found - std::begin(masks)) + 1,
                           dontSendNotification);
        bars.setValue(studio.settings.bars,dontSendNotification);
        tempo.setValue(studio.settings.tempo,dontSendNotification);
        for (int i = 0; i < bgp::tracks; ++i) {
            auto& strip = mixer[i];
            strip.gain.setValue(studio.settings.gain[i],dontSendNotification);
            strip.pan.setValue(studio.settings.pan[i],dontSendNotification);
            strip.mute.setToggleState(studio.settings.muted & (1u << i),dontSendNotification);
            strip.solo.setToggleState(studio.settings.solo & (1u << i),dontSendNotification);
        }
    }
    void selectFile(TextButton* button) {
        const bool reading = button == &load;
        const String suffix = button == &midi ? ".mid" : button == &wave ? ".wav" : ".bgp";
        chooser = std::make_unique<FileChooser>(button->getButtonText(), File{}, "*" + suffix);
        chooser->launchAsync((reading ? FileBrowserComponent::openMode :
            FileBrowserComponent::saveMode | FileBrowserComponent::warnAboutOverwriting)
            | FileBrowserComponent::canSelectFiles, [this,button,suffix,reading](const FileChooser& selected) {
                auto file = selected.getResult();
                if (file == File{}) return;
                if (!reading && !file.hasFileExtension(suffix)) file = file.withFileExtension(suffix);
                bool success = false;
                if (button == &midi || button == &wave) {
                    auto path = std::filesystem::u8path(file.getFullPathName().toStdString());
                    success = button == &midi ? bgp::exportMidi(path,studio.settings,studio.pattern)
                                              : bgp::exportWave(path,studio.settings,studio.pattern);
                } else if (reading) {
                    MemoryBlock data;
                    if (file.getSize() <= 1048576 && file.loadFileAsData(data)
                        && studio.restore(data.getData(),int(data.getSize()))) {
                        history.clear();
                        future.clear();
                        syncSettings();
                        success = true;
                    }
                } else {
                    MemoryBlock data;
                    studio.getStateInformation(data);
                    success = file.replaceWithData(data.getData(),data.getSize());
                }
                status.setText(success ? "Done" : "File operation failed",dontSendNotification);
            });
    }
    Studio& studio;
    Roll roll;
    TextButton generate{"GENERATE MIDI"}, play{"Play"}, stop{"Stop"}, save{"Save"},
               load{"Load"}, midi{"MIDI"}, wave{"WAV"}, undo{"Undo"}, redo{"Redo"};
    ToggleButton loop{"Loop"};
    ComboBox key, scale, mode, genre;
    Slider bars, tempo;
    Label status;
    std::unique_ptr<FileChooser> chooser;
};

AudioProcessorEditor* Studio::createEditor() { return new Editor(*this); }
}
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new Studio; }

#include "Engine.h"
#include "Library.h"
#include "StudioLook.h"
#include "SampleAnalysis.h"
#include <juce_audio_utils/juce_audio_utils.h>
#include <algorithm>
#include <atomic>
#include <cmath>

namespace {
using namespace juce;
constexpr int maxNotes = 2048;

class Studio final : public AudioProcessor {
public:
    Studio() : AudioProcessor(BusesProperties().withOutput("Stereo", AudioChannelSet::stereo(), true)) {
        addParameter(masterVolume = new AudioParameterFloat(
            ParameterID{"masterVolume",1},"Master Volume",NormalisableRange<float>{-60.0f,6.0f,0.1f},0.0f));
        pattern = bgp::generate(settings);
        publish();
    }
    bgp::Settings settings;
    bgp::Pattern pattern;
    std::atomic<bool> playing{false}, loop{true}, hostSync{false};
    std::atomic<int> cursor{-1}, previewPad{-1};
    AudioParameterFloat* masterVolume = nullptr;
    float masterGain() const noexcept { return Decibels::decibelsToGain(masterVolume->get()); }
    bgp::Library library;
    File libraryRoot, kitFolder;
    std::array<File, 16> customSamples;
    std::unique_ptr<bgp::Kit> selectedKit;

    void publishKit() {
        auto next = selectedKit ? std::make_unique<bgp::Kit>(*selectedKit) : nullptr;
        {
            const SpinLock::ScopedLockType guard(exchange);
            pendingKit.swap(next);
            ++kitRevision;
            publishedRoot = libraryRoot;
            publishedFolder = kitFolder;
            publishedSamples = customSamples;
        }
    }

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
        smoothedMaster.reset(rate,0.02);
        smoothedMaster.setCurrentAndTargetValue(masterGain());
    }
    void releaseResources() override {}
    bool hasEditor() const override { return true; }
    AudioProcessorEditor* createEditor() override;

    void processBlock(AudioBuffer<float>& buffer, MidiBuffer& midi) override {
        ScopedNoDenormals noDenormals;
        {
            const SpinLock::ScopedTryLockType guard(exchange);
            if (guard.isLocked() && appliedKit != kitRevision) {
                activeKit.swap(pendingKit);
                appliedKit = kitRevision;
                previewing = -1;
            }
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
        double tempo = activeSettings.tempo;
        bool run = playing.load();
        bool hostDriven = false;
        double hostStep = 0;
        const int steps = activeSettings.bars * bgp::stepsPerBar;
        if (hostSync.load()) {
            if (auto* head = getPlayHead()) {
                if (const auto position = head->getPosition()) {
                    const auto bpm = position->getBpm();
                    const auto ppq = position->getPpqPosition();
                    if (bpm && ppq && std::isfinite(*bpm) && std::isfinite(*ppq)
                        && *bpm >= 1 && *bpm <= 1000) {
                        tempo = *bpm;
                        run = position->getIsPlaying() && *ppq >= 0;
                        hostDriven = true;
                        hostStep = std::fmod(*ppq, steps / 4.0) * 4;
                    }
                }
            }
        }
        const double stepSize = rate * 15.0 / tempo;
        const int64_t total = std::max<int64_t>(1, std::llround(stepSize * steps));
        if (hostDriven != wasHostDriven) resetPlayback();
        wasHostDriven = hostDriven;
        if (run && hostDriven) {
            const auto target = std::min(total - 1, int64_t(std::llround(hostStep * stepSize)));
            if (target < frame || tempo != lastTempo) first = 0;
            frame = target;
        }
        lastTempo = tempo;
        const int requestedPad = previewPad.exchange(-1);
        if (requestedPad >= 0 && requestedPad < 16) {
            previewing = requestedPad;
            previewAge = 0;
        }
        if (!run) resetPlayback();
        auto event = midi.begin();
        const auto finish = midi.end();
        smoothedMaster.setTargetValue(masterGain());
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
                    const auto* pad = activeKit && n.role >= bgp::drums ? activeKit->forNote(n.pitch) : nullptr;
                    const auto duration = pad ? pad->mono.size() / pad->rate : n.length * stepSize / rate + 0.21;
                    if (frame < int64_t(n.step * stepSize + duration * rate)) break;
                    ++first;
                }
                for (int j = first; j < activeCount; ++j) {
                    auto n = active[j];
                    double age = ((frame - int64_t(n.step * stepSize)) / rate);
                    double released = std::max(0.0, age - n.length * stepSize / rate);
                    if (age < 0) break;
                    const auto* pad = activeKit && n.role >= bgp::drums ? activeKit->forNote(n.pitch) : nullptr;
                    if ((pad || released < 0.21) && (mix[n.role][0] || mix[n.role][1])) {
                        auto sample = pad ? 0.25 * pad->at(age) * n.velocity / 127.0
                                          : bgp::voice(n.role,n.pitch,age,released,n.velocity / 127.0,activeSettings.genre,activeSettings.sound);
                        value[0] += sample * mix[n.role][0];
                        value[1] += sample * mix[n.role][1];
                    }
                }
                if (++frame >= total) {
                    resetPlayback();
                    if (!hostDriven && !loop.load()) { run = false; playing.store(false); }
                }
            }
            for (int pitch = 0; pitch < 128; ++pitch) {
                auto& key = keys[pitch];
                if (key.velocity == 0) continue;
                auto sample = bgp::voice(bgp::melody, pitch, key.age, key.release,
                                         key.velocity, activeSettings.genre,activeSettings.sound);
                value[0] += sample * mix[bgp::melody][0];
                value[1] += sample * mix[bgp::melody][1];
                key.age += 1 / rate;
                if (!key.held && (key.release += 1 / rate) >= 0.0625) key.velocity = 0;
            }
            if (previewing >= 0) {
                const auto* pad = activeKit ? &activeKit->pads[size_t(previewing)] : nullptr;
                if (pad && pad->mono.empty()) pad = nullptr;
                const double signal = pad ? 0.25 * pad->at(previewAge)
                    : bgp::voice(bgp::drums,bgp::Kit::notes[size_t(previewing)],previewAge,0,1);
                value[0] += signal;
                value[1] += signal;
                previewAge += 1 / rate;
                if (previewAge >= (pad ? pad->mono.size() / pad->rate : 0.35)) previewing = -1;
            }
            const auto master = smoothedMaster.getNextValue();
            left[i] = float(std::clamp(value[0] * master, -1.0, 1.0));
            right[i] = float(std::clamp(value[1] * master, -1.0, 1.0));
        }
        cursor.store(run ? int(frame / stepSize) : -1);
    }

    void getStateInformation(MemoryBlock& data) override {
        bgp::Settings saved;
        bgp::Pattern notes;
        notes.reserve(maxNotes);
        File root, folder;
        std::array<File, 16> samples;
        {
            const SpinLock::ScopedLockType guard(exchange);
            saved = snapshot;
            root = publishedRoot;
            folder = publishedFolder;
            samples = publishedSamples;
            notes.assign(pending.begin(), pending.begin() + count);
        }
        XmlElement xml("BGPProject");
        xml.setAttribute("version", 1);
        xml.setAttribute("hostSync", hostSync.load());
        xml.setAttribute("masterVolumeDb",double(masterVolume->get()));
        xml.setAttribute("libraryRoot", root.getFullPathName());
        xml.setAttribute("kitFolder", folder.getFullPathName());
        for (int i = 0; i < 16; ++i)
            if (samples[i] != File{}) xml.setAttribute("sample" + String(i), samples[i].getFullPathName());
        xml.setAttribute("key", saved.key); xml.setAttribute("scale", saved.scale);
        xml.setAttribute("bars", saved.bars); xml.setAttribute("tempo", saved.tempo);
        xml.setAttribute("density", saved.density);
        xml.setAttribute("randomness", saved.randomness);
        xml.setAttribute("humanize", saved.humanize);
        xml.setAttribute("groove", saved.groove);
        xml.setAttribute("swing", saved.swing);
        xml.setAttribute("sound", saved.sound);
        xml.setAttribute("length", saved.length);
        xml.setAttribute("velocity", saved.velocity);
        xml.setAttribute("octave", saved.octave);
        xml.setAttribute("complexity", saved.complexity);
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
        restored.randomness = xml->getIntAttribute("randomness",0);
        restored.humanize = xml->getIntAttribute("humanize",0);
        restored.groove = xml->getIntAttribute("groove",0);
        restored.swing = xml->getIntAttribute("swing",0);
        restored.sound = xml->getIntAttribute("sound",-1);
        restored.length = xml->getIntAttribute("length",100);
        restored.velocity = xml->getIntAttribute("velocity",100);
        restored.octave = xml->getIntAttribute("octave",4);
        restored.complexity = xml->getIntAttribute("complexity",-1);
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
        auto restoreFile = [&](const String& name) {
            const auto value = xml->getStringAttribute(name);
            return File::isAbsolutePath(value) ? File(value) : File{};
        };
        libraryRoot = restoreFile("libraryRoot");
        kitFolder = restoreFile("kitFolder");
        String error;
        selectedKit = kitFolder.isDirectory() ? library.readKit(kitFolder, error) : nullptr;
        for (int i = 0; i < 16; ++i) {
            customSamples[i] = restoreFile("sample" + String(i));
            if (!customSamples[i].existsAsFile()) continue;
            if (!selectedKit) selectedKit = std::make_unique<bgp::Kit>();
            library.readSample(customSamples[i], selectedKit->pads[i], error);
        }
        hostSync.store(xml->getBoolAttribute("hostSync",false));
        const double gainDb = xml->getDoubleAttribute("masterVolumeDb",0);
        if (std::isfinite(gainDb))
            masterVolume->setValueNotifyingHost(masterVolume->convertTo0to1(float(std::clamp(gainDb,-60.0,6.0))));
        settings = restored;
        pattern = std::move(notes);
        publishKit();
        publish();
        return true;
    }
private:
    struct Key { double age, release, velocity; bool held; };
    std::array<Key, 128> keys{};
    SpinLock exchange;
    std::unique_ptr<bgp::Kit> pendingKit, activeKit;
    uint64_t kitRevision = 0, appliedKit = 0;
    File publishedRoot, publishedFolder;
    std::array<File, 16> publishedSamples;
    int previewing = -1;
    double previewAge = 0;
    std::array<bgp::Note, maxNotes> pending{}, active{};
    bgp::Settings snapshot, activeSettings;
    int count = 0, activeCount = 0;
    uint64_t revision = 0, applied = 0, patternRevision = 0, appliedPattern = 0;
    bgp::Mix mix{};
    SmoothedValue<float> smoothedMaster{1.0f};
    int64_t frame = 0;
    double rate = 44100;
    int first = 0;
    bool wasHostDriven = false;
    double lastTempo = 0;
    void resetPlayback() { frame = 0; first = 0; }
};

class Roll final : public Component, private Timer {
public:
    explicit Roll(Studio& p) : studio(p) { startTimerHz(24); }
    enum Tool { draw, select, erase };
    Tool tool = draw;
    int division = 1;
    bool snapping = true;
    void quantize() {
        if (studio.pattern.empty() || division == 1) return;
        beforeEdit();
        for (auto& n : studio.pattern)
            n.step = std::min((n.step + division / 2) / division * division,
                              studio.settings.bars * 16 - n.length);
        studio.publish();
    }
    void paint(Graphics& g) override {
        g.fillAll(Colour(0xff080808));
        const auto area = grid();
        const float step = float(area.getWidth()) / (studio.settings.bars * 16);
        const float row = float(area.getHeight()) / pitches;
        if (area.isEmpty()) return;
        const std::array<Colour,6> palette{Colour(0xffe77b86),Colour(0xffde8b53),Colour(0xfff3cb86),
            Colour(0xff6da8ff),Colour(0xff8fb0dd),Colour(0xffdc7cdd)};
        const char* names[] = {"C","C#","D","D#","E","F","F#","G","G#","A","A#","B"};
        g.setFont(FontOptions(float(std::max(8,area.getY()-5))));
        for (int i = 0; i < pitches; ++i) {
            const int pitch = highest - i;
            const int y = area.getY() + int(i * row);
            const int bottom = area.getY() + int((i+1)*row);
            const int height = bottom-y;
            const bool black = String(names[pitch % 12]).endsWithChar('#');
            g.setColour(Colour(black ? 0xff080808 : 0xff222222));
            g.fillRect(area.getX(),y,area.getWidth(),height);
            g.setColour(Colour(0xff303030));
            g.drawHorizontalLine(y,float(area.getX()),float(area.getRight()));
            g.setColour(Colour(0xffe9e5e1));
            g.fillRect(0,y,area.getX()-1,height);
            if (black) {
                g.setColour(Colour(0xff222222));
                g.fillRect(0,y,area.getX()*2/3,height);
            }
            if (pitch % 12 == 0) {
                g.setColour(Colour(0xff222222));
                g.setFont(FontOptions(float(std::max(8,std::min(height+1,13)))).withStyle("Bold"));
                g.drawText("C" + String(pitch/12-1),2,y,area.getX()-6,height,Justification::centredRight);
            }
        }
        for (int i = 0; i < studio.settings.bars * 16; i += std::max(1,std::min(4,division))) {
            const int x = area.getX()+int(i*step);
            g.setColour(Colour(i%16 == 0 ? 0xff777777 : i%4 == 0 ? 0xff3d3d3d : 0xff242424));
            g.drawVerticalLine(x,float(area.getY()),float(getHeight()));
            if (i%16 == 0) {
                g.setColour(Colour(0xfff1eee9));
                g.setFont(FontOptions(float(std::max(9,area.getY()-6))).withStyle("Bold"));
                g.drawText(String(i/16+1),x+3,0,25,area.getY(),Justification::centredLeft);
            }
        }
        g.setColour(Colour(0xff4e4e4e));
        g.drawHorizontalLine(area.getBottom(),0,float(getWidth()));
        g.drawText("VEL",0,area.getBottom(),area.getX(),getHeight()-area.getBottom(),Justification::centred);
        for (size_t i = 0; i < studio.pattern.size(); ++i) {
            const auto n = studio.pattern[i];
            const float x = area.getX()+n.step*step;
            const auto c = palette[size_t(n.role)];
            const int lane = getHeight()-area.getBottom()-3;
            const int velocity = std::max(1,n.velocity*lane/127);
            g.setColour(c);
            g.fillRect(x,float(getHeight()-velocity-2),std::max(1.0f,std::min(7.0f,step-1)),float(velocity));
            if (n.pitch > highest || n.pitch <= highest-pitches) continue;
            Rectangle<float> note(x+1,area.getY()+(highest-n.pitch)*row,
                std::max(1.0f,n.length*step-2),std::max(2.0f,row-1));
            g.setGradientFill(ColourGradient(c.brighter(0.35f),0,note.getY(),c.darker(0.4f),0,note.getBottom(),false));
            g.fillRect(note);
            g.setColour(int(i)==selected ? Colours::white : c.brighter(0.7f));
            g.drawRect(note,0.7f);
        }
        const int position = studio.cursor.load();
        if (position >= 0) {
            const float x = area.getX()+position*step;
            g.setColour(Colour(0x60d6763a));
            g.drawLine(x,float(area.getY()),x,float(getHeight()),5);
            g.setColour(Colour(0xffe9a268));
            g.drawLine(x,float(area.getY()),x,float(getHeight()),1.5f);
        }
    }
    void mouseWheelMove(const MouseEvent&,const MouseWheelDetails& wheel) override {
        if (wheel.deltaY != 0) highest = jlimit(pitches-1,127,highest+(wheel.deltaY>0 ? 4 : -4));
        repaint();
    }
    std::function<void()> beforeEdit;
    void mouseDown(const MouseEvent& event) override {
        if (event.x < grid().getX() || event.y < grid().getY()) return;
        if (event.y >= grid().getBottom()) {
            const auto step = stepAt(event.x,false);
            if (studio.pattern.empty()) return;
            auto note = std::min_element(studio.pattern.begin(),studio.pattern.end(),[step](auto a,auto b) {
                return std::abs(a.step-step)<std::abs(b.step-step);
            });
            if (std::abs(note->step-step)>1) return;
            beforeEdit();
            note->velocity = jlimit(1,127,127*(getHeight()-event.y)/std::max(1,getHeight()-grid().getBottom()));
            studio.publish();
            return;
        }
        originStep = stepAt(event.x,false);
        originPitch = pitchAt(event.y);
        selected = -1;
        edited = false;
        auto& notes = studio.pattern;
        auto found = std::find_if(notes.begin(),notes.end(), [&](auto n) {
            return n.pitch == originPitch && originStep >= n.step && originStep < n.step + n.length;
        });
        if (event.mods.isRightButtonDown() || tool == erase) {
            if (found != notes.end()) {
                beforeEdit();
                notes.erase(found);
                studio.publish();
            }
        } else if (found != notes.end()) {
            selected = int(found - notes.begin());
            original = *found;
            resizing = event.mods.isShiftDown();
        } else if (tool == draw && notes.size() < maxNotes) {
            beforeEdit();
            notes.push_back({stepAt(event.x),1,originPitch,96,bgp::melody});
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
    static constexpr int pitches = 37;
    int highest = 81;
    Rectangle<int> grid() const {
        return getLocalBounds().withTrimmedLeft(std::max(32,getWidth()/12))
            .withTrimmedTop(std::max(17,getHeight()/14)).withTrimmedBottom(std::max(22,getHeight()/8));
    }
    int pitchAt(int y) const {
        return jlimit(0,127,highest-(y-grid().getY())*pitches/std::max(1,grid().getHeight()));
    }
    int stepAt(int x,bool snap = true) const {
        const int steps = studio.settings.bars * 16;
        const int raw = jlimit(0,steps-1,(x-grid().getX())*steps/std::max(1,grid().getWidth()));
        return snap && snapping ? raw/division*division : raw;
    }
    void timerCallback() override { repaint(); }
};

class MidiExportButton final : public TextButton {
public:
    MidiExportButton() : TextButton("EXPORT MIDI") {}
    std::function<void()> exportDrag;
    void mouseDrag(const MouseEvent& event) override {
        if (event.getDistanceFromDragStart() < 6 || dragged) return;
        dragged = true;
        setState(buttonNormal);
        if (exportDrag) exportDrag();
    }
    void mouseDown(const MouseEvent& event) override {
        dragged = false;
        TextButton::mouseDown(event);
    }
    void mouseUp(const MouseEvent& event) override {
        if (dragged) setState(buttonNormal);
        TextButton::mouseUp(event);
    }
private:
    bool dragged = false;
};

class Editor final : public AudioProcessorEditor, public FileDragAndDropTarget {
public:
    explicit Editor(Studio& p) : AudioProcessorEditor(p), studio(p), roll(p) {
        setLookAndFeel(&look);
        for (auto* component : std::initializer_list<Component*>{&roll,&generate,&play,&stop,&loop,&hostSync,&key,
             &scale,&bars,&tempo,&mode,&genre,&undo,&redo,&save,&load,&midi,&wave,&status,&master}) addAndMakeVisible(component);
        for (auto* component : std::initializer_list<Component*>{&libraryTitle,&location,&rescan,&verify,&factoryKit,&loadKit,&clearKit,&samplePad,&importSample,&preview,&libraryStatus})
            addChildComponent(component);
        for (auto* component : std::initializer_list<Component*>{&sound,&octaveMenu,&soundLock,&search,
                 &browserLibrary,&variation,&regenerate,&playTop,&stopTop,&loopTop,&draw,&select,&erase,
                 &quantize,&snap,&grid,&sampleDrop,&sampleTempo,&sampleTarget,&sampleGenerate})
            addAndMakeVisible(component);
        for (int i = 0; i < int(nav.size()); ++i) {
            auto& tab = nav[size_t(i)];
            tab.setButtonText(navNames[size_t(i)]);
            addAndMakeVisible(tab);
            tab.setEnabled(i != 4 && i != 5 && i != 14 && i != 15);
            if (!tab.isEnabled()) tab.setTooltip("Workspace pending in this development build");
            tab.onClick = [this,i] { selectTab(i); };
        }
        for (int i = 0; i < int(soundNames.size()); ++i) {
            sound.addItem(soundNames[size_t(i)],i+1);
            auto& preset = presets[size_t(i)];
            preset.setButtonText(soundNames[size_t(i)]);
            preset.onClick = [this,i] { sound.setSelectedId(i+1); };
            addAndMakeVisible(preset);
        }
        search.setTextToShowWhenEmpty("Search sounds...",Colour(0xffada6a0));
        search.onTextChange = [this] { updatePresets(); };
        sound.onChange = [this] {
            studio.settings.sound = sound.getSelectedId()-1;
            studio.publish(false);
            updatePresets();
        };
        for (int i = 2; i <= 6; ++i) octaveMenu.addItem(String(i),i);
        octaveMenu.onChange = [this] { parameters[6].setValue(octaveMenu.getSelectedId()); };
        browserLibrary.onClick = [this] { selectTab(12); };
        for (int i=0; i<int(parameters.size()); ++i) {
            auto& knob = parameters[size_t(i)];
            knob.setName(parameterNames[size_t(i)]);
            knob.setSliderStyle(Slider::RotaryHorizontalVerticalDrag);
            const int lows[] = {0,0,0,0,0,1,2,25,0,0};
            const int highs[] = {100,100,100,100,100,100,6,100,100,100};
            knob.setRange(lows[i],highs[i],1);
            knob.setTextBoxStyle(Slider::TextBoxBelow,false,64,19);
            if (i != 6) knob.setTextValueSuffix("%");
            addAndMakeVisible(knob);
        }
        parameters[6].onValueChange = [this] { octaveMenu.setSelectedId(int(parameters[6].getValue()),dontSendNotification); };
        parameters[8].setValue(30,dontSendNotification);
        draw.onClick = [this] { setTool(Roll::draw); };
        select.onClick = [this] { setTool(Roll::select); };
        erase.onClick = [this] { setTool(Roll::erase); };
        quantize.onClick = [this] { roll.quantize(); };
        snap.setToggleState(true,dontSendNotification);
        snap.onClick = [this] { roll.snapping = snap.getToggleState(); };
        grid.addItemList({"Grid 1/16","Grid 1/8","Grid 1/4","Grid 1/2"},1);
        grid.setSelectedId(1);
        grid.onChange = [this] { roll.division = 1 << std::max(0,grid.getSelectedId()-1); };
        setTool(Roll::draw);
        sampleDrop.onClick = [this] { chooseReferenceSample(); };
        sampleTempo.setName("Sample BPM");
        sampleTarget.setName("Sample output");
        sampleTempo.setRange(40,240,1);
        sampleTempo.setTextValueSuffix(" BPM");
        sampleTempo.setTextBoxStyle(Slider::TextBoxLeft,false,70,24);
        sampleTempo.setValue(96,dontSendNotification);
        sampleTarget.addItemList({"Melody","Bassline","Drum pattern"},1);
        sampleTarget.setSelectedId(1);
        sampleGenerate.setEnabled(false);
        sampleGenerate.onClick = [this] { generateFromReference(); };
        for (int i = 0; i < 16; ++i) {
            auto& pad = pads[i];
            pad.setButtonText(String(i + 1) + "  " + padNames[i]);
            pad.setColour(TextButton::buttonColourId,Colour(0xff222222));
            pad.setColour(TextButton::buttonOnColourId,Colour(0xff592a17));
            pad.onClick = [this,i] { samplePad.setSelectedId(i + 1); triggerPad(i); };
            addChildComponent(pad);
            samplePad.addItem(padNames[i], i + 1);
        }
        samplePad.setSelectedId(1);
        location.onClick = [this] { chooseLibrary(); };
        rescan.onClick = [this] { scanLibrary(); };
        verify.onClick = [this] {
            auto id = factoryKit.getSelectedId();
            if (id < 1 || id > int(kits.size())) return;
            String error;
            auto result = studio.library.readKit(kits[size_t(id - 1)].directory,error);
            libraryStatus.setText(result ? "Selected kit verified. All 16 pads decoded." : error,dontSendNotification);
        };
        loadKit.onClick = [this] {
            auto id = factoryKit.getSelectedId();
            if (id < 1 || id > int(kits.size())) return;
            const auto& item = kits[size_t(id - 1)];
            String error;
            if (auto loaded = studio.library.readKit(item.directory,error)) {
                studio.selectedKit = std::move(loaded);
                studio.kitFolder = item.directory;
                studio.customSamples = {};
                studio.publishKit();
                libraryStatus.setText("Loaded " + item.name,dontSendNotification);
                repaint();
            } else libraryStatus.setText(error,dontSendNotification);
        };
        clearKit.onClick = [this] {
            studio.selectedKit.reset();
            studio.kitFolder = File{};
            studio.customSamples = {};
            studio.publishKit();
            libraryStatus.setText("Using built-in drum synthesis.",dontSendNotification);
            repaint();
        };
        samplePad.onChange = [this] { repaint(); };
        preview.onClick = [this] { triggerPad(samplePad.getSelectedId() - 1); };
        importSample.onClick = [this] { chooseSample(); };
        scanLibrary();
        genre.setName("Genre");
        scale.setName("Scale");
        bars.setName("Bars");
        StringArray keys{"C","C♯","D","E♭","E","F","F♯","G","A♭","A","B♭","B"};
        key.addItemList(keys, 1);
        for (auto* name : bgp::scaleNames) scale.addItem(name, scale.getNumItems() + 1);
        mode.addItemList({"Full Beat","Chords","Melody","Hybrid","Bass and 808","Drum Generator",
                          "Percussion Generator"}, 1);
        mode.setSelectedId(1);
        for (auto* name : bgp::genreNames) genre.addItem(name, genre.getNumItems() + 1);
        genre.onChange = [this] {
            tempo.setValue(bgp::genreTempo(genre.getSelectedId()-1));
            if (!soundLock.getToggleState()) sound.setSelectedId(bgp::genreSound(genre.getSelectedId()-1)+1);
            repaint();
        };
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
        master.setSliderStyle(Slider::RotaryHorizontalVerticalDrag);
        master.setTextBoxStyle(Slider::NoTextBox,false,0,0);
        master.setTextValueSuffix(" dB");
        master.setName("Master Volume");
        master.setTooltip("Master Volume");
        masterAttachment = std::make_unique<SliderParameterAttachment>(*studio.masterVolume,master);
        bars.setRange(4,32,1); bars.setTextValueSuffix(" bars");
        tempo.setRange(40,240,1); tempo.setTextValueSuffix(" BPM");
        for (auto* slider : {&bars,&tempo}) {
            slider->setSliderStyle(Slider::IncDecButtons);
            slider->setTextBoxStyle(Slider::TextBoxLeft,false,78,25);
            slider->onValueChange = [this] { repaint(); };
        }
        syncSettings();
        loop.setToggleState(true,dontSendNotification);
        loop.onClick = [this] { studio.loop.store(loop.getToggleState()); };
        hostSync.setVisible(!JUCEApplicationBase::isStandaloneApp());
        hostSync.onClick = [this] {
            studio.playing.store(false);
            studio.hostSync.store(hostSync.getToggleState());
        };
        midi.setTooltip("Click to save MIDI, or drag it into your DAW");
        midi.exportDrag = [this] {
            auto file = std::make_shared<TemporaryFile>(".mid");
            auto path = std::filesystem::u8path(file->getFile().getFullPathName().toStdString());
            if (!bgp::exportMidi(path,studio.settings,studio.pattern)) {
                status.setText("MIDI drag file could not be written",dontSendNotification);
                return;
            }
            if (!DragAndDropContainer::performExternalDragDropOfFiles({file->getFile().getFullPathName()},
                    false,&midi,[file] {}))
                status.setText("MIDI drag unavailable. Click MIDI to save a file.",dontSendNotification);
        };
        generate.setColour(TextButton::buttonColourId,Colour(0xff963811));
        roll.beforeEdit = [this] { checkpoint(); };
        undo.onClick = [this] { restoreHistory(history, future); };
        redo.onClick = [this] { restoreHistory(future, history); };
        generate.onClick = [this] { generatePattern(1); };
        regenerate.onClick = [this] { generatePattern(0); };
        variation.onClick = [this] { generatePattern(2 + uint32_t(parameters[8].getValue())); };
        play.onClick = [this] { studio.playing.store(true); };
        stop.onClick = [this] { studio.playing.store(false); };
        playTop.onClick = play.onClick;
        stopTop.onClick = stop.onClick;
        loopTop.setClickingTogglesState(true);
        loopTop.setToggleState(true,dontSendNotification);
        loopTop.onClick = [this] {
            loop.setToggleState(loopTop.getToggleState(),dontSendNotification);
            studio.loop.store(loopTop.getToggleState());
        };
        loop.onClick = [this] {
            studio.loop.store(loop.getToggleState());
            loopTop.setToggleState(loop.getToggleState(),dontSendNotification);
        };
        for (auto* button : std::initializer_list<TextButton*>{&save,&load,&midi,&wave})
            button->onClick = [this,button] { selectFile(button); };
        setResizable(true,true);
        setResizeLimits(800,500,3200,2000);
        setSize(1600,1000);
        selectTab(0);
    }
    ~Editor() override { setLookAndFeel(nullptr); }
    bool isInterestedInFileDrag(const StringArray& files) override {
        return files.size() == 1 && File::isAbsolutePath(files[0])
            && File(files[0]).hasFileExtension("wav;aif;aiff");
    }
    void fileDragEnter(const StringArray&,int,int) override {
        sampleDrop.setColour(TextButton::buttonColourId,Colour(0xff592a17));
    }
    void fileDragExit(const StringArray&) override {
        sampleDrop.setColour(TextButton::buttonColourId,Colour(0xff171717));
    }
    void filesDropped(const StringArray& files,int x,int y) override {
        fileDragExit(files);
        if (!isInterestedInFileDrag(files)) return;
        for (int pad=0; pad<16; ++pad)
            if (workspace==2 && pads[pad].getBounds().contains(x,y)) {
                samplePad.setSelectedId(pad+1);
                importPad(File(files[0]),pad);
                return;
            }
        loadReference(File(files[0]));
    }
    void paint(Graphics& g) override {
        g.fillAll(Colour(0xff000000));
        Graphics::ScopedSaveState state(g);
        g.addTransform(AffineTransform::scale(getWidth()/1600.0f,getHeight()/1000.0f));
        panel(g,{5,5,1590,96});
        panel(g,{12,287,310,604});
        panel(g,{332,287,934,186});
        panel(g,{332,480,934,411});
        panel(g,{1276,287,312,604});
        panel(g,{12,900,1576,49});
        panel(g,{12,955,1576,34});
        g.setGradientFill(ColourGradient(Colour(0xffdf9b68),0,14,Colour(0xffb65724),0,58,false));
        g.setFont(FontOptions(55).withStyle("Bold"));
        g.drawText("HITMAKER",28,9,305,53,Justification::centredLeft);
        Path signal;
        signal.startNewSubPath(329,42);
        for (int i=1;i<213;++i) {
            const auto envelope = (1.0f-i/213.0f)*4.8f;
            signal.lineTo(329.0f+i,42.0f+envelope*std::sin(i*2.18f)*std::cos(i*0.29f));
        }
        g.setColour(Colour(0xffd6763a));
        g.strokePath(signal,PathStrokeType(1));
        caption(g,"MIDI WORKSTATION  /  BY B-G-P",{30,65,460,24},21,Justification::centredLeft);
        const char* captions[]={"GENRE","SOUND","KEY","SCALE","BARS","OCTAVE","SOUND LOCK"};
        for (int i=0;i<7;++i) {
            panel(g,{12+i*226.0f,112,220,65});
            caption(g,captions[i],{25+i*226,115,190,22},16,Justification::centredLeft);
        }
        g.setColour(Colour(0xffd6763a));
        g.fillRect(22.0f,326.0f,286.0f,1.0f);
        g.fillRect(1290.0f,326.0f,284.0f,1.0f);
        caption(g,"SOUND BROWSER",{22,290,286,37},23);
        caption(g,"MIDI GENERATION WORKSPACE",{342,291,910,34},22);
        caption(g,"PARAMETERS",{1281,291,300,37},23);
        caption(g,"MASTER",{1488,77,96,19},14);
        caption(g,"4/4",{1178,35,84,36},19);
        if (workspace == 0) {
            caption(g,"PIANO ROLL",{342,482,165,35},19);
        } else if (workspace == 3) {
            caption(g,"MIXER",{342,488,910,40},22);
        } else if (workspace == 4) {
            caption(g,"PROJECT SETTINGS",{342,488,910,40},22);
        }
        for (int i=0;i<int(parameters.size());++i) {
            const int x=1290+i%2*144, y=330+i/2*110;
            caption(g,parameterNames[size_t(i)],{x,y,137,27},18);
        }
        caption(g,genre.getText().toUpperCase()+"   |   "+key.getText()+" "+scale.getText().toUpperCase()
            +"   |   "+sound.getText().toUpperCase()+"   |   "+String(int(bars.getValue()))+" BARS",
            {30,956,790,31},17,Justification::centredLeft);
        caption(g,"HITMAKER V1.0",{1380,956,188,31},17,Justification::centredRight);
        if (workspace == 1 || workspace == 2) {
            g.addTransform(AffineTransform::scale(1600.0f/getWidth(),1000.0f/getHeight()));
            drawWaveform(g);
        }
    }
    void resized() override {
        auto put = [this](Component& c,int x,int y,int w,int h) { c.setBounds(scaled({x,y,w,h})); };
        put(playTop,596,22,95,51); put(stopTop,700,22,95,51); put(loopTop,805,22,95,51);
        put(tempo,1015,22,150,51); put(master,1503,8,66,69);
        if (hostSync.isVisible()) put(hostSync,923,25,88,45);
        put(genre,24,139,194,34); put(sound,250,139,194,34); put(key,476,139,194,34);
        put(scale,702,139,194,34); put(bars,928,139,194,34);
        put(octaveMenu,1154,139,194,34); put(soundLock,1380,139,194,34);
        put(mode,0,0,0,0);
        for (int i=0;i<17;++i) {
            const bool top=i<8;
            const int j=top?i:i-8;
            const int count=top?8:9;
            const int start=12+j*1576/count, end=12+(j+1)*1576/count;
            put(nav[size_t(i)],start,top?191:234,end-start-5,38);
        }
        put(search,24,333,286,41); put(browserLibrary,24,384,286,38);
        updatePresets();
        for (int i=0;i<int(parameters.size());++i)
            put(parameters[size_t(i)],1290+i%2*144,355+i/2*110,137,77);
        put(undo,355,342,96,43); put(redo,459,342,96,43);
        put(generate,572,326,445,78); put(variation,1041,325,204,39); put(regenerate,1041,370,204,39);
        put(play,390,421,118,39); put(stop,520,421,118,39); put(loop,652,421,105,39);
        put(midi,775,421,213,39); put(wave,1000,421,245,39);
        put(save,346,553,200,45); put(load,556,553,200,45);
        put(draw,520,484,93,34); put(select,620,484,94,34); put(erase,721,484,92,34);
        put(quantize,820,484,112,34); put(snap,946,484,90,34); put(grid,1090,484,162,34);
        put(roll,342,525,914,356);
        put(sampleDrop,21,906,564,36); put(sampleTempo,605,904,223,38);
        put(sampleTarget,850,906,221,36); put(sampleGenerate,1084,906,250,36);
        put(status,820,956,550,29);
        if (workspace==1 || workspace==2) layoutLibrary(scaled({342,486,914,397}));
        if (workspace==3) {
            auto console=scaled({354,542,890,310});
            for (auto& strip : mixer) {
                auto cell=console.removeFromLeft(scaled({0,0,148,1}).getWidth()).reduced(4);
                strip.name.setBounds(cell.removeFromTop(23));
                strip.gain.setBounds(cell.removeFromTop(std::max(35,cell.getHeight()/2)));
                strip.pan.setBounds(cell.removeFromTop(std::max(25,cell.getHeight()/2)));
                auto toggles=cell.removeFromTop(25);
                strip.mute.setBounds(toggles.removeFromLeft(toggles.getWidth()/2));
                strip.solo.setBounds(toggles);
            }
        }
    }
private:
    bgp::StudioLook look;
    const std::array<const char*,17> navNames{"HOME","CHORDS","MELODY","HYBRID","FLEX","TYPE BEAT","BASS/808","FULL BEAT",
        "DRUM MACHINE","DRUM GEN","PERCUSSION","PIANO ROLL","LIBRARY","MIXER","EFFECTS","SCALE & THEORY","SETTINGS"};
    const std::array<const char*,4> soundNames{"Warm Keys","Dark Keys","Vintage Organ","Wide Pad"};
    const std::array<const char*,10> parameterNames{"Complexity","Density","Swing","Groove","Humanize","Velocity",
        "Octave","Length","Variation","Random"};
    std::array<TextButton,17> nav;
    std::array<TextButton,4> presets;
    std::array<Slider,10> parameters;
    TextEditor search;
    TextButton browserLibrary{"FACTORY LIBRARY"}, variation{"VARIATION"}, regenerate{"REGENERATE"},
        playTop{"Play"}, stopTop{"Stop"}, loopTop{"Loop"}, draw{"Draw"}, select{"Select"}, erase{"Erase"},
        quantize{"Quantize"}, sampleDrop{"Drop audio here or browse for WAV / AIFF"}, sampleGenerate{"Generate from sample"};
    ToggleButton soundLock{"Sound Lock"}, snap{"Snap"};
    ComboBox sound, octaveMenu, grid, sampleTarget;
    Slider sampleTempo;
    bgp::SampleAnalysis analysis;
    File referenceSample;
    int activeTab = 0;

    Rectangle<int> scaled(Rectangle<int> box) const {
        return box.toFloat().transformedBy(AffineTransform::scale(getWidth()/1600.0f,getHeight()/1000.0f)).getSmallestIntegerContainer();
    }
    static void panel(Graphics& g,Rectangle<float> box) {
        g.setGradientFill(ColourGradient(Colour(0xff222222),0,box.getY(),Colour(0xff070707),0,box.getBottom(),false));
        g.fillRoundedRectangle(box,7);
        g.setColour(Colour(0xff4e4e4e));
        g.drawRoundedRectangle(box.reduced(0.7f),7,1.2f);
    }
    static void caption(Graphics& g,const String& text,Rectangle<int> box,float height,
                        Justification align = Justification::centred) {
        g.setColour(Colour(0xfff1eee9));
        g.setFont(FontOptions(height).withStyle("Bold"));
        g.drawFittedText(text,box,align,1);
    }
    void setTool(Roll::Tool selected) {
        roll.tool=selected;
        int index=0;
        for (auto* control : {&draw,&select,&erase})
            control->setColour(TextButton::buttonColourId,Colour(index++==selected ? 0xff592a17 : 0xff171717));
    }
    void updatePresets() {
        int row=0;
        for (int i=0;i<int(presets.size());++i) {
            auto& button=presets[size_t(i)];
            const bool match=button.getButtonText().containsIgnoreCase(search.getText());
            button.setVisible(match);
            if (match) button.setBounds(scaled({34,434+row++*43,266,37}));
            button.setColour(TextButton::buttonColourId,Colour(sound.getSelectedId()==i+1 ? 0xff592a17 : 0xff171717));
        }
        repaint();
    }
    void selectTab(int tab) {
        activeTab=tab;
        for (int i=0;i<int(nav.size());++i)
            nav[size_t(i)].setColour(TextButton::buttonColourId,Colour(i==activeTab ? 0xff592a17 : 0xff171717));
        const int modes[]={1,2,3,4,0,0,5,1,0,6,7,0,0,0,0,0,0};
        if (modes[tab]) mode.setSelectedId(modes[tab],dontSendNotification);
        setWorkspace(tab==12 ? 1 : tab==8 ? 2 : tab==13 ? 3 : tab==16 ? 4 : 0);
    }
    void generatePattern(uint32_t seedChange,int referenceRole=-1) {
        checkpoint();
        auto& s=studio.settings;
        s.key=key.getSelectedId()-1; s.scale=scale.getSelectedId()-1;
        s.bars=int(bars.getValue()); s.tempo=int(tempo.getValue());
        s.genre=genre.getSelectedId()-1; s.sound=sound.getSelectedId()-1;
        s.complexity=int(parameters[0].getValue()); s.density=int(parameters[1].getValue());
        s.swing=int(parameters[2].getValue()); s.groove=int(parameters[3].getValue());
        s.humanize=int(parameters[4].getValue()); s.velocity=int(parameters[5].getValue());
        s.octave=int(parameters[6].getValue()); s.length=int(parameters[7].getValue());
        s.randomness=int(parameters[9].getValue());
        const unsigned masks[]={63,1,2,7,8,16,32};
        s.mask=masks[std::max(0,mode.getSelectedId()-1)];
        if (referenceRole>=0) {
            s.mask=1u<<referenceRole;
            s.tempo=int(sampleTempo.getValue());
            if (referenceRole<bgp::drums && analysis.pitch>=0) s.key=analysis.pitch%12;
        }
        s.seed+=seedChange;
        studio.pattern=bgp::generate(s);
        studio.publish();
        if (referenceRole>=0) syncSettings();
        roll.repaint();
        repaint();
    }
    void chooseReferenceSample() {
        chooser=std::make_unique<FileChooser>("Choose a reference sample",File{},"*.wav;*.aif;*.aiff");
        chooser->launchAsync(FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles,
            [this](const FileChooser& fc) { if (fc.getResult().existsAsFile()) loadReference(fc.getResult()); });
    }
    void loadReference(const File& file) {
        bgp::Sample sample;
        String error;
        if (!studio.library.readSample(file,sample,error)) {
            status.setText(error,dontSendNotification);
            return;
        }
        analysis=bgp::analyseSample(sample);
        referenceSample=file;
        sampleDrop.setButtonText(file.getFileName());
        sampleTempo.setValue(analysis.tempo ? analysis.tempo : tempo.getValue(),dontSendNotification);
        sampleGenerate.setEnabled(true);
        const auto message=analysis.tempo ? "Estimated "+String(analysis.tempo)+" BPM" : String("Set sample BPM");
        status.setText(message,dontSendNotification);
    }
    void generateFromReference() {
        if (referenceSample==File{}) return;
        const int roles[]={bgp::melody,bgp::bass,bgp::drums};
        generatePattern(1,roles[jlimit(0,2,sampleTarget.getSelectedId()-1)]);
    }
    const std::array<const char*,16> padNames{"Kick","Snare","Clap","Closed Hat","Open Hat","Cymbal","Low Tom","High Tom","Rim","Shaker","Congas","Bongo","Cowbell","Clave","Woodblock","808"};
    std::array<TextButton,16> pads;
    TextButton location{"Locate / Change"},
               rescan{"Rescan"}, verify{"Verify Selected"}, loadKit{"Load Kit"}, clearKit{"Built-in Drums"},
               importSample{"Import WAV / AIFF"}, preview{"Preview Pad"};
    Label libraryTitle, libraryStatus;
    ComboBox factoryKit, samplePad;
    std::vector<bgp::LibraryKit> kits;
    int workspace = 0;
    Rectangle<int> waveform;

    void triggerPad(int pad) {
        if (pad < 0 || pad >= 16) return;
        studio.previewPad.store(pad);
        pads[pad].setToggleState(true,dontSendNotification);
        Component::SafePointer<TextButton> button(&pads[pad]);
        Timer::callAfterDelay(120,[button] {
            if (button != nullptr) button->setToggleState(false,dontSendNotification);
        });
    }
    void drawWaveform(Graphics& g) {
        if (waveform.isEmpty()) return;
        g.setColour(Colour(0xff080808));
        g.fillRect(waveform);
        g.setColour(Colour(0xff555555));
        g.drawRect(waveform);
        const auto pad = samplePad.getSelectedId() - 1;
        if (!studio.selectedKit || pad < 0 || pad >= 16
            || studio.selectedKit->pads[size_t(pad)].mono.empty()) {
            g.setColour(Colour(0xffada6a0));
            g.drawText("No sample loaded on this pad",waveform,Justification::centred);
            return;
        }
        const auto& samples = studio.selectedKit->pads[size_t(pad)].mono;
        const int width = waveform.getWidth() - 2;
        if (width < 1) return;
        const float height = waveform.getHeight() * 0.46f;
        const float mid = float(waveform.getCentreY());
        g.setColour(Colour(0xffde8b53));
        for (int x = 0; x < width; ++x) {
            const auto begin = size_t(x) * samples.size() / size_t(width);
            const auto end = std::max(begin + 1,size_t(x + 1) * samples.size() / size_t(width));
            auto peaks = std::minmax_element(samples.begin() + begin,samples.begin() + end);
            g.drawVerticalLine(waveform.getX() + 1 + x,mid - *peaks.second * height,
                              mid - *peaks.first * height + 1);
        }
    }
    void setWorkspace(int page) {
        workspace = page;
        for (auto* component : std::initializer_list<Component*>{&roll,&draw,&select,&erase,&quantize,&snap,&grid})
            component->setVisible(page==0);
        save.setVisible(page==4);
        load.setVisible(page==4);
        for (auto& strip : mixer)
            for (auto* component : std::initializer_list<Component*>{&strip.name,&strip.gain,&strip.pan,&strip.mute,&strip.solo})
                component->setVisible(page == 3);
        for (auto* component : std::initializer_list<Component*>{&libraryTitle,&libraryStatus,&samplePad,&preview})
            component->setVisible(page == 1 || page == 2);
        for (auto* component : std::initializer_list<Component*>{&location,&rescan,&verify,&factoryKit,&loadKit,&clearKit})
            component->setVisible(page == 1);
        importSample.setVisible(page == 2);
        for (auto& pad : pads) pad.setVisible(page == 2);
        libraryTitle.setText(page == 1 ? "Factory drum kits" : "Sixteen sample pads",dontSendNotification);
        resized();
        repaint();
    }
    void layoutLibrary(Rectangle<int> area) {
        libraryTitle.setBounds(area.removeFromTop(36));
        auto row = area.removeFromTop(36);
        if (workspace == 1) {
            for (auto* control : {&location,&rescan,&verify,&loadKit,&clearKit})
                control->setBounds(row.removeFromLeft(128).reduced(2));
            factoryKit.setBounds(area.removeFromTop(36).reduced(2));
        } else {
            importSample.setBounds(row.removeFromLeft(150).reduced(2));
        }
        if (workspace == 1) row = area.removeFromTop(36);
        samplePad.setBounds(row.removeFromLeft(130).reduced(2));
        preview.setBounds(row.removeFromLeft(90).reduced(2));
        libraryStatus.setBounds(area.removeFromTop(32));
        waveform = area.removeFromTop(76).reduced(4);
        if (workspace == 2) {
            for (int y = 0; y < 4; ++y) {
                auto padRow = area.removeFromTop(area.getHeight() / (4 - y));
                for (int x = 0; x < 4; ++x)
                    pads[y * 4 + x].setBounds(padRow.removeFromLeft(padRow.getWidth() / (4 - x)).reduced(5));
            }
        }
    }
    void scanLibrary() {
        kits = studio.libraryRoot.isDirectory() ? bgp::Library::scan(studio.libraryRoot) : std::vector<bgp::LibraryKit>{};
        factoryKit.clear(dontSendNotification);
        int index = 1;
        int selected = 0;
        for (const auto& kit : kits) {
            if (kit.directory == studio.kitFolder) selected = index;
            factoryKit.addItem(kit.name,index++);
        }
        factoryKit.setSelectedId(selected ? selected : kits.empty() ? 0 : 1,dontSendNotification);
        libraryStatus.setText(kits.empty() ? "Locate the extracted Factory Sound Library folder."
                             : String(int(kits.size())) + " kits available.",dontSendNotification);
    }
    void chooseLibrary() {
        chooser = std::make_unique<FileChooser>("Locate Factory Sound Library",studio.libraryRoot);
        chooser->launchAsync(FileBrowserComponent::openMode | FileBrowserComponent::canSelectDirectories,
            [this](const FileChooser& fc) {
                auto root = fc.getResult();
                if (!root.isDirectory()) return;
                if (studio.libraryRoot != File{} && studio.kitFolder.isAChildOf(studio.libraryRoot)) {
                    const auto moved = root.getChildFile(studio.kitFolder.getRelativePathFrom(studio.libraryRoot));
                    String error;
                    if (auto relocated = studio.library.readKit(moved,error)) {
                        for (int i = 0; i < 16; ++i)
                            if (studio.customSamples[i] != File{} && studio.selectedKit)
                                relocated->pads[i] = studio.selectedKit->pads[i];
                        studio.selectedKit = std::move(relocated);
                        studio.kitFolder = moved;
                    }
                }
                studio.libraryRoot = root;
                studio.publishKit();
                scanLibrary();
            });
    }
    void chooseSample() {
        const int pad = samplePad.getSelectedId() - 1;
        if (pad < 0 || pad >= 16) return;
        chooser = std::make_unique<FileChooser>("Import drum sample",File{},"*.wav;*.aif;*.aiff");
        chooser->launchAsync(FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles,
            [this,pad](const FileChooser& fc) {
                auto file = fc.getResult();
                if (!file.existsAsFile()) return;
                importPad(file,pad);
            });
    }
    void importPad(const File& file, int pad) {
        String error;
        bgp::Sample result;
        if (studio.library.readSample(file,result,error)) {
            if (!studio.selectedKit) studio.selectedKit = std::make_unique<bgp::Kit>();
            studio.selectedKit->pads[size_t(pad)] = std::move(result);
            studio.customSamples[size_t(pad)] = file;
            studio.publishKit();
            libraryStatus.setText("Imported " + file.getFileName(),dontSendNotification);
            repaint();
        } else libraryStatus.setText(error,dontSendNotification);
    }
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
        hostSync.setToggleState(studio.hostSync.load(),dontSendNotification);
        genre.setSelectedId(studio.settings.genre + 1,dontSendNotification);
        key.setSelectedId(studio.settings.key + 1,dontSendNotification);
        scale.setSelectedId(studio.settings.scale + 1,dontSendNotification);
        const unsigned masks[] = {63,1,2,7,8,16,32};
        auto found = std::find(std::begin(masks),std::end(masks),studio.settings.mask);
        mode.setSelectedId(found == std::end(masks) ? 1 : int(found - std::begin(masks)) + 1,
                           dontSendNotification);
        const auto& settings = studio.settings;
        sound.setSelectedId(1+(settings.sound>=0 ? settings.sound : bgp::genreSound(settings.genre)),dontSendNotification);
        octaveMenu.setSelectedId(settings.octave,dontSendNotification);
        const int values[]={settings.complexity<0 ? settings.density : settings.complexity,
            settings.density,settings.swing,settings.groove,settings.humanize,settings.velocity,
            settings.octave,settings.length,int(parameters[8].getValue()),settings.randomness};
        for (int i=0;i<10;++i) parameters[size_t(i)].setValue(values[i],dontSendNotification);
        updatePresets();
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
                                              : bgp::exportWave(path,studio.settings,studio.pattern,studio.selectedKit.get(),studio.masterGain());
                } else if (reading) {
                    MemoryBlock data;
                    if (file.getSize() <= 1048576 && file.loadFileAsData(data)
                        && studio.restore(data.getData(),int(data.getSize()))) {
                        history.clear();
                        future.clear();
                        syncSettings();
                        scanLibrary();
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
               load{"Load"}, wave{"EXPORT WAV"}, undo{"Undo"}, redo{"Redo"};
    MidiExportButton midi;
    ToggleButton loop{"Loop"}, hostSync{"Host Sync"};
    ComboBox key, scale, mode, genre;
    Slider bars, tempo, master;
    std::unique_ptr<SliderParameterAttachment> masterAttachment;
    Label status;
    std::unique_ptr<FileChooser> chooser;
};

AudioProcessorEditor* Studio::createEditor() { return new Editor(*this); }
}
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new Studio; }

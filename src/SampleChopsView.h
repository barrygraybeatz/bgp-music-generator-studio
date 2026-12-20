#pragma once
#include "ContentLocation.h"
#include "Library.h"
#include "DrumPad.h"
#include "ChopFlipMidi.h"
#include "SampleAnalysis.h"
#include "StemJob.h"
#include "ExportDragButton.h"
#include "BeatHeadView.h"

namespace bgp {
class SampleChopsView : public juce::Component, private juce::Timer {
public:
    juce::ComboBox output;
    std::function<void()> selectedPadChanged, pageChanged;
    std::function<void(Sample)> auditionFlip;
    int selectedPad() const { return selected; }
    void flashPads(unsigned hits) {
        for (int i=0;i<bank.count;++i)
            if (hits & (1u<<i)) pads[size_t(i)].flash();
    }
    explicit SampleChopsView(Library& files) : library(files) {
        using namespace juce;
        for (auto* control : std::initializer_list<Component*>{&browse, &method, &count, &bpm, &chop, &reverse, &status, &output, &merge, &undoSlice, &sliceHelp, &pitch, &windowSize})
            addAndMakeVisible(*control);
        for (auto* item : std::initializer_list<Component*>{&crateFolder,&crateSearch,&crateResults,&crateNext,&crateShuffle,&nextWindow,&stemFolder,&stemSolo,&reChop,&matchTempo,&sourceTempo})
            addAndMakeVisible(*item);
        addAndMakeVisible(openFlip);
        addChildComponent(flipView);
        addChildComponent(beatHead);
        beatHead.requestSource=[this] { if (browse.onClick) browse.onClick(); };
        beatHead.audition=[this](Sample sample) { if (auditionFlip) auditionFlip(std::move(sample)); };
        flipView.audition=[this](Sample sample) { if (auditionFlip) auditionFlip(std::move(sample)); };
        flipView.close=[this] { showFlipPage(false); };
        flipView.requestSource=[this] { if (browse.onClick) browse.onClick(); };
        flipView.printed=[this](const File& file,double bakedTempo) {
            sourceTempo.setValue(bakedTempo,dontSendNotification);
            if (bank.sourceBpm>0) bank.sourceBpm=int(sourceTempo.getValue());
            pitch.setValue(0,dontSendNotification);
            bank.pitchSemitones=0;
            windowSize.setSelectedId(60,dontSendNotification);
            updateGridTempo();
            if (!load(file)) return false;
            showFlipPage(false);
            return true;
        };
        openFlip.onClick=[this] { showFlipPage(true); };
        crateSearch.setTextToShowWhenEmpty("Find in crate",Colours::grey);
        crateSearch.onTextChange=[this] { filterCrate(); };
        crateResults.setTextWhenNothingSelected("Choose a sample");
        crateResults.onChange=[this] {
            const auto item=crateResults.getSelectedId()-1;
            if (isPositiveAndBelow(item,crateMatches.size())) auditionCrate(item);
        };
        const juce::Component::SafePointer<SampleChopsView> safe(this);
        crateFolder.onClick=[this, safe] {
            chooser=std::make_unique<FileChooser>("Choose a local sample crate",crateRoot);
            chooser->launchAsync(FileBrowserComponent::openMode | FileBrowserComponent::canSelectDirectories,
                [safe](const FileChooser& dialog) {
                    if (safe && dialog.getResult().isDirectory()) safe->indexCrate(dialog.getResult());
                });
        };
        crateNext.onClick=[this] { stepCrate(false); };
        crateShuffle.onClick=[this] { stepCrate(true); };
        nextWindow.onClick=[this] {
            const auto duration=bank.source.rate>0 ? bank.source.mono.size()/bank.source.rate : 10.;
            if (sourceFile.exists() && load(sourceFile,bank.sourceOffset+duration) && trigger) trigger(0);
        };
        stemFolder.onClick=[this, safe] {
            chooser=std::make_unique<FileChooser>("Choose a folder of aligned stems",crateRoot);
            chooser->launchAsync(FileBrowserComponent::openMode | FileBrowserComponent::canSelectDirectories,
                [safe](const FileChooser& dialog) {
                    if (safe && dialog.getResult().isDirectory()) safe->load(dialog.getResult());
                });
        };
        addAndMakeVisible(separateStems);
        addAndMakeVisible(exportStems);
        addAndMakeVisible(stemProgressBar);
        separateStems.onClick=[this] { beginIsolation(); };
        exportStems.onClick=[this] { chooseStemExport(); };
        exportStems.exportDrag=[this] {
            const auto paths=activeStemFiles();
            if (!paths.isEmpty()) DragAndDropContainer::performExternalDragDropOfFiles(paths,false,&exportStems);
        };
        stemProgressBar.setPercentageDisplay(true);
        stemSolo.addItemList({"No solo","Vocals only","Drums only","Bass only","Other only"},1);
        stemSolo.setSelectedId(1,dontSendNotification);
        stemSolo.onChange=[this] { mixStems(); };
        for (size_t i=0;i<stemToggles.size();++i) {
            auto& toggle=stemToggles[i];
            toggle.setButtonText(stemNames[i]);
            toggle.setToggleState(true,dontSendNotification);
            toggle.onClick=[this] {
                stemSolo.setSelectedId(1,dontSendNotification);
                mixStems();
            };
            addAndMakeVisible(toggle);
            auto& gain=stemGains[i];
            addAndMakeVisible(gain);
            gain.setName(String(stemNames[i])+" gain");
            gain.setRange(-24,6,.5);
            gain.setValue(0,dontSendNotification);
            gain.setTextValueSuffix(" dB");
            gain.setTextBoxStyle(Slider::TextBoxLeft,false,62,22);
            gain.onValueChange=[this] { mixStems(false); };
        }
        reChop.onClick=[this] {
            const auto before=captureEdit();
            if (!bank.reroll(selected,Random::getSystemRandom().nextDouble())) return;
            remember(before);
            if (publish) publish(bank);
            refresh();
            if (trigger) trigger(selected);
        };
        sourceTempo.setName("Source tempo");
        sourceTempo.setRange(40,240,1);
        sourceTempo.setValue(120);
        sourceTempo.setTextValueSuffix(" source BPM");
        sourceTempo.setTextBoxStyle(Slider::TextBoxLeft,false,110,24);
        const auto timing=[this] {
            bank.sourceBpm=matchTempo.getToggleState() ? int(sourceTempo.getValue()) : 0;
            updateGridTempo();
            resetFlipSource();
            if (publish && hasSample()) publish(bank);
        };
        matchTempo.onClick=timing;
        sourceTempo.onValueChange=timing;
        method.addItemList({"Even slices", "Transient slices", "Quarter-note grid", "Eighth-note grid",
                            "Sixteenth-note grid", "Eighth-note triplets", "Bar grid", "Half-note grid",
                            "Thirty-second-note grid", "Quarter-note triplets", "Manual markers",
                            "2-bar phrases", "4-bar phrases", "Vocal / one-shot regions", "Decay tails", "Lazy / Offset (16)"}, 1);
        method.setName("Slice method");
        windowSize.setName("Sample window length");
        for (int seconds : {10,30,60}) windowSize.addItem(String(seconds)+" s window",seconds);
        windowSize.setSelectedId(10,dontSendNotification);
        windowSize.setTooltip("Choose the length of the next file window. Only the WAV and AIFF loader supports longer windows.");
        pitch.setName("Slice pitch");
        pitch.setRange(-24,24,1);
        pitch.setSliderStyle(Slider::IncDecButtons);
        pitch.setTextBoxStyle(Slider::TextBoxLeft,false,54,20);
        pitch.setTextValueSuffix(" st");
        pitch.setTooltip("Pitch and speed move together. Audition a pad, then Auto Chop to cut the pitched timing.");
        pitch.onValueChange=[this] {
            bank.pitchSemitones=int(pitch.getValue());
            if (publish && hasSample()) publish(bank);
        };
        method.setSelectedId(1);
        sliceHelp.setText("Double-click to split • Drag to trim • Right-click a marker to merge",dontSendNotification);
        setName("Sample slicer");
        for (int n=1;n<=32;++n) count.addItem(String(n) + (n==1 ? " pad" : " pads"), n);
        count.setSelectedId(16);
        for (auto* item:std::initializer_list<Component*>{&flipGenre,&generateFlip,&exportFlip,&poly,&sensitivity,&detectTempo})
            addAndMakeVisible(item);
        flipGenre.addItemList({"Boom Bap / Jazz","Trap / Drill","R&B / Soul","House / Filter"},1);
        flipGenre.setSelectedId(1);
        flipGenre.onChange=[this] { flipGenerated=false; };
        generateFlip.onClick=[this] {
            if (!bank.count) return;
            ++flipVariation;
            flipGenerated=true;
            playChops(followsHost ? hostGridTempo : localGridTempo);
        };
        exportFlip.onClick=[this] { saveFlipMidi(); };
        exportFlip.exportDrag=[this] {
            if (!flipGenerated || !bank.count) return;
            const auto file=File::getSpecialLocation(File::tempDirectory)
                .getNonexistentChildFile("Chop Flip",".mid");
            if (writeFlipMidi(file))
                DragAndDropContainer::performExternalDragDropOfFiles({file.getFullPathName()},false,&exportFlip);
        };
        detectTempo.onClick=[this,timing] {
            if (!hasSample()) return;
            const auto detected=analyseSample(bank.source).tempo;
            if (detected<40 || detected>240) {
                status.setText("Enter the source BPM to enable tempo match.",juce::dontSendNotification);
                return;
            }
            sourceTempo.setValue(detected,juce::dontSendNotification);
            matchTempo.setToggleState(true,juce::dontSendNotification);
            timing();
        };
        poly.onClick=[this] { bank.polyphonic=poly.getToggleState(); if (publish && hasSample()) publish(bank); };
        sensitivity.setRange(0,100,1);
        sensitivity.setValue(50,dontSendNotification);
        sensitivity.setTextValueSuffix("% threshold sensitivity");
        sensitivity.setTextBoxStyle(Slider::TextBoxLeft,false,128,20);
        sensitivity.onValueChange=[this] { bank.sensitivity=float(sensitivity.getValue()/100); };
        const std::array<const char*,4> names{"Pitch","Cutoff","Gain","Pan"};
        const std::array<double,4> lo{-12,80,0,-1},hi{12,20000,2,1},step{1,1,.01,.01};
        for (size_t i=0;i<padSettings.size();++i) {
            auto& control=padSettings[i];
            addAndMakeVisible(control);
            control.setName(names[i]);
            control.setTextValueSuffix(" "+String(names[i]));
            control.setRange(lo[i],hi[i],step[i]);
            if (i==1) control.setSkewFactorFromMidPoint(3000);
            control.setTextBoxStyle(Slider::TextBoxLeft,false,72,20);
            control.onValueChange=[this,i] {
                if (selected<0 || selected>=bank.count) return;
                bank.pads[selected].*padFields[i]=float(padSettings[i].getValue());
                if (publish) publish(bank);
            };
        }
        count.setName("Chop pad count");
        count.onChange=[this] { resized(); };
        bpm.setName("Slice grid tempo");
        bpm.setRange(1, 1000, .01);
        bpm.setValue(120);
        bpm.setTextValueSuffix(" BPM");
        bpm.setTextBoxStyle(Slider::TextBoxLeft, false, 64, 22);
        bpm.onValueChange=[this] { localGridTempo=bpm.getValue(); };
        merge.onClick=[this] { removeMarker(selected); };
        undoSlice.onClick=[this] {
            if (edits.empty()) return;
            const auto last=edits.back();
            edits.pop_back();
            bank.edges=last.edges;
            bank.reverse=last.reverse;
            bank.pads=last.padSounds;
            bank.takeStart=last.starts;
            bank.takeEnd=last.ends;
            bank.count=last.count;
            bank.mode=last.mode;
            bank.requestedCount=last.requested;
            bank.gridBpm=last.tempo;
            syncSliceControls();
            finishEdit(last.selected);
        };
        browse.onClick = [this] {
            chooser = std::make_unique<FileChooser>("Load a sample to chop", sourceFile.getParentDirectory(), "*.wav;*.aif;*.aiff;*.mp3;*.flac;*.ogg");
            const Component::SafePointer<SampleChopsView> safe(this);
            chooser->launchAsync(FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles,
                [safe](const FileChooser& browser) {
                    if (safe && browser.getResult().existsAsFile()) safe->load(browser.getResult());
                });
        };
        chop.onClick = [this] { autoChop(); };
        reverse.onClick = [this] {
            if (selected < 0) return;
            remember(captureEdit());
            bank.reverse[size_t(selected)] = reverse.getToggleState();
            if (publish) publish(bank);
            refresh();
        };
        for (int i = 0; i < 32; ++i) {
            auto& pad = pads[size_t(i)];
            pad.number = i + 1;
            pad.onClick = [this, i] {
                selected = i;
                if (selectedPadChanged) selectedPadChanged();
                refresh();
                if (trigger) trigger(i);
                pads[size_t(i)].flash();
            };
            addAndMakeVisible(pad);
        }
        syncStems();
        refresh();
    }

    ~SampleChopsView() override { cancelIsolation(); }

    void shutdown() {
        cancelIsolation();
        stemChooser.reset();
        chooser.reset();
        midiChooser.reset();
        flipView.shutdown();
    }

    std::function<void(const ChopBank&)> publish;
    std::function<void(int)> trigger;
    const juce::File& loadedFile() const { return sourceFile; }
    void restoreBank(const ChopBank& saved,const juce::File& file) {
        cancelIsolation();
        isolatedStems.reset();
        bank=saved;
        edits.clear();
        flipGenerated=false;
        poly.setToggleState(bank.polyphonic,juce::dontSendNotification);
        sensitivity.setValue(bank.sensitivity*100,juce::dontSendNotification);
        if (!bank.source.mono.empty()) {
            localGridTempo=bank.gridBpm;
            syncSliceControls();
        }
        pitch.setValue(bank.pitchSemitones,juce::dontSendNotification);
        windowSize.setSelectedId(bank.windowSeconds,juce::dontSendNotification);
        matchTempo.setToggleState(bank.sourceBpm>0,juce::dontSendNotification);
        if (bank.sourceBpm>0) sourceTempo.setValue(bank.sourceBpm,juce::dontSendNotification);
        updateGridTempo();
        sourceFile=file;
        filename=file.getFileName();
        resetFlipSource();
        syncStems();
        selected=-1;
        if (selectedPadChanged) selectedPadChanged();
        refresh();
        resized();
        if (pageChanged) pageChanged();
    }
    bool load(const juce::File& file,double offset=0.) {
        juce::String error;
        const bool sameStems=file==sourceFile && file.isDirectory();
        const auto mask=sameStems ? bank.stemMask : 15u;
        unsigned available=0;
        Sample decodedSample;
        const int seconds=file.isDirectory() ? 10 : windowSize.getSelectedId();
        const bool decoded=file.isDirectory() ? library.readStemWindow(file,decodedSample,error,offset,mask,available)
                                              : library.readSampleWindow(file,decodedSample,error,offset,seconds);
        if (!decoded) {
            status.setText(error, juce::dontSendNotification);
            return false;
        }
        cancelIsolation();
        isolatedStems.reset();
        bank.stereoSource.reset();
        bank.source=std::move(decodedSample);
        bank.windowSeconds=seconds;
        bank.count=0;
        edits.clear();
        if (!headerTabs) showFlipPage(false);
        sourceFile=file;
        bank.sourceOffset=offset;
        bank.stemMask=mask;
        bank.stemsAvailable=available;
        syncStems();
        filename = file.getFileName();
        resetFlipSource();
        autoChop();
        if (pageChanged) pageChanged();
        return true;
    }
    void useHeaderTabs() {
        headerTabs=true;
        openFlip.setVisible(false);
        flipView.useHeaderTabs(true);
    }
    bool isFlipPage() const { return flipView.isVisible(); }
    bool isBeatHeadPage() const { return beatHead.isVisible(); }
    void showFlipPage(bool enabled) { showAudioPage(enabled ? 1 : 0); }
    void showBeatHeadPage() { showAudioPage(2); }

    void showAudioPage(int page) {
        if (page==(isBeatHeadPage() ? 2 : isFlipPage() ? 1 : 0)) return;
        if (isBeatHeadPage()) beatHead.stopPreview();
        if (isFlipPage()) flipView.stopPreview();
        if (page && !extendedFlipSource && sourceFile.existsAsFile()) {
            juce::String error;
            if (library.readSampleWindow(sourceFile,flipSource,error,bank.sourceOffset,60.)) {
                extendedFlipSource=true;
                flipView.setSource(flipSource,bank.sourceBpm);
            }
        }
        if (page==2) refreshBeatHeadSource();
        for (auto* child : getChildren())
            child->setVisible(child==&flipView ? page==1 : child==&beatHead ? page==2
                              : page==0 && !(headerTabs && child==&openFlip));
        if (page==1) flipView.toFront(false);
        if (page==2) beatHead.toFront(false);
        if (pageChanged) pageChanged();
    }
    bool hasSample() const { return !bank.source.mono.empty(); }
    void resetChopOrder() {
        for (size_t i = 0; i < chopOrder.size(); ++i) chopOrder[i] = int(i);
    }
    bool canVaryChops() const {
        return hasSample() && (isBeatHeadPage() || isFlipPage() || bank.count > 1);
    }
    bool varyChops() {
        if (!canVaryChops()) return false;
        if (isBeatHeadPage()) { beatHead.generate(); return true; }
        if (isFlipPage()) return flipView.varyArrangement();
        const int first = juce::Random::getSystemRandom().nextInt(bank.count);
        const int second = (first + 1 + juce::Random::getSystemRandom().nextInt(bank.count - 1)) % bank.count;
        std::swap(chopOrder[size_t(first)], chopOrder[size_t(second)]);
        juce::StringArray order;
        for (int i = 0; i < bank.count; ++i) order.add(juce::String(chopOrder[size_t(i)] + 1));
        status.setText("Playback order: " + order.joinIntoString(" / "), juce::dontSendNotification);
        return true;
    }
    Sample renderChops(double bpm) {
        if (isBeatHeadPage()) { beatHead.setTempo(bpm); return beatHead.renderAudio(); }
        if (isFlipPage()) return flipView.renderAudio();
        Sample result;
        if (bank.count <= 0 || bank.source.rate <= 0) return result;
        result.rate = bank.source.rate;
        const auto speed = bank.speed(bpm);
        if (flipGenerated) {
            const auto genre=flipGenre.getSelectedId()-1;
            const auto hits=makeChopFlip(bank,genre,flipVariation);
            const auto framesPerTick=result.rate*60./std::clamp(bpm,40.,300.)/480.;
            result.mono.resize(size_t(std::llround(7680*framesPerTick)));
            std::array<ChopVoice,32> voices{};
            size_t next=0;
            for (size_t frame=0;frame<result.mono.size();++frame) {
                while (next<hits.size() && size_t(std::llround(hits[next].tick*framesPerTick))<=frame) {
                    const auto& hit=hits[next++];
                    startChopVoice(voices,{hit.pad,-1,0,hit.velocity/127.f,0,hit.transpose,hit.pickup,hit.cutoff},
                                   genre==2 || bank.polyphonic,result.rate);
                }
                for (auto& voice:voices) if (voice.pad>=0) {
                    const auto stereo=voice.next(bank,result.rate,speed);
                    result.mono[frame]+=(stereo[0]+stereo[1])*.4f;
                }
                const auto endFade=std::min(1.,(result.mono.size()-1-frame)/(.010*result.rate));
                result.mono[frame]=std::tanh(result.mono[frame])*float(endFade);
            }
            return result;
        }
        for (int i = 0; i < bank.count; ++i) {
            const int pad = chopOrder[size_t(i)];
            const int frames = int(std::ceil(bank.length(pad) / speed));
            for (int frame = 0; frame < frames; ++frame)
                result.mono.push_back(bank.at(pad, frame * speed / result.rate,speed));
        }
        return result;
    }
    void playChops(double bpm) {
        if (isBeatHeadPage()) { beatHead.setTempo(bpm); beatHead.playPreview(); return; }
        if (isFlipPage()) { flipView.playPreview(); return; }
        if (hasSample() && auditionFlip) auditionFlip(renderChops(bpm));
    }
    bool generateChops() {
        if (!hasSample()) return false;
        if (isBeatHeadPage()) { beatHead.generate(); return true; }
        if (flipView.isVisible()) { flipView.generate(); return true; }
        autoChop();
        return true;
    }
    void stopFlipPreview() { if (isBeatHeadPage()) beatHead.stopPreview(); else flipView.stopPreview(); }

    void setTempo(double tempo,bool fromHost=false) {
        flipView.setTempo(tempo,fromHost);
        beatHead.setTempo(tempo);
        if (fromHost) hostGridTempo=tempo;
        else if (bank.count==0) localGridTempo=tempo;
        followsHost=fromHost;
        updateGridTempo();
    }

    void setDefaultSliceCount(int slices) { count.setSelectedId(slices,juce::dontSendNotification); }

    void setRackLayout(bool active) {
        if (rackLayout==active) return;
        rackLayout=active;
        resized();
        repaint();
    }

    void resized() override {
        flipView.setBounds(getLocalBounds());
        beatHead.setBounds(getLocalBounds());
        const auto scaledHeight=[this](int pixels) {
            return juce::roundToInt(pixels*std::clamp(getHeight()/422.f,.33f,1.25f));
        };
        auto area=getLocalBounds().reduced(scaledHeight(16),scaledHeight(9));
        auto crate=area.removeFromTop(scaledHeight(38));
        const int slot=crate.getWidth()/13;
        crateFolder.setBounds(crate.removeFromLeft(slot*2).reduced(2));
        crateSearch.setBounds(crate.removeFromLeft(slot*2).reduced(2));
        crateResults.setBounds(crate.removeFromLeft(slot*3).reduced(2));
        crateNext.setBounds(crate.removeFromLeft(slot*2).reduced(2));
        crateShuffle.setBounds(crate.removeFromLeft(slot*2).reduced(2));
        nextWindow.setBounds(crate.reduced(2));
        auto stemActions=area.removeFromTop(scaledHeight(27));
        separateStems.setBounds(stemActions.removeFromLeft(stemActions.getWidth()/4).reduced(2));
        exportStems.setBounds(stemActions.removeFromLeft(stemActions.getWidth()/3).reduced(2));
        stemProgressBar.setBounds(stemActions.reduced(2));
        auto stems=area.removeFromTop(scaledHeight(29));
        stemFolder.setBounds(stems.removeFromLeft(stems.getWidth()/5).reduced(2,0));
        stemSolo.setBounds(stems.removeFromRight(stems.getWidth()/4).reduced(2,0));
        for (size_t i=0;i<stemGains.size();++i) {
            auto cell=stems.removeFromLeft(stems.getWidth()/int(stemGains.size()-i));
            stemToggles[i].setBounds(cell.removeFromLeft(cell.getWidth()/2));
            stemGains[i].setBounds(cell);
        }
        auto row = area.removeFromTop(scaledHeight(38));
        const int unit = row.getWidth() / 10;
        browse.setBounds(row.removeFromLeft(unit * 2).reduced(3));
        method.setBounds(row.removeFromLeft(unit * 2).reduced(3));
        count.setBounds(row.removeFromLeft(unit).reduced(3));
        bpm.setBounds(row.removeFromLeft(unit * 2).reduced(3));
        chop.setBounds(row.removeFromLeft(unit * 2).reduced(3));
        reverse.setBounds(row.reduced(3));
        auto info=area.removeFromTop(scaledHeight(26));
        output.setBounds(info.removeFromRight(info.getWidth()/4).reduced(3,0));
        const auto part=info.getWidth()/7;
        reChop.setBounds(info.removeFromRight(part*2).reduced(2,0));
        matchTempo.setBounds(info.removeFromRight(part).reduced(2,0));
        sourceTempo.setBounds(info.removeFromRight(part*2).reduced(2,0));
        openFlip.setBounds(info.removeFromRight(std::min(115,info.getWidth()/2)).reduced(2,0));
        status.setBounds(info);
        bpm.setTextBoxStyle(juce::Slider::TextBoxLeft,false,std::min(64,bpm.getWidth()/2),scaledHeight(22));
        sourceTempo.setTextBoxStyle(juce::Slider::TextBoxLeft,false,std::min(110,sourceTempo.getWidth()*2/3),scaledHeight(24));
        auto editRow=area.removeFromTop(scaledHeight(27));
        merge.setBounds(editRow.removeFromLeft(editRow.getWidth()/7).reduced(2,1));
        undoSlice.setBounds(editRow.removeFromLeft(editRow.getWidth()/6).reduced(2,1));
        windowSize.setBounds(editRow.removeFromLeft(editRow.getWidth()/5).reduced(2,1));
        pitch.setBounds(editRow.removeFromLeft(editRow.getWidth()/5).reduced(2,1));
        sliceHelp.setBounds(editRow.reduced(5,0));
        auto flipRow=area.removeFromTop(scaledHeight(29));
        const int unitFlip=flipRow.getWidth()/7;
        for (auto* item:std::initializer_list<juce::Component*>{&flipGenre,&generateFlip,&exportFlip,&poly,&detectTempo})
            item->setBounds(flipRow.removeFromLeft(unitFlip).reduced(2));
        sensitivity.setBounds(flipRow.reduced(2));
        auto padRowSettings=area.removeFromTop(scaledHeight(27));
        const int settingWidth=padRowSettings.getWidth()/4;
        for (auto& control:padSettings) control.setBounds(padRowSettings.removeFromLeft(settingWidth).reduced(2));
        if (rackLayout) {
            const int columns=bank.count>16 ? 16 : std::max(8,bank.count);
            auto padRow=area.removeFromBottom(scaledHeight(53));
            waveform=area.reduced(3,scaledHeight(5));
            for (int i=0;i<32;++i) {
                const int left=padRow.getX()+padRow.getWidth()*(i%columns)/columns;
                const int right=padRow.getX()+padRow.getWidth()*(i%columns+1)/columns;
                pads[size_t(i)].setBounds(i<(bank.count>16 ? 32 : columns) ? juce::Rectangle<int>(left,padRow.getY()+padRow.getHeight()*(i/columns)/2,right-left,padRow.getHeight()/(bank.count>16 ? 2 : 1)).reduced(scaledHeight(3))
                                                   : juce::Rectangle<int>());
            }
            return;
        }
        const int columns=bank.count>16 ? 8 : 4;
        const int pitch = std::min(area.getHeight() / 4, area.getWidth() / (columns*2));
        auto padArea = area.removeFromLeft(pitch * columns + 14).withTrimmedRight(14);
        waveform = area.reduced(3, 8);
        for (int i = 0; i < 32; ++i) {
            const int column = i % columns, rowFromBottom = i / columns;
            const int x = padArea.getX() + column * pitch;
            const int y = padArea.getY() + (3 - rowFromBottom) * pitch;
            pads[size_t(i)].setBounds(i<columns*4 ? juce::Rectangle<int>(x, y, pitch, pitch).reduced(std::max(2, pitch / 16)) : juce::Rectangle<int>());
        }
    }

    void paint(juce::Graphics& g) override {
        using namespace juce;
        g.fillAll(StudioLook::surfaceFor(*this,Colour(0xff141416),.13f));
        const auto waveAccent=Colour(0xff98ee4d);
        g.setColour(waveAccent.darker(.55f));
        g.drawRoundedRectangle(getLocalBounds().toFloat().reduced(1), 7, 1);
        g.setColour(Colour(0xff080808));
        g.fillRect(waveform);
        if (!hasSample()) return;
        const auto& data = bank.source.mono;
        const auto xAt = [&](size_t frame) { return float(waveform.getX()) + float(frame) / float(data.size()) * float(waveform.getWidth()); };
        const float y = float(waveform.getCentreY());
        if (selected >= 0) {
            const auto i = selected;
            g.setColour(Colour(0xff213820));
            g.fillRect(xAt(bank.start(i)), float(waveform.getY()), xAt(bank.end(i))-xAt(bank.start(i)), float(waveform.getHeight()));
        }
        for (int x = 0; x < waveform.getWidth(); ++x) {
            const auto begin = size_t(x) * data.size() / size_t(waveform.getWidth());
            const auto end = std::max(begin + 1, size_t(x + 1) * data.size() / size_t(waveform.getWidth()));
            const auto peak = std::minmax_element(data.begin() + begin, data.begin() + end);
            const auto height = float(waveform.getHeight()) * 0.46f;
            g.setColour(waveAccent);
            g.drawVerticalLine(waveform.getX()+x, y - std::clamp(*peak.second,-1.0f,1.0f) * height,
                               y - std::clamp(*peak.first,-1.0f,1.0f) * height);
        }
        g.setFont(FontOptions(12).withStyle("Bold"));
        for (int i=0;i<bank.count;++i) {
            const auto first=xAt(bank.start(i));
            const auto last=xAt(bank.end(i));
            if (bank.takeEnd[size_t(i)] && i!=selected) {
                g.setColour(waveAccent.withAlpha(.09f));
                g.fillRect(first,float(waveform.getY()),last-first,float(waveform.getHeight()));
            }
            if (last-first>=21) {
                g.setColour(waveAccent.withAlpha(.88f));
                g.drawText(String(i+1),Rectangle<float>(first+3,float(waveform.getY()+3),last-first-6,15),
                           Justification::centredLeft);
            }
        }
        for (int i = 1; i <= bank.count; ++i) {
            g.setColour(waveAccent.brighter(.5f));
            g.drawLine(xAt(bank.edges[size_t(i)]), float(waveform.getY()),
                       xAt(bank.edges[size_t(i)]), float(waveform.getBottom()));
        }
    }

    void mouseDown(const juce::MouseEvent& e) override {
        if (!waveform.contains(e.getPosition()) || !bank.count) return;
        const auto where=frameAt(e.x);
        int nearest=-1;
        auto distance=std::max<size_t>(1,bank.source.mono.size()*8/size_t(waveform.getWidth()))+1;
        for (int i=0;i<=bank.count;++i) {
            const auto edge=bank.edges[size_t(i)];
            const auto gap=std::max(edge,where)-std::min(edge,where);
            if (gap<distance) { nearest=i; distance=gap; }
        }
        if (e.mods.isPopupMenu()) {
            removeMarker(nearest);
            return;
        }
        if (e.getNumberOfClicks()>1) return;
        if (nearest>=0) {
            dragging=nearest;
            dragBefore=captureEdit();
            return;
        }
        const auto pad=bank.padAt(where);
        if (pad>=0) {
            selected=pad;
            if (selectedPadChanged) selectedPadChanged();
            refresh();
            if (trigger) trigger(pad);
        }
    }

    void mouseDoubleClick(const juce::MouseEvent& e) override {
        if (!waveform.contains(e.getPosition())) return;
        dragging=-1;
        const auto frame=frameAt(e.x);
        const auto pad=bank.padAt(frame);
        const auto before=captureEdit();
        if (!bank.splitAt(frame)) return;
        remember(before);
        finishEdit(pad+1);
    }

    void mouseDrag(const juce::MouseEvent& e) override {
        if (dragging<0 || waveform.isEmpty()) return;
        const auto i=size_t(dragging);
        const auto upper=dragging==bank.count ? bank.source.mono.size() : bank.edges[i+1]-1;
        const auto lower=i>0 ? bank.edges[i-1]+1 : 0;
        const auto edge=bank.snap(frameAt(e.x),lower,upper);
        if (edge==bank.edges[i]) return;
        if (i>0) bank.takeEnd[i-1]=0;
        if (i<size_t(bank.count)) bank.takeEnd[i]=0;
        bank.edges[i]=edge;
        repaint();
    }

    void mouseUp(const juce::MouseEvent&) override {
        if (dragging<0) return;
        const auto marker=dragging;
        dragging=-1;
        if (bank.edges==dragBefore.edges) {
            bank.takeEnd=dragBefore.ends;
            return;
        }
        remember(dragBefore);
        bank.mode=ChopMode::manual;
        finishEdit(std::max(0,marker-1));
    }

private:
    Library& library;
    juce::File sourceFile,crateRoot;
    juce::Array<juce::File> crateFiles,crateMatches;
    juce::TextButton crateFolder{"Crate Folder"},crateNext{"Next Sample"},crateShuffle{"Surprise Me"},nextWindow{"Next Window"},reChop{"New Chop for Pad"};
    juce::TextButton stemFolder{"Open Stem Folder"};
    std::array<juce::ToggleButton,4> stemToggles;
    juce::ComboBox stemSolo;
    juce::TextEditor crateSearch;
    juce::ComboBox crateResults;
    juce::ToggleButton matchTempo{"Match BPM"};
    juce::Slider sourceTempo;
    int crateSelected=-1;

    juce::TextButton separateStems{"Isolate 4 Stems"};
    ExportDragButton exportStems{"Export Active Stems"};
    std::array<juce::Slider,4> stemGains;
    std::shared_ptr<StemJob> pendingStems,isolatedStems;
    std::unique_ptr<StemWorker> stemWorker;
    std::unique_ptr<juce::FileChooser> stemChooser;
    double stemProgress=0;
    juce::ProgressBar stemProgressBar{stemProgress};

    void cancelIsolation() {
        stopTimer();
        stemWorker.reset();
        pendingStems.reset();
        stemProgress=0;
    }

    void beginIsolation() {
        using namespace juce;
        if (pendingStems || !sourceFile.existsAsFile() || !hasSample()) return;
        pendingStems=std::make_shared<StemJob>();
        const auto base=userContentFolder("Stems").getChildFile("Chop Deck Stems");
        pendingStems->folder=base.getChildFile(sourceFile.getFileNameWithoutExtension()+" "+Uuid().toString());
        const auto job=pendingStems;
        stemProgress=0;
        separateStems.setEnabled(false);
        startTimerHz(20);
        stemWorker=std::make_unique<StemWorker>(job,sourceFile,bank.sourceOffset,int(bank.source.mono.size()));
        if (!stemWorker->startThread(Thread::Priority::low)) {
            cancelIsolation();
            separateStems.setEnabled(true);
            status.setText("Could not start the stem worker.",dontSendNotification);
        }
    }

    void timerCallback() override {
        if (!pendingStems) return;
        stemProgress=pendingStems->progress.load(std::memory_order_relaxed)*.01;
        if (!pendingStems->done.load(std::memory_order_acquire)) return;
        stopTimer();
        auto job=std::move(pendingStems);
        stemWorker.reset();
        if (job->error.isNotEmpty()) {
            separateStems.setEnabled(true);
            status.setText(job->error,juce::dontSendNotification);
            return;
        }
        isolatedStems=std::move(job);
        stemProgress=1;
        sourceFile=isolatedStems->folder;
        bank.sourceOffset=0;
        bank.stemMask=bank.stemsAvailable=15;
        for (auto& gain:stemGains) gain.setValue(0,juce::dontSendNotification);
        syncStems();
        mixStems(false);
        status.setText("DSP isolation ready • Solo, mute, or export the stems.",juce::dontSendNotification);
    }

    juce::StringArray activeStemFiles() const {
        juce::StringArray paths;
        if (!sourceFile.isDirectory()) return paths;
        for (const auto& file:sourceFile.findChildFiles(juce::File::findFiles,false,"*.wav")) {
            auto name=file.getFileNameWithoutExtension().trim().toLowerCase();
            if (name=="music" || name=="instrumental") name="other";
            for (size_t i=0;i<stemNames.size();++i)
                if ((bank.stemMask & (1u<<i)) && name.equalsIgnoreCase(stemNames[i]))
                    paths.add(file.getFullPathName());
        }
        return paths;
    }

    void chooseStemExport() {
        using namespace juce;
        const auto paths=activeStemFiles();
        if (paths.isEmpty()) return;
        stemChooser=std::make_unique<FileChooser>("Export active stems",userContentFolder("Stems"));
        const Component::SafePointer<SampleChopsView> safe(this);
        stemChooser->launchAsync(FileBrowserComponent::openMode | FileBrowserComponent::canSelectDirectories,
            [safe,paths](const FileChooser& chooser) {
                const auto folder=chooser.getResult();
                if (!safe || !folder.isDirectory()) return;
                bool copied=true;
                for (const auto& path:paths) {
                    const File source(path);
                    const auto target=folder.getNonexistentChildFile(source.getFileNameWithoutExtension(),".wav",false);
                    copied=source.copyFileTo(target) && copied;
                }
                safe->status.setText(copied ? "Active stems exported." : "Some stems could not be exported.",
                                     dontSendNotification);
            });
    }

    void syncStems() {
        separateStems.setEnabled(sourceFile.existsAsFile() && !pendingStems);
        exportStems.setEnabled(sourceFile.isDirectory() && bank.stemMask!=0);

        stemSolo.setEnabled(bank.stemsAvailable!=0);
        stemSolo.setSelectedId(1,juce::dontSendNotification);
        for (size_t i=0;i<stemToggles.size();++i) {
            stemGains[i].setEnabled(isolatedStems!=nullptr);
            stemToggles[i].setEnabled((bank.stemsAvailable & (1u<<i))!=0);
            stemToggles[i].setToggleState((bank.stemMask & (1u<<i))!=0,juce::dontSendNotification);
            stemSolo.setItemEnabled(int(i)+2,(bank.stemsAvailable & (1u<<i))!=0);
        }
    }

    void mixStems(bool audition=true) {
        if (!bank.stemsAvailable) return;
        unsigned mask=0;
        const auto solo=stemSolo.getSelectedId()-2;
        if (solo>=0) mask=1u<<unsigned(solo);
        else for (size_t i=0;i<stemToggles.size();++i)
            if (stemToggles[i].getToggleState()) mask|=1u<<i;
        juce::String error;
        Sample mixed;
        unsigned available=0;
        if (isolatedStems) {
            mixed.rate=isolatedStems->rate;
            mixed.mono.assign(bank.source.mono.size(),0);
            available=15;
            auto stereo=std::make_shared<ChopBank::StereoSource>();
            for (auto& channel:*stereo) channel.resize(mixed.mono.size());
            for (size_t i=0;i<stemNames.size();++i) {
                if (!(mask & (1u<<i))) continue;
                const auto& audio=isolatedStems->audio[i];
                const auto* left=audio.getReadPointer(0);
                const auto* right=audio.getReadPointer(1);
                const auto gain=juce::Decibels::decibelsToGain(float(stemGains[i].getValue()));
                for (size_t frame=0;frame<mixed.mono.size();++frame) {
                    (*stereo)[0][frame]+=gain*left[frame];
                    (*stereo)[1][frame]+=gain*right[frame];
                }
            }
            for (size_t frame=0;frame<mixed.mono.size();++frame)
                mixed.mono[frame]=((*stereo)[0][frame]+(*stereo)[1][frame])*.5f;
            bank.stereoSource=std::move(stereo);
        } else if (!library.readStemWindow(sourceFile,mixed,error,bank.sourceOffset,mask,available)
            || mixed.mono.size()!=bank.source.mono.size() || mixed.rate!=bank.source.rate) {
            status.setText(error.isNotEmpty() ? error : "The source stems have changed.",juce::dontSendNotification);
            return;
        }
        bank.source=std::move(mixed);
        bank.stemsAvailable=available;
        bank.stemMask=mask;
        bank.snapEdges();
        exportStems.setEnabled(sourceFile.isDirectory() && mask!=0);
        resetFlipSource();
        if (publish) publish(bank);
        refresh();
        if (audition && selected>=0 && trigger) trigger(selected);
    }
    void indexCrate(const juce::File& root) {
        crateRoot=root;
        crateFiles.clear();
        for (const auto& entry:juce::RangedDirectoryIterator(root,true,"*.wav;*.aif;*.aiff;*.mp3;*.flac;*.ogg"))
            if (entry.getFile().existsAsFile() && crateFiles.size()<20000) crateFiles.add(entry.getFile());
            else if (crateFiles.size()>=20000) break;
        crateFiles.sort();
        filterCrate();
    }
    void filterCrate() {
        crateMatches.clear();
        const auto query=crateSearch.getText().trim();
        for (const auto& file:crateFiles)
            if (file.getRelativePathFrom(crateRoot).containsIgnoreCase(query)) crateMatches.add(file);
        crateSelected=-1;
        crateResults.clear(juce::dontSendNotification);
        for (int i=0;i<juce::jmin(250,crateMatches.size());++i)
            crateResults.addItem(crateMatches[i].getRelativePathFrom(crateRoot),i+1);
        crateResults.setTextWhenNothingSelected(juce::String(crateMatches.size())+" matches");
    }
    void stepCrate(bool random) {
        
        const int size=crateMatches.size();
        if (!size) {
            status.setText("Choose a folder containing your audio samples.",juce::dontSendNotification);
            return;
        }
        const auto first=crateSelected+1;
        const auto offset=random ? juce::Random::getSystemRandom().nextInt(juce::jmax(1,size-1)) : 0;
        for (int attempt=0;attempt<juce::jmin(12,size);++attempt)
            if (auditionCrate((first+offset+attempt)%size)) return;
        status.setText("No playable files found in this selection.",juce::dontSendNotification);
    }
    bool auditionCrate(int index) {
        const auto presetCount=count.getSelectedId();
        count.setSelectedId(7,juce::dontSendNotification);
        if (!load(crateMatches[index])) {
            count.setSelectedId(presetCount,juce::dontSendNotification);
            return false;
        }
        crateSelected=index;
        if (index<250) crateResults.setSelectedId(index+1,juce::dontSendNotification);
        else crateResults.setText(crateMatches[index].getFileName(),juce::dontSendNotification);
        if (bank.count>0 && trigger) trigger(0);
        return true;
    }
    ChopBank bank;
    std::array<int,32> chopOrder{};
    Sample flipSource;
    bool extendedFlipSource=false;
    LoopFlipView flipView;
    BeatHeadView beatHead;
    void refreshBeatHeadSource() {
        beatHead.setSource(extendedFlipSource ? &flipSource : &bank.source,bank.sourceBpm,filename);
    }
    void resetFlipSource() {
        resetChopOrder();
        flipView.setSource(bank.source,bank.sourceBpm);
        extendedFlipSource=false;
        flipSource={};
        if (isBeatHeadPage()) {
            juce::String error;
            if (sourceFile.existsAsFile())
                extendedFlipSource=library.readSampleWindow(sourceFile,flipSource,error,bank.sourceOffset,60.);
            if (extendedFlipSource) flipView.setSource(flipSource,bank.sourceBpm);
            refreshBeatHeadSource();
        }
    }
    juce::TextButton openFlip{"Loop Flip"};
    juce::String filename;
    juce::Rectangle<int> waveform;
    std::unique_ptr<juce::FileChooser> chooser;
    std::array<DrumPad, 32> pads;
    juce::TextButton browse{"Drop / Browse Sample"}, chop{"Auto Chop"};
    juce::TextButton merge{"Merge Left"},undoSlice{"Undo Slice Edit"};
    juce::Label sliceHelp;
    juce::ComboBox method, count, windowSize;
    juce::Slider pitch, sensitivity;
    juce::ComboBox flipGenre;
    juce::TextButton generateFlip{"Generate Chop Flip"},detectTempo{"Detect BPM"};
    ExportDragButton exportFlip{"Export Chop MIDI"};
    juce::ToggleButton poly{"Polyphonic"};
    std::array<juce::Slider,4> padSettings;
    static constexpr std::array<float ChopBank::Pad::*,4> padFields{
        &ChopBank::Pad::pitch,&ChopBank::Pad::cutoff,&ChopBank::Pad::gain,&ChopBank::Pad::pan};
    unsigned flipVariation=0;
    bool flipGenerated=false;
    std::unique_ptr<juce::FileChooser> midiChooser;

    bool writeFlipMidi(const juce::File& file) const {
        using namespace juce;
        const auto hits=makeChopFlip(bank,flipGenre.getSelectedId()-1,flipVariation);
        if (hits.empty()) return false;
        MidiMessageSequence sequence;
        const auto add=[&](MidiMessage message,int tick) {
            message.setTimeStamp(tick);
            sequence.addEvent(message);
        };
        const auto tempo=std::clamp(followsHost ? hostGridTempo : localGridTempo,40.,300.);
        add(MidiMessage::tempoMetaEvent(int(std::round(60000000./tempo))),0);
        for (size_t i=0;i<hits.size();++i) {
            const auto& hit=hits[i];
            const int end=i+1<hits.size() ? hits[i+1].tick : 7680;
            add(MidiMessage::noteOn(1,36+hit.pad,uint8(hit.velocity)),hit.tick);
            add(MidiMessage::noteOff(1,36+hit.pad),std::min(hit.tick+119,end-1));
        }
        add(MidiMessage::endOfTrack(),7680);
        MidiFile midi;
        midi.setTicksPerQuarterNote(480);
        midi.addTrack(sequence);
        FileOutputStream output(file);
        return output.openedOk() && output.setPosition(0) && output.truncate().wasOk() && midi.writeTo(output);
    }

    void saveFlipMidi() {
        using namespace juce;
        if (!flipGenerated || !bank.count) return;
        midiChooser=std::make_unique<FileChooser>("Save chop pattern",
            File::getSpecialLocation(File::userDocumentsDirectory).getChildFile("Chop Flip.mid"),"*.mid");
        const Component::SafePointer<SampleChopsView> safe(this);
        midiChooser->launchAsync(FileBrowserComponent::saveMode | FileBrowserComponent::canSelectFiles |
            FileBrowserComponent::warnAboutOverwriting,[safe](const FileChooser& chooser) {
                if (safe && chooser.getResult()!=File{} && !safe->writeFlipMidi(chooser.getResult().withFileExtension(".mid")))
                    safe->status.setText("Could not export chop MIDI.",dontSendNotification);
            });
    }
    juce::Slider bpm;
    juce::ToggleButton reverse{"Reverse Pad"};
    juce::Label status;
    int selected = -1, dragging = -1;
    bool rackLayout=false,headerTabs=false;

    size_t frameAt(int x) const {
        return size_t(std::clamp(x-waveform.getX(),0,waveform.getWidth())) * bank.source.mono.size() / size_t(waveform.getWidth());
    }
    struct SliceEdit {
        std::array<size_t,33> edges;
        std::array<bool,32> reverse;
        std::array<ChopBank::Pad,32> padSounds;
        std::array<size_t,32> starts,ends;
        int count,requested,selected;
        ChopMode mode;
        double tempo;
    };
    std::vector<SliceEdit> edits;
    SliceEdit dragBefore{};
    double localGridTempo=120.,hostGridTempo=120.;
    bool followsHost=false;

    SliceEdit captureEdit() const {
        return {bank.edges,bank.reverse,bank.pads,bank.takeStart,bank.takeEnd,bank.count,bank.requestedCount,
                selected,bank.mode,bank.gridBpm};
    }
    void remember(const SliceEdit& before) {
        if (edits.size()==24) edits.erase(edits.begin());
        edits.push_back(before);
    }
    void updateGridTempo() {
        bpm.setEnabled(!followsHost && bank.sourceBpm==0);
        bpm.setValue(bank.sourceBpm>0 ? bank.sourceBpm : followsHost ? hostGridTempo : localGridTempo,
                     juce::dontSendNotification);
    }
    void syncSliceControls() {
        method.setSelectedId(int(bank.mode)+1,juce::dontSendNotification);
        count.setSelectedId(bank.requestedCount,juce::dontSendNotification);
    }
    void finishEdit(int pad) {
        selected=pad;
        method.setSelectedId(int(bank.mode)+1,juce::dontSendNotification);
        if (selectedPadChanged) selectedPadChanged();
        if (publish) publish(bank);
        refresh();
        resized();
    }
    void removeMarker(int marker) {
        const auto before=captureEdit();
        if (!bank.removeMarker(marker)) return;
        remember(before);
        finishEdit(marker-1);
    }
    void autoChop() {
        resetChopOrder();
        flipGenerated=false;
        if (!hasSample()) return;
        const auto mode=ChopMode(juce::jlimit(0,int(ChopMode::lazy),method.getSelectedId()-1));
        if (mode==ChopMode::manual && bank.count && bank.mode==ChopMode::manual) return;
        if (bank.count) remember(captureEdit());
        bank.slice(mode,count.getSelectedId(),bpm.getValue());
        finishEdit(-1);
        if (!bank.count) status.setText(mode==ChopMode::tails ? "No clear decay tails found. Try manual markers."
                                                           : "No isolated hits found. Try manual markers.",
                                         juce::dontSendNotification);
    }
    void refresh() {
        using namespace juce;
        chop.setEnabled(hasSample());
        generateFlip.setEnabled(bank.count>0);
        detectTempo.setEnabled(hasSample());
        for (size_t i=0;i<padSettings.size();++i) {
            padSettings[i].setEnabled(selected>=0 && selected<bank.count);
            if (selected>=0 && selected<bank.count)
                padSettings[i].setValue(bank.pads[selected].*padFields[i],dontSendNotification);
        }
        merge.setEnabled(selected>0 && selected<bank.count);
        undoSlice.setEnabled(!edits.empty());
        openFlip.setEnabled(bank.count!=0);
        reverse.setEnabled(selected >= 0);
        reChop.setEnabled(selected>=0);
        nextWindow.setEnabled(hasSample());
        pitch.setEnabled(hasSample());
        reverse.setToggleState(selected >= 0 && bank.reverse[size_t(selected)], dontSendNotification);
        for (int i = 0; i < 32; ++i) {
            auto& pad = pads[size_t(i)];
            pad.voice = i >= bank.count ? "Empty" : bank.reverse[size_t(i)] ? "Reverse" : "Slice";
            pad.setButtonText("Pad " + String(i + 1) + " " + pad.voice);
            pad.selected = i == selected;
            pad.repaint();
            pad.setEnabled(i < bank.count);
        }
        status.setText(bank.count ? filename+"  •  "+String(bank.count)+" slices  •  "+String(bank.sourceOffset,0)+"s"
                                 : hasSample() ? filename+"  •  No slices found"
                                               : "Drop an audio sample or browse to load one.",
                       dontSendNotification);
        repaint();
    }
};
}

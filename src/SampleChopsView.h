#pragma once
#include "ContentLocation.h"
#include "Library.h"
#include "DrumPad.h"
#include "SampleChops.h"
#include "LoopFlipView.h"

namespace bgp {
class SampleChopsView : public juce::Component {
public:
    juce::ComboBox output;
    std::function<void()> selectedPadChanged;
    std::function<void(Sample)> auditionFlip;
    int selectedPad() const { return selected; }
    void flashPads(unsigned hits) {
        for (int i=0;i<bank.count;++i)
            if (hits & (1u<<i)) pads[size_t(i)].flash();
    }
    explicit SampleChopsView(Library& files) : library(files) {
        using namespace juce;
        for (auto* control : std::initializer_list<Component*>{&browse, &method, &count, &bpm, &chop, &reverse, &status, &output})
            addAndMakeVisible(*control);
        for (auto* item : std::initializer_list<Component*>{&crateFolder,&crateSearch,&crateResults,&crateNext,&crateShuffle,&nextWindow,&stemFolder,&stemSolo,&reChop,&matchTempo,&sourceTempo})
            addAndMakeVisible(*item);
        addAndMakeVisible(openFlip);
        addChildComponent(flipView);
        flipView.audition=[this](Sample sample) { if (auditionFlip) auditionFlip(std::move(sample)); };
        flipView.close=[this] { flipView.setVisible(false); };
        openFlip.onClick=[this] {
            if (!extendedFlipSource && sourceFile.existsAsFile()) {
                juce::String error;
                if (library.readSampleWindow(sourceFile,flipSource,error,bank.sourceOffset,60.)) {
                    extendedFlipSource=true;
                    flipView.setSource(flipSource,bank.sourceBpm);
                }
            }
            flipView.setVisible(true);
            flipView.toFront(false);
        };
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
            if (sourceFile.exists() && load(sourceFile,bank.sourceOffset+10) && trigger) trigger(0);
        };
        stemFolder.onClick=[this, safe] {
            chooser=std::make_unique<FileChooser>("Choose a folder of aligned stems",crateRoot);
            chooser->launchAsync(FileBrowserComponent::openMode | FileBrowserComponent::canSelectDirectories,
                [safe](const FileChooser& dialog) {
                    if (safe && dialog.getResult().isDirectory()) safe->load(dialog.getResult());
                });
        };
        stemSolo.addItemList({"No solo","Vocals only","Drums only","Bass only","Music only"},1);
        stemSolo.setSelectedId(1,dontSendNotification);
        stemSolo.onChange=[this] { mixStems(); };
        for (size_t i=0;i<stemToggles.size();++i) {
            auto& toggle=stemToggles[i];
            toggle.setButtonText(std::array{"Vox","Drums","Bass","Music"}[i]);
            toggle.setToggleState(true,dontSendNotification);
            toggle.onClick=[this] {
                stemSolo.setSelectedId(1,dontSendNotification);
                mixStems();
            };
            addAndMakeVisible(toggle);
        }
        reChop.onClick=[this] {
            if (!bank.reroll(selected,Random::getSystemRandom().nextDouble())) return;
            if (publish) publish(bank);
            refresh();
            if (trigger) trigger(selected);
        };
        sourceTempo.setRange(40,240,1);
        sourceTempo.setValue(120);
        sourceTempo.setTextValueSuffix(" source BPM");
        sourceTempo.setTextBoxStyle(Slider::TextBoxLeft,false,110,24);
        const auto timing=[this] {
            bank.sourceBpm=matchTempo.getToggleState() ? int(sourceTempo.getValue()) : 0;
            if (publish && hasSample()) publish(bank);
        };
        matchTempo.onClick=timing;
        sourceTempo.onValueChange=timing;
        method.addItemList({"Even slices", "Transient slices", "Quarter-note grid", "Eighth-note grid",
                            "Sixteenth-note grid", "Eighth-note triplets"}, 1);
        method.setSelectedId(1);
        for (const int n : {4, 7, 8, 12, 16}) count.addItem(String(n) + " pads", n);
        count.setSelectedId(16);
        count.setName("Chop pad count");
        count.onChange=[this] { resized(); };
        bpm.setRange(40, 240, 1);
        bpm.setValue(120);
        bpm.setTextValueSuffix(" BPM");
        bpm.setTextBoxStyle(Slider::TextBoxLeft, false, 64, 22);
        browse.onClick = [this] {
            chooser = std::make_unique<FileChooser>("Load a sample to chop", bgp::installedInstrumentFolder(), "*.wav;*.aif;*.aiff");
            chooser->launchAsync(FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles,
                [this](const FileChooser& browser) { if (browser.getResult().existsAsFile()) load(browser.getResult()); });
        };
        chop.onClick = [this] { autoChop(); };
        reverse.onClick = [this] {
            if (selected < 0) return;
            bank.reverse[size_t(selected)] = reverse.getToggleState();
            publish(bank);
            refresh();
        };
        for (int i = 0; i < 16; ++i) {
            auto& pad = pads[size_t(i)];
            pad.number = i + 1;
            pad.onClick = [this, i] {
                selected = i;
                if (selectedPadChanged) selectedPadChanged();
                refresh();
                trigger(i);
                pads[size_t(i)].flash();
            };
            addAndMakeVisible(pad);
        }
        syncStems();
        refresh();
    }

    std::function<void(const ChopBank&)> publish;
    std::function<void(int)> trigger;
    const juce::File& loadedFile() const { return sourceFile; }
    void restoreBank(const ChopBank& saved,const juce::File& file) {
        bank=saved;
        matchTempo.setToggleState(bank.sourceBpm>0,juce::dontSendNotification);
        if (bank.sourceBpm>0) sourceTempo.setValue(bank.sourceBpm,juce::dontSendNotification);
        sourceFile=file;
        filename=file.getFileName();
        resetFlipSource();
        syncStems();
        selected=-1;
        refresh();
        resized();
    }
    bool load(const juce::File& file,double offset=0.) {
        juce::String error;
        const bool sameStems=file==sourceFile && file.isDirectory();
        const auto mask=sameStems ? bank.stemMask : 15u;
        unsigned available=0;
        const bool decoded=file.isDirectory() ? library.readStemWindow(file,bank.source,error,offset,mask,available)
                                              : library.readSampleWindow(file,bank.source,error,offset);
        if (!decoded) {
            status.setText(error + " (WAV/AIFF)", juce::dontSendNotification);
            return false;
        }
        sourceFile=file;
        bank.sourceOffset=offset;
        bank.stemMask=mask;
        bank.stemsAvailable=available;
        syncStems();
        filename = file.getFileName();
        resetFlipSource();
        autoChop();
        return true;
    }
    bool hasSample() const { return !bank.source.mono.empty(); }
    bool generateChops() {
        if (!hasSample()) return false;
        if (flipView.isVisible()) { flipView.generate(); return true; }
        autoChop();
        return true;
    }
    void setTempo(double tempo,bool fromHost=false) {
        flipView.setTempo(tempo,fromHost);
        bpm.setEnabled(!fromHost);
        if (fromHost || bank.count==0) bpm.setValue(tempo,juce::dontSendNotification);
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
        auto area = getLocalBounds().reduced(16, 9);
        auto crate=area.removeFromTop(38);
        const int slot=crate.getWidth()/13;
        crateFolder.setBounds(crate.removeFromLeft(slot*2).reduced(2));
        crateSearch.setBounds(crate.removeFromLeft(slot*2).reduced(2));
        crateResults.setBounds(crate.removeFromLeft(slot*3).reduced(2));
        crateNext.setBounds(crate.removeFromLeft(slot*2).reduced(2));
        crateShuffle.setBounds(crate.removeFromLeft(slot*2).reduced(2));
        nextWindow.setBounds(crate.reduced(2));
        auto stems=area.removeFromTop(29);
        stemFolder.setBounds(stems.removeFromLeft(stems.getWidth()/5).reduced(2,0));
        for (auto& control:stemToggles) control.setBounds(stems.removeFromLeft(stems.getWidth()/6).reduced(2,0));
        stemSolo.setBounds(stems.removeFromLeft(stems.getWidth()/2).reduced(2,0));
        auto row = area.removeFromTop(38);
        const int unit = row.getWidth() / 10;
        browse.setBounds(row.removeFromLeft(unit * 2).reduced(3));
        method.setBounds(row.removeFromLeft(unit * 2).reduced(3));
        count.setBounds(row.removeFromLeft(unit).reduced(3));
        bpm.setBounds(row.removeFromLeft(unit * 2).reduced(3));
        chop.setBounds(row.removeFromLeft(unit * 2).reduced(3));
        reverse.setBounds(row.reduced(3));
        auto info=area.removeFromTop(26);
        output.setBounds(info.removeFromRight(info.getWidth()/4).reduced(3,0));
        const auto part=info.getWidth()/7;
        reChop.setBounds(info.removeFromRight(part*2).reduced(2,0));
        matchTempo.setBounds(info.removeFromRight(part).reduced(2,0));
        sourceTempo.setBounds(info.removeFromRight(part*2).reduced(2,0));
        openFlip.setBounds(info.removeFromRight(std::min(115,info.getWidth()/2)).reduced(2,0));
        status.setBounds(info);
        if (rackLayout) {
            const int columns=std::max(8,bank.count);
            auto padRow=area.removeFromBottom(53);
            waveform=area.reduced(3,5);
            for (int i=0;i<16;++i) {
                const int left=padRow.getX()+padRow.getWidth()*i/columns;
                const int right=padRow.getX()+padRow.getWidth()*(i+1)/columns;
                pads[size_t(i)].setBounds(i<columns ? juce::Rectangle<int>(left,padRow.getY(),right-left,53).reduced(3)
                                                   : juce::Rectangle<int>());
            }
            return;
        }
        const int pitch = std::min(area.getHeight() / 4, area.getWidth() / 8);
        auto padArea = area.removeFromLeft(pitch * 4 + 14).withTrimmedRight(14);
        waveform = area.reduced(3, 8);
        for (int i = 0; i < 16; ++i) {
            const int column = i % 4, rowFromBottom = i / 4;
            const int x = padArea.getX() + column * pitch;
            const int y = padArea.getY() + (3 - rowFromBottom) * pitch;
            pads[size_t(i)].setBounds(juce::Rectangle<int>(x, y, pitch, pitch).reduced(std::max(2, pitch / 16)));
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
        if (bank.count == 0) return;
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
        for (int i = 1; i <= bank.count; ++i) {
            g.setColour(waveAccent.brighter(.5f));
            g.drawLine(xAt(bank.edges[size_t(i)]), float(waveform.getY()),
                       xAt(bank.edges[size_t(i)]), float(waveform.getBottom()));
        }
    }

    void mouseDown(const juce::MouseEvent& e) override {
        if (!waveform.contains(e.getPosition()) || bank.count == 0) return;
        const auto where = frameAt(e.x);
        const auto tolerance = std::max<size_t>(1, bank.source.mono.size() * 8 / size_t(waveform.getWidth()));
        for (int i = 1; i <= bank.count; ++i) {
            const auto edge = bank.edges[size_t(i)];
            if (std::max(edge, where) - std::min(edge, where) <= tolerance) {
                dragging = i;
                return;
            }
        }
    }
    void mouseDrag(const juce::MouseEvent& e) override {
        if (dragging < 1) return;
        const auto i = size_t(dragging);
        const auto upper = dragging == bank.count ? bank.source.mono.size() : bank.edges[i+1] - 1;
        if (i>0) bank.takeEnd[i-1]=0;
        if (i<size_t(bank.count)) bank.takeEnd[i]=0;
        bank.edges[i] = std::clamp(frameAt(e.x), bank.edges[i-1] + 1, upper);
        repaint();
    }
    void mouseUp(const juce::MouseEvent&) override {
        if (dragging < 1) return;
        dragging = -1;
        publish(bank);
    }

private:
    Library& library;
    juce::File sourceFile,crateRoot;
    juce::Array<juce::File> crateFiles,crateMatches;
    juce::TextButton crateFolder{"Crate Folder"},crateNext{"Next Sample"},crateShuffle{"Surprise Me"},nextWindow{"Next 10 sec"},reChop{"New Chop for Pad"};
    juce::TextButton stemFolder{"Open Stem Folder"};
    std::array<juce::ToggleButton,4> stemToggles;
    juce::ComboBox stemSolo;
    juce::TextEditor crateSearch;
    juce::ComboBox crateResults;
    juce::ToggleButton matchTempo{"Match BPM"};
    juce::Slider sourceTempo;
    int crateSelected=-1;

    void syncStems() {
        stemSolo.setEnabled(bank.stemsAvailable!=0);
        stemSolo.setSelectedId(1,juce::dontSendNotification);
        for (size_t i=0;i<stemToggles.size();++i) {
            stemToggles[i].setEnabled((bank.stemsAvailable & (1u<<i))!=0);
            stemToggles[i].setToggleState((bank.stemMask & (1u<<i))!=0,juce::dontSendNotification);
            stemSolo.setItemEnabled(int(i)+2,(bank.stemsAvailable & (1u<<i))!=0);
        }
    }

    void mixStems() {
        if (!bank.stemsAvailable) return;
        unsigned mask=0;
        const auto solo=stemSolo.getSelectedId()-2;
        if (solo>=0) mask=1u<<unsigned(solo);
        else for (size_t i=0;i<stemToggles.size();++i)
            if (stemToggles[i].getToggleState()) mask|=1u<<i;
        juce::String error;
        Sample mixed;
        unsigned available=0;
        if (!library.readStemWindow(sourceFile,mixed,error,bank.sourceOffset,mask,available)
            || mixed.mono.size()!=bank.source.mono.size() || mixed.rate!=bank.source.rate) {
            status.setText(error.isNotEmpty() ? error : "The source stems have changed.",juce::dontSendNotification);
            return;
        }
        bank.source=std::move(mixed);
        bank.stemsAvailable=available;
        bank.stemMask=mask;
        if (publish) publish(bank);
        refresh();
        if (selected>=0 && trigger) trigger(selected);
    }
    void indexCrate(const juce::File& root) {
        crateRoot=root;
        crateFiles.clear();
        for (const auto& entry:juce::RangedDirectoryIterator(root,true,"*.wav;*.aif;*.aiff"))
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
        if (!crateRoot.isDirectory()) indexCrate(installedInstrumentFolder());
        const int size=crateMatches.size();
        if (!size) {
            status.setText("Choose a crate folder with WAV or AIFF files.",juce::dontSendNotification);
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
    Sample flipSource;
    bool extendedFlipSource=false;
    LoopFlipView flipView;
    void resetFlipSource() {
        flipView.setSource(bank.source,bank.sourceBpm);
        extendedFlipSource=false;
        flipSource={};
    }
    juce::TextButton openFlip{"Loop Flip"};
    juce::String filename;
    juce::Rectangle<int> waveform;
    std::unique_ptr<juce::FileChooser> chooser;
    std::array<DrumPad, 16> pads;
    juce::TextButton browse{"Drop / Browse Sample"}, chop{"Auto Chop"};
    juce::ComboBox method, count;
    juce::Slider bpm;
    juce::ToggleButton reverse{"Reverse Pad"};
    juce::Label status;
    int selected = -1, dragging = -1;
    bool rackLayout=false;

    size_t frameAt(int x) const {
        return size_t(std::clamp(x-waveform.getX(),0,waveform.getWidth())) * bank.source.mono.size() / size_t(waveform.getWidth());
    }
    void autoChop() {
        bank.slice(ChopMode(method.getSelectedId()-1), count.getSelectedId(), bpm.getValue());
        selected = -1;
        if (selectedPadChanged) selectedPadChanged();
        publish(bank);
        refresh();
        resized();
    }
    void refresh() {
        using namespace juce;
        chop.setEnabled(bank.count != 0);
        openFlip.setEnabled(bank.count!=0);
        reverse.setEnabled(selected >= 0);
        reChop.setEnabled(selected>=0);
        nextWindow.setEnabled(bank.count>0);
        reverse.setToggleState(selected >= 0 && bank.reverse[size_t(selected)], dontSendNotification);
        for (int i = 0; i < 16; ++i) {
            auto& pad = pads[size_t(i)];
            pad.voice = i >= bank.count ? "Empty" : bank.reverse[size_t(i)] ? "Reverse" : "Slice";
            pad.setButtonText("Pad " + String(i + 1) + " " + pad.voice);
            pad.selected = i == selected;
            pad.repaint();
            pad.setEnabled(i < bank.count);
        }
        status.setText(bank.count ? filename+"  •  "+String(bank.sourceOffset,0)+"s"
                                 : "Drop a WAV / AIFF or choose a crate folder.",
                       dontSendNotification);
        repaint();
    }
};
}

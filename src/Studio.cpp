#include <tuple>
#include "SongStarterBank.h"
#include "SynthChord.h"
#include <string_view>
#include <random>
#include "HouseMidiBank.h"
#include "FactoryDrumCharts.h"
#include "Engine.h"
#include "AiDrums.h"
#include "AiMidi.h"
#include "AiSynth.h"
#include "MidiFeedbackKeyboard.h"
#include "ForgeLayersView.h"
#include "ControllerPads.h"
#include "PedalboardView.h"
#include "SuiteLink.h"
#include "CategoryPrompt.h"
#include "DrumVoiceBank.h"
#include "Library.h"
#include "PersonalLibraryView.h"
#include "ContentLocation.h"
#include "StudioLook.h"
#include "PluginColors.h"
#include "HitmakerBrand.h"
#include "DrumLayering.h"
#include "HitmakerGenerateButton.h"
#include "SampleAnalysis.h"
#include "SampleChopsView.h"
#include "SynthDesigner.h"
#include "SynthRackView.h"
#include "GranularView.h"
#include "SmartPreset.h"
#include "MixerStrip.h"
#include <juce_audio_utils/juce_audio_utils.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <optional>
#include <future>
#include <mutex>

namespace {
using namespace juce;
constexpr int maxNotes = 2048;
using MidiBars=std::array<bool,32>;
void snapGeneratedMidi(bgp::Pattern&,int,int,unsigned);
void trimMidiLoop(bgp::Pattern&,int);
bgp::Pattern replaceMidiBars(const bgp::Pattern&,const bgp::Pattern&,int,unsigned,const MidiBars&);
juce::AudioDeviceManager* (*standaloneAudioDevices)()=nullptr;

class Studio final : public AudioProcessor, private Timer {
public:
    // Workspace 2 is the shipped MIDI Generator, which opens on tab 11.
    static constexpr int melodyWorkspace=102, demoWorkspace=103;
    bool isDemo() const { return workspace==demoWorkspace; }
    static constexpr unsigned hybridRoles=bgp::roleBit(bgp::chords)|bgp::roleBit(bgp::melody)|bgp::roleBit(bgp::counter);
    int initialTab() const {
        if (workspace==melodyWorkspace || isDemo()) return 2;
        return workspace==2 ? 11 : std::max(0,workspace);
    }
    static constexpr int padOutputs=16;
    std::array<std::atomic<int>,32> barHarmony{};
    std::atomic<int> generatedGrid{bgp::ticksPerStep};
    std::atomic<int> arpOrder{0},arpClock{bgp::ticksPerStep},arpFigure{0};
    std::atomic<bool> heldArp{false};
    static constexpr int mixerTracks=bgp::tracks+padOutputs;
    std::array<std::atomic<float>,bgp::masterChannel+1> mixerPeaks{};
    static BusesProperties outputs(int workspace) {
        BusesProperties buses;
        buses.addBus(false,"Stereo",AudioChannelSet::stereo());
        for (int i=1;i<=padOutputs && (workspace<0 || workspace==8 || workspace==19);++i)
            buses.addBus(false,"Pad Out "+String(i),AudioChannelSet::stereo(),false);
        return buses;
    }

    Studio(int tab,const char* name) : AudioProcessor(outputs(tab)), workspace(tab), productName(name) {
        if (workspace<0) pedalboard=std::make_unique<bgp::Pedalboard>(*this);
        if (workspace==1) {
            settings.mask=bgp::roleBit(bgp::chords);
            settings.keyLocked=settings.scaleLocked=true;
            settings.chordPerformance=7;
            settings.complexity=50;
        }
        if (workspace==melodyWorkspace || isDemo()) settings.mask=bgp::roleBit(bgp::melody);
        if (workspace==3) settings.mask=hybridRoles;
        if (workspace==2 || workspace==4 || workspace==5) settings.mask=bgp::midiRoles;
        if (workspace==6) { settings.mask=bgp::roleBit(bgp::bass); settings.bassVoicing=bgp::automaticGenreBass; }
        if (workspace==8) settings.mask=bgp::roleBit(bgp::drums);
        if (workspace==11) settings.mask=bgp::roleBit(bgp::melody);
        if (workspace==17) settings.mask=bgp::roleBit(bgp::synth);
        if (workspace==19) { settings.mask=0; chopWorkspace.store(true); }
        audition.store(workspace<0 ? bgp::midiRoles : settings.mask);
        if (workspace==1) pattern=bgp::generateChordProgression(settings);
        else if (workspace==melodyWorkspace) pattern=bgp::generateTopLine(settings,bgp::generateChordProgression(settings));
        else if (workspace==6) pattern=bgp::generateRootBass(settings,bgp::generateChordProgression(settings));
        else pattern=bgp::generate(settings);
        if ((isMidiWorkspace() && workspace!=melodyWorkspace) || workspace==11)
            snapGeneratedMidi(pattern,settings.bars,generatedGrid.load(),bgp::midiRoles);
        if (workspace==8) loadBeatShiftStarter();
        if (workspace==17) {
            const auto saved=defaultSoundPath();
            if (File::isAbsolutePath(saved) && File(saved).isDirectory()) {
                libraryRoot=File(saved);
                publishKit();
            }
            matchSynthPresetLevel();
        }
        publish();
        if (workspace==1) {
            if (lastChordPlaybackTempo!=chordPlaybackTempo()) publish();
            const std::lock_guard<std::mutex> lock(chordLeadersMutex);
            if (chordLeaders.empty()) bgp::SuiteLink::automaticLocation().deleteFile();
            chordLeaders.push_back(this);
        }
        if (canLiveLink()) {
            timerCallback();
            startTimer(200);
        }
    }

    ~Studio() override {
        stopTimer();
        if (workspace==8) clearKickLink();
        if (workspace!=1) return;
        const std::lock_guard<std::mutex> lock(chordLeadersMutex);
        if (!chordLeaders.empty() && chordLeaders.front()==this)
            bgp::SuiteLink::automaticLocation().deleteFile();
        chordLeaders.erase(std::remove(chordLeaders.begin(),chordLeaders.end(),this),chordLeaders.end());
    }

    bool canLiveLink() const {
        return workspace==1 || workspace==2 || workspace==6 || workspace==8
            || workspace==11 || workspace==melodyWorkspace;
    }

    const std::optional<bgp::SuiteLink>& currentLiveHarmony() const { return followedHarmony; }
    void publishImportedChords() { if (workspace==1) timerCallback(); }
    unsigned liveUpdate=0;

    static File libraryLocationFile() {
        return File::getSpecialLocation(File::userApplicationDataDirectory)
            .getChildFile("HITMAKER MIDI Generator Studio").getChildFile("factory-library-path.txt");
    }
    static bool isBeatShiftStarterFolder(const File& folder) {
        const auto bank=folder.getParentDirectory();
        if (bank.getFileName()!="Beat Shift Kits") return false;
        const auto pack=bank.getParentDirectory().getFileName();
        return (folder.getFileName()=="Starter Kit" && pack=="HITMAKER Starter Libraries")
            || (folder.getFileName()=="Hip Hop Starter" && pack=="HITMAKER Higher Vision User Libraries");
    }
    static File beatShiftStarterLocation() {
        return libraryLocationFile().getSiblingFile("beat-shift-starter-kit.txt");
    }
    void rememberBeatShiftStarter(const File& folder) {
        if (workspace!=8 || !isBeatShiftStarterFolder(folder)) return;
        const auto setting=beatShiftStarterLocation();
        if (setting.getParentDirectory().createDirectory().wasOk())
            setting.replaceWithText(folder.getFullPathName());
    }
    static std::array<File,3> starterLibraryRoots() {
        const auto installed=bgp::contentRoot();
        const auto documents=File::getSpecialLocation(File::userDocumentsDirectory);
        constexpr auto folder="HITMAKER Starter Libraries";
        return {
            bgp::contentLocationFile().getSiblingFile("User").getChildFile(folder),
            installed==File{} ? File{} : installed.getChildFile("User").getChildFile(folder),
            documents.getChildFile(folder)
        };
    }
    void loadBeatShiftStarter() {
        const auto stored=beatShiftStarterLocation().loadFileAsString().trim();
        const auto roots=starterLibraryRoots();
        constexpr auto path="Beat Shift Kits/Starter Kit";
        const auto content=bgp::contentRoot();
        const auto factory=content==File{} ? File{} : content.getChildFile("Sounds/Starter/Starter Kit");
        const std::array<File,5> candidates{
            File::isAbsolutePath(stored) ? File(stored) : File{},
            factory,
            roots[0].getChildFile(path),
            roots[1]==File{} ? File{} : roots[1].getChildFile(path),
            roots[2].getChildFile(path)
        };
        constexpr std::array<size_t,6> pads{0,1,3,4,5,8};
        for (const auto& folder:candidates) {
            if (!folder.isDirectory() || (folder!=factory && !isBeatShiftStarterFolder(folder))) continue;
            std::array<File,16> sources;
            String error;
            auto loaded=library.readUserKit(folder,sources,error);
            if (!loaded || std::any_of(pads.begin(),pads.end(),
                                       [&sources](size_t pad) { return !sources[pad].existsAsFile(); })) continue;
            selectedKit=std::move(loaded);
            if (folder==factory) kitFolder=folder;
            else customSamples=sources;
            settings.drumSound=0;
            publishKit();
            return;
        }
    }
    static String defaultSoundPath() {
        const auto root=bgp::contentRoot();
        if (root!=File{} && root.getChildFile("Sounds").isDirectory())
            return root.getChildFile("Sounds").getFullPathName();
        return libraryLocationFile().loadFileAsString().trim();
    }
    const int workspace;
    const String productName;
    std::atomic<int> linkGroup{1};
    AudioParameterFloat* const masterVolume=[this] {
        auto* parameter=new AudioParameterFloat(
            ParameterID{"masterVolume",1},"Master Volume",NormalisableRange<float>{-60.0f,6.0f,0.1f},0.0f);
        addParameter(parameter);
        return parameter;
    }();
    std::unique_ptr<bgp::Pedalboard> pedalboard;
    bgp::Settings settings;
    bgp::Pattern pattern;
    std::atomic<bool> playing{false}, loop{true}, hostSync{false};
    std::atomic<unsigned> audition{bgp::midiRoles}, stopRevision{0};
    std::atomic<int> auditionHatVoice{-1};
    std::atomic<unsigned> midiInputRevision{0};
    std::array<std::atomic<unsigned>,128> midiHeldChannels{};
    std::array<std::atomic<bool>,128> midiKeyAttacks{};
    std::atomic<double> hostTempo{0.0};
    std::atomic<int> lastMidiInput{0};
    std::atomic<int> controllerProfile{0}, controllerFirstPad{36};
    std::atomic<bool> learnControllerFirstPad{false};
    void stopAudition(unsigned scope) {
        playing.store(false);
        hostSync.store(false);
        audition.store(scope);
        previewPad.store(-1);
        theoryPreview.store(-1);
        previewMidiSound.store(-1);
        previewRiffRoot.store(-1);
        granularPlaying.store(false);
        ++stopRevision;
    }
    std::array<std::atomic<int>,128> synthAuditionKeys{};
    std::atomic<bool> previewSynth{false}, monitorMidiSound{false};
    std::atomic<int> previewMidiSound{-1};
    std::atomic<int> synthPreviewPitch{60};
    std::atomic<int> synthRiffBank{0}, previewRiffRoot{-1}, riffCursorTick{-1};
    std::atomic<int> rememberedForgeStarter{0};
    std::atomic<int> chordScale{0}, chordPlay{0};
    std::atomic<bool> chordLearning{false};
    std::atomic<uint64_t> chordVoicing{0}, chordCapture{0};
    static constexpr int customRiffBank=41, songStarterBank=42;
    struct UserPhrase {
        bgp::Pattern notes;
        int bars=4, bpm=120, root=60;
    };
    UserPhrase userRiff, songStarter;
    UserPhrase& userPhrase(int bank) { return bank==songStarterBank ? songStarter : userRiff; }
    void publishCustomRiff(int bank) {
        const auto& phrase=userPhrase(bank);
        const SpinLock::ScopedLockType guard(exchange);
        pendingRiffCount=std::min(phrase.notes.size(),pendingRiff.size());
        std::copy_n(phrase.notes.begin(),pendingRiffCount,pendingRiff.begin());
        std::stable_sort(pendingRiff.begin(),pendingRiff.begin()+pendingRiffCount,[](const auto& a,const auto& b) {
            return a.startTick()<b.startTick();
        });
        pendingRiffTiming={phrase.bars,phrase.bpm,phrase.root};
        ++riffRevision;
    }
    static constexpr int riffsPerGenre=15;
    static bool riffHasSwing(int take) { return take==4 || take==7 || take==14; }
    static bool riffHasStrum(int take) { return take==9 || take==12 || take==14; }
    static const auto& synthRiffs() {
        struct Motif {
            std::array<int,8> steps, intervals;
            int count;
        };
        constexpr Motif motifs[]{
            {{0,3,7,10,14},{0,3,7,5,3},5}, // Hip-Hop
            {{0,6,11,15},{12,7,3,2},4}, // Trap
            {{0,2,5,9,11,14},{0,-2,3,5,3,0},6}, // Boom Bap
            {{1,4,7,13},{7,3,2,-2},4}, // Drill
            {{0,5,9,12,15},{3,7,10,14,12},5}, // R&B
            {{2,5,6,11,14},{7,10,14,9,5},5}, // Neo Soul
            {{0,4,6,8,13},{0,4,7,9,7},5}, // Soul
            {{0,2,4,7,8,10,14},{0,4,7,12,11,9,7},7}, // Gospel
            {{0,3,6,10,12,15},{0,7,9,7,4,2},6}, // Afrobeats
            {{0,4,7,10,15},{0,12,7,10,7},5}, // Amapiano
            {{2,5,8,11,14},{0,3,12,7,14},5}, // Afro House
            {{0,3,8,10,14},{7,5,3,0,-2},5}, // Dancehall
            {{2,6,10,14},{4,7,9,7},4}, // Reggae
            {{0,3,7,8,12,15},{0,3,7,5,3,2},6}, // Reggaeton
            {{0,3,6,9,12,14},{0,4,7,11,9,7},6}, // Latin
            {{1,3,6,8,10,13,15},{4,7,12,7,4,5,9},7}, // Salsa
            {{0,2,4,6,9,11,13},{0,7,12,14,15,14,12},7}, // Bachata
            {{0,4,7,9,12},{0,2,4,7,4},5}, // Pop
            {{0,1,4,6,9,12,15},{0,7,12,7,3,5,2},7}, // K-Pop
            {{0,4,8,10,12,14},{0,0,7,7,12,10},6}, // EDM
            {{2,4,6,9,12,14},{0,12,7,10,7,3},6}, // House
            {{0,3,6,11,13},{0,3,10,7,5},5}, // Deep House
            {{0,1,6,8,11,14},{0,0,3,0,7,3},6}, // Tech House
            {{0,2,5,8,10,13},{0,1,0,12,1,0},6}, // Techno
            {{0,1,2,4,6,8,10,12},{0,7,12,15,14,12,7,3},8}, // Trance
            {{0,2,6,8,13},{0,12,1,0,-5},5}, // Dubstep
            {{0,3,4,7,10,13,14},{0,12,10,7,3,5,7},7}, // Drum and Bass
            {{1,2,5,8,11,12,15},{12,7,10,3,0,7,5},7}, // Jungle
            {{1,5,8,13},{7,4,2,-1},4}, // Lo-Fi
            {{0,3,4,7,8,11,14},{0,4,6,7,10,9,4},7}, // Jazz
            {{0,2,6,8,11,14},{0,3,5,6,7,3},6}, // Blues
            {{0,1,4,7,9,11,14},{0,0,7,10,0,12,7},7}, // Funk
            {{0,2,4,6,8,10,12,14},{0,12,4,16,7,19,9,21},8}, // Disco
            {{0,2,4,9,12,14},{0,0,3,5,3,0},6}, // Rock
            {{0,1,2,5,6,8,11,12},{0,0,1,0,6,0,3,1},8}, // Metal
            {{0,2,5,6,8,12,13},{0,7,5,5,7,12,7},7}, // Punk
            {{0,3,4,8,10,14},{0,4,7,9,7,4},6}, // Country
            {{0,4,8,11,14},{0,2,5,4,2},5}, // Folk
            {{0,2,3,4,6,8,12},{0,2,4,7,11,12,16},7}, // Classical
            {{0,7,12},{0,7,15},3}, // Cinematic
        };
        static_assert(std::size(motifs)==bgp::originalGenreCount);
        // Preserve the opening motif and vary the answer and turnaround.
        constexpr std::array<int,3> rests[riffsPerGenre]{
            {-1,-1,-1}, {1,-1,-1}, {-1,1,-1}, {-1,-1,1}, {1,1,-1},
            {1,-1,1}, {-1,1,1}, {1,1,1}, {2,-1,1}, {-1,2,1},
            {2,-1,-1}, {-1,2,-1}, {-1,-1,2}, {2,1,-1}, {1,2,-1}
        };
        static const auto banks=[&] {
            std::array<std::array<bgp::Pattern,riffsPerGenre>,bgp::originalGenreCount> result;
            for (size_t genre=0;genre<result.size();++genre) {
                const auto& motif=motifs[genre];
                for (int take=0;take<riffsPerGenre;++take) {
                    auto& phrase=result[genre][size_t(take)];
                    for (int bar=0;bar<4;++bar) {
                        const int rotation=bar==0 && take<10 ? 0
                            : (take+(bar==2 ? 0 : bar))%motif.count;
                        for (int hit=0;hit<motif.count;++hit) {
                            if (bar>0 && hit==rests[take][size_t(bar-1)]) continue;
                            const int step=motif.steps[hit];
                            const int next=hit+1<motif.count ? motif.steps[hit+1] : bgp::stepsPerBar;
                            const int gap=next-step;
                            const bool reverseAnswer=take>=10 && (take-10)%2==bar%2;
                            const int contourIndex=reverseAnswer ? motif.count-1-hit : hit;
                            const int interval=motif.intervals[(contourIndex+rotation)%motif.count];
                            const int pitch=60+(bar==3 && hit==motif.count-1 ? 0 : interval+(bar==3 && hit==0 && take==3 ? 12 : 0));
                            const int gate=std::min(gap, motif.count<5 || genre==4 || genre==5 ? 5 : 2);
                            const int swing=riffHasSwing(take) && step%4!=0 ? (step%2 ? 24 : 36) : 0;
                            const int cell=bar*bgp::stepsPerBar+step;
                            const int end=gate*bgp::ticksPerStep;
                            const int velocity=hit==0 ? 98 : (step%4==0 ? 87 : 75);
                            if (riffHasStrum(take) && hit==0) {
                                // Stagger an open fifth and octave around the melody note.
                                const bool down=take==12;
                                const std::array<int,3> offsets=down ? std::array<int,3>{0,-5,-12}
                                                                    : std::array<int,3>{-12,-5,0};
                                for (int voice=0;voice<3;++voice) {
                                    const int delay=swing+voice*(take==14 ? 24 : 18);
                                    phrase.push_back({cell,gate,pitch+offsets[size_t(voice)],
                                                      velocity-(offsets[size_t(voice)]==0 ? 0 : 15),
                                                      bgp::melody,delay,end-delay});
                                }
                            } else {
                                phrase.push_back({cell,gate,pitch,velocity,bgp::melody,
                                                  swing,swing ? end-swing : 0});
                            }
                        }
                    }
                }
            }
            return result;
        }();
        return banks;
    }
    std::atomic<int> cursor{-1}, cursorTick{-1}, previewPad{-1}, theoryPreview{-1};
    float masterGain() const noexcept { return Decibels::decibelsToGain(masterVolume->get()); }
    bgp::Library library;
    File libraryRoot, kitFolder;
    std::array<File, 16> customSamples;
    std::unique_ptr<bgp::Kit> selectedKit;
    std::shared_ptr<const bgp::Sample> hatOneShot;
    File hatOneShotFile;
    void useHatOneShot(File file,std::shared_ptr<const bgp::Sample> sample) {
        hatOneShot=std::move(sample);
        const SpinLock::ScopedLockType lock(exchange);
        hatOneShotFile=std::move(file);
        pendingHatOneShot=hatOneShot;
        ++hatOneShotRevision;
    }

    std::atomic<bool> chopWorkspace{false};
    File chopFile;
    std::atomic<int> chopTrigger{-1};
    std::atomic<unsigned> chopRecall{0};
    void previewLoopFlip(bgp::Sample sample,bool personal=false) {
        auto next=std::make_unique<bgp::Sample>(std::move(sample));
        const SpinLock::ScopedLockType guard(exchange);
        pendingLoopFlip.swap(next);
        pendingLibraryPreview=personal;
        ++loopFlipRevision;
    }
    std::atomic<unsigned> drumPadHits{0},chopPadHits{0};

    std::atomic<bool> granularPlaying{false}, granularKeyboardEnabled{false};
    std::array<std::atomic<int>,128> granularUiKeys{};
    void publishGranular(const bgp::GranularStack& texture, bool preview) {
        auto next = std::make_unique<bgp::GranularStack>(texture);
        if (preview) stopAudition(0);
        const SpinLock::ScopedLockType guard(exchange);
        pendingGranular.swap(next);
        pendingGranularPreview=preview;
        ++granularRevision;
        if (preview) granularPlaying.store(true);
    }

    std::pair<File,bgp::ChopBank> currentChops() {
        const SpinLock::ScopedLockType guard(exchange);
        const auto& bank=chopRevision==appliedChops ? activeChops : pendingChops;
        return {chopFile,bank ? *bank : bgp::ChopBank{}};
    }

    void publishChops(const bgp::ChopBank& bank,const File& file={}) {
        auto next = std::make_unique<bgp::ChopBank>(bank);
        const SpinLock::ScopedLockType guard(exchange);
        pendingChops.swap(next);
        chopFile=file;
        ++chopRevision;
    }

    using SynthSource=std::pair<File,std::shared_ptr<const bgp::RecordedInstrument>>;
    bool setSynthOneShot(const File& file,String& error,const std::function<void()>& beforeCommit={}) {
        std::shared_ptr<const bgp::RecordedInstrument> next;
        if (file!=File{}) {
            auto patch=std::make_shared<bgp::RecordedInstrument>();
            bgp::Sample sample;
            if (!library.readSampleWindow(file,sample,error,0.,60.)) return false;
            patch->zones.push_back({60,std::move(sample)});
            for (int pitch=0;pitch<128;++pitch)
                patch->ratios[size_t(pitch)]=std::exp2((pitch-60)/12.);
            next=std::move(patch);
        }
        if (beforeCommit) beforeCommit();
        publishSynthSource({file,std::move(next)});
        return true;
    }

    void publishSynthSource(const SynthSource& source) {
        const SpinLock::ScopedLockType lock(exchange);
        synthOneShotFile=source.first;
        pendingSynthOneShot=source.second;
        ++synthOneShotRevision;
    }

    void clearSynthOneShot() {
        String unused;
        setSynthOneShot({},unused);
    }

    auto synthOneShotSnapshot() {
        const SpinLock::ScopedLockType lock(exchange);
        return std::make_pair(synthOneShotFile,
            synthOneShotRevision==appliedSynthOneShot ? activeSynthOneShot : pendingSynthOneShot);
    }

    std::shared_ptr<const bgp::ForgeLayers> forgeLayerSnapshot() {
        const SpinLock::ScopedLockType guard(exchange);
        return forgeLayerRevision==appliedForgeLayers ? activeForgeLayers : pendingForgeLayers;
    }

    void publishForgeLayers(std::shared_ptr<const bgp::ForgeLayers> bank) {
        const SpinLock::ScopedLockType guard(exchange);
        pendingForgeLayers.swap(bank);
        ++forgeLayerRevision;
    }

    bgp::Sample renderGranularPreset(const bgp::Settings* candidate=nullptr,int pitch=60,bool useCustom=true) {
        std::shared_ptr<const bgp::RecordedBank> bank;
        {
            const SpinLock::ScopedLockType guard(exchange);
            bank=recordedRevision==appliedRecorded ? activeRecorded : pendingRecorded;
        }
        const auto patch=candidate ? *candidate : settings;
        const auto layers=candidate ? nullptr : forgeLayerSnapshot();
        const bool layered=layers && layers->enabled();
        const auto recorded=[&](int preset) -> const bgp::RecordedInstrument* {
            if (!bank || !isPositiveAndBelow(preset,int(bank->size())) || (*bank)[size_t(preset)].zones.empty())
                return nullptr;
            return &(*bank)[size_t(preset)];
        };
        const auto custom=useCustom ? synthOneShotSnapshot().second : nullptr;
        const auto* source=!patch.synthPatch.enabled && !patch.promptPatch.active() && patch.synthVariation==0
            ? (custom ? custom.get() : recorded(patch.synthSound)) : nullptr;
        const auto* first=patch.promptPatch.active() ? recorded(patch.promptPatch.first) : nullptr;
        const auto* second=patch.promptPatch.active() ? recorded(patch.promptPatch.second) : nullptr;
        bgp::Sample sample;
        const int renderRate=candidate ? 24000 : 44100;
        const double duration=candidate ? 1.2 : 2.;
        sample.rate=renderRate;
        sample.mono.resize(size_t(renderRate*duration));
        for (size_t i=0;i<sample.mono.size();++i) {
            const double age=double(i)/renderRate;
            const double release=std::max(0.0,age-(candidate ? .85 : 1.5));
            double value;
            if (layered) {
                const auto output=layers->render(pitch,age,release,.85,-1,renderRate,patch.tempo);
                value=(output[0]+output[1])*.5;
            } else if (source) value=source->play(pitch,age,release,.85);
            else if (first || second) {
                const auto& prompt=patch.promptPatch;
                const auto layer=[&](int program,const bgp::RecordedInstrument* instrument) {
                    return instrument ? instrument->play(pitch,age*(1+0.0007*prompt.variation),release,.85)
                                      : bgp::voice(bgp::synth,pitch,age,release,.85,patch.genre,program,
                                                   prompt.variation,nullptr,renderRate);
                };
                value=layer(prompt.first,first);
                if (prompt.second>=0) value+=(layer(prompt.second,second)-value)*prompt.blend*.01;
            } else value=bgp::renderVoice(patch,bgp::synth,pitch,age,release,.85,renderRate);
            sample.mono[i]=float(candidate ? value : std::clamp(value*patch.synthLevel*.001,-1.0,1.0));
        }
        return sample;
    }

    struct CheckedPreset { bgp::Sample preview; int gain=0; };

    CheckedPreset checkPresetLevel(const bgp::Settings& candidate,int pitch,bool useCustom=true) {
        auto sample=renderGranularPreset(&candidate,pitch,useCustom);
        bgp::SmartPreset::Preview preview;
        bgp::ChannelEffects effects;
        effects.configure(candidate.effects,candidate.drive,candidate.tone,sample.rate);
        bgp::SynthRack rack;
        rack.prepare(sample.rate);
        rack.configure(candidate.synthRack);
        for (const float frame:sample.mono) {
            const auto wet=rack.process(effects.process({frame,frame}));
            preview.add(wet[0],wet[1]);
        }
        return {std::move(sample),preview.gain()};
    }

    void matchSynthPresetLevel() {
        if (workspace!=17) return;
        const int category=bgp::synthPresetCategory(settings.synthSound);
        const int pitch=(category==5 || category==6) ? 48 : 60;
        const auto checked=checkPresetLevel(settings,pitch);
        settings.synthLevel=checked.gain>0 ? checked.gain : 1000;
    }

    static constexpr int waveformBins=96;
    using Waveform=std::array<std::pair<float,float>,waveformBins>;
    std::array<bool,bgp::synthPresetNames.size()> recordedSources{};
    std::array<Waveform,bgp::synthPresetNames.size()> recordedWaveforms{};
    void publishKit() {
        if (libraryRoot!=recordedRoot) {
            auto bank=libraryRoot.isDirectory() ? library.readRecordedBank(libraryRoot) : nullptr;
            for (size_t i=0;i<recordedSources.size();++i) {
                recordedSources[i]=bank && !(*bank)[i].zones.empty();
                if (!recordedSources[i]) continue;
                const auto& instrument=(*bank)[i];
                const auto& samples=instrument.zones[instrument.nearest[60]].sample.mono;
                for (size_t n=0;n<waveformBins;++n) {
                    const auto first=samples.begin()+samples.size()*n/waveformBins;
                    const auto last=samples.begin()+samples.size()*(n+1)/waveformBins;
                    if (first==last) {
                        recordedWaveforms[i][n]={};
                        continue;
                    }
                    const auto [low,high]=std::minmax_element(first,last);
                    recordedWaveforms[i][n]={*low,*high};
                }
            }
            std::shared_ptr<const bgp::RecordedBank> ready(std::move(bank));
            const SpinLock::ScopedLockType guard(exchange);
            pendingRecorded.swap(ready);
            recordedRoot=libraryRoot;
            ++recordedRevision;
        }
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

    auto drumEditVersion() const { return std::make_pair(revision,kitRevision); }

    void beginChordRecording() {
        const SpinLock::ScopedLockType guard(chordRecordLock);
        const auto tempo=hostTempo.load();
        chordRecordTempo=tempo>0 ? tempo : settings.tempo;
        chordRecordEnd=settings.bars*bgp::ticksPerBar;
        chordRecordPosition=0;
        chordRecordCount=0;
        chordRecordStarted=false;
        chordRecording=true;
        for (auto& channel:chordRecordHeld) channel.fill(-1);
    }
    bgp::Pattern finishChordRecording() {
        const SpinLock::ScopedLockType guard(chordRecordLock);
        chordRecording=false;
        const int end=std::clamp(roundToInt(chordRecordPosition),1,chordRecordEnd);
        for (auto& channel:chordRecordHeld)
            for (auto& slot:channel) closeRecordedChord(slot,end);
        return {chordRecorded.begin(),chordRecorded.begin()+chordRecordCount};
    }

    std::vector<int> linkedKickTicks(int bars) const {
        std::vector<int> kicks;
        if (!followedKickLink) return kicks;
        const int end=bars*bgp::ticksPerBar;
        for (int offset=0;offset<end;offset+=followedKickLink->bars*bgp::ticksPerBar)
            for (int tick:followedKickLink->kicks)
                if (offset+tick<end) kicks.push_back(offset+tick);
        return kicks;
    }
    bgp::Pattern performed808(const bgp::Pattern& source) const {
        auto result=source;
        if (workspace!=6 || !settings.bass808 || !followedKickLink || followedKickLink->mode==0) return result;
        bgp::applyKick808Lock(result,settings,linkedKickTicks(settings.bars),followedKickLink->mode);
        return result;
    }

    int chordPlaybackTempo() const {
        const auto bpm=hostTempo.load();
        return bpm>0 ? jlimit(40,240,roundToInt(bpm)) : settings.tempo;
    }
    void publish(bool restart = true) {
        bgp::Pattern performed;
        if (workspace==1) {
            auto chordSettings=settings;
            chordSettings.tempo=lastChordPlaybackTempo=chordPlaybackTempo();
            performed=bgp::performChordProgression(pattern,chordSettings);
        } else if (workspace==8) {
            performed=pattern;
            bgp::applyDrumLinearMode(performed,settings);
            bgp::limitDrumGridVoices(performed);
            publishKickLink(performed);
        } else if (workspace==6 && settings.bass808 && followedKickLink) {
            performed=performed808(pattern);
        }
        const auto& playback=workspace==1 || workspace==8 || (workspace==6 && settings.bass808 && followedKickLink)
            ? performed : pattern;
        const SpinLock::ScopedLockType guard(exchange);
        snapshot = settings;
        count = std::min(int(playback.size()), maxNotes);
        std::copy_n(playback.begin(), count, pending.begin());
        std::sort(pending.begin(), pending.begin() + count, [](auto a, auto b) { return a.startTick()<b.startTick(); });
        ++revision;
        if (restart) ++patternRevision;
    }

private:
    SpinLock chordRecordLock;
    bool chordRecording=false,chordRecordStarted=false;
    int chordRecordCount=0,chordRecordEnd=bgp::ticksPerBar;
    double chordRecordTempo=120,chordRecordPosition=0;
    std::array<bgp::Note,maxNotes> chordRecorded{};
    std::array<std::array<int,128>,16> chordRecordHeld{};

    void closeRecordedChord(int& slot,int tick) {
        if (slot<0) return;
        auto& note=chordRecorded[size_t(slot)];
        note.gateTicks=std::max(1,tick-note.startTick());
        slot=-1;
    }
    void captureChordInput(const MidiBuffer& midi,int frames) {
        const SpinLock::ScopedTryLockType guard(chordRecordLock);
        if (!guard.isLocked() || !chordRecording) return;
        const double ticksPerSample=chordRecordTempo*bgp::ticksPerQuarter/(60.0*rate);
        int originSample=0;
        for (const auto event:midi) {
            if (event.numBytes<3) continue;
            const int type=event.data[0]&240;
            const int pitch=event.data[1]&127;
            const bool onset=type==144 && event.data[2]>0;
            if (!chordRecordStarted) {
                if (!onset) continue;
                chordRecordStarted=true;
                originSample=event.samplePosition;
            }
            const int tick=std::min(chordRecordEnd,roundToInt(
                chordRecordPosition+(event.samplePosition-originSample)*ticksPerSample));
            auto& held=chordRecordHeld[size_t(event.data[0]&15)];
            if (type==176 && (pitch==120 || pitch==123))
                for (auto& slot:held) closeRecordedChord(slot,tick);
            if (type!=128 && type!=144) continue;
            auto& slot=held[size_t(pitch)];
            closeRecordedChord(slot,tick);
            if (!onset || tick>=chordRecordEnd || chordRecordCount>=maxNotes) continue;
            slot=chordRecordCount++;
            chordRecorded[size_t(slot)]={tick/bgp::ticksPerStep,1,pitch,event.data[2],bgp::chords,tick%bgp::ticksPerStep,1};
        }
        if (chordRecordStarted)
            chordRecordPosition=std::min(double(chordRecordEnd),chordRecordPosition+(frames-originSample)*ticksPerSample);
    }

    const String kickLinkOwner=Uuid().toString();
    std::optional<bgp::Kick808Link> sentKickLink,followedKickLink;
    Time kickLinkTimestamp;
    int kickLinkHeartbeat=0;

    void clearKickLink() {
        if (sentKickLink) {
            const auto current=bgp::Kick808Link::receive();
            if (current && current->owner==kickLinkOwner) bgp::Kick808Link::location().deleteFile();
            sentKickLink.reset();
        }
    }
    void publishKickLink(const bgp::Pattern& playback) {
        bgp::Kick808Link next{kickLinkOwner,settings.bars,settings.kick808Lock,{}};
        for (const auto& note:playback)
            if (note.role==bgp::drums && bgp::gmDrumNote(note.pitch)==36 && bgp::valid(settings,note))
                next.kicks.push_back(note.startTick());
        std::sort(next.kicks.begin(),next.kicks.end());
        next.kicks.erase(std::unique(next.kicks.begin(),next.kicks.end()),next.kicks.end());
        if ((!sentKickLink || !(*sentKickLink==next)) && next.send()) sentKickLink=std::move(next);
    }

    inline static std::mutex chordLeadersMutex;
    inline static std::vector<Studio*> chordLeaders;
    std::optional<bgp::SuiteLink> sentHarmony, followedHarmony;
    int liveHeartbeat=0, lastChordPlaybackTempo=0;
    std::atomic<bool> rejoinLiveLink{false};

    void timerCallback() override {
        if (workspace==8 && sentKickLink && ++kickLinkHeartbeat>=5) {
            kickLinkHeartbeat=0;
            const auto current=bgp::Kick808Link::receive();
            if (current && current->owner==kickLinkOwner)
                bgp::Kick808Link::location().setLastModificationTime(Time::getCurrentTime());
        } else if (workspace==6) {
            const auto stamp=bgp::Kick808Link::location().getLastModificationTime();
            const bool expired=Time::getCurrentTime().toMilliseconds()-stamp.toMilliseconds()>4000;
            if (stamp!=kickLinkTimestamp || (expired && followedKickLink)) {
                kickLinkTimestamp=stamp;
                const auto next=expired ? std::nullopt : bgp::Kick808Link::receive();
                if (bool(next)!=bool(followedKickLink) || (next && !(*next==*followedKickLink))) {
                    followedKickLink=next;
                    if (settings.bass808) publish();
                }
            }
        }
        if (rejoinLiveLink.exchange(false)) followedHarmony.reset();
        const auto file=bgp::SuiteLink::automaticLocation();
        if (workspace==1) {
            const std::lock_guard<std::mutex> lock(chordLeadersMutex);
            if (chordLeaders.empty() || chordLeaders.front()!=this) return;
            bgp::SuiteLink next{settings,{}};
            if (const auto bpm=hostTempo.load();bpm>0)
                next.settings.tempo=jlimit(40,240,roundToInt(bpm));
            for (const auto& note:pattern)
                if (note.role==bgp::chords && bgp::valid(next.settings,note)) next.chords.push_back(note);
            if (!sentHarmony || !sentHarmony->matches(next)) {
                if (bgp::SuiteLink::send(file,next.settings,next.chords)) sentHarmony=std::move(next);
            } else if (++liveHeartbeat>=5) {
                liveHeartbeat=0;
                if (!file.setLastModificationTime(Time::getCurrentTime())) sentHarmony.reset();
            }
            return;
        }
        if (Time::getCurrentTime().toMilliseconds()-file.getLastModificationTime().toMilliseconds()>4000) {
            if (followedHarmony) {
                followedHarmony.reset();
                ++liveUpdate;
            }
            return;
        }
        auto incoming=bgp::SuiteLink::receive(file);
        if (!incoming || (followedHarmony && followedHarmony->matches(*incoming))) return;
        followedHarmony=std::move(incoming);
        followedHarmony->applyContext(settings);

        if (workspace==8) {
            pattern.erase(std::remove_if(pattern.begin(),pattern.end(),
                [this](const auto& note) { return !bgp::valid(settings,note); }),pattern.end());
        } else {
            auto follower=settings;
            const auto previousPattern=pattern;
            follower.mask &= ~bgp::roleBit(bgp::chords);
            if (workspace==11)
                pattern=bgp::makeArpeggio(follower,followedHarmony->chords,
                    bgp::ArpDirection(arpOrder.load()),arpClock.load(),0,false,bgp::ArpRhythm(arpFigure.load()));
            else if (workspace==melodyWorkspace && follower.mask==bgp::roleBit(bgp::melody))
                pattern=bgp::generateTopLine(follower,followedHarmony->chords);
            else if (workspace==6) {
                pattern=bgp::generateRootBass(follower,followedHarmony->chords,linkedKickTicks(follower.bars));
            } else {
                pattern=bgp::generate(follower);
                followedHarmony->fitPattern(pattern);
                snapGeneratedMidi(pattern,settings.bars,generatedGrid.load(),follower.mask & bgp::midiRoles);
            }
            MidiBars unlocked{};
            bool hasLocks=false;
            for (int bar=0;bar<settings.bars;++bar) {
                unlocked[size_t(bar)]=!(barHarmony[size_t(bar)].load()&1);
                hasLocks|=!unlocked[size_t(bar)];
            }
            if (hasLocks) {
                auto restored=replaceMidiBars(previousPattern,pattern,settings.bars,follower.mask & bgp::midiRoles,unlocked);
                if (restored.size()<=size_t(maxNotes)) pattern=std::move(restored);
                else pattern=previousPattern;
                trimMidiLoop(pattern,settings.bars);
                if (workspace==2 || workspace==6 || workspace==11)
                    pattern.erase(std::remove_if(pattern.begin(),pattern.end(),[](const auto& note) {
                        return note.role==bgp::chords;
                    }),pattern.end());
            }
            if (workspace==2 || workspace==6 || workspace==11) {
                const auto remaining=std::max(0,maxNotes-int(pattern.size()));
                const auto count=std::min(followedHarmony->chords.size(),size_t(remaining));
                pattern.insert(pattern.end(),followedHarmony->chords.begin(),followedHarmony->chords.begin()+count);
            }
        }
        publish();
        ++liveUpdate;
    }

public:
    const String getName() const override { return productName; }
    bool acceptsMidi() const override { return true; }
    bool isMidiWorkspace() const { return (workspace>=1 && workspace<=5) || workspace==melodyWorkspace; }
    bool producesMidi() const override { return isMidiWorkspace() || workspace==8 || workspace==11; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 8.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const String getProgramName(int) override { return {}; }
    void changeProgramName(int, const String&) override {}
    bool isBusesLayoutSupported(const BusesLayout& layout) const override {
        if (layout.getMainOutputChannelSet()!=AudioChannelSet::stereo()) return false;
        for (const auto& output : layout.outputBuses)
            if (!output.isDisabled() && output!=AudioChannelSet::stereo()) return false;
        return true;
    }
    void prepareToPlay(double sampleRate, int) override {
        rate = sampleRate;
        drumVoiceBank.prepare(rate);
        if (producesMidi()) { generatedMidi.ensureSize(maxNotes*48); midiGates.fill(0); }
        if (pedalboard) pedalboard->prepare(sampleRate);
        (void) bgp::midiPreviewTrim(0);
        if (workspace==6 || workspace<0) (void) bgp::bassPresetTrim(bgp::bassPresetFor(settings));
        resetPlayback();
        keys = {};
        synthPreviewAge=-1;
        lastPitch=-1;
        pendingStrum={};
        configureEffects();
        if (workspace<0 || workspace==17) synthRack.prepare(rate);
        if (workspace<0) for (auto& rack : mixerRacks) rack.prepare(rate);
        synthEffects.reset();
        drumEffects.reset();
        for (auto& aux : auxDrumEffects) aux.reset();
        smoothedMaster.reset(rate,0.02);
        smoothedMaster.setCurrentAndTargetValue(masterGain());
        smoothedSynthLevel.reset(rate,.02);
        smoothedSynthLevel.setCurrentAndTargetValue(settings.synthLevel*.001);
    }
    void releaseResources() override {
        for (auto& note:midiHeldChannels) note.store(0,std::memory_order_relaxed);
        for (auto& attack:midiKeyAttacks) attack.store(false,std::memory_order_relaxed);
    }
    bool hasEditor() const override { return true; }
    AudioProcessorEditor* createEditor() override;

    void processBlock(AudioBuffer<float>& buffer, MidiBuffer& midi) override {
        ScopedNoDenormals noDenormals;
        if (buffer.getNumSamples()==0) return;
        if (workspace==1) captureChordInput(midi,buffer.getNumSamples());
        for (const auto event:midi) {
            if (event.numBytes<3) continue;
            const int kind=event.data[0]&240;
            const auto pitch=size_t(event.data[1]&127);
            const auto channel=1u<<(event.data[0]&15);
            if (kind==144 && event.data[2]!=0) {
                midiHeldChannels[pitch].fetch_or(channel,std::memory_order_relaxed);
                midiKeyAttacks[pitch].store(true,std::memory_order_relaxed);
            } else if (kind==128 || kind==144) {
                midiHeldChannels[pitch].fetch_and(~channel,std::memory_order_relaxed);
            } else if (kind==176 && (pitch==120 || pitch==123)) {
                for (auto& note:midiHeldChannels) note.fetch_and(~channel,std::memory_order_relaxed);
            }
            if ((kind==144 && event.data[2]!=0) || kind==176) {
                lastMidiInput.store((event.data[0]<<8)|event.data[1],std::memory_order_relaxed);
                midiInputRevision.fetch_add(1,std::memory_order_release);
            }
        }
        int requestedChop = -1;
        bool riffUpdated=false;
        {
            const SpinLock::ScopedTryLockType guard(exchange);
            if (guard.isLocked()) {
                if (riffRevision!=activeRiffRevision) {
                    activeRiffCount=pendingRiffCount;
                    std::copy_n(pendingRiff.begin(),activeRiffCount,activeRiff.begin());
                    activeRiffTiming=pendingRiffTiming;
                    activeRiffRevision=riffRevision;
                    riffUpdated=true;
                }
                if (chopRevision != appliedChops) {
                    activeChops.swap(pendingChops);
                    appliedChops = chopRevision;
                    chopFadeTail=lastChopOutput;
                    chopFadeRemaining=int(std::max(1.,std::round(rate*.005)));
                    chopVoices={};
                }
                if (synthOneShotRevision!=appliedSynthOneShot) {
                    activeSynthOneShot.swap(pendingSynthOneShot);
                    appliedSynthOneShot=synthOneShotRevision;
                }
                if (forgeLayerRevision!=appliedForgeLayers) {
                    activeForgeLayers.swap(pendingForgeLayers);
                    appliedForgeLayers=forgeLayerRevision;
                }
                if (recordedRevision!=appliedRecorded) {
                    activeRecorded.swap(pendingRecorded);
                    appliedRecorded=recordedRevision;
                }
                if (appliedLoopFlip!=loopFlipRevision) {
                    activeLoopFlip.swap(pendingLoopFlip);
                    activeLibraryPreview=pendingLibraryPreview;
                    appliedLoopFlip=loopFlipRevision;
                    loopFlipAge=0;
                }
                requestedChop = chopTrigger.exchange(-1);
                if (appliedGranular != granularRevision) {
                    activeGranular.swap(pendingGranular);
                    appliedGranular = granularRevision;
                    if (pendingGranularPreview) granularAge = 0;
                }
            }
            if (guard.isLocked() && appliedKit != kitRevision) {
                drumVoiceBank.reset();
                activeKit.swap(pendingKit);
                appliedKit = kitRevision;
                previewing = -1;
            }
            if (guard.isLocked() && hatOneShotRevision!=appliedHatOneShot) {
                drumVoiceBank.reset();
                activeHatOneShot.swap(pendingHatOneShot);
                appliedHatOneShot=hatOneShotRevision;
            }
            if (guard.isLocked() && applied != revision) {
                activeSettings = snapshot;
                activeCount = count;
                std::copy_n(pending.begin(), count, active.begin());
                mix = bgp::mixFor(activeSettings);
                configureEffects();
                if (appliedPattern != patternRevision) {
                    resetPlayback();
                    appliedPattern = patternRevision;
                }
                applied = revision;
            }
        }
        const auto scope=audition.load();
        const auto stopped=stopRevision.load();
        const int hatVoice=auditionHatVoice.load();
        auto* head=getPlayHead();
        const auto hostPosition=head ? head->getPosition() : Optional<AudioPlayHead::PositionInfo>{};
        const double dawBpm=bgp::dawTempo(hostPosition);
        hostTempo.store(dawBpm,std::memory_order_relaxed);
        const double tempo=dawBpm>0 ? dawBpm : activeSettings.tempo;
        synthRack.setEighthDelay(activeSettings.synthPatch.enabled &&
            activeSettings.synthPatch.category.kind==bgp::CategorySynth::lead,tempo);
        bgp::Settings syncedSettings=activeSettings;
        syncedSettings.tempo=roundToInt(tempo);
        const auto& drumPlaybackSettings=dawBpm>0 ? syncedSettings : activeSettings;
        const auto drumSourceFor=[&](const bgp::Note& note) -> const bgp::Sample* {
            if (hatVoice>=0 && activeHatOneShot && bgp::matchesHatVoice(note,bgp::HatVoice(hatVoice)))
                return activeHatOneShot.get();
            if (activeKit && bgp::rhythmic(note.role) && (note.role!=bgp::drums || activeSettings.drumSound==0))
                return activeKit->forNote(note.pitch);
            return nullptr;
        };
        if (scope!=lastScope || stopped!=lastStop || hatVoice!=lastHatVoice) {
            lastHatVoice=hatVoice;
            keys={};
            heldSynthKeys={};
            monoPitch=-1;
            lastPitch=-1;
            synthPreviewAge=-1;
            midiSoundAudition={};
            pendingStrum={};
            previewing=-1;
            if (workspace==8) drumVoiceBank.reset();
            controllerHatAge=-1;
            synthRack.reset();
            for (auto& rack : mixerRacks) rack.reset();
            synthEffects.reset();
            drumEffects.reset();
            for (auto& aux : auxDrumEffects) aux.reset();
            resetPlayback();
            lastScope=scope;
            lastStop=stopped;
        }
        const bool chopMode = chopWorkspace.load();
        if (!chopMode || stopped != chopStop) {
            chopVoices={};
            chopFadeRemaining=0;
            lastChopOutput={};
        }
        const auto chopRate=activeChops ? activeChops->speed(tempo) : 1.0;
        chopStop=stopped;
        if (chopMode && requestedChop>=0) startChop(requestedChop,1.f);
        const auto* recorded=!activeSettings.synthPatch.enabled && !activeSettings.promptPatch.active() &&
            activeSettings.synthVariation==0 ? (activeSynthOneShot ? activeSynthOneShot.get() :
                activeRecorded ? &(*activeRecorded)[size_t(activeSettings.synthSound)] : nullptr) : nullptr;
        if (recorded && recorded->zones.empty()) recorded=nullptr;
        const auto& prompt=activeSettings.promptPatch;
        const auto promptSample=[&](int preset) -> const bgp::RecordedInstrument* {
            if (!activeRecorded || preset<0) return nullptr;
            const auto& requested=(*activeRecorded)[size_t(preset)];
            if (!requested.zones.empty()) return &requested;
            // Styled flute prompts share the same recorded concert flute
            // when a dedicated recording for that flute variant is absent.
            if (std::string_view(bgp::synthPresetNames[size_t(preset)]).find("Flute")==std::string_view::npos) return nullptr;
            const auto& concert=(*activeRecorded)[bgp::concertFlutePreset];
            return concert.zones.empty() ? nullptr : &concert;
        };
        const auto* firstPrompt=promptSample(prompt.first);
        const auto* secondPrompt=promptSample(prompt.second);
        const bool usePromptSamples=prompt.active() && (firstPrompt || secondPrompt);
        const auto renderPrompt=[&](int pitch,double age,double release,double velocity,double phaseAge=-1.0) {
            const auto layer=[&](int preset,const bgp::RecordedInstrument* instrument) {
                if (instrument) {
                    const auto readTime=phaseAge>=0 ? phaseAge : age;
                    return instrument->play(pitch,readTime*(1+0.0007*prompt.variation),release,velocity);
                }
                return bgp::voice(bgp::synth,pitch,age,release,velocity,activeSettings.genre,preset,prompt.variation,
                                  nullptr,rate,phaseAge);
            };
            const auto first=layer(prompt.first,firstPrompt);
            if (prompt.second<0) return first;
            return first+(layer(prompt.second,secondPrompt)-first)*prompt.blend*.01;
        };
        const bool layeredSynth=activeForgeLayers && activeForgeLayers->enabled();
        const auto voiceTail = [this,recorded,usePromptSamples,layeredSynth](int role, double fallback) {
            if (layeredSynth && role==bgp::synth) return activeForgeLayers->tail();
            if (recorded && role==bgp::synth) return .14;
            if (usePromptSamples && role==bgp::synth) fallback=std::max(fallback,.14);
            return bgp::renderVoiceTail(activeSettings,role,fallback);
        };
        const bool externalKeys= !chopMode && (scope & (bgp::midiRoles|bgp::roleBit(bgp::synth)))!=0;
        const int keyboardRole=workspace==6 ? bgp::bass : workspace==1 ? bgp::chords
            : scope==bgp::roleBit(bgp::synth) ? bgp::synth : bgp::melody;
        if (previewSynth.exchange(false) && keyboardRole==bgp::synth) synthPreviewAge=0;
        if (keyboardRole!=bgp::synth) synthPreviewAge=-1;
        const int chordMode=keyboardRole==bgp::synth ? chordScale.load() : 0;
        const bool learning=chordMode && chordLearning.load();
        const int chordStyle=chordPlay.load();
        const int chordState=chordMode ? chordMode*8+chordStyle*2+int(learning) : 0;
        if (chordState!=lastChordState || chordStop!=stopped) {
            keys={};
            pendingStrum={};
            chordTrigger=-1;
            lastChordState=chordState;
            chordStop=stopped;
        }
        const int riffBank=keyboardRole==bgp::synth && !chordMode ? synthRiffBank.load() : 0;
        if (riffBank!=lastRiffBank || riffStop!=stopped || (riffBank>=customRiffBank && riffUpdated)) {
            if (lastRiffBank || riffBank) keys={};
            riffRoot=-1;
            riffEnds.fill(0);
            lastRiffBank=riffBank;
            riffStop=stopped;
        }
        const auto releaseRiff=[&] {
            for (size_t pitch=0;pitch<riffEnds.size();++pitch)
                if (riffEnds[pitch]>0) keys[pitch].held=false;
            riffEnds.fill(0);
            riffRoot=-1;
        };
        const auto triggerRiff=[&](int pitch,int velocity,bool preview=false) {
            releaseRiff();
            transportRiff=preview;
            riffRoot=pitch;
            riffVelocity=velocity;
            riffTick=0;
            riffNote=0;
            riffTake=(riffTake+1)%riffsPerGenre;
        };
        if (const int root=previewRiffRoot.exchange(-1); root>=0 && riffBank)
            triggerRiff(root,108,true);
        auto previousPitch=lastPitch;
        const auto startKey=[&](int pitch,double velocity) {
            auto& voice=keys[pitch];
            voice={0,0,velocity,true,0,previousPitch<0 ? pitch : previousPitch,++pitchSeed,activeSettings.pitchMotion};
            if (keyboardRole==bgp::synth && activeSettings.polyRandom>0) {
                const auto depth=activeSettings.polyRandom*.01;
                voice.level=1+.12*depth*bgp::SynthPatch::randomBipolar(voice.seed,40);
                voice.pitchRatio=std::exp2(9*depth*bgp::SynthPatch::randomBipolar(voice.seed,41)/1200.0);
                if (activeSettings.synthPatch.enabled)
                    voice.patch=activeSettings.synthPatch.randomized(voice.seed,activeSettings.polyRandom);
            }
            lastPitch=pitch;
        };
        // Chord and riff triggers keep their own multivoice playback rules.
        const int voiceMode=workspace==17 && keyboardRole==bgp::synth && !chordMode && !riffBank &&
                            !granularKeyboardEnabled.load() ? activeSettings.synthVoiceMode : 0;
        if (voiceMode!=lastVoiceMode) {
            keys={};
            heldSynthKeys={};
            pendingStrum={};
            monoPitch=lastPitch=-1;
            lastVoiceMode=voiceMode;
        }
        const auto changeMonoPitch=[&](int pitch,int velocity) {
            if (monoPitch==pitch && voiceMode==2) return;
            if (monoPitch>=0 && voiceMode==2 && keys[monoPitch].held) {
                auto voice=keys[monoPitch];
                keys[monoPitch]={};
                const bool integrated=voice.motion.enabled || voice.pitchRatio!=1 || voice.motionStart>0;
                voice.phaseAge=(integrated ? voice.phaseAge : voice.age)*std::exp2((monoPitch-pitch)/12.0);
                voice.motion=activeSettings.pitchMotion;
                voice.motionStart=voice.age;
                voice.from=monoPitch;
                keys[pitch]=voice;
                lastPitch=pitch;
            } else {
                if (lastPitch>=0) keys[lastPitch]={};
                previousPitch=lastPitch;
                startKey(pitch,velocity/127.0);
            }
            monoPitch=pitch;
        };
        const auto playKey=[&](int pitch,int velocity) {
            if (!voiceMode) { startKey(pitch,velocity/127.0); return; }
            heldSynthKeys[pitch]={++synthKeyOrder,velocity};
            changeMonoPitch(pitch,velocity);
        };
        const auto releaseKey=[&](int pitch) {
            if (!voiceMode) { keys[pitch].held=false; return; }
            heldSynthKeys[pitch]={};
            if (monoPitch!=pitch) return;
            const auto prior=std::max_element(heldSynthKeys.begin(),heldSynthKeys.end(),
                [](const auto& a,const auto& b) { return a.order<b.order; });
            if (prior->order) changeMonoPitch(int(prior-heldSynthKeys.begin()),prior->velocity);
            else {
                keys[pitch].held=false;
                monoPitch=-1;
            }
        };
        const auto releaseChord=[&] {
            for (int n=0;n<playingChord.count;++n) keys[playingChord.pitches[n]].held=false;
            pendingStrum={};
            chordTrigger=-1;
        };
        const auto playChord=[&](int pitch,int velocity) {
            if (learning) {
                chordCapture.store(bgp::learnChordNote(chordCapture.load(),pitch));
                startKey(pitch,velocity/127.0);
                return;
            }
            releaseChord();
            playingChord=bgp::makeChord(pitch,chordMode==2,chordVoicing.load());
            chordTrigger=pitch;
            chordVelocity=velocity;
            arpFrame=0;
            arpIndex=0;
            const int spacing=std::max(1,roundToInt(activeSettings.strumMs*.001*rate));
            for (int n=0;n<playingChord.count;++n) {
                const int note=playingChord.pitches[n];
                if (chordStyle==0) startKey(note,velocity/127.0);
                if (chordStyle==1) pendingStrum[note]={n*spacing,velocity};
            }
        };
        const auto releaseChordKey=[&](int pitch) {
            if (learning) keys[pitch].held=false;
            else if (pitch==chordTrigger) releaseChord();
        };
        for (size_t pitch=0;pitch<synthAuditionKeys.size();++pitch) {
            const auto event=synthAuditionKeys[pitch].load();
            if (event==lastSynthKey[pitch]) continue;
            lastSynthKey[pitch]=event;
            if (keyboardRole!=bgp::synth) continue;
            if (chordMode) {
                if (event>0) playChord(int(pitch),event);
                else releaseChordKey(int(pitch));
            } else if (riffBank) {
                if (event>0) triggerRiff(int(pitch),event);
                else if (riffRoot==int(pitch)) releaseRiff();
            } else if (event>0) playKey(int(pitch),event);
            else releaseKey(int(pitch));
        }
        bool run=playing.load();
        bool hostDriven=false;
        double hostStep=0;
        const int steps=activeSettings.bars*bgp::stepsPerBar;
        if (hostSync.load() && hostPosition && dawBpm>0) {
            const auto ppq=hostPosition->getPpqPosition();
            if (ppq && std::isfinite(*ppq)) {
                run=hostPosition->getIsPlaying() && *ppq>=0;
                hostDriven=true;
                hostStep=std::fmod(*ppq,steps/4.0)*4;
            }
        }
        const double riffTempo=dawBpm>0 ? dawBpm : riffBank>=customRiffBank ? activeRiffTiming[1]
            : riffBank ? bgp::genreTempo(riffBank-1) : tempo;
        const auto riffTicksPerSample=riffTempo*bgp::ticksPerQuarter/(60.0*rate);
        const double stepSize=bgp::samplesPerSequencerTick(rate,tempo)*bgp::ticksPerStep;
        const int64_t total = std::max<int64_t>(1, std::llround(stepSize * steps));
        if (hostDriven != wasHostDriven) resetPlayback();
        wasHostDriven = hostDriven;
        if (run && hostDriven) {
            const auto target = std::min(total - 1, int64_t(std::llround(hostStep * stepSize)));
            if (target < frame || tempo != lastTempo) first = 0;
            frame = target;
        } else if (run && lastTempo>0 && tempo!=lastTempo) {
            frame=std::min(total-1,int64_t(std::llround(frame*lastTempo/tempo)));
            first=0;
            midiReset=true;
        }
        lastTempo = tempo;
        unsigned drumHits=0,chopHits=0;
        const auto triggerDrum=[&](const bgp::Note& hit,int forcedPad=-1) {
            const int routePitch=hit.pitch==47 ? 50 : hit.pitch;
            auto index=std::find(bgp::Kit::notes.begin(),bgp::Kit::notes.end(),routePitch);
            const int pad=forcedPad>=0 ? forcedPad : index!=bgp::Kit::notes.end()
                ? int(index-bgp::Kit::notes.begin()) : (hit.pitch==51 ? 5 : 3);
            const auto* sample=drumSourceFor(hit);
            drumVoiceBank.trigger(bgp::DrumVoiceBank::fromPattern(activeSettings,hit,pad,
                activeSettings.drumOutput[size_t(pad)],sample));
            drumHits|=1u<<pad;
        };
        const int requestedPad = previewPad.exchange(-1);
        if (requestedPad >= 0 && requestedPad < 16) {
            if (workspace==8)
                triggerDrum({0,1,bgp::Kit::notes[size_t(requestedPad)],127,bgp::drums},requestedPad);
            else {
                previewing = requestedPad;
                previewAge = 0;
                previewVelocity=1.f;
                drumHits|=1u<<requestedPad;
            }
        }
        const int theoryNote=theoryPreview.exchange(-1);
        if (isPositiveAndBelow(theoryNote,128)) {
            keys[theoryNote]={0,0,0.8,false};
        }
        if (isMidiWorkspace() && !JUCEApplicationBase::isStandaloneApp()) {
            renderMidi(buffer,midi,run,hostDriven,scope,stepSize,total,syncedSettings);
            return;
        }
        const bool useHeldArp=workspace==11 && heldArp.load();
        const bool outputSequence=(workspace==8 || (workspace==11 && !useHeldArp))
            && !JUCEApplicationBase::isStandaloneApp();
        const int endedArp=!useHeldArp && wasHeldArp ? activeArpPitch : -1;
        if (useHeldArp!=wasHeldArp) {
            keys={};
            if (!useHeldArp) {
                activeArpPitch=-1;
                heldArpKeys={};
                resetPlayback();
            }
        }
        if (useHeldArp) {
            const bool panic=heldArpStop!=stopped;
            heldArpStop=stopped;
            renderHeldArp(midi,buffer.getNumSamples(),tempo,!wasHeldArp,panic);
            run=false;
        }
        if (outputSequence) {
            collectMidi(run,hostDriven,scope,stepSize,total,buffer.getNumSamples(),
                workspace==8 ? bgp::gmDrumChannel : 1,hatVoice);
            if (endedArp>=0) generatedMidi.addEvent(MidiMessage::noteOff(1,endedArp),0);
        }
        wasHeldArp=useHeldArp;
        // Some hosts submit partial buffers as they disable a channel. MIDI-only
        // processing above remains independent of the audio output layout.
        if (buffer.getNumChannels()<2) {
            buffer.clear();
            if (outputSequence) {
                midi.clear();
                midi.addEvents(generatedMidi,0,buffer.getNumSamples(),0);
            }
            return;
        }
        if (!run) resetPlayback();
        const auto arpStep=std::max(1,roundToInt(rate*15.0/tempo));
        auto event = midi.begin();
        const auto finish = midi.end();
        smoothedMaster.setTargetValue(masterGain());
        if (workspace==17) smoothedSynthLevel.setTargetValue(layeredSynth ? 1. : activeSettings.synthLevel*.001);
        if (pedalboard) pedalboard->beginBlock(dawBpm);
        const bool granularKeys = granularKeyboardEnabled.load();
        if (!granularKeys || granularStop!=stopped) granularVoices={};
        granularStop=stopped;
        for (size_t pitch=0;granularKeys && activeGranular && pitch<granularUiKeys.size();++pitch) {
            const int velocity=granularUiKeys[pitch].load();
            if (velocity==lastGranularUiKeys[pitch]) continue;
            lastGranularUiKeys[pitch]=velocity;
            if (velocity) startGranularKey(int(pitch),velocity);
            else releaseGranularKey(int(pitch));
        }
        const bool renderGranular = granularPlaying.load() && activeGranular;
        std::array<std::array<float*,2>,padOutputs+1> output{};
        for (int bus=1;bus<getBusCount(false) && bus<=padOutputs;++bus) {
            if (getChannelCountOfBus(false,bus)!=2) continue;
            const auto firstChannel=getChannelIndexInProcessBlockBuffer(false,bus,0);
            if (firstChannel+1>=buffer.getNumChannels()) continue;
            for (int c=0;c<2;++c) {
                buffer.clear(firstChannel+c,0,buffer.getNumSamples());
                output[bus][c]=buffer.getWritePointer(firstChannel+c);
            }
        }
        std::array<int,128> drumRoute{};
        std::array<unsigned,128> drumPadMask{};
        std::array<std::array<double,2>,padOutputs> padBalance{};
        std::array<float,bgp::masterChannel+1> blockPeaks{};
        const auto usesPads=workspace<0 || workspace==8 || workspace==19;
        if (usesPads) for (int i=0;i<padOutputs;++i) padBalance[i]=bgp::padOutputBalance(activeSettings,i);
        const auto groupMix=bgp::groupBalance(activeSettings);
        const auto meter=[&](int channel,double a,double b) {
            blockPeaks[channel]=std::max(blockPeaks[channel],float(std::max(std::abs(a),std::abs(b))));
        };
        for (size_t pad=0;pad<bgp::Kit::notes.size();++pad) {
            drumRoute[bgp::Kit::notes[pad]]=activeSettings.drumOutput[pad];
            drumPadMask[bgp::Kit::notes[pad]]=1u<<pad;
        }
        auto* left = buffer.getWritePointer(0);
        auto* right = buffer.getWritePointer(1);
        const bool strumEnabled=keyboardRole==bgp::synth && activeSettings.strumDirection!=0;
        const int strumSpacing=std::max(1,roundToInt(activeSettings.strumMs*.001*rate));
        std::array<int,128> strumChord{};
        for (int i = 0; i < buffer.getNumSamples(); ++i) {
            previousPitch=lastPitch;
            bool chordInput=false;
            while (event != finish && (*event).samplePosition <= i) {
                auto m = *event++;
                if (m.numBytes >= 3) {
                    int kind = m.data[0] & 240;
                    int pitch = m.data[1] & 127;
                    if (granularKeys && activeGranular) {
                        if (kind==144 && m.data[2]) startGranularKey(pitch,m.data[2]);
                        else if (kind==128 || kind==144) releaseGranularKey(pitch);
                        else if (kind==176 && (pitch==120 || pitch==123)) granularVoices={};
                    }
                    if (kind==144 && m.data[2]) {
                        if (learnControllerFirstPad.exchange(false)) controllerFirstPad.store(jlimit(0,112,pitch));
                        if (chopMode) {
                            const auto profile=controllerProfile.load();
                            const auto root=bgp::controllerProfiles[size_t(profile)].chromaticPads
                                ? controllerFirstPad.load() : 36;
                            const int pad=pitch-root;
                            if (activeChops && isPositiveAndBelow(pad,activeChops->count)) chopHits|=1u<<pad;
                            startChop(pad,m.data[2]/127.f);
                        }
                    }
                    if (kind==144 && m.data[2] && !chopMode && !granularKeys) {
                        if (hatVoice>=0) {
                            const int note=bgp::hatRootMidiPitch+pitch%bgp::hatPianoRollNotes;
                            controllerHat={0,1,bgp::hatVoicePitch(bgp::HatVoice(hatVoice)),m.data[2],bgp::drums,0,0,-1,note};
                            if (workspace==8) triggerDrum(controllerHat);
                            else controllerHatAge=0;
                        } else if (workspace==8 || scope==bgp::roleBit(bgp::drums)) {
                            const int pad=bgp::controllerPadForNote(pitch,controllerProfile.load(),
                                                                    controllerFirstPad.load(),bgp::Kit::notes);
                            if (workspace==8 && (m.data[0]&15)==bgp::gmDrumChannel-1 && bgp::gmDrumNote(pitch)>=0)
                                triggerDrum({0,1,pitch,m.data[2],bgp::drums});
                            else if (workspace==8 && pad>=0)
                                triggerDrum({0,1,bgp::Kit::notes[size_t(pad)],m.data[2],bgp::drums},pad);
                            else if (pad>=0) {
                                previewing=pad;
                                previewAge=0;
                                previewVelocity=m.data[2]/127.f;
                                drumHits|=1u<<pad;
                            }
                        }
                    }
                    if (externalKeys && !granularKeys && kind == 144 && m.data[2]) {
                        if (chordMode) playChord(pitch,m.data[2]);
                        else if (riffBank) triggerRiff(pitch,m.data[2]);
                        else if (strumEnabled && !voiceMode) {
                            strumChord[pitch]=m.data[2];
                            chordInput=true;
                        } else playKey(pitch,m.data[2]);
                    }
                    if (kind==128 || (kind==144 && !m.data[2])) {
                        if (chordMode) releaseChordKey(pitch);
                        else {
                            if (riffBank) {
                                if (pitch==riffRoot) releaseRiff();
                            } else releaseKey(pitch);
                            pendingStrum[pitch]={};
                        }
                        strumChord[pitch]=0;
                    }
                    if (kind==176 && (m.data[1]==120 || m.data[1]==123)) {
                        releaseRiff();
                        releaseChord();
                        keys={};
                        heldSynthKeys={};
                        monoPitch=lastPitch=-1;
                        pendingStrum={};
                        strumChord={};
                    }
                }
            }
            if (chordMode && !learning && chordStyle==2 && chordTrigger>=0 && playingChord.count>0) {
                if (arpFrame==0) {
                    startKey(playingChord.pitches[arpIndex],chordVelocity/127.0);
                } else if (arpFrame==std::max(1,arpStep*3/4)) {
                    keys[playingChord.pitches[arpIndex]].held=false;
                }
                if (++arpFrame>=arpStep) {
                    keys[playingChord.pitches[arpIndex]].held=false;
                    arpFrame=0;
                    arpIndex=(arpIndex+1)%playingChord.count;
                }
            }
            if (chordInput) {
                int offset=0;
                for (int n=0;n<128;++n) {
                    const int pitch=activeSettings.strumDirection==1 ? n : 127-n;
                    const int velocity=strumChord[pitch];
                    if (velocity==0) continue;
                    strumChord[pitch]=0;
                    pendingStrum[pitch]={offset,velocity};
                    offset+=strumSpacing;
                }
            }
            bgp::MixerRack::Stereo value{}, group{};
            std::array<bgp::MixerRack::Stereo,bgp::tracks> roles{};
            std::array<std::array<double,2>,padOutputs+1> padDrums{}, padChops{};
            const auto drumBus=[&](int bus) -> std::array<double,2>& {
                return bus ? padDrums[bus] : roles[bgp::drums];
            };
            if (run) {
                while (first < activeCount) {
                    auto n = active[first];
                    const auto* pad=drumSourceFor(n);
                    const double held=n.durationTicks()*stepSize/(bgp::ticksPerStep*rate);
                    const auto duration = bgp::rhythmic(n.role) ? bgp::drumNoteDuration(drumPlaybackSettings,n,pad,held) : held+voiceTail(n.role,0.21);
                    if (frame < int64_t(n.startTick()*stepSize/bgp::ticksPerStep + duration * rate)) break;
                    ++first;
                }
                for (int j = first; j < activeCount; ++j) {
                    auto n = active[j];
                    double age = ((frame - int64_t(n.startTick()*stepSize/bgp::ticksPerStep)) / rate);
                    const double held = n.durationTicks()*stepSize/(bgp::ticksPerStep*rate);
                    double released = std::max(0.0, age - held);
                    if (age < 0) break;
                    if (!(scope & bgp::roleBit(n.role))) continue;
                    if (hatVoice>=0 && (n.role!=bgp::drums
                        || !bgp::matchesHatVoice(n,bgp::HatVoice(hatVoice)))) continue;
                    if (workspace==8 && bgp::rhythmic(n.role)) {
                        if (age==0) triggerDrum(n);
                        continue;
                    }
                    const auto* pad=drumSourceFor(n);
                    const bool shapedHat=bgp::hatLane(n)>=0;
                    const bool sounding=shapedHat ? age<bgp::drumNoteDuration(drumPlaybackSettings,n,pad,held)
                                                  : pad || released<voiceTail(n.role,0.21);
                    if (sounding && (mix[n.role][0] || mix[n.role][1])) {
                        if (n.role==bgp::drums && age==0)
                            drumHits|=drumPadMask[n.pitch];
                        if (layeredSynth && n.role==bgp::synth) {
                            const auto stereo=activeForgeLayers->render(n.pitch,age,released,n.velocity/127.,-1,rate,tempo);
                            for (size_t c=0;c<2;++c) roles[bgp::synth][c]+=stereo[c]*mix[bgp::synth][c];
                            continue;
                        }
                        if (n.role==bgp::synth && activeSettings.synthPatch.enabled && activeSettings.synthPatch.category.active()) {
                            const auto hz=440.*std::exp2((n.pitch-69)/12.);
                            for (size_t c=0;c<2;++c)
                                roles[bgp::synth][c]+=activeSettings.synthPatch.renderCategory(hz,age,released,
                                    n.velocity/127.,rate,-1,int(c)*2-1)*mix[bgp::synth][c];
                            continue;
                        }
                        auto sample = shapedHat ? bgp::renderDrumNote(drumPlaybackSettings,n,pad,age,held,rate)
                                          : pad ? 0.25 * pad->at(age) * n.velocity / 127.0
                                          : recorded && n.role==bgp::synth ? recorded->play(n.pitch,age,released,n.velocity/127.0)
                                          : usePromptSamples && n.role==bgp::synth ? renderPrompt(n.pitch,age,released,n.velocity/127.0)
                                          : bgp::renderVoice(syncedSettings,n.role,n.pitch,age,released,n.velocity/127.0,rate,n.slideFrom);
                        auto& bus=n.role==bgp::drums ? drumBus(drumRoute[n.pitch]) : roles[n.role];
                        bus[0] += sample * mix[n.role][0];
                        bus[1] += sample * mix[n.role][1];
                    }
                }
                if (++frame >= total) {
                    frame=0;
                    first=0;
                    if (!hostDriven && !loop.load()) { run = false; playing.store(false); }
                }
            }
            if (riffBank && riffRoot>=0) {
                const bool custom=riffBank>=customRiffBank;
                const auto* factory=custom ? nullptr : &synthRiffs()[size_t(riffBank-1)][size_t(riffTake)];
                const auto* notes=custom ? activeRiff.data() : factory->data();
                const auto count=custom ? activeRiffCount : factory->size();
                while (riffNote<count && riffTick>=notes[riffNote].startTick()) {
                    const auto& note=notes[riffNote++];
                    int pitch=note.pitch-(custom ? activeRiffTiming[2] : 60)+riffRoot;
                    while (pitch<0) pitch+=12;
                    while (pitch>127) pitch-=12;
                    riffEnds[size_t(pitch)]=note.endTick();
                    startKey(pitch,note.velocity*riffVelocity/(127.0*127.0));
                }
                riffTick+=riffTicksPerSample;
                const int loopTicks=(custom ? activeRiffTiming[0] : 4)*bgp::ticksPerBar;
                if (riffTick>=loopTicks) {
                    const int root=riffRoot;
                    releaseRiff();
                    if (!transportRiff || loop.load()) {
                        riffRoot=root;
                        riffTick-=loopTicks;
                        riffNote=0;
                    }
                }
            }
            for (int pitch = 0; pitch < 128; ++pitch) {
                auto& key = keys[pitch];
                if (riffEnds[size_t(pitch)]>0 && riffTick>=riffEnds[size_t(pitch)]) {
                    key.held=false;
                    riffEnds[size_t(pitch)]=0;
                }
                auto& pending=pendingStrum[pitch];
                if (pending.velocity && pending.samples--==0) {
                    startKey(pitch,pending.velocity/127.0);
                    pending={};
                }
                if (key.velocity == 0) continue;
                const bool motion=keyboardRole==bgp::synth && key.motion.enabled;
                const auto* patch=keyboardRole==bgp::synth && key.patch.enabled ? &key.patch : nullptr;
                const bool modulated=motion || (keyboardRole==bgp::synth && (key.pitchRatio!=1 || key.motionStart>0));
                const bool playRecording=recorded && keyboardRole==bgp::synth && !patch;
                const bool voiceIsLayered=layeredSynth && keyboardRole==bgp::synth;
                const auto& voicePatch=patch ? *patch : activeSettings.synthPatch;
                const bool categoryVoice=keyboardRole==bgp::synth && voicePatch.enabled && voicePatch.category.active();
                auto stereo=voiceIsLayered
                    ? activeForgeLayers->render(pitch,key.age,key.release,key.velocity,modulated ? key.phaseAge : -1,rate,tempo)
                    : std::array<double,2>{};
                if (categoryVoice && !voiceIsLayered) {
                    const double hz=440.*std::exp2((pitch-69)/12.);
                    for (size_t c=0;c<2;++c)
                        stereo[c]=voicePatch.renderCategory(hz,key.age,key.release,key.velocity,rate,
                            modulated ? key.phaseAge : -1,int(c)*2-1);
                }
                const auto sample = voiceIsLayered || categoryVoice ? 0 : playRecording ? recorded->play(pitch,modulated ? key.phaseAge : key.age,key.release,key.velocity)
                    : usePromptSamples && keyboardRole==bgp::synth && !patch ? renderPrompt(pitch,key.age,key.release,key.velocity,modulated ? key.phaseAge : -1)
                    : bgp::renderVoice(syncedSettings,keyboardRole,pitch,key.age,key.release,key.velocity,rate,-1,
                                                modulated ? key.phaseAge : -1,patch);
                if (modulated)
                    key.phaseAge+=key.pitchRatio*(motion ?
                        std::exp2(key.motion.offset(pitch,key.from,key.seed,key.age-key.motionStart,key.release)/12.0) : 1)/rate;
                const auto keyGain=keyboardRole==bgp::synth ? key.level : 1.;
                auto& bus=roles[keyboardRole];
                for (size_t c=0;c<2;++c) bus[c]+=(sample+stereo[c])*keyGain*mix[keyboardRole][c];
                key.age += 1 / rate;
                if (!key.held && (key.release += 1 / rate) >= (patch && !voiceIsLayered ? patch->tail() : voiceTail(keyboardRole,0.0625))) key.velocity = 0;
            }
            if (synthPreviewAge>=0) {
                const int pitch=synthPreviewPitch.load(std::memory_order_relaxed);
                constexpr double gate=.65;
                const auto released=std::max(0.0,synthPreviewAge-gate);
                auto stereo=layeredSynth ? activeForgeLayers->render(pitch,synthPreviewAge,released,.72,-1,rate,tempo)
                                               : std::array<double,2>{};
                const auto& previewPatch=activeSettings.synthPatch;
                const bool categoryVoice=previewPatch.enabled && previewPatch.category.active();
                if (categoryVoice && !layeredSynth) {
                    const double hz=440.*std::exp2((pitch-69)/12.);
                    for (size_t c=0;c<2;++c)
                        stereo[c]=previewPatch.renderCategory(hz,synthPreviewAge,released,.72,rate,-1,int(c)*2-1);
                }
                const auto sample=layeredSynth || categoryVoice ? 0 : recorded ? recorded->play(pitch,synthPreviewAge,released,.72)
                    : usePromptSamples ? renderPrompt(pitch,synthPreviewAge,released,.72)
                    : bgp::renderVoice(syncedSettings,bgp::synth,pitch,synthPreviewAge,released,.72,rate);
                for (size_t c=0;c<2;++c) roles[bgp::synth][c]+=(sample+stereo[c])*mix[bgp::synth][c];
                synthPreviewAge+=1/rate;
                if (released>=voiceTail(bgp::synth,.0625)) synthPreviewAge=-1;
            }
            if (workspace==8) drumVoiceBank.render([&](int bus,double l,double r) {
                auto& target=drumBus(bus);
                target[0]+=l*mix[bgp::drums][0]*std::sqrt(2.);
                target[1]+=r*mix[bgp::drums][1]*std::sqrt(2.);
            });
            if (controllerHatAge>=0) {
                constexpr double hold=.18;
                const auto* source=drumSourceFor(controllerHat);
                const double sample=bgp::renderDrumNote(drumPlaybackSettings,controllerHat,source,controllerHatAge,hold,rate);
                roles[bgp::drums][0]+=sample*mix[bgp::drums][0];
                roles[bgp::drums][1]+=sample*mix[bgp::drums][1];
                controllerHatAge+=1/rate;
                if (controllerHatAge>=bgp::drumNoteDuration(drumPlaybackSettings,controllerHat,source,hold))
                    controllerHatAge=-1;
            }
            if (previewing >= 0) {
                const auto* pad = activeKit && activeSettings.drumSound==0 ? &activeKit->pads[size_t(previewing)] : nullptr;
                if (pad && pad->mono.empty()) pad = nullptr;
                const bgp::Note note{0,1,bgp::Kit::notes[size_t(previewing)],127,bgp::drums};
                const bool hat=bgp::hatLane(note.pitch)>=0;
                const double signal = hat ? bgp::renderDrumNote(activeSettings,note,pad,previewAge,0.14,rate)
                    : pad ? 0.25 * pad->at(previewAge)
                    : bgp::voice(bgp::drums,bgp::Kit::notes[size_t(previewing)],previewAge,0,1,activeSettings.genre,activeSettings.drumSound);
                auto& bus=drumBus(activeSettings.drumOutput[size_t(previewing)]);
                bus[0]+=signal*mix[bgp::drums][0]*std::sqrt(2.0)*previewVelocity;
                bus[1]+=signal*mix[bgp::drums][1]*std::sqrt(2.0)*previewVelocity;
                previewAge += 1 / rate;
                const auto duration=hat ? bgp::drumNoteDuration(activeSettings,note,pad,0.14)
                                        : pad ? pad->mono.size()/pad->rate : 0.35;
                if (previewAge>=duration) previewing=-1;
            }
            if (renderGranular && granularPlaying.load(std::memory_order_relaxed) && granularAge < bgp::GranularTexture::duration) {
                const auto grain = activeGranular->at(granularAge);
                value[0] += grain[0];
                value[1] += grain[1];
                granularAge += 1 / rate;
            }
            if (granularKeys && activeGranular) {
                for (auto& voice : granularVoices) {
                    if (!voice.velocity) continue;
                    const auto signal=activeGranular->at(voice.age,-1,voice.pitch-60);
                    const double gain=0.38*voice.velocity/127.0*std::max(0.0,1.0-voice.release/0.24);
                    value[0]+=signal[0]*gain;
                    value[1]+=signal[1]*gain;
                    voice.age+=1/rate;
                    if (!voice.held) voice.release+=1/rate;
                    if (voice.age>=bgp::GranularTexture::duration || voice.release>=0.24) voice={};
                }
            }
            for (auto& voice:chopVoices) {
                if (voice.pad<0) continue;
                if (voice.age==0) chopHits|=1u<<voice.pad;
                const auto destination=voice.pad<16 ? activeSettings.chopOutput[size_t(voice.pad)] : 0;
                auto& bus=padChops[destination];
                const auto signal=voice.next(*activeChops,rate,chopRate);
                bus[0]+=signal[0]*.8f;
                bus[1]+=signal[1]*.8f;
            }
            if (chopMode) {
                lastChopOutput=padChops;
                if (chopFadeRemaining>0) {
                    const auto fade=chopFadeRemaining--/std::max(1.,std::round(rate*.005));
                    for (size_t bus=0;bus<padChops.size();++bus)
                        for (size_t channel=0;channel<2;++channel)
                            padChops[bus][channel]+=chopFadeTail[bus][channel]*fade;
                }
                for (size_t channel=0;channel<2;++channel) value[channel]+=padChops[0][channel];
            }
            if ((chopMode || activeLibraryPreview) && activeLoopFlip && loopFlipAge*activeLoopFlip->rate<double(activeLoopFlip->mono.size())) {
                const auto sample=activeLoopFlip->at(loopFlipAge);
                value[0]+=sample;
                value[1]+=sample;
                loopFlipAge+=1/rate;
            }
            if (scope & bgp::roleBit(bgp::synth)) {
                auto& synth=roles[bgp::synth];
                synth=synthRack.process(synthEffects.process(synth));
                if (workspace==17) {
                    const auto presetLevel=smoothedSynthLevel.getNextValue();
                    for (auto& channel:synth) channel=std::tanh(channel*1.7*presetLevel);
                }
            }
            roles[bgp::drums]=drumEffects.process(roles[bgp::drums]);
            const auto master = smoothedMaster.getNextValue();
            const auto send=[&](int channel,bgp::MixerRack::Stereo signal,int outputBus) {
                if (!pedalboard) {
                    if (!outputBus) { value[0]+=signal[0]; value[1]+=signal[1]; return; }
                } else signal=mixerRacks[channel].process(signal);
                meter(channel,signal[0],signal[1]);
                for (size_t c=0;c<2;++c) {
                    if (pedalboard && activeSettings.channelFx[channel].group) group[c]+=signal[c];
                    else if (outputBus && output[outputBus][c])
                        output[outputBus][c][i]=float(std::clamp(signal[c]*master,-1.0,1.0));
                    else value[c]+=signal[c];
                }
            };
            for (int role=0;role<bgp::tracks;++role) send(role,roles[role],0);
            for (int bus=1;usesPads && bus<=padOutputs;++bus) {
                const auto drums=auxDrumEffects[bus-1].process(padDrums[bus]);
                bgp::MixerRack::Stereo signal{};
                for (size_t c=0;c<2;++c)
                    signal[c]=(drums[c]+padChops[bus][c])*padBalance[bus-1][c];
                send(bgp::tracks+bus-1,signal,bus);
            }
            if (pedalboard) group=mixerRacks[bgp::groupChannel].process(group);
            for (size_t c=0;c<2;++c) {
                group[c]*=groupMix[c];
                value[c]+=group[c];
            }
            meter(bgp::groupChannel,group[0],group[1]);
            if (pedalboard) value=mixerRacks[bgp::masterChannel].process(pedalboard->process(value));
            meter(bgp::masterChannel,value[0]*master,value[1]*master);
            left[i] = float(workspace==8 ? bgp::DrumVoiceBank::limit(value[0]*master)
                : std::clamp(value[0]*master,-1.,1.));
            right[i] = float(workspace==8 ? bgp::DrumVoiceBank::limit(value[1]*master)
                : std::clamp(value[1]*master,-1.,1.));
        }
        for (size_t i=0;i<blockPeaks.size();++i)
            mixerPeaks[i].store(std::max(blockPeaks[i],mixerPeaks[i].load(std::memory_order_relaxed)*0.93f),std::memory_order_relaxed);
        if (drumHits) drumPadHits.fetch_or(drumHits,std::memory_order_relaxed);
        if (chopHits) chopPadHits.fetch_or(chopHits,std::memory_order_relaxed);
        cursor.store(run ? int(frame / stepSize) : -1);
        cursorTick.store(run ? int(frame*bgp::ticksPerStep/stepSize) : -1);
        riffCursorTick.store(riffBank && riffRoot>=0 ? int(riffTick) : -1,std::memory_order_relaxed);
        if (outputSequence) {
            midi.clear();
            midi.addEvents(generatedMidi,0,buffer.getNumSamples(),0);
        }
    }

    void getStateInformation(MemoryBlock& data) override {
        bgp::Settings saved;
        bgp::Pattern notes;
        notes.reserve(maxNotes);
        File root, folder, sampleSource, hatSource, synthSource;
        std::array<size_t,33> sliceEdges{};
        unsigned sliceReverse=0;
        std::array<bgp::ChopBank::Pad,32> slicePads{};
        bool slicePoly=false;
        float sliceSensitivity=.5f;
        std::array<size_t,32> sliceStarts{},sliceEnds{};
        int sliceSourceBpm=0,sliceMode=0,sliceRequested=16,slicePitch=0,sliceWindow=10;
        double sliceGridBpm=120.;
        double sliceSourceOffset=0;
        unsigned sliceStemMask=15;
        int sliceCount=0;
        std::array<File, 16> samples;
        {
            const SpinLock::ScopedLockType guard(exchange);
            saved = snapshot;
            root = publishedRoot;
            folder = publishedFolder;
            samples = publishedSamples;
            hatSource=hatOneShotFile;
            synthSource=synthOneShotFile;
            if (workspace==19) {
                sampleSource=chopFile;
                const auto& chops=chopRevision==appliedChops ? activeChops : pendingChops;
                if (chops) {
                    sliceEdges=chops->edges;
                    slicePads=chops->pads;
                    slicePoly=chops->polyphonic;
                    sliceSensitivity=chops->sensitivity;
                    sliceStarts=chops->takeStart;
                    sliceEnds=chops->takeEnd;
                    sliceSourceBpm=chops->sourceBpm;
                    sliceSourceOffset=chops->sourceOffset;
                    sliceStemMask=chops->stemMask;
                    sliceCount=chops->count;
                    sliceMode=int(chops->mode);
                    sliceRequested=chops->requestedCount;
                    sliceGridBpm=chops->gridBpm;
                    slicePitch=chops->pitchSemitones;
                    sliceWindow=chops->windowSeconds;
                    for (int i=0;i<sliceCount;++i) if (chops->reverse[i]) sliceReverse|=1u<<i;
                }
            }
            notes.assign(pending.begin(), pending.begin() + count);
        }
        XmlElement xml("BGPProject");
        if (sliceCount>0) {
            xml.setAttribute("slicePoly",slicePoly);
            xml.setAttribute("sliceSensitivity",double(sliceSensitivity));
            for (int pad=0;pad<sliceCount;++pad) {
                const auto& sound=slicePads[pad];
                xml.setAttribute("sliceTune"+String(pad),double(sound.pitch));
                xml.setAttribute("sliceCutoff"+String(pad),double(sound.cutoff));
                xml.setAttribute("sliceGain"+String(pad),double(sound.gain));
                xml.setAttribute("slicePan"+String(pad),double(sound.pan));
            }
        }

        if (synthSource!=File{}) xml.setAttribute("synthOneShotFile",synthSource.getFullPathName());
        xml.setAttribute("version", 1);
        xml.setAttribute("hostSync", hostSync.load());
        xml.setAttribute("drumSound",saved.drumSound);
        xml.setAttribute("drumKitTake",String::toHexString(saved.drumKitTake));
        xml.setAttribute("bassVoicing",saved.bassVoicing);
        xml.setAttribute("bass808",saved.bass808);
        xml.setAttribute("bassRhythmDensity",saved.bassRhythmDensity);
        xml.setAttribute("bassRuleGlide",saved.bassRuleGlide);
        xml.setAttribute("bassSlideMode",saved.bassSlideMode);
        xml.setAttribute("bassSlideMs",saved.bassSlideMs);
        xml.setAttribute("bassTune",saved.bassTune);
        xml.setAttribute("bassDecay",saved.bassDecay);
        xml.setAttribute("bassDrive",saved.bassDrive);
        xml.setAttribute("bassLevel",saved.bassLevel);
        xml.setAttribute("mixerPadChannels",saved.mixerPadChannels);
        xml.setAttribute("groupGain",saved.groupGain);
        xml.setAttribute("groupPan",saved.groupPan);
        xml.setAttribute("groupMute",saved.groupMute);
        for (int channel=0;channel<=bgp::masterChannel;++channel) {
            const auto prefix="mixer"+String(channel)+"_";
            xml.setAttribute(prefix+"group",saved.channelFx[channel].group);
            for (int slot=0;slot<bgp::MixerChannelSettings::slots;++slot)
                xml.setAttribute(prefix+"insert"+String(slot),saved.channelFx[channel].inserts[slot]);
        }
        xml.setAttribute("padMixerMute",int(saved.padMute));
        xml.setAttribute("padMixerSolo",int(saved.padSolo));
        for (int pad=0;pad<16;++pad) {
            xml.setAttribute("drumOut"+String(pad),saved.drumOutput[pad]);
            xml.setAttribute("chopOut"+String(pad),saved.chopOutput[pad]);
            xml.setAttribute("padMixerGain"+String(pad),saved.padGain[pad]);
            xml.setAttribute("drumPadVolume"+String(pad),saved.drumPadVolume[pad]);
            xml.setAttribute("drumPadPan"+String(pad),saved.drumPadPan[pad]);
            xml.setAttribute("drumPadPitch"+String(pad),saved.drumPadPitch[pad]);
            xml.setAttribute("drumPadDecay"+String(pad),saved.drumPadDecay[pad]);
            xml.setAttribute("padMixerPan"+String(pad),saved.padPan[pad]);
        }
        for (int lane=0;lane<int(saved.hatSounds.size());++lane) {
            const auto prefix="hatSound"+String(lane);
            const auto& shape=saved.hatSounds[size_t(lane)];
            xml.setAttribute(prefix+"Tune",shape.tune);
            xml.setAttribute(prefix+"Reverb",shape.reverb);
            xml.setAttribute(prefix+"Delay",shape.delay);
            xml.setAttribute(prefix+"Level",shape.level);
        }
        xml.setAttribute("controllerProfile",controllerProfile.load());
        xml.setAttribute("controllerMappingVersion",1);
        xml.setAttribute("controllerFirstPad",controllerFirstPad.load());
        xml.setAttribute("hatOneShotFile",hatSource.getFullPathName());
        xml.setAttribute("hatVoice",int(saved.hatVoice));
        xml.setAttribute("hatKey",saved.hatKey);
        xml.setAttribute("hatScale",saved.hatScale);
        xml.setAttribute("drumTriplets",saved.drumTriplets);
        xml.setAttribute("drumTimeMode",saved.drumTimeMode);
        if (workspace==11) {
            xml.setAttribute("arpOrder",arpOrder.load());
            xml.setAttribute("arpClock",arpClock.load());
            xml.setAttribute("arpFigure",arpFigure.load());
            xml.setAttribute("heldArp",heldArp.load());
            xml.setAttribute("arpOctaves",saved.arpOctaves);
            xml.setAttribute("arpGate",saved.arpGate);
            xml.setAttribute("arpSwingPercent",saved.arpSwingPercent);
            xml.setAttribute("arpGenreProfile",saved.arpGenreProfile);
        }
        xml.setAttribute("drumGridSteps",saved.drumGridSteps);
        xml.setAttribute("drumLinear",saved.drumLinear);
        xml.setAttribute("kick808Lock",saved.kick808Lock);
        xml.setAttribute("hatFillMode",saved.hatFillMode);
        xml.setAttribute("hatFillTune",saved.hatFillTune);
        xml.setAttribute("hatFillRamp",saved.hatFillRamp);
        xml.setAttribute("masterVolumeDb",double(masterVolume->get()));
        xml.setAttribute("libraryRoot", root.getFullPathName());
        xml.setAttribute("kitFolder", folder.getFullPathName());
        for (int i = 0; i < 16; ++i)
            if (samples[i] != File{}) xml.setAttribute("sample" + String(i), samples[i].getFullPathName());
        xml.setAttribute("keyLocked",saved.keyLocked);
        xml.setAttribute("scaleLocked",saved.scaleLocked);
        xml.setAttribute("key", saved.key); xml.setAttribute("scale", saved.scale);
        for (size_t bar=0;bar<barHarmony.size();++bar)
            if (const int value=barHarmony[bar].load();value!=0) xml.setAttribute("barHarmony"+String(int(bar)),value);
        xml.setAttribute("generatedGrid",generatedGrid.load());
        xml.setAttribute("bars", saved.bars); xml.setAttribute("tempo", saved.tempo);
        xml.setAttribute("density", saved.density);
        xml.setAttribute("randomness", saved.randomness);
        xml.setAttribute("humanize", saved.humanize);
        xml.setAttribute("groove", saved.groove);
        xml.setAttribute("swing", saved.swing);
        xml.setAttribute("sound", saved.sound);
        xml.setAttribute("synthSound",saved.synthSound);
        if (const auto layers=forgeLayerSnapshot()) bgp::saveForgeLayers(xml,*layers);
        xml.setAttribute("promptFirst",saved.promptPatch.first);
        xml.setAttribute("promptSecond",saved.promptPatch.second);
        xml.setAttribute("promptBlend",saved.promptPatch.blend);
        xml.setAttribute("promptVariation",saved.promptPatch.variation);
        xml.setAttribute("synthVariation",saved.synthVariation);
        xml.setAttribute("synthLevel",saved.synthLevel);
        xml.setAttribute("customSynthEnabled",saved.synthPatch.enabled);
        if (saved.synthPatch.category.active()) {
            const auto& category=saved.synthPatch.category;
            xml.setAttribute("customSynthCategory",int(category.kind));
            xml.setAttribute("customSynthCategorySeed",String::toHexString(category.seed));
            xml.setAttribute("customSynthModifiers",int(category.modifiers));
            xml.setAttribute("customSynthCategoryVariation",int(category.variation));
        }
        for (int i=0;i<bgp::SynthPatch::size;++i)
            xml.setAttribute("customSynth"+String(i),saved.synthPatch.values[size_t(i)]);
        const auto& resonator=saved.synthPatch.resonator;
        xml.setAttribute("customSynthResonator",resonator.enabled);
        xml.setAttribute("customSynthResonatorLocks",resonator.locks);
        for (int i=0;i<bgp::Resonator::size;++i)
            xml.setAttribute("customSynthResonator"+String(i),resonator.values[size_t(i)]);
        xml.setAttribute("synthEffects",saved.effects);
        for (int i=0;i<bgp::SynthRackSettings::size;++i) {
            xml.setAttribute("synthFxWet"+String(i),saved.synthRack.wet[i]);
            xml.setAttribute("synthFxAmount"+String(i),saved.synthRack.amount[i]);
            xml.setAttribute("synthFxOrder"+String(i),saved.synthRack.order[i]);
        }
        for (size_t i=0;i<saved.synthRack.atmosphere.size();++i)
            xml.setAttribute("synthAtmosphere"+String(int(i)),saved.synthRack.atmosphere[i]);
        xml.setAttribute("synthDrive",saved.drive);
        xml.setAttribute("synthTone",saved.tone);
        xml.setAttribute("drumEffects",saved.drumEffects);
        xml.setAttribute("drumDrive",saved.drumDrive);
        xml.setAttribute("drumTone",saved.drumTone);
        xml.setAttribute("length", saved.length);
        xml.setAttribute("velocity", saved.velocity);
        xml.setAttribute("octave", saved.octave);
        xml.setAttribute("complexity", saved.complexity);
        xml.setAttribute("strumDirection",saved.strumDirection);
        xml.setAttribute("strumMs",saved.strumMs);
        xml.setAttribute("polyRandom",saved.polyRandom);
        xml.setAttribute("synthVoiceMode",saved.synthVoiceMode);
        xml.setAttribute("rhythmicChords",saved.rhythmicChords);
        xml.setAttribute("chordPerformance",saved.chordPerformance);
        xml.setAttribute("chordBassRoot",saved.chordBassRoot);
        xml.setAttribute("pluckMelody",saved.pluckMelody);
        xml.setAttribute("pitchMotion",saved.pitchMotion.enabled);
        xml.setAttribute("pitchMotionglideMs",saved.pitchMotion.glideMs);
        xml.setAttribute("pitchMotionholdRate",saved.pitchMotion.holdRate);
        xml.setAttribute("pitchMotionattackMs",saved.pitchMotion.attackMs);
        xml.setAttribute("pitchMotionsustain",saved.pitchMotion.sustain);
        xml.setAttribute("pitchMotionreleaseMs",saved.pitchMotion.releaseMs);
        xml.setAttribute("pitchMotionHoldCents",saved.pitchMotion.holdCents);
        xml.setAttribute("pitchMotionrange",saved.pitchMotion.range);
        xml.setAttribute("genre", saved.genre);
        xml.setAttribute("muted", int(saved.muted));
        xml.setAttribute("solo", int(saved.solo));
        for (int i = 0; i < bgp::tracks; ++i) {
            xml.setAttribute("gain" + String(i), saved.gain[i]);
            xml.setAttribute("pan" + String(i), saved.pan[i]);
        }
        xml.setAttribute("seed", String(int64(saved.seed))); xml.setAttribute("mask", int(saved.mask));
        xml.setAttribute("flexMask",int(saved.flexMask));
        xml.setAttribute("primaryStyle",saved.primaryStyle);
        xml.setAttribute("secondaryStyle",saved.secondaryStyle);
        xml.setAttribute("styleBlend",saved.styleBlend);
        for (auto n : notes) {
            auto* child = xml.createNewChildElement("Note");
            child->setAttribute("step", n.step); child->setAttribute("length", n.length);
            child->setAttribute("pitch", n.pitch); child->setAttribute("velocity", n.velocity);
            child->setAttribute("role", n.role);
            if (n.tickOffset!=0) child->setAttribute("tickOffset",n.tickOffset);
            if (n.gateTicks!=0) child->setAttribute("gateTicks",n.gateTicks);
            if (n.slideFrom>=0) child->setAttribute("slideFrom",n.slideFrom);
            if (n.hatMidiPitch>=0) child->setAttribute("hatMidiPitch",n.hatMidiPitch);
            if (n.drumTune!=0) child->setAttribute("drumTune",n.drumTune);
            if (n.chordRoot>=0) child->setAttribute("chordRoot",n.chordRoot);
        }
        if (pedalboard) pedalboard->save(xml);
        xml.setAttribute("suiteLinkGroup",linkGroup.load());
        xml.setAttribute("synthRiffBank",workspace==17 ? rememberedForgeStarter.load() : synthRiffBank.load());
        xml.setAttribute("chordScale",chordScale.load());
        xml.setAttribute("chordPlay",chordPlay.load());
        xml.setAttribute("chordVoicing",String::toHexString(static_cast<int64>(chordVoicing.load())));
        const auto savePhrase=[&](const char* attribute,const UserPhrase& phrase) {
            if (phrase.notes.empty()) return;
            XmlElement savedRiff("Riff");
            savedRiff.setAttribute("bars",phrase.bars);
            savedRiff.setAttribute("bpm",phrase.bpm);
            savedRiff.setAttribute("root",phrase.root);
            for (const auto& note:phrase.notes) {
                auto* event=savedRiff.createNewChildElement("Hit");
                event->setAttribute("tick",note.startTick());
                event->setAttribute("gate",note.durationTicks());
                event->setAttribute("pitch",note.pitch);
                event->setAttribute("velocity",note.velocity);
            }
            xml.setAttribute(attribute,savedRiff.toString());
        };
        savePhrase("customRiff",userRiff);
        savePhrase("songStarter",songStarter);
        if (workspace==19 && sampleSource!=File{}) {
            xml.setAttribute("chopSource",sampleSource.getFullPathName());
            xml.setAttribute("sliceCount",sliceCount);
            xml.setAttribute("sliceMode",sliceMode);
            xml.setAttribute("sliceRequested",sliceRequested);
            xml.setAttribute("sliceGridBpm",sliceGridBpm);
            xml.setAttribute("slicePitch",slicePitch);
            xml.setAttribute("sliceWindow",sliceWindow);
            xml.setAttribute("sliceReverse",int(sliceReverse));
            for (int edge=0;edge<=sliceCount;++edge)
                xml.setAttribute("sliceEdge"+String(edge),int(sliceEdges[edge]));
            xml.setAttribute("sliceSourceBpm",sliceSourceBpm);
            xml.setAttribute("sliceSourceOffset",sliceSourceOffset);
            xml.setAttribute("sliceStemMask",int(sliceStemMask));
            for (int pad=0;pad<sliceCount;++pad) {
                if (!sliceEnds[size_t(pad)]) continue;
                xml.setAttribute("sliceStart"+String(pad),int(sliceStarts[size_t(pad)]));
                xml.setAttribute("sliceEnd"+String(pad),int(sliceEnds[size_t(pad)]));
            }
        }
        copyXmlToBinary(xml, data);
    }
    void setStateInformation(const void* data, int size) override {
        if (restore(data,size) && canLiveLink()) rejoinLiveLink=true;
    }
    bool restore(const void* data, int size) {
        auto xml = getXmlFromBinary(data, size);
        if (!xml || !xml->hasTagName("BGPProject") || xml->getIntAttribute("version") != 1) return false;
        bgp::Settings restored;
        restored.keyLocked=xml->getBoolAttribute("keyLocked");
        restored.scaleLocked=xml->getBoolAttribute("scaleLocked");
        restored.key = xml->getIntAttribute("key"); restored.scale = xml->getIntAttribute("scale");
        restored.bars = xml->getIntAttribute("bars"); restored.tempo = xml->getIntAttribute("tempo");
        restored.density = xml->getIntAttribute("density");
        restored.randomness = xml->getIntAttribute("randomness",0);
        restored.humanize = xml->getIntAttribute("humanize",0);
        restored.groove = xml->getIntAttribute("groove",0);
        restored.swing = xml->getIntAttribute("swing",0);
        restored.sound = xml->getIntAttribute("sound",-1);
        restored.synthSound=xml->getIntAttribute("synthSound",0);
        const auto promptIndex=[&](const char* name) {
            const int preset=xml->getIntAttribute(name,-1);
            return isPositiveAndBelow(preset,int(bgp::synthPresetNames.size())) ? preset : -1;
        };
        restored.promptPatch={promptIndex("promptFirst"),promptIndex("promptSecond"),
            jlimit(0,100,xml->getIntAttribute("promptBlend",30)),
            jlimit(0,15,xml->getIntAttribute("promptVariation",0))};
        restored.synthVariation=xml->getIntAttribute("synthVariation",0);
        restored.synthLevel=jlimit(1,4000,xml->getIntAttribute("synthLevel",1000));
        restored.synthPatch.enabled=xml->getBoolAttribute("customSynthEnabled",false);
        for (int i=0;i<bgp::SynthPatch::size;++i)
            restored.synthPatch.values[size_t(i)]=jlimit(bgp::SynthPatch::minimum[i],bgp::SynthPatch::maximum[i],
                xml->getIntAttribute("customSynth"+String(i),bgp::SynthPatch::defaults[i]));
        const int category=xml->getIntAttribute("customSynthCategory",-1);
        if (category>=0 && category<int(bgp::CategorySynth::count))
            restored.synthPatch.category=bgp::CategorySynth::make(bgp::CategorySynth::Kind(category),
                uint32_t(xml->getStringAttribute("customSynthCategorySeed").getHexValue64()),
                unsigned(jlimit(0,255,xml->getIntAttribute("customSynthModifiers"))),
                unsigned(jlimit(0,10000000,xml->getIntAttribute("customSynthCategoryVariation"))));
        auto& resonator=restored.synthPatch.resonator;
        resonator.enabled=xml->getBoolAttribute("customSynthResonator",false);
        resonator.locks=jlimit(0,7,xml->getIntAttribute("customSynthResonatorLocks"));
        for (int i=0;i<bgp::Resonator::size;++i)
            resonator.values[size_t(i)]=jlimit(bgp::Resonator::minimum[i],bgp::Resonator::maximum[i],
                xml->getIntAttribute("customSynthResonator"+String(i),bgp::Resonator::defaults[i]));
        restored.effects=xml->getBoolAttribute("synthEffects",false);
        unsigned seen=0;
        auto order=restored.synthRack.order;
        for (int i=0;i<bgp::SynthRackSettings::size;++i) {
            restored.synthRack.wet[i]=jlimit(0,100,xml->getIntAttribute("synthFxWet"+String(i)));
            restored.synthRack.amount[i]=jlimit(0,100,xml->getIntAttribute("synthFxAmount"+String(i),restored.synthRack.amount[i]));
            order[i]=jlimit(0,int(bgp::SynthRackSettings::size)-1,xml->getIntAttribute("synthFxOrder"+String(i),i));
            seen |= 1u<<order[i];
        }
        if (seen==(1u<<bgp::SynthRackSettings::size)-1) restored.synthRack.order=order;
        for (size_t i=0;i<restored.synthRack.atmosphere.size();++i)
            restored.synthRack.atmosphere[i]=jlimit(0,100,xml->getIntAttribute("synthAtmosphere"+String(int(i)),
                bgp::SynthRackSettings{}.atmosphere[i]));
        restored.drive=xml->getIntAttribute("synthDrive",35);
        restored.tone=xml->getIntAttribute("synthTone",58);
        restored.drumEffects=xml->getBoolAttribute("drumEffects",false);
        restored.drumTriplets=xml->getBoolAttribute("drumTriplets",false);
        restored.drumTimeMode=jlimit(0,2,xml->getIntAttribute("drumTimeMode"));
        restored.drumLinear=xml->getBoolAttribute("drumLinear");
        const int drumSteps=xml->getIntAttribute("drumGridSteps");
        if (drumSteps==12 || drumSteps==16 || drumSteps==24 || drumSteps==32) restored.drumGridSteps=drumSteps;
        restored.kick808Lock=jlimit(0,2,xml->getIntAttribute("kick808Lock"));
        restored.hatFillMode=jlimit(0,4,xml->getIntAttribute("hatFillMode"));
        const int tune=xml->getIntAttribute("hatFillTune");
        restored.hatFillTune=tune<=-2 ? jlimit(-5,-2,tune) : 0;
        restored.hatFillRamp=jlimit(0,2,xml->getIntAttribute("hatFillRamp"));
        restored.drumSound=jlimit(0,workspace==8 ? 9 : 3,xml->getIntAttribute("drumSound",0));
        restored.drumKitTake=uint32_t(xml->getStringAttribute("drumKitTake").getHexValue64());
        restored.bassVoicing=xml->getIntAttribute("bassVoicing",workspace==6 ? bgp::automaticGenreBass : -1);
        restored.bass808=xml->getBoolAttribute("bass808",workspace==6 && (restored.bassVoicing==2 || restored.bassVoicing==3));
        restored.bassRhythmDensity=jlimit(0,2,xml->getIntAttribute("bassRhythmDensity",1));
        restored.bassRuleGlide=xml->getBoolAttribute("bassRuleGlide");
        restored.bassSlideMode=jlimit(0,2,xml->getIntAttribute("bassSlideMode",0));
        restored.bassSlideMs=jlimit(40,240,xml->getIntAttribute("bassSlideMs",125));
        restored.bassTune=jlimit(-100,100,xml->getIntAttribute("bassTune",0));
        restored.bassDecay=jlimit(10,100,xml->getIntAttribute("bassDecay",100));
        restored.bassDrive=jlimit(0,100,xml->getIntAttribute("bassDrive",0));
        restored.bassLevel=jlimit(0,150,xml->getIntAttribute("bassLevel",100));
        restored.mixerPadChannels=jlimit(9,padOutputs,xml->getIntAttribute("mixerPadChannels",9));
        restored.groupGain=jlimit(0,150,xml->getIntAttribute("groupGain",100));
        restored.groupPan=jlimit(-100,100,xml->getIntAttribute("groupPan"));
        restored.groupMute=xml->getBoolAttribute("groupMute");
        for (int channel=0;channel<=bgp::masterChannel;++channel) {
            const auto prefix="mixer"+String(channel)+"_";
            auto& target=restored.channelFx[channel];
            target.group=channel<bgp::groupChannel && xml->getBoolAttribute(prefix+"group");
            for (int slot=0;slot<bgp::MixerChannelSettings::slots;++slot)
                target.inserts[slot]=jlimit(0,int(bgp::SynthRackSettings::size),xml->getIntAttribute(prefix+"insert"+String(slot)));
        }
        restored.padMute=unsigned(xml->getIntAttribute("padMixerMute",0))&65535u;
        restored.padSolo=unsigned(xml->getIntAttribute("padMixerSolo",0))&65535u;
        for (int pad=0;pad<16;++pad) {
            restored.drumOutput[pad]=jlimit(0,padOutputs,xml->getIntAttribute("drumOut"+String(pad)));
            restored.chopOutput[pad]=jlimit(0,padOutputs,xml->getIntAttribute("chopOut"+String(pad)));
            restored.padGain[pad]=jlimit(0,150,xml->getIntAttribute("padMixerGain"+String(pad),100));
            restored.drumPadVolume[pad]=jlimit(0,150,xml->getIntAttribute("drumPadVolume"+String(pad),100));
            restored.drumPadPan[pad]=jlimit(-100,100,xml->getIntAttribute("drumPadPan"+String(pad)));
            restored.drumPadPitch[pad]=jlimit(-24,24,xml->getIntAttribute("drumPadPitch"+String(pad)));
            restored.drumPadDecay[pad]=jlimit(10,200,xml->getIntAttribute("drumPadDecay"+String(pad),100));
            restored.padPan[pad]=jlimit(-100,100,xml->getIntAttribute("padMixerPan"+String(pad),0));
        }
        for (int lane=0;lane<int(restored.hatSounds.size());++lane) {
            const auto prefix="hatSound"+String(lane);
            auto& shape=restored.hatSounds[size_t(lane)];
            shape.tune=jlimit(-12,12,xml->getIntAttribute(prefix+"Tune"));
            shape.reverb=jlimit(0,100,xml->getIntAttribute(prefix+"Reverb"));
            shape.delay=jlimit(0,100,xml->getIntAttribute(prefix+"Delay"));
            shape.level=jlimit(0,150,xml->getIntAttribute(prefix+"Level",100));
        }
        restored.hatVoice=bgp::HatVoice(xml->getIntAttribute("hatVoice",0));
        restored.hatKey=xml->getIntAttribute("hatKey",0);
        restored.hatScale=xml->getIntAttribute("hatScale",0);
        restored.drumDrive=xml->getIntAttribute("drumDrive",35);
        restored.drumTone=xml->getIntAttribute("drumTone",75);
        restored.length = xml->getIntAttribute("length",100);
        restored.velocity = xml->getIntAttribute("velocity",100);
        restored.octave = xml->getIntAttribute("octave",4);
        restored.complexity = xml->getIntAttribute("complexity",-1);
        restored.strumDirection=jlimit(0,2,xml->getIntAttribute("strumDirection",0));
        restored.strumMs=jlimit(workspace==1 ? 0 : 4,workspace==1 ? 40 : 45,xml->getIntAttribute("strumMs",18));
        restored.polyRandom=jlimit(0,100,xml->getIntAttribute("polyRandom"));
        restored.synthVoiceMode=jlimit(0,2,xml->getIntAttribute("synthVoiceMode"));
        restored.rhythmicChords=xml->getBoolAttribute("rhythmicChords");
        restored.chordPerformance=jlimit(0,7,xml->getIntAttribute("chordPerformance"));
        restored.chordBassRoot=xml->getBoolAttribute("chordBassRoot");
        restored.pluckMelody=xml->getBoolAttribute("pluckMelody");
        restored.pitchMotion.enabled=xml->getBoolAttribute("pitchMotion");
        restored.pitchMotion.glideMs=jlimit(1,2000,xml->getIntAttribute("pitchMotionglideMs",restored.pitchMotion.glideMs));
        restored.pitchMotion.holdRate=jlimit(1,40,xml->getIntAttribute("pitchMotionholdRate",restored.pitchMotion.holdRate));
        restored.pitchMotion.attackMs=jlimit(1,1000,xml->getIntAttribute("pitchMotionattackMs",restored.pitchMotion.attackMs));
        restored.pitchMotion.sustain=jlimit(0,100,xml->getIntAttribute("pitchMotionsustain",restored.pitchMotion.sustain));
        restored.pitchMotion.releaseMs=jlimit(1,2000,xml->getIntAttribute("pitchMotionreleaseMs",restored.pitchMotion.releaseMs));
        restored.pitchMotion.holdCents=jlimit(0,bgp::PitchMotion::maxHoldCents,
            xml->getIntAttribute("pitchMotionHoldCents",restored.pitchMotion.holdCents));
        restored.pitchMotion.range=jlimit(0,24,xml->getIntAttribute("pitchMotionrange",restored.pitchMotion.range));
        restored.genre = xml->getIntAttribute("genre", 0);
        restored.muted = unsigned(xml->getIntAttribute("muted", 0));
        restored.solo = unsigned(xml->getIntAttribute("solo", 0));
        for (int i = 0; i < bgp::tracks; ++i) {
            restored.gain[i] = xml->getIntAttribute("gain" + String(i),restored.gain[i]);
            restored.pan[i] = xml->getIntAttribute("pan" + String(i), 0);
        }
        restored.seed = uint32_t(xml->getStringAttribute("seed").getLargeIntValue());
        restored.mask = unsigned(xml->getIntAttribute("mask"));
        restored.flexMask=unsigned(xml->getIntAttribute("flexMask",int(bgp::midiRoles)));
        restored.primaryStyle=xml->getIntAttribute("primaryStyle",0);
        restored.secondaryStyle=xml->getIntAttribute("secondaryStyle",1);
        restored.styleBlend=xml->getIntAttribute("styleBlend",0);
        if (!bgp::valid(restored) || xml->getNumChildElements() > maxNotes) return false;
        bgp::Pattern notes;
        for (auto* child : xml->getChildIterator()) {
            bgp::Note n{child->getIntAttribute("step"), child->getIntAttribute("length"),
                        child->getIntAttribute("pitch"), child->getIntAttribute("velocity"),
                        child->getIntAttribute("role"),child->getIntAttribute("tickOffset",0),child->getIntAttribute("gateTicks",0),child->getIntAttribute("slideFrom",-1),
                        child->getIntAttribute("hatMidiPitch",-1),child->getIntAttribute("drumTune"),child->getIntAttribute("chordRoot",-1)};
            if (!child->hasTagName("Note") || !bgp::valid(restored,n)) return false;
            notes.push_back(n);
        }
        auto restoreFile = [&](const String& name) {
            const auto value = xml->getStringAttribute(name);
            return File::isAbsolutePath(value) ? File(value) : File{};
        };
        if (workspace==17) {
            const auto priorLayers=forgeLayerSnapshot();
            publishForgeLayers(xml->hasAttribute("forgeLayer0")
                ? std::make_shared<bgp::ForgeLayers>(bgp::restoreForgeLayers(*xml,library,priorLayers.get())) : nullptr);
            const auto file=restoreFile("synthOneShotFile");
            if (file!=synthOneShotSnapshot().first) {
                String error;
                if (!setSynthOneShot(file,error)) clearSynthOneShot();
            }
        }
        const auto nextHatFile=restoreFile("hatOneShotFile");
        if (nextHatFile!=hatOneShotFile) {
            auto sample=std::make_shared<bgp::Sample>();
            String error;
            if (nextHatFile.existsAsFile() && library.readSample(nextHatFile,*sample,error))
                useHatOneShot(nextHatFile,std::move(sample));
            else useHatOneShot({},{});
        }
        libraryRoot = restoreFile("libraryRoot");
        const auto configuredSounds=defaultSoundPath();
        if (!libraryRoot.isDirectory() && File::isAbsolutePath(configuredSounds))
            libraryRoot=File(configuredSounds);
        kitFolder = restoreFile("kitFolder");
        if (workspace==19) {
            const auto source=restoreFile("chopSource");
            bgp::ChopBank bank;
            String error;
            const int count=jlimit(0,32,xml->getIntAttribute("sliceCount"));
            const auto offset=xml->getDoubleAttribute("sliceSourceOffset",0);
            bank.stemMask=unsigned(jlimit(0,15,xml->getIntAttribute("sliceStemMask",15)));
            const int savedWindow=xml->getIntAttribute("sliceWindow",10);
            bank.windowSeconds=!source.isDirectory() && (savedWindow==30 || savedWindow==60) ? savedWindow : 10;
            const bool decoded=source!=File{} && (source.isDirectory()
                ? library.readStemWindow(source,bank.source,error,offset,bank.stemMask,bank.stemsAvailable)
                : library.readSampleWindow(source,bank.source,error,offset,bank.windowSeconds));
            if (decoded) {
                bank.sourceOffset=std::max(0.,offset);
                bank.count=count;
                bank.polyphonic=xml->getBoolAttribute("slicePoly");
                bank.sensitivity=float(jlimit(0.,1.,xml->getDoubleAttribute("sliceSensitivity",.5)));
                bank.mode=bgp::ChopMode(jlimit(0,int(bgp::ChopMode::lazy),xml->getIntAttribute("sliceMode")));
                bank.requestedCount=jlimit(1,32,xml->getIntAttribute("sliceRequested",count));
                bank.pitchSemitones=jlimit(-24,24,xml->getIntAttribute("slicePitch"));
                const auto savedGridBpm=xml->getDoubleAttribute("sliceGridBpm",120.);
                if (std::isfinite(savedGridBpm)) bank.gridBpm=jlimit(1.,1000.,savedGridBpm);
                const auto reversed=unsigned(xml->getIntAttribute("sliceReverse"));
                for (int edge=0;edge<=count;++edge) {
                    const int position=xml->getIntAttribute("sliceEdge"+String(edge),-1);
                    if (position<0 || size_t(position)>bank.source.mono.size() ||
                        (edge>0 && size_t(position)<=bank.edges[edge-1])) { bank={}; break; }
                    bank.edges[edge]=size_t(position);
                    if (edge<count) bank.reverse[edge]=(reversed&(1u<<edge))!=0;
                }
                const int sourceBpm=xml->getIntAttribute("sliceSourceBpm",0);
                if (sourceBpm>=40 && sourceBpm<=240) bank.sourceBpm=sourceBpm;
                for (int pad=0;pad<bank.count;++pad) {
                    auto& sound=bank.pads[pad];
                    sound.pitch=float(jlimit(-12.,12.,xml->getDoubleAttribute("sliceTune"+String(pad),0)));
                    sound.cutoff=float(jlimit(80.,20000.,xml->getDoubleAttribute("sliceCutoff"+String(pad),20000)));
                    sound.gain=float(jlimit(0.,2.,xml->getDoubleAttribute("sliceGain"+String(pad),1)));
                    sound.pan=float(jlimit(-1.,1.,xml->getDoubleAttribute("slicePan"+String(pad),0)));
                    const auto first=xml->getIntAttribute("sliceStart"+String(pad),-1);
                    const auto last=xml->getIntAttribute("sliceEnd"+String(pad),-1);
                    if (first>=0 && last>first) bank.setTake(pad,size_t(first),size_t(last));
                }
            }
            publishChops(bank,source);
            ++chopRecall;
        }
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
        if (pedalboard) pedalboard->restore(*xml);
        const auto savedGroup=xml->getIntAttribute("suiteLinkGroup",1);
        linkGroup=savedGroup>=11 && savedGroup<=18 ? 1 : jlimit(1,8,savedGroup);
        const auto restorePhrase=[&](const char* attribute,UserPhrase& phrase) {
        phrase={};
        const auto savedRiff=xml->getStringAttribute(attribute);
        if (savedRiff.length()<=512*1024)
            if (const auto riff=parseXML(savedRiff); riff && riff->hasTagName("Riff")) {
                phrase.bars=jlimit(1,16,riff->getIntAttribute("bars",4));
                phrase.bpm=jlimit(40,240,riff->getIntAttribute("bpm",120));
                phrase.root=jlimit(0,127,riff->getIntAttribute("root",60));
                const int limit=phrase.bars*bgp::ticksPerBar;
                for (const auto* event:riff->getChildIterator()) {
                    if (phrase.notes.size()>=4096) break;
                    const int start=event->getIntAttribute("tick",-1);
                    const int gate=event->getIntAttribute("gate");
                    const int pitch=event->getIntAttribute("pitch",-1);
                    const int velocity=event->getIntAttribute("velocity");
                    if (!event->hasTagName("Hit") || start<0 || start>=limit || gate<1 || gate>limit-start ||
                        pitch<0 || pitch>127 || velocity<1 || velocity>127) continue;
                    phrase.notes.push_back({start/bgp::ticksPerStep,(gate+bgp::ticksPerStep-1)/bgp::ticksPerStep,
                                         pitch,velocity,bgp::melody,start%bgp::ticksPerStep,gate});
                }
            }
        };
        restorePhrase("customRiff",userRiff);
        restorePhrase("songStarter",songStarter);
        int bank=jlimit(0,songStarterBank,xml->getIntAttribute("synthRiffBank",0));
        if (bank==customRiffBank && userRiff.notes.empty()) bank=0;
        if (bank==songStarterBank && songStarter.notes.empty()) {
            const auto& clip=bgp::songStarterClips.front();
            songStarter={clip.notes,4,clip.bpm,clip.root};
        }
        if (bank>0 && bank<customRiffBank) synthRiffs();
        if (bank>=customRiffBank) publishCustomRiff(bank);
        if (workspace==17) rememberedForgeStarter.store(bank);
        synthRiffBank.store(workspace==17 ? 0 : bank);
        previewRiffRoot.store(-1);
        chordScale.store(jlimit(0,2,xml->getIntAttribute("chordScale")));
        chordPlay.store(jlimit(0,2,xml->getIntAttribute("chordPlay")));
        chordVoicing.store(static_cast<uint64_t>(xml->getStringAttribute("chordVoicing").getHexValue64()));
        chordLearning.store(false);
        controllerProfile.store(jlimit(0,int(bgp::controllerProfiles.size())-1,xml->getIntAttribute("controllerProfile",0)));
        const auto profile=controllerProfile.load();
        const auto initialPad=bgp::defaultFirstControllerPad(profile);
        const auto pad=xml->getIntAttribute("controllerFirstPad",initialPad);
        controllerFirstPad.store(jlimit(0,112,profile==bgp::kompleteKontrolProfile && pad==36 &&
            !xml->hasAttribute("controllerMappingVersion") ? initialPad : pad));
        learnControllerFirstPad.store(false);
        for (size_t bar=0;bar<barHarmony.size();++bar)
            barHarmony[bar].store(xml->getIntAttribute("barHarmony"+String(int(bar)),0)
                & (workspace==1 ? 1 : -1));
        generatedGrid.store(jlimit(1,bgp::ticksPerBar,xml->getIntAttribute("generatedGrid",bgp::ticksPerStep)));
        if (workspace==1) {
            if (!bgp::isChordScale(restored.scale)) restored.scale=0;
            restored.keyLocked=restored.scaleLocked=true;
        }
        if (workspace==11) {
            arpOrder.store(jlimit(0,int(bgp::ArpDirection::pedal),xml->getIntAttribute("arpOrder")));
            restored.arpOctaves=jlimit(1,4,xml->getIntAttribute("arpOctaves",1));
            restored.arpGate=jlimit(10,120,xml->getIntAttribute("arpGate",75));
            restored.arpSwingPercent=jlimit(50,65,xml->getIntAttribute("arpSwingPercent",50));
            restored.arpGenreProfile=xml->getBoolAttribute("arpGenreProfile");
            constexpr int divisions[]{240,120,160,60,80,480};
            const int clock=xml->getIntAttribute("arpClock",120);
            arpClock.store(std::find(std::begin(divisions),std::end(divisions),clock)!=std::end(divisions) ? clock : 120);
            arpFigure.store(jlimit(0,2,xml->getIntAttribute("arpFigure")));
            heldArp.store(xml->getBoolAttribute("heldArp"));
        }
        settings = restored;
        pattern = std::move(notes);
        publishKit();
        publish();
        return true;
    }
private:
    struct Key {
        double age, release, velocity;
        bool held;
        double phaseAge=0;
        int from=0;
        uint32_t seed=0;
        bgp::PitchMotion motion;
        bgp::SynthPatch patch;
        double level=1,pitchRatio=1,motionStart=0;
    };
    double synthPreviewAge=-1;
    int lastPitch=-1;
    uint32_t pitchSeed=0;
    std::array<Key, 128> keys{};
    struct HeldSynthKey { uint64_t order=0; int velocity=0; };
    std::array<HeldSynthKey,128> heldSynthKeys{};
    uint64_t synthKeyOrder=0;
    int monoPitch=-1, lastVoiceMode=0;
    struct PendingStrum { int samples=0,velocity=0; };
    std::array<PendingStrum,128> pendingStrum{};
    bgp::ChordVoicing playingChord;
    int chordTrigger=-1, chordVelocity=0, arpFrame=0, arpIndex=0, lastChordState=0;
    unsigned chordStop=0;
    std::array<int,128> lastSynthKey{};
    int lastRiffBank=0, riffRoot=-1, riffVelocity=0, riffTake=riffsPerGenre-1;
    bool transportRiff=false;
    std::array<int,128> riffEnds{};
    std::array<bgp::Note,4096> pendingRiff{}, activeRiff{};
    size_t pendingRiffCount=0, activeRiffCount=0;
    unsigned riffRevision=0, activeRiffRevision=0;
    std::array<int,3> pendingRiffTiming{4,120,60}, activeRiffTiming{4,120,60};
    unsigned riffStop=0;
    size_t riffNote=0;
    double riffTick=0;
    SpinLock exchange;
    std::shared_ptr<const bgp::ForgeLayers> pendingForgeLayers,activeForgeLayers;
    uint64_t forgeLayerRevision=0,appliedForgeLayers=0;
    File recordedRoot;
    std::shared_ptr<const bgp::RecordedBank> pendingRecorded,activeRecorded;
    uint64_t recordedRevision=0,appliedRecorded=0;
    std::unique_ptr<bgp::Kit> pendingKit, activeKit;
    std::shared_ptr<const bgp::Sample> pendingHatOneShot,activeHatOneShot;
    uint64_t hatOneShotRevision=0,appliedHatOneShot=0;
    std::unique_ptr<bgp::ChopBank> pendingChops, activeChops;
    std::unique_ptr<bgp::GranularStack> pendingGranular, activeGranular;
    uint64_t granularRevision=0, appliedGranular=0;
    double granularAge=0;
    bool pendingGranularPreview=false;
    struct GranularVoice { int pitch=0, velocity=0; double age=0, release=0; bool held=false; };
    std::array<GranularVoice,8> granularVoices{};
    std::array<int,128> lastGranularUiKeys{};
    unsigned granularStop=0;

    void startGranularKey(int pitch,int velocity) {
        granularPlaying.store(false);
        auto slot=std::find_if(granularVoices.begin(),granularVoices.end(),[pitch](const auto& v) { return v.velocity && v.pitch==pitch; });
        if (slot==granularVoices.end())
            slot=std::find_if(granularVoices.begin(),granularVoices.end(),[](const auto& v) { return !v.velocity; });
        if (slot==granularVoices.end())
            slot=std::max_element(granularVoices.begin(),granularVoices.end(),[](const auto& a,const auto& b) { return a.age<b.age; });
        *slot={pitch,velocity,0,0,true};
    }
    void releaseGranularKey(int pitch) {
        for (auto& voice : granularVoices)
            if (voice.velocity && voice.pitch==pitch) voice.held=false;
    }
    uint64_t chopRevision = 0, appliedChops = 0;
    unsigned chopStop = 0;
    std::array<bgp::ChopVoice,32> chopVoices{};
    std::array<std::array<double,2>,padOutputs+1> lastChopOutput{},chopFadeTail{};
    int chopFadeRemaining=0;
    std::unique_ptr<bgp::Sample> pendingLoopFlip,activeLoopFlip;
    bool pendingLibraryPreview=false,activeLibraryPreview=false;
    File synthOneShotFile;
    std::shared_ptr<const bgp::RecordedInstrument> pendingSynthOneShot,activeSynthOneShot;
    uint64_t synthOneShotRevision=0,appliedSynthOneShot=0;
    uint64_t loopFlipRevision=0,appliedLoopFlip=0;
    double loopFlipAge=0;

    void startChop(int pad, float velocity) noexcept {
        if (!activeChops || !isPositiveAndBelow(pad, activeChops->count)) return;
        bgp::startChopVoice(chopVoices,{pad,-1,0,velocity},activeChops->polyphonic,rate);
    }
    uint64_t kitRevision = 0, appliedKit = 0;
    File publishedRoot, publishedFolder;
    std::array<File, 16> publishedSamples;
    bgp::DrumVoiceBank drumVoiceBank;
    int previewing = -1;
    double previewAge = 0;
    std::array<bgp::Note, maxNotes> pending{}, active{};
    bgp::Settings snapshot, activeSettings;
    int count = 0, activeCount = 0;
    uint64_t revision = 0, applied = 0, patternRevision = 0, appliedPattern = 0;
    bgp::Mix mix{};
    bgp::ChannelEffects synthEffects,drumEffects;
    std::array<bgp::ChannelEffects,padOutputs> auxDrumEffects;
    bgp::SynthRack synthRack;
    std::array<bgp::MixerRack,bgp::masterChannel+1> mixerRacks;
    void configureEffects() {
        for (int channel=0;channel<=bgp::masterChannel;++channel)
            if (workspace<0) mixerRacks[channel].configure(activeSettings.channelFx[channel]);
        synthEffects.configure(activeSettings.effects,activeSettings.drive,activeSettings.tone,rate);
        synthRack.configure(activeSettings.synthRack);
        drumEffects.configure(activeSettings.drumEffects,activeSettings.drumDrive,activeSettings.drumTone,rate);
        for (auto& aux : auxDrumEffects)
            aux.configure(activeSettings.drumEffects,activeSettings.drumDrive,activeSettings.drumTone,rate);
    }
    bgp::Note controllerHat{};
    double controllerHatAge=-1;
    float previewVelocity=1.f;
    unsigned lastScope=bgp::midiRoles, lastStop=0;
    int lastHatVoice=-1;
    SmoothedValue<float> smoothedMaster{1.0f};
    SmoothedValue<double> smoothedSynthLevel{1.};
    int64_t frame = 0;
    double rate = 44100;
    int first = 0;
    bool wasHostDriven = false;
    double lastTempo = 0;
    std::array<int64_t,128> midiGates{};
    MidiBuffer generatedMidi;
    int64_t expectedFrame=-1, nextMidiOff=0;
    bool midiReset=true;
    struct MonitorVoice { double age=0, release=0, velocity=0; bool held=false; };
    std::array<MonitorVoice,128> midiMonitorVoices{};
    MonitorVoice midiSoundAudition;
    int midiSoundPitch=60;
    struct HeldArpKey { unsigned channels=0; uint64_t order=0; int velocity=0; };
    std::array<HeldArpKey,128> heldArpKeys{};
    bool wasHeldArp=false;
    int activeArpPitch=-1,heldArpIndex=0,heldArpPrevious=-1;
    unsigned heldArpStop=0,heldArpRandom=831u;
    uint64_t heldArpOrder=0;
    double arpNext=0,arpRelease=0;
    void renderHeldArp(MidiBuffer& midi,int samples,double tempo,bool entering,bool panic) {
        generatedMidi.clear();
        const auto stop=[&](int sample) {
            if (activeArpPitch>=0) generatedMidi.addEvent(MidiMessage::noteOff(1,activeArpPitch),sample);
            activeArpPitch=-1;
        };
        if (entering) {
            for (size_t pitch=0;pitch<midiGates.size();++pitch)
                if (midiGates[pitch]) generatedMidi.addEvent(MidiMessage::noteOff(1,int(pitch)),0);
            midiGates.fill(0);
        }
        if (entering || panic) {
            stop(0);
            heldArpKeys={};
            arpNext=0;
            heldArpIndex=0;
            heldArpPrevious=-1;
        }
        const auto direction=bgp::ArpDirection(arpOrder.load());
        const int division=arpClock.load();
        const double tickPerSample=1.0/bgp::samplesPerSequencerTick(rate,tempo);
        auto event=midi.begin();
        const auto finish=midi.end();
        for (int sample=0;sample<samples;++sample) {
            while (event!=finish && (*event).samplePosition<=sample) {
                const auto message=(*event).getMessage();
                ++event;
                const unsigned bit=1u<<(std::max(1,message.getChannel())-1);
                if (message.isNoteOn()) {
                    auto& key=heldArpKeys[size_t(message.getNoteNumber())];
                    if (!key.channels) {
                        key.order=++heldArpOrder;
                        heldArpIndex=0;
                        heldArpPrevious=-1;
                    }
                    key.channels|=bit;
                    key.velocity=message.getVelocity();
                } else if (message.isNoteOff()) {
                    const int pitch=message.getNoteNumber();
                    auto& key=heldArpKeys[size_t(pitch)];
                    key.channels&=~bit;
                    if (!key.channels && activeArpPitch>=0 && (pitch%12==activeArpPitch%12 ||
                        std::none_of(heldArpKeys.begin(),heldArpKeys.end(),[](const auto& held) { return held.channels!=0; })))
                        stop(sample);
                } else if (message.isAllNotesOff() || message.isAllSoundOff()) {
                    for (auto& key:heldArpKeys) key.channels&=~bit;
                    stop(sample);
                }
            }
            if (activeArpPitch>=0 && arpRelease<=0) stop(sample);
            if (arpNext<=0) {
                std::array<int,128> pitches{};
                int count=0;
                for (size_t pitch=0;pitch<heldArpKeys.size();++pitch)
                    if (heldArpKeys[pitch].channels) pitches[size_t(count++)]=int(pitch);
                if (count>0) {
                    if (direction==bgp::ArpDirection::orderPlayed)
                        std::sort(pitches.begin(),pitches.begin()+count,[&](int a,int b) {
                            return heldArpKeys[size_t(a)].order<heldArpKeys[size_t(b)].order;
                        });
                    count=bgp::expandArpPool(pitches,count,activeSettings.arpOctaves,direction==bgp::ArpDirection::orderPlayed);
                    stop(sample);
                    heldArpRandom=heldArpRandom*1664525u+1013904223u;
                    const int previous=heldArpPrevious<count ? heldArpPrevious : -1;
                    const int index=bgp::arpVoiceIndex(direction,count,heldArpIndex++,previous,heldArpRandom);
                    activeArpPitch=pitches[size_t(index)];
                    heldArpPrevious=index;
                    const int velocity=heldArpIndex%4==1 ? 112 : 77;
                    generatedMidi.addEvent(MidiMessage::noteOn(1,activeArpPitch,uint8(velocity)),sample);
                    const int swing=division*(activeSettings.arpSwingPercent-50)/50;
                    const int actual=division+(heldArpIndex%2 ? swing : -swing);
                    arpNext+=actual;
                    arpRelease=std::min(actual,actual*activeSettings.arpGate/100);
                } else {
                    arpNext=0;
                    heldArpIndex=0;
                    heldArpPrevious=-1;
                }
            }
            arpNext=std::max(-tickPerSample,arpNext-tickPerSample);
            arpRelease-=tickPerSample;
        }
        midi.clear();
        midi.addEvents(generatedMidi,0,samples,0);
    }
    int midiFirst=0;
    std::pair<int64_t,bool> collectMidi(bool run,bool hostDriven,unsigned scope,double stepSize,
                                      int64_t total,int samples,int channel,int hatVoice=-1) {
        const bool drumOutput=channel==bgp::gmDrumChannel;
        auto position=frame;
        generatedMidi.clear();
        const auto silence=[&](int sample) {
            for (size_t pitch=0;pitch<midiGates.size();++pitch) {
                if (midiGates[pitch])
                    generatedMidi.addEvent(MidiMessage::noteOff(channel,int(pitch)),sample);
            }
            midiGates.fill(0);
            nextMidiOff=total;
        };
        const auto toFrame=[stepSize](int tick) { return int64_t(tick*stepSize/bgp::ticksPerStep); };
        if (midiReset || !run || std::abs(position-expectedFrame)>1) {
            silence(0);
            midiFirst=0;
            while (midiFirst<activeCount && toFrame(active[midiFirst].startTick())<position) ++midiFirst;
            midiReset=false;
        }
        for (int sample=0;run && sample<samples;++sample) {
            if (position>=nextMidiOff) {
                nextMidiOff=total;
                for (size_t pitch=0;pitch<midiGates.size();++pitch) {
                    if (!midiGates[pitch]) continue;
                    if (midiGates[pitch]<=position) {
                        generatedMidi.addEvent(MidiMessage::noteOff(channel,int(pitch)),sample);
                        midiGates[pitch]=0;
                    } else nextMidiOff=std::min(nextMidiOff,midiGates[pitch]);
                }
            }
            while (midiFirst<activeCount && toFrame(active[midiFirst].startTick())<=position) {
                const auto& note=active[midiFirst++];
                if (!(scope & bgp::roleBit(note.role))) continue;
                if (drumOutput && !bgp::rhythmic(note.role)) continue;
                if (drumOutput && hatVoice>=0 && !bgp::matchesHatVoice(note,bgp::HatVoice(hatVoice))) continue;
                const int pitch=drumOutput ? bgp::gmDrumNote(note.pitch) : note.pitch;
                if (pitch<0) continue;
                if (drumOutput && pitch==42 && midiGates[46]) {
                    generatedMidi.addEvent(MidiMessage::noteOff(channel,46),sample);
                    midiGates[46]=0;
                }
                if (midiGates[size_t(pitch)]) generatedMidi.addEvent(MidiMessage::noteOff(channel,pitch),sample);
                generatedMidi.addEvent(MidiMessage::noteOn(channel,pitch,uint8(note.velocity)),sample);
                midiGates[size_t(pitch)]=std::clamp(toFrame(note.endTick()),position+1,total);
                nextMidiOff=std::min(nextMidiOff,midiGates[size_t(pitch)]);
            }
            if (++position>=total) {
                silence(sample);
                position=0;
                midiFirst=0;
                if (!hostDriven && !loop.load()) run=false;
            }
        }
        expectedFrame=run ? position : -1;
        return {position,run};
    }
    void renderMidi(AudioBuffer<float>& buffer,MidiBuffer& midi,bool run,bool hostDriven,
                    unsigned scope,double stepSize,int64_t total,const bgp::Settings& previewSettings) {
        buffer.clear();
        const auto [position,stillRunning]=collectMidi(run,hostDriven,scope,stepSize,total,buffer.getNumSamples(),1);
        frame=position;
        if (run && !stillRunning) playing.store(false);
        run=stillRunning;
        const bool monitor=monitorMidiSound.load();
        if (!monitor) midiMonitorVoices={};
        if (const int pitch=previewMidiSound.exchange(-1); isPositiveAndBelow(pitch,128)) {
            midiSoundPitch=pitch;
            midiSoundAudition={0,0,.8,true};
        }
        if (monitor || midiSoundAudition.velocity>0) {
            const double delta=1/rate;
            auto event=generatedMidi.begin();
            const auto end=generatedMidi.end();
            const auto render=[&](MonitorVoice& voice,int pitch) {
                const double value=bgp::renderVoice(previewSettings,bgp::melody,pitch,voice.age,voice.release,voice.velocity,rate);
                voice.age+=delta;
                if (!voice.held && (voice.release+=delta)>=.15) voice.velocity=0;
                return value;
            };
            const float level=masterGain();
            for (int i=0;i<buffer.getNumSamples();++i) {
                while (monitor && event!=end && (*event).samplePosition<=i) {
                    const auto message=(*event++).getMessage();
                    auto& voice=midiMonitorVoices[size_t(message.getNoteNumber())];
                    if (message.isNoteOn()) voice={0,0,message.getFloatVelocity(),true};
                    else voice.held=false;
                }
                double value=0;
                if (monitor)
                    for (size_t pitch=0;pitch<midiMonitorVoices.size();++pitch) {
                        auto& voice=midiMonitorVoices[pitch];
                        if (voice.velocity>0) value+=render(voice,int(pitch));
                    }
                if (midiSoundAudition.velocity>0) {
                    if (midiSoundAudition.age>=.32) midiSoundAudition.held=false;
                    value+=render(midiSoundAudition,midiSoundPitch);
                }
                const float output=level*float(std::tanh(value));
                for (int channel=0;channel<buffer.getNumChannels();++channel) buffer.setSample(channel,i,output);
            }
        }
        midi.addEvents(generatedMidi,0,buffer.getNumSamples(),0);
        cursor.store(run ? int(frame/stepSize) : -1);
        cursorTick.store(run ? int(frame*bgp::ticksPerStep/stepSize) : -1);
    }
    void resetPlayback() { frame = 0; first = 0; midiReset=true; }
};

namespace midiGrid {
constexpr std::array<int,8> ticks{120,60,30,240,480,960,80,160};
constexpr std::array<const char*,8> labels{
    "1/16","1/32","1/64","1/8","1/4","1/2","1/16 Triplet","1/8 Triplet"
};
void populate(ComboBox& menu,int initial) {
    for (size_t i=0;i<labels.size();++i) menu.addItem("Grid "+String(labels[i]),int(i)+1);
    menu.setSelectedId(initial,dontSendNotification);
}
int selection(const ComboBox& menu) {
    return ticks[size_t(jlimit(0,int(ticks.size())-1,menu.getSelectedId()-1))];
}
int snap(int tick,int spacing) { return roundToInt(double(tick)/spacing)*spacing; }
void setStart(bgp::Note& note,int tick) {
    note.step=tick/bgp::ticksPerStep;
    note.tickOffset=tick%bgp::ticksPerStep;
}
}

// Keep the note onset and any microtiming when changing its right edge.
void resizeMidiGate(bgp::Note& note,int duration,int endTick) {
    if (endTick<=note.startTick()) return;
    duration=jlimit(1,endTick-note.startTick(),duration);
    note.length=std::max(1,duration/bgp::ticksPerStep);
    note.gateTicks=duration%bgp::ticksPerStep==0 ? 0 : duration;
}

void trimMidiLoop(bgp::Pattern& notes,int bars) {
    const int limit=bars*bgp::ticksPerBar;
    notes.erase(std::remove_if(notes.begin(),notes.end(),
            [limit](const auto& note) { return note.startTick()>=limit; }),notes.end());
    for (auto& note : notes)
        if (note.endTick()>limit) resizeMidiGate(note,limit-note.startTick(),limit);
}

void snapGeneratedMidi(bgp::Pattern& notes,int bars,int grid,unsigned roles) {
    const int limit=bars*bgp::ticksPerBar;
    if (limit<=0 || grid<=0 || roles==0) return;
    const int latest=(limit-1)/grid*grid;
    for (auto& note:notes) {
        if (!(roles & bgp::roleBit(note.role))) continue;
        const int duration=note.durationTicks();
        midiGrid::setStart(note,jlimit(0,latest,midiGrid::snap(note.startTick(),grid)));
        resizeMidiGate(note,duration,limit);
        const int beatOffset=note.startTick()%bgp::ticksPerQuarter;
        if (note.startTick()%bgp::ticksPerBar==0) note.velocity=std::max(note.velocity,90);
        else if (beatOffset==0) note.velocity=std::max(note.velocity,81);
        else if (beatOffset!=bgp::ticksPerQuarter/2) note.velocity=std::min(note.velocity,87);
    }
    std::stable_sort(notes.begin(),notes.end(),[](const auto& a,const auto& b) {
        return std::tuple(a.role,a.pitch,a.startTick())<std::tuple(b.role,b.pitch,b.startTick());
    });
    size_t count=0;
    for (auto note:notes) {
        if (count>0 && (roles & bgp::roleBit(note.role))) {
            auto& previous=notes[count-1];
            if (previous.role==note.role && previous.pitch==note.pitch) {
                const int space=note.startTick()-previous.startTick();
                if (space==0) {
                    previous.velocity=std::max(previous.velocity,note.velocity);
                    resizeMidiGate(previous,std::max(previous.durationTicks(),note.durationTicks()),limit);
                    continue;
                }
                if (space<previous.durationTicks()) resizeMidiGate(previous,space,limit);
            }
        }
        notes[count++]=note;
    }
    notes.resize(count);
    std::stable_sort(notes.begin(),notes.end(),[](const auto& a,const auto& b) {
        return a.startTick()<b.startTick();
    });
}

void fitMidiLoop(bgp::Pattern& notes,int sourceBars,int targetBars) {
    const size_t original=notes.size();
    for (int offset=sourceBars;offset<targetBars;offset+=sourceBars) {
        for (size_t index=0;index<original && notes.size()<size_t(maxNotes);++index) {
            auto note=notes[index];
            note.step+=offset*bgp::stepsPerBar;
            notes.push_back(note);
        }
    }
    trimMidiLoop(notes,targetBars);
}

constexpr std::array<const char*,12> barPitchNames{"C","C#","D","Eb","E","F","F#","G","Ab","A","Bb","B"};
int fittedScalePitch(int pitch,int key,int scale,int direction=0) {
    const auto& degrees=bgp::scales[size_t(jlimit(0,int(bgp::scales.size())-1,scale))];
    const auto inScale=[&](int candidate) {
        const int degree=(candidate-key+120)%12;
        return std::find(degrees.begin(),degrees.end(),degree)!=degrees.end();
    };
    for (int distance=direction==0 ? 0 : 1;distance<=12;++distance) {
        for (int sign : {1,-1}) {
            if (direction!=0 && direction!=sign) continue;
            const int candidate=pitch+sign*distance;
            if (isPositiveAndBelow(candidate,128) && inScale(candidate)) return candidate;
        }
    }
    return pitch;
}

bgp::Pattern replaceMidiBars(const bgp::Pattern& current,const bgp::Pattern& replacement,
                            int bars,unsigned roles,const MidiBars& replace) {
    bgp::Pattern merged;
    const int limit=bars*bgp::ticksPerBar;
    const auto append=[&](const bgp::Pattern& source,bool newNotes) {
        for (auto note:source) {
            if (!(roles & bgp::roleBit(note.role))) {
                if (!newNotes) merged.push_back(note);
                continue;
            }
            const int end=std::min(limit,note.endTick());
            for (int start=std::max(0,note.startTick());start<end;) {
                int bar=start/bgp::ticksPerBar;
                const bool useNew=replace[size_t(bar)];
                while (++bar<bars && replace[size_t(bar)]==useNew) {}
                const int next=std::min(end,bar*bgp::ticksPerBar);
                if (newNotes==useNew) {
                    auto part=note;
                    midiGrid::setStart(part,start);
                    resizeMidiGate(part,next-start,limit);
                    if (start!=note.startTick()) part.slideFrom=-1;
                    merged.push_back(part);
                }
                start=next;
            }
        }
    };
    append(current,false);
    append(replacement,true);
    std::stable_sort(merged.begin(),merged.end(),[](const auto& a,const auto& b) { return a.startTick()<b.startTick(); });
    return merged;
}

class Roll final : public Component, private Timer {
public:
    explicit Roll(Studio& p) : studio(p), highest(p.workspace==6 ? 59 : 81) {
        setName("MIDI Piano Roll");
        startTimerHz(24);
    }
    enum Tool { draw, select, erase };
    Tool tool = draw;
    unsigned shownRoles=bgp::midiRoles;
    bool readOnly=false;
    bool editingRiff=false;
private:
    bgp::MidiVisualKeys incomingKeys{};
public:
    std::function<void()> regenerateBars;
    void clearBarSelection() { selectedBar=-1; firstBar=-1; allNotesSelected=false; repaint(); }
    bool hasBarConstraints() const {
        if (selectedBar>=0) return true;
        for (int bar=0;bar<barsForEdit();++bar)
            if (barState(bar)!=0) return true;
        return false;
    }
    std::pair<int,int> harmonyForBar(int bar) const { return {barKey(bar),barScale(bar)}; }
    MidiBars barsToGenerate() const {
        MidiBars result{};
        for (int i=0;i<barsForEdit();++i)
            result[size_t(i)]=!(barState(i)&1) && (selectedBar<0 || inSelectedBars(i));
        return result;
    }
    void applyBarScales(bgp::Pattern& notes) const {
        for (auto& note:notes) {
            const auto bar=note.startTick()/bgp::ticksPerBar;
            if (bar>=0 && bar<barsForEdit() && (barState(bar)>>1)!=0) {
                const int delta=(barKey(bar)-studio.settings.key+18)%12-6;
                note.pitch=fittedScalePitch(jlimit(0,127,note.pitch+delta),barKey(bar),barScale(bar));
                if (note.slideFrom>=0) note.slideFrom=fittedScalePitch(jlimit(0,127,note.slideFrom+delta),barKey(bar),barScale(bar));
            }
        }
    }
    int viewPitch() const { return highest-pitches/2; }
    void showIncomingKeys(const bgp::MidiVisualKeys& keys,int newestAttack) {
        if (isVisible() && newestAttack>=0 && (newestAttack>highest || newestAttack<=highest-pitches) &&
            std::none_of(keys.begin()+highest-pitches+1,keys.begin()+highest+1,[](bool down) { return down; }))
            revealPitch(newestAttack);
        if (incomingKeys==keys) return;
        incomingKeys=keys;
        repaint();
    }
    void revealPitch(int pitch) { setHighest(pitch+pitches/2); }
    std::function<void(int)> onPitchViewChanged;
    bool setSelectedPitch(int pitch) {
        auto& notes=notesForEdit();
        if (readOnly || !isPositiveAndBelow(selected,int(notes.size()))) return false;
        auto& note=notes[size_t(selected)];
        if (note.pitch==pitch) return true;
        if (!editingRiff) beforeEdit();
        note.pitch=jlimit(0,127,pitch);
        publishEdit();
        repaint();
        return true;
    }
    void showRiff(bool enabled) {
        if (editingRiff==enabled) return;
        editingRiff=enabled;
        if (enabled) {
            previousRoles=shownRoles;
            previousRole=editRole;
            previousReadOnly=readOnly;
            shownRoles=bgp::roleBit(bgp::melody);
            editRole=bgp::melody;
            readOnly=false;
        } else {
            shownRoles=previousRoles;
            editRole=previousRole;
            readOnly=previousReadOnly;
        }
        selected=-1;
        if (enabled && !studio.userPhrase(studio.synthRiffBank.load()).notes.empty()) {
            const auto highestNote=std::max_element(notesForEdit().begin(),notesForEdit().end(),
                [](const auto& a,const auto& b) { return a.pitch<b.pitch; })->pitch;
            setHighest(highestNote+4);
        }
        repaint();
    }
    int editRole=bgp::melody;
    int gridTicks=bgp::ticksPerStep;
    bool snapping = true;
    void quantize() {
        if (readOnly || notesForEdit().empty()) return;
        bool changed=false;
        const int end=barsForEdit()*bgp::ticksPerBar;
        for (auto& note:notesForEdit()) {
            if (!(shownRoles & bgp::roleBit(note.role))) continue;
            const int latest=std::max(0,(end-note.durationTicks())/gridTicks*gridTicks);
            const int tick=jlimit(0,latest,midiGrid::snap(note.startTick(),gridTicks));
            if (tick==note.startTick()) continue;
            if (!changed && !editingRiff) beforeEdit();
            changed=true;
            midiGrid::setStart(note,tick);
        }
        if (changed) { publishEdit(); repaint(); }
    }
    void paint(Graphics& g) override {
        g.fillAll(bgp::StudioLook::surfaceFor(*this,Colour(0xff080808),.09f));
        const auto area = grid();
        const float step = float(area.getWidth()) / (barsForEdit() * 16);
        const float row = float(area.getHeight()) / pitches;
        if (area.isEmpty()) return;
        std::array<Colour,bgp::tracks> palette{Colour(0xffad4244),Colour(0xffe3a548),Colour(0xfff3cb86),
            Colour(studio.workspace==6 ? 0xffe98d50 : 0xff6da8ff),Colour(0xff8fb0dd),Colour(0xffdc7cdd),Colour(0xff42dfd7)};
        Colour playhead(0xffff4525);
        if (const auto* theme=dynamic_cast<const bgp::StudioLook*>(&getLookAndFeel()); theme && studio.workspace>=0) {
            const auto accent=theme->accent;
            palette[bgp::melody]=accent.brighter(.42f);
            palette[bgp::chords]=accent.interpolatedWith(Colour(0xffaf93c0),.27f);
            palette[bgp::bass]=accent.darker(.26f);
            playhead=accent.brighter(.3f);
        }
        const char* names[] = {"C","C#","D","D#","E","F","F#","G","G#","A","A#","B"};
        g.setFont(FontOptions(float(std::max(8,area.getY()-5))));
        for (int i = 0; i < pitches; ++i) {
            const int pitch = highest - i;
            const int y = area.getY() + int(i * row);
            const int bottom = area.getY() + int((i+1)*row);
            const int height = bottom-y;
            const bool black = String(names[pitch % 12]).endsWithChar('#');
            const bool down=incomingKeys[size_t(pitch)];
            g.setColour(Colour(black ? 0xff080808 : 0xff222222));
            g.fillRect(area.getX(),y,area.getWidth(),height);
            g.setColour(Colour(0xff303030));
            g.drawHorizontalLine(y,float(area.getX()),float(area.getRight()));
            g.setColour(Colour(0xffead8bb));
            g.fillRect(0,y,area.getX()-1,height);
            if (black) {
                g.setColour(Colour(0xff222222));
                g.fillRect(0,y,area.getX()*2/3,height);
            }
            if (down) {
                g.setColour(playhead.withAlpha(.78f));
                g.fillRect(0,y,area.getX()-1,height);
                g.setColour(playhead.darker(.65f));
                g.fillRect(0,y,area.getX()-1,std::min(2,height));
            }
            if (pitch % 12 == 0) {
                g.setColour(Colour(0xff222222));
                g.setFont(FontOptions(float(std::max(8,std::min(height+1,13)))).withStyle("Bold"));
                g.drawText("C" + String(pitch/12-1),2,y,area.getX()-6,height,Justification::centredRight);
            }
        }
        const int end=barsForEdit()*bgp::ticksPerBar;
        for (int tick=0;tick<end;tick+=gridTicks) {
            const int x=area.getX()+roundToInt(tick*step/bgp::ticksPerStep);
            const bool barLine=tick%bgp::ticksPerBar==0;
            g.setColour(Colour(barLine ? 0xff777777 : tick%bgp::ticksPerQuarter==0 ? 0xff3d3d3d : 0xff242424));
            g.drawVerticalLine(x,float(area.getY()),float(getHeight()));
        }
        for (int bar=0;bar<barsForEdit();++bar) {
            const int x=area.getX()+roundToInt(bar*16*step);
            const int right=area.getX()+roundToInt((bar+1)*16*step);
            const auto header=Rectangle<int>(x+1,0,std::max(1,right-x-2),area.getY());
            const bool locked=(barState(bar)&1)!=0;
            const bool marked=inSelectedBars(bar);
            g.setColour(playhead.withAlpha(marked ? .26f : .12f));
            g.fillRect(header);
            if (marked || locked) {
                g.setColour(playhead.withAlpha(marked ? .10f : .06f));
                g.fillRect(x,area.getY(),right-x,area.getHeight());
            }
            g.setColour(Colours::white);
            const int numberHeight=std::max(11,header.getHeight()/2);
            g.setFont(FontOptions(float(numberHeight-1)).withStyle("Bold"));
            g.drawFittedText(String(bar+1)+(locked ? "  LOCK" : ""),header.withHeight(numberHeight).reduced(2,0),
                             Justification::centred,1);
            g.setFont(FontOptions(float(numberHeight-2)));
            g.drawFittedText(harmonyLabel(bar),header.withTrimmedTop(numberHeight).reduced(2,0),
                             Justification::centred,1);
        }
        g.setColour(Colour(0xff4e4e4e));
        g.drawHorizontalLine(area.getBottom(),0,float(getWidth()));
        g.drawText("VEL",0,area.getBottom(),area.getX(),getHeight()-area.getBottom(),Justification::centred);
        for (size_t i = 0; i < notesForEdit().size(); ++i) {
            const auto n = notesForEdit()[i];
            if (!(shownRoles & bgp::roleBit(n.role))) continue;
            const float x = area.getX()+n.startTick()*step/bgp::ticksPerStep;
            const auto c = palette[size_t(n.role)];
            const int lane = getHeight()-area.getBottom()-3;
            const int velocity = std::max(1,n.velocity*lane/127);
            g.setColour(int(i)==selected ? Colours::white : c);
            g.fillRect(x,float(getHeight()-velocity-2),std::max(1.0f,std::min(7.0f,step-1)),float(velocity));
            if (n.pitch > highest || n.pitch <= highest-pitches) continue;
            Rectangle<float> note(x+1,area.getY()+(highest-n.pitch)*row,
                std::max(1.0f,n.durationTicks()*step/bgp::ticksPerStep-2),std::max(2.0f,row-1));
            g.setGradientFill(ColourGradient(c.brighter(0.35f),0,note.getY(),c.darker(0.4f),0,note.getBottom(),false));
            g.fillRoundedRectangle(note,2.f);
            g.setColour(int(i)==selected || batchSelected(n) ? Colours::white : c.brighter(.95f));
            g.drawRoundedRectangle(note.reduced(.4f),1.7f,.8f);
            if (n.slideFrom>=0 && studio.settings.bass808) {
                const auto from=std::clamp(n.slideFrom,highest-pitches+1,highest);
                const auto sourceY=area.getY()+(highest-from)*row+row*.5f;
                g.setColour(Colour(0xffffd979));
                g.drawLine(note.getX(),sourceY,note.getX()+std::min(note.getWidth(),step*.7f),note.getCentreY(),1.4f);
            }
        }
        const int position = editingRiff ? studio.riffCursorTick.load(std::memory_order_relaxed) : studio.cursorTick.load();
        if (position >= 0 && position<end) {
            const float x = area.getX()+position*step/bgp::ticksPerStep;
            g.setColour(playhead.withAlpha(.24f));
            g.drawLine(x,float(area.getY()),x,float(getHeight()),5);
            g.setColour(playhead);
            g.drawLine(x,float(area.getY()),x,float(getHeight()),1.5f);
        }
    }
    void mouseWheelMove(const MouseEvent&,const MouseWheelDetails& wheel) override {
        if (wheel.deltaY!=0) setHighest(highest+(wheel.deltaY>0 ? 4 : -4));
    }
    std::function<void()> beforeEdit;
    void mouseDown(const MouseEvent& event) override {
        velocityNote=-1;
        dragNote=false;
        const auto areaForClick=grid();
        if (readOnly || event.x<areaForClick.getX() || areaForClick.isEmpty()) return;
        const int bar=jlimit(0,barsForEdit()-1,(event.x-areaForClick.getX())*barsForEdit()/areaForClick.getWidth());
        if (event.mods.isPopupMenu()) { showRollMenu(bar); return; }
        if (event.y<areaForClick.getY()) {
            selectBar(bar,event.mods.isShiftDown());
            return;
        }
        if (event.y>=grid().getBottom()) {
            const auto area=grid();
            const float pixelsPerTick=float(area.getWidth())/(barsForEdit()*bgp::ticksPerBar);
            const int laneHeight=std::max(1,getHeight()-area.getBottom()-3);
            float best=1000.f;
            for (size_t i=0;i<notesForEdit().size();++i) {
                const auto& note=notesForEdit()[i];
                if (!(shownRoles & bgp::roleBit(note.role))) continue;
                const float x=area.getX()+note.startTick()*pixelsPerTick;
                const float dx=std::abs(event.position.x-x);
                if (dx>8.f) continue;
                const float y=getHeight()-2-note.velocity*laneHeight/127.f;
                const float score=dx+std::abs(event.position.y-y)*.12f-(int(i)==selected ? 2.f : 0.f);
                if (score<best) {
                    best=score;
                    velocityNote=int(i);
                }
            }
            if (velocityNote>=0) {
                selected=velocityNote;
                velocityEdited=false;
                repaint();
            }
            return;
        }
        originTick=tickAt(event.position.x);
        originPitch = pitchAt(event.y);
        selected = -1;
        edited = false;
        auto& notes = notesForEdit();
        const auto area=grid();
        const double tick=double(event.position.x-area.getX())*barsForEdit()*bgp::ticksPerBar/area.getWidth();
        auto found = std::find_if(notes.begin(),notes.end(), [&](auto n) {
            return (shownRoles & bgp::roleBit(n.role)) && n.pitch==originPitch
                && tick>=n.startTick() && tick<n.endTick();
        });
        if (event.getNumberOfClicks()>1 || tool == erase) {
            if (found != notes.end()) {
                if (!editingRiff) beforeEdit();
                notes.erase(found);
                publishEdit();
            }
        } else if (found != notes.end()) {
            selected = int(found - notes.begin());
            dragNote=true;
            allNotesSelected=false;
            original = *found;
            const double ticksPerPixel=double(barsForEdit()*bgp::ticksPerBar)/area.getWidth();
            const double edge=std::min(original.durationTicks()*0.45,6.0*ticksPerPixel);
            resizing=event.mods.isShiftDown() || original.endTick()-tick<=edge;
        } else if (tool == draw && shownRoles && notes.size() < maxNotes) {
            int role=editRole;
            if (!(shownRoles & bgp::roleBit(role)))
                for (role=0;role<bgp::tracks && !(shownRoles & bgp::roleBit(role));++role) {}
            if (role>=bgp::tracks) return;
            if (!editingRiff) beforeEdit();
            const int start=snapping ? originTick/gridTicks*gridTicks : originTick;
            bgp::Note note{0,1,originPitch,96,role};
            midiGrid::setStart(note,start);
            resizeMidiGate(note,snapping ? gridTicks : bgp::ticksPerStep,barsForEdit()*bgp::ticksPerBar);
            notes.push_back(note);
            publishEdit();
        }
        repaint();
    }
    void mouseDrag(const MouseEvent& event) override {
        if (velocityNote>=0) { changeVelocity(event.y); return; }
        if (readOnly || !dragNote || selected < 0 || selected >= int(notesForEdit().size())) return;
        const int delta=tickAt(event.position.x)-originTick;
        const int pitchDelta=pitchAt(event.y)-originPitch;
        const int endTick=barsForEdit()*bgp::ticksPerBar;
        auto next=original;
        if (resizing) {
            int end=original.endTick()+delta;
            if (snapping && delta!=0) end=midiGrid::snap(end,gridTicks);
            const int minimum=snapping ? (original.startTick()/gridTicks+1)*gridTicks : original.startTick()+1;
            if (delta!=0) resizeMidiGate(next,std::max(minimum,end)-original.startTick(),endTick);
        } else {
            int start=original.startTick()+delta;
            int latest=endTick-original.durationTicks();
            if (snapping && delta!=0) {
                start=midiGrid::snap(start,gridTicks);
                latest=latest/gridTicks*gridTicks;
            }
            midiGrid::setStart(next,jlimit(0,std::max(0,latest),start));
            next.pitch=jlimit(0,127,original.pitch+pitchDelta);
        }
        auto& note=notesForEdit()[size_t(selected)];
        if (next.startTick()==note.startTick() && next.durationTicks()==note.durationTicks() && next.pitch==note.pitch) return;
        if (!edited && !editingRiff) beforeEdit();
        edited=true;
        note=next;
        publishEdit();
        repaint();
    }
    void mouseUp(const MouseEvent&) override { velocityNote=-1; dragNote=false; }
private:
    bool dragNote=false,allNotesSelected=false;
    int selectedBar=-1,firstBar=-1;
    int barState(int bar) const { return studio.barHarmony[size_t(bar)].load(); }
    int barKey(int bar) const {
        if (studio.workspace==1) return studio.settings.key;
        const int key=(barState(bar)>>1)&15;
        return key>0 && key<=12 ? key-1 : studio.settings.key;
    }
    int barScale(int bar) const {
        if (studio.workspace==1) return studio.settings.scale;
        const int scale=barState(bar)>>5;
        return scale>0 && scale<=int(bgp::scales.size()) ? scale-1 : studio.settings.scale;
    }
    bool inSelectedBars(int bar) const {
        return selectedBar>=0 && bar>=std::min(firstBar,selectedBar) && bar<=std::max(firstBar,selectedBar);
    }
    bool batchSelected(const bgp::Note& note) const {
        return (shownRoles & bgp::roleBit(note.role)) && (allNotesSelected || inSelectedBars(note.startTick()/bgp::ticksPerBar));
    }
    void selectBar(int bar,bool extend) {
        if (!extend || firstBar<0) firstBar=bar;
        selectedBar=bar;
        allNotesSelected=false;
        repaint();
    }
    void transposeSelection(int amount,bool degrees) {
        auto& notes=notesForEdit();
        auto adjusted=notes;
        for (auto& note:adjusted) {
            if (!batchSelected(note)) continue;
            const int bar=jlimit(0,barsForEdit()-1,note.startTick()/bgp::ticksPerBar);
            const auto move=[&](int pitch) {
                return degrees ? fittedScalePitch(pitch,barKey(bar),barScale(bar),amount) : pitch+amount;
            };
            const int pitch=move(note.pitch);
            const int slide=note.slideFrom<0 ? -1 : move(note.slideFrom);
            if (!isPositiveAndBelow(pitch,128) || slide>=128 || (note.slideFrom>=0 && slide<0)) return;
            note.pitch=pitch;
            note.slideFrom=slide;
        }
        if (beforeEdit) beforeEdit();
        notes=std::move(adjusted);
        publishEdit();
        repaint();
    }
    void changeBarHarmony(int bar,int key,int scale) {
        if (beforeEdit) beforeEdit();
        const int oldKey=barKey(bar);
        studio.barHarmony[size_t(bar)].store((barState(bar)&1) | ((key+1)<<1) | ((scale+1)<<5));
        for (auto& note:notesForEdit()) {
            if (note.startTick()/bgp::ticksPerBar!=bar || !(shownRoles & bgp::roleBit(note.role))) continue;
            const auto move=[&](int pitch) {
                return fittedScalePitch(jlimit(0,127,pitch+(key-oldKey+18)%12-6),key,scale);
            };
            note.pitch=move(note.pitch);
            if (note.slideFrom>=0) note.slideFrom=move(note.slideFrom);
        }
        publishEdit();
        repaint();
    }
    String harmonyLabel(int bar) {
        const int start=bar*bgp::ticksPerBar, end=start+bgp::ticksPerBar;
        int onset=end;
        for (const auto& note:notesForEdit())
            if (note.role==bgp::chords && note.endTick()>start && note.startTick()<end)
                onset=std::min(onset,std::max(start,note.startTick()));
        std::array<bool,12> tones{};
        int lowest=128;
        for (const auto& note:notesForEdit()) {
            if (onset==end || note.role!=bgp::chords || note.startTick()>onset || note.endTick()<=onset) continue;
            tones[size_t(note.pitch%12)]=true;
            lowest=std::min(lowest,note.pitch);
        }
        String chord;
        if (lowest<128) {
            for (int offset=0;offset<12;++offset) {
                const int root=(lowest+offset)%12;
                if (!tones[size_t(root)] || !tones[size_t((root+7)%12)]) continue;
                const bool minor=tones[size_t((root+3)%12)] && !tones[size_t((root+4)%12)];
                if (!minor && !tones[size_t((root+4)%12)]) {
                    if (tones[size_t((root+2)%12)]) {
                        chord=String(barPitchNames[size_t(root)])+"sus2";
                        break;
                    }
                    continue;
                }
                chord=String(barPitchNames[size_t(root)])+(minor ? "m" : "");
                if (tones[size_t((root+11)%12)]) chord+="maj7";
                else if (tones[size_t((root+10)%12)]) chord+="7";
                else if (tones[size_t((root+2)%12)]) chord+="add9";
                break;
            }
        }
        const auto scale=String(barPitchNames[size_t(barKey(bar))])+" "+String(bgp::scaleNames[size_t(barScale(bar))]);
        return chord.isNotEmpty() ? chord+" / "+scale : scale;
    }
    void showRollMenu(int bar) {
        PopupMenu menu,keys,scales;
        menu.addItem(1,"Select all notes");
        menu.addItem(2,"Select bar "+String(bar+1));
        menu.addItem(3,"Extend selection to bar "+String(bar+1),firstBar>=0);
        menu.addItem(4,"Clear selection",allNotesSelected || selectedBar>=0);
        menu.addSeparator();
        const bool selectedNotes=allNotesSelected || selectedBar>=0;
        menu.addItem(5,"Move up one octave",selectedNotes);
        menu.addItem(6,"Move down one octave",selectedNotes);
        menu.addItem(7,"Move up one scale degree",selectedNotes);
        menu.addItem(8,"Move down one scale degree",selectedNotes);
        menu.addSeparator();
        menu.addItem(9,(barState(bar)&1) ? "Unlock this bar" : "Lock this bar");
        menu.addItem(10,selectedBar>=0 ? "Generate selected bars" : "Generate this bar",bool(regenerateBars));
        if (studio.workspace!=1) {
            for (int i=0;i<12;++i) keys.addItem(100+i,barPitchNames[size_t(i)],true,i==barKey(bar));
            for (int i=0;i<int(bgp::scaleNames.size());++i)
                scales.addItem(200+i,String(bgp::scaleNames[size_t(i)]),true,i==barScale(bar));
            menu.addSubMenu("Bar key",keys);
            menu.addSubMenu("Bar scale",scales);
        }
        const SafePointer<Roll> safe(this);
        menu.showMenuAsync(PopupMenu::Options{},[safe,bar](int result) {
            if (!safe || !result || safe->readOnly || bar>=safe->barsForEdit()) return;
            if (result>=200) safe->changeBarHarmony(bar,safe->barKey(bar),result-200);
            else if (result>=100) safe->changeBarHarmony(bar,result-100,safe->barScale(bar));
            else if (result==1) { safe->clearBarSelection(); safe->allNotesSelected=true; }
            else if (result==2 || result==3) safe->selectBar(bar,result==3);
            else if (result==4) safe->clearBarSelection();
            else if (result<=8) safe->transposeSelection(result==5 ? 12 : result==6 ? -12 : result==7 ? 1 : -1,result>=7);
            else if (result==9) {
                if (safe->beforeEdit) safe->beforeEdit();
                safe->studio.barHarmony[size_t(bar)].fetch_xor(1);
            } else if (safe->regenerateBars) {
                if (safe->selectedBar<0) safe->selectBar(bar,false);
                safe->regenerateBars();
            }
            safe->repaint();
        });
    }
    int velocityNote=-1;
    bool velocityEdited=false;
    void changeVelocity(int y) {
        auto& notes=notesForEdit();
        if (readOnly || !isPositiveAndBelow(velocityNote,int(notes.size()))) return;
        const int level=jlimit(1,127,roundToInt(127.f*(getHeight()-2-y)/std::max(1,getHeight()-grid().getBottom()-3)));
        auto& note=notes[size_t(velocityNote)];
        if (note.velocity!=level) {
            if (!velocityEdited && !editingRiff && beforeEdit) beforeEdit();
            velocityEdited=true;
            note.velocity=level;
            publishEdit();
        }
        repaint();
    }
    bgp::Pattern& notesForEdit() { return editingRiff ? studio.userPhrase(studio.synthRiffBank.load()).notes : studio.pattern; }
    int barsForEdit() const { return editingRiff ? studio.userPhrase(studio.synthRiffBank.load()).bars : studio.settings.bars; }
    void publishEdit() {
        if (editingRiff) studio.publishCustomRiff(studio.synthRiffBank.load());
        else studio.publish();
    }
    Studio& studio;
    unsigned previousRoles=bgp::midiRoles;
    int previousRole=bgp::melody;
    bool previousReadOnly=false;
    int selected=-1,originTick=0,originPitch=0;
    bgp::Note original{};
    bool edited = false, resizing = false;
    static constexpr int pitches = 37;
    int highest;
    void setHighest(int pitch) {
        const int next=jlimit(pitches-1,127,pitch);
        if (next==highest) return;
        highest=next;
        if (onPitchViewChanged) onPitchViewChanged(viewPitch());
        repaint();
    }
    Rectangle<int> grid() const {
        return getLocalBounds().withTrimmedLeft(std::max(32,getWidth()/12))
            .withTrimmedTop(std::max(27,getHeight()/10)).withTrimmedBottom(std::max(22,getHeight()/8));
    }
    int pitchAt(int y) const {
        return jlimit(0,127,highest-(y-grid().getY())*pitches/std::max(1,grid().getHeight()));
    }
    int tickAt(float x) const {
        const int end=barsForEdit()*bgp::ticksPerBar;
        return jlimit(0,end-1,int((x-grid().getX())*end/std::max(1,grid().getWidth())));
    }
    void timerCallback() override { repaint(); }
};

class DrumGrid final : public Component, private Timer {
public:
    explicit DrumGrid(Studio& owner) : studio(owner) {
        for (size_t lane=0;lane<laneButtons.size();++lane) {
            auto& button=laneButtons[lane];
            button.setButtonText("GEN");
            button.onClick=[this,lane] { if (onGenerate) onGenerate(pitchAt(lane),laneLabel(lane)); };
            addAndMakeVisible(button);
        }
        setLaneBank(0);
        startTimerHz(24);
    }
    void setLaneBank(int bank) {
        laneBank=bank;
        for (size_t lane=0;lane<laneButtons.size();++lane) {
            auto& button=laneButtons[lane];
            const bool visible=laneBank!=2;
            button.setVisible(visible);
            if (visible) {
                const String name=laneLabel(lane);
                button.setName("Generate "+name);
                button.setTooltip("Generate only the "+name+" lane");
            }
        }
        resized();
        repaint();
    }
    void setRackSteps(bool enabled) {
        if (rackSteps==enabled) return;
        rackSteps=enabled;
        repaint();
    }
    void selectPad(int index) { selectedPitch=bgp::Kit::notes[size_t(index)]; repaint(); }
    void setHatVoice(bgp::HatVoice voice) { selectedHat=voice; repaint(); }
    void showIncomingKeys(const bgp::MidiVisualKeys& keys) {
        bgp::MidiVisualKeys mapped{};
        for (size_t pitch=0;pitch<keys.size();++pitch)
            if (keys[pitch]) mapped[bgp::hatRootMidiPitch+pitch%bgp::hatPianoRollNotes]=true;
        if (hatKeys==mapped) return;
        hatKeys=mapped;
        if (laneBank==2) repaint();
    }
private:
    bgp::MidiVisualKeys hatKeys{};
public:
    int bar=0;
    int gridTicks=bgp::ticksPerStep;
    std::function<void()> beforeEdit;
    std::function<void(int,const char*)> onGenerate;

    void resized() override {
        if (laneBank==2) return;
        const auto rowHeight=float(getHeight()-header)/float(laneCount());
        for (size_t lane=0;lane<laneCount();++lane)
            laneButtons[lane].setBounds(getWidth()-side+4,header+roundToInt(float(lane)*rowHeight)+2,
                                        side-8,std::max(1,roundToInt(rowHeight)-4));
    }
    void paint(Graphics& g) override {
        const auto view=timeline();
        if (view.isEmpty()) return;
        const int start=bar*bgp::ticksPerBar;
        const int span=visibleBars()*bgp::ticksPerBar;
        const auto rowHeight=view.getHeight()/float(laneCount());
        const bool hatTimeline=laneBank==2;
        const auto xFor=[&](int tick) { return view.getX()+float(tick-start)*view.getWidth()/float(span); };
        const auto yFor=[&](size_t lane) { return view.getY()+float(lane)*rowHeight; };
        g.setFont(FontOptions(12).withStyle("Bold"));
        g.setColour(Colour(0xffdcb975));
        g.drawText(hatTimeline ? "PITCH" : "LANE",Rectangle<int>(4,0,72,header),Justification::centredLeft);
        if (!hatTimeline) g.drawText("REGEN",Rectangle<int>(getWidth()-side,0,side,header),Justification::centred);
        for (size_t lane=0;lane<laneCount();++lane) {
            const auto y=yFor(lane);
            const bool selected=pitchAt(lane)==selectedPitch;
            const bool even=lane%2==0;
            const auto laneColour=Colour(selected ? 0xff303136 : even ? 0xff1c1d20 : 0xff141518);
            g.setColour(bgp::StudioLook::surfaceFor(*this,laneColour,selected ? .42f : .03f));
            g.fillRect(0.f,y,float(getWidth()),rowHeight-1);
            if (hatTimeline) {
                const int pitch=pitchAt(lane);
                const auto black=MidiMessage::isMidiNoteBlack(pitch);
                const auto& settings=studio.settings;
                const int degree=(pitch-settings.hatKey+12)%12;
                const auto& intervals=bgp::scales[size_t(settings.hatScale)];
                const bool inScale=std::find(intervals.begin(),intervals.end(),degree)!=intervals.end();
                const bool tonic=degree==0;
                const bool down=hatKeys[size_t(pitch)];
                g.setColour(down ? Colour(0xff6fe5ff) : Colour(black ? 0xff252830 : 0xffbfaf94));
                g.fillRect(0.f,y,view.getX()-1.f,rowHeight-1.f);
                g.setColour(Colour(tonic ? 0xff392d24 : inScale ? 0xff202329 : 0xff14161c));
                g.fillRect(view.getX(),y,view.getWidth(),rowHeight);
                g.setColour(Colour(0xff3c3e46));
                g.drawHorizontalLine(roundToInt(y),view.getX(),view.getRight());
                if (pitch%12==0 || tonic) {
                    g.setColour(black ? Colours::white : Colour(0xff201712));
                    g.setFont(FontOptions(std::max(6.f,rowHeight-1.f)).withStyle("Bold"));
                    g.drawText(MidiMessage::getMidiNoteName(pitch,true,true,4),
                               Rectangle<float>(4,y,view.getX()-8,rowHeight),Justification::centredRight);
                }
                continue;
            }
            g.setColour(Colour(0xfff1d9a5));
            g.drawFittedText(laneLabel(lane),Rectangle<float>(4,y,view.getX()-6,rowHeight).getSmallestIntegerContainer(),
                             Justification::centredLeft,1);
        }
        const int gridStep=gridTicks;
        if (rackSteps) {
            const float cellWidth=float(gridStep)*view.getWidth()/float(span);
            for (int tick=start;tick<start+span;tick+=gridStep) {
                const float x=xFor(tick);
                for (size_t lane=0;lane<laneCount();++lane) {
                    auto cell=Rectangle<float>(x+1.f,yFor(lane)+2.f,
                        std::max(1.f,std::min(cellWidth,view.getRight()-x)-2.f),rowHeight-4.f);
                    g.setColour(Colour(0xff2a2520));
                    g.fillRoundedRectangle(cell,2.f);
                    g.setColour(Colour(0xff504030));
                    g.drawRoundedRectangle(cell,2.f,.65f);
                }
                if (cellWidth>=19.f && tick-start!=0) {
                    g.setColour(Colour(0xfff4ce79));
                    g.drawText(String((tick-start)/gridStep+1),Rectangle<float>(x,0,cellWidth,header),
                               Justification::centred);
                }
            }
        }
        for (int tick=start;tick<=start+span;tick+=gridStep) {
            const float x=xFor(tick);
            const bool barLine=tick%bgp::ticksPerBar==0;
            const bool beatLine=tick%bgp::ticksPerQuarter==0;
            g.setColour(Colour(barLine ? 0xff96713c : beatLine ? 0xff614c40
                : hatTimeline && tick%(gridStep*2)==0 ? 0xff363840 : 0xff292b30));
            g.drawVerticalLine(roundToInt(x),view.getY(),view.getBottom());
            if (barLine && tick<start+span) {
                g.setFont(FontOptions(12).withStyle("Bold"));
                g.setColour(Colour(0xfff4ce79));
                g.drawText("BAR "+String(tick/bgp::ticksPerBar+1),Rectangle<float>(x+5,0,69,header),Justification::centredLeft);
            }
        }
        for (const auto& note:studio.pattern) {
            if (note.role!=bgp::drums || note.startTick()<start || note.startTick()>=start+span) continue;
            if (hatTimeline && !bgp::matchesHatVoice(note,selectedHat)) continue;
            const int pitch=hatTimeline ? std::max(bgp::hatRootMidiPitch,note.hatMidiPitch) : note.pitch;
            for (size_t lane=0;lane<laneCount();++lane) {
                if (pitch!=pitchAt(lane)) continue;
                const auto hat=bgp::matchesHatVoice(note.pitch,bgp::HatVoice::alternating);
                const float x=xFor(note.startTick());
                const float w=std::max(2.f,std::min(view.getRight(),xFor(note.endTick()))-x-1);
                if (hatTimeline) {
                    const float h=juce::jlimit(3.f,8.f,rowHeight*(0.55f+note.velocity/600.f));
                    const float y=yFor(lane)+(rowHeight-h)*0.5f;
                    g.setColour(Colour(0xffffc078).withMultipliedAlpha(0.55f+note.velocity/300.f));
                    g.fillRoundedRectangle(x+0.5f,y,w,h,1.f);
                    break;
                }
                if (rackSteps) {
                    const auto cellRight=std::min(view.getRight(),xFor(note.startTick()+gridStep));
                    auto pad=Rectangle<float>(x+1.f,yFor(lane)+2.f,std::max(1.f,cellRight-x-2.f),rowHeight-4.f);
                    g.setGradientFill(ColourGradient(Colour(0xffffd37a),pad.getCentre(),Colour(0xffb75b18),
                                                       pad.getBottomRight(),true));
                    g.fillRoundedRectangle(pad,2.f);
                    break;
                }
                const float h=hat ? juce::jlimit(3.f,rowHeight*0.57f,rowHeight*note.velocity/158.f) : rowHeight*0.67f;
                g.setColour(Colour(hat ? 0xffeec97d : 0xffbf623b).withMultipliedAlpha(0.58f+note.velocity/310.f));
                g.fillRoundedRectangle(Rectangle<float>(x+0.5f,yFor(lane)+(rowHeight-h)/2,w,h),hat ? 1.5f : 3.f);
                break;
            }
        }
        if (hatTimeline) {
            const auto lane=velocityLane();
            g.setColour(Colour(0xff4e4e4e));
            g.drawHorizontalLine(roundToInt(lane.getY()),0.f,float(getWidth()));
            g.drawText("VEL",Rectangle<float>(0,lane.getY(),view.getX(),lane.getHeight()),Justification::centred);
            for (const auto& note:studio.pattern) {
                if (!bgp::matchesHatVoice(note,selectedHat) || note.startTick()<start || note.startTick()>=start+span) continue;
                const auto height=std::max(1.f,(lane.getHeight()-3)*note.velocity/127.f);
                g.setColour(Colour(0xffffc078));
                g.fillRect(xFor(note.startTick()),lane.getBottom()-height-1,3.f,height);
            }
            for (const int beat : {bgp::ticksPerQuarter,bgp::ticksPerQuarter/2}) {
                const int third=beat/3;
                for (int tick=start;tick+beat<=start+span;tick+=beat) {
                    std::array<const bgp::Note*,3> group{};
                    for (const auto& note : studio.pattern) {
                        const auto offset=note.startTick()-tick;
                        if (offset>=0 && offset<third*3 && offset%third==0 &&
                            note.role==bgp::drums && bgp::matchesHatVoice(note,selectedHat))
                            group[size_t(offset/third)]=&note;
                    }
                    if (!group[0] || !group[1] || !group[2]) continue;
                    if (group[0]->hatMidiPitch!=group[1]->hatMidiPitch ||
                        group[1]->hatMidiPitch!=group[2]->hatMidiPitch) continue;
                    const auto pitch=std::clamp(group[0]->hatMidiPitch,bgp::hatRootMidiPitch,
                                                 bgp::hatRootMidiPitch+bgp::hatPianoRollNotes-1);
                    const auto lane=size_t(bgp::hatRootMidiPitch+bgp::hatPianoRollNotes-1-pitch);
                    const auto left=xFor(tick)+2.f, right=xFor(tick+third*2)+7.f;
                    const auto top=std::max(view.getY()+1.f,yFor(lane)-3.f);
                    g.setColour(Colour(0xffe7d3a8));
                    g.drawLine(left,top,right,top,.8f);
                    g.drawLine(left,top,left,top+3.f,.8f);
                    g.drawLine(right,top,right,top+3.f,.8f);
                    g.setFont(FontOptions(9.f).withStyle("Bold"));
                    g.drawText("3",Rectangle<float>((left+right)*.5f-5.f,top-10.f,10.f,10.f),Justification::centred);
                }
            }
        }
        const int position=studio.cursorTick.load();
        if (position>=start && position<start+span) {
            g.setColour(Colour(0xffffc66d));
            g.drawVerticalLine(roundToInt(xFor(position)),view.getY(),view.getBottom());
        }
    }
    void mouseDown(const MouseEvent& event) override {
        hatEditLane=-1;
        hatResizeIndex=-1;
        velocityNote=-1;
        const auto view=timeline();
        if (laneBank==2 && velocityLane().contains(event.position) && bar<studio.settings.bars) {
            const auto lane=velocityLane();
            const int start=bar*bgp::ticksPerBar;
            const int span=visibleBars()*bgp::ticksPerBar;
            float best=1000.f;
            for (size_t i=0;i<studio.pattern.size();++i) {
                const auto& note=studio.pattern[i];
                if (!bgp::matchesHatVoice(note,selectedHat) || note.startTick()<start || note.startTick()>=start+span) continue;
                const auto x=view.getX()+float(note.startTick()-start)*view.getWidth()/span;
                const auto dx=std::abs(event.position.x-x);
                if (dx>8.f) continue;
                const auto y=lane.getBottom()-1-note.velocity*std::max(1.f,lane.getHeight()-3)/127.f;
                const auto score=dx+std::abs(event.position.y-y)*.12f;
                if (score<best) {
                    best=score;
                    velocityNote=int(i);
                }
            }
            velocityEdited=false;
            return;
        }
        if (!view.contains(event.position) || bar>=studio.settings.bars) return;
        const auto lane=std::min(laneCount()-1,size_t((event.y-header)*int(laneCount())/view.getHeight()));
        const int pitch=pitchAt(lane);
        const int start=bar*bgp::ticksPerBar;
        const int span=visibleBars()*bgp::ticksPerBar;
        const auto where=start+(event.position.x-view.getX())*span/view.getWidth();
        if (laneBank==2) {
            hatEditLane=int(lane);
            hatEditErase=event.getNumberOfClicks()>1 || event.mods.isRightButtonDown();
            hatEditCheckpoint=false;
            hatEditTick=hatCell(where,start);
            if (!hatEditErase) {
                const auto& notes=studio.pattern;
                const auto edge=std::find_if(notes.begin(),notes.end(),[&](const auto& note) {
                    return bgp::matchesHatVoice(note,selectedHat)
                        && std::max(bgp::hatRootMidiPitch,note.hatMidiPitch)==pitch
                        && where>=note.startTick() && where<note.endTick()
                        && (event.mods.isShiftDown() || note.endTick()-where<=std::min(note.durationTicks()*0.48f,5.f*span/view.getWidth()));
                });
                if (edge!=notes.end()) {
                    hatResizeIndex=int(edge-notes.begin());
                    hatResizeOrigin=where;
                    hatResizeNote=*edge;
                    return;
                }
            }
            editHatCells(hatEditTick,hatEditTick,where);
            return;
        }
        auto& notes=studio.pattern;
        // Hit-test the existing note's visible range so off-grid rolls can be edited.
        auto existing=std::find_if(notes.begin(),notes.end(),[&](const auto& note) {
            return note.role==bgp::drums && note.pitch==pitch && where>=note.startTick() && where<note.endTick();
        });
        if (existing==notes.end() && notes.size()>=maxNotes) return;
        if (beforeEdit) beforeEdit();
        if (existing!=notes.end()) notes.erase(existing);
        else {
            const int tick=start+int((where-start)/gridTicks)*gridTicks;
            bgp::Note note{0,1,pitch,94,bgp::drums};
            midiGrid::setStart(note,tick);
            resizeMidiGate(note,gridTicks,studio.settings.bars*bgp::ticksPerBar);
            notes.push_back(note);
        }
        studio.publish();
        repaint();
    }
    void mouseDrag(const MouseEvent& event) override {
        if (velocityNote>=0) { changeVelocity(event.y); return; }
        if (laneBank!=2 || hatEditLane<0 || !timeline().contains(event.position)) return;
        const auto view=timeline();
        const int start=bar*bgp::ticksPerBar;
        const float where=start+(event.position.x-view.getX())*visibleBars()*bgp::ticksPerBar/view.getWidth();
        if (hatResizeIndex>=0) {
            auto& notes=studio.pattern;
            if (!isPositiveAndBelow(hatResizeIndex,int(notes.size()))) return;
            const int shift=where==hatResizeOrigin ? 0
                : midiGrid::snap(roundToInt(hatResizeNote.endTick()+where-hatResizeOrigin),gridTicks)-hatResizeNote.endTick();
            if (shift==0 && !hatEditCheckpoint) return;
            if (!hatEditCheckpoint && beforeEdit) beforeEdit();
            hatEditCheckpoint=true;
            auto& note=notes[size_t(hatResizeIndex)];
            note=hatResizeNote;
            const int minimum=(note.startTick()/gridTicks+1)*gridTicks-note.startTick();
            if (shift!=0) resizeMidiGate(note,std::max(minimum,note.durationTicks()+shift),studio.settings.bars*bgp::ticksPerBar);
            studio.publish();
            repaint();
            return;
        }
        const int tick=hatCell(where,start);
        if (tick==hatEditTick) return;
        editHatCells(std::min(hatEditTick,tick),std::max(hatEditTick,tick),where);
        hatEditTick=tick;
    }
    void mouseUp(const MouseEvent&) override { velocityNote=-1; }
private:
    int velocityNote=-1;
    bool velocityEdited=false;
    void changeVelocity(int y) {
        if (!isPositiveAndBelow(velocityNote,int(studio.pattern.size()))) return;
        const auto lane=velocityLane();
        auto& note=studio.pattern[size_t(velocityNote)];
        const int next=jlimit(1,127,roundToInt(127*(lane.getBottom()-1-y)/std::max(1.f,lane.getHeight()-3)));
        if (next==note.velocity) return;
        if (!velocityEdited && beforeEdit) beforeEdit();
        velocityEdited=true;
        note.velocity=next;
        studio.publish();
        repaint();
    }
    Rectangle<float> velocityLane() const {
        const auto view=timeline();
        return {view.getX(),view.getBottom(),view.getWidth(),float(getHeight())-view.getBottom()};
    }
    int hatEditLane=-1,hatEditTick=0,hatResizeIndex=-1;
    float hatResizeOrigin=0.f;
    bgp::Note hatResizeNote{};
    bool hatEditErase=false,hatEditCheckpoint=false;
    int hatSpacing() const { return gridTicks; }
    int hatCell(float where,int start) const { return start+int((where-start)/hatSpacing())*hatSpacing(); }
    void editHatCells(int first,int last,float where) {
        const int pitch=bgp::hatVoicePitch(selectedHat);
        const int midiPitch=pitchAt(size_t(hatEditLane));
        const int spacing=hatSpacing();
        auto& notes=studio.pattern;
        auto checkpointOnce=[&] {
            if (!hatEditCheckpoint && beforeEdit) beforeEdit();
            hatEditCheckpoint=true;
        };
        bool changed=false;
        for (int tick=first;tick<=last;tick+=spacing) {
            auto existing=std::find_if(notes.begin(),notes.end(),[&](const auto& note) {
                if (!bgp::matchesHatVoice(note,selectedHat)
                    || std::max(bgp::hatRootMidiPitch,note.hatMidiPitch)!=midiPitch) return false;
                const bool inCell=note.startTick()>=tick && note.startTick()<tick+spacing;
                return inCell || (first==last && where>=note.startTick() && where<note.endTick());
            });
            if (hatEditErase && existing!=notes.end()) {
                checkpointOnce();
                notes.erase(existing);
                changed=true;
            } else if (!hatEditErase && existing==notes.end() && notes.size()<maxNotes) {
                checkpointOnce();
                bgp::Note note{0,1,pitch,94,bgp::drums,0,0,-1,midiPitch};
                midiGrid::setStart(note,tick);
                resizeMidiGate(note,spacing,studio.settings.bars*bgp::ticksPerBar);
                notes.push_back(note);
                changed=true;
            }
        }
        if (changed) { studio.publish(); repaint(); }
    }
    void timerCallback() override { if (isShowing()) repaint(); }
    static constexpr int header=22,side=55;
    inline static constexpr std::array<const char*,16> laneNames{
        "Kick","Snare","Clap","Closed Hat","Open Hat","Cymbal","Low Tom","Mid Tom",
        "Rim","Shaker","Congas","Bongo","Cowbell","Clave","Woodblock","808"};
    bgp::HatVoice selectedHat=bgp::HatVoice::closed;
    size_t laneCount() const { return laneBank==2 ? bgp::hatPianoRollNotes : laneButtons.size(); }
    int pitchAt(size_t lane) const {
        if (laneBank==2) return bgp::hatRootMidiPitch+bgp::hatPianoRollNotes-1-int(lane);
        const int pitch=bgp::Kit::notes[size_t(laneBank)*8+lane];
        return pitch==50 && studio.workspace==8 ? 47 : pitch;
    }
    const char* laneLabel(size_t lane) const {
        return laneNames[size_t(laneBank)*8+lane];
    }
    bool rackSteps=false;
    int visibleBars() const { return std::max(1,std::min(rackSteps ? 1 : 4,studio.settings.bars-bar)); }
    Rectangle<float> timeline() const {
        const int gutter=jlimit(66,102,getWidth()/8);
        return {float(gutter),float(header),float(getWidth()-gutter-(laneBank==2 ? 4 : side)),float(getHeight()-header-(laneBank==2 ? std::max(18,getHeight()/9) : 0))};
    }
    Studio& studio;
    int laneBank=0, selectedPitch=36;
    std::array<TextButton,8> laneButtons;
};

class PresetWaveform final : public juce::Component {
public:
    explicit PresetWaveform(Studio& owner):studio(owner) {
        setName("Synth source waveform");
        setInterceptsMouseClicks(false,false);
    }
    void paint(juce::Graphics& g) override {
        using namespace juce;
        const auto& settings=studio.settings;
        const auto [sampleFile,userSource]=studio.synthOneShotSnapshot();
        const auto* oneShot=userSource && !settings.synthPatch.enabled && !settings.promptPatch.active() ?
            &userSource->zones.front().sample.mono : nullptr;
        const size_t index=size_t(settings.synthSound);
        const bool recorded=studio.recordedSources[index] && !settings.synthPatch.enabled &&
                            !settings.promptPatch.active() && settings.synthVariation==0;
        auto area=getLocalBounds().toFloat().reduced(1);
        g.setColour(Colour(0xff141416));
        g.fillRoundedRectangle(area,4);
        g.setColour(Colour(0xffe6bc67));
        g.setFont(FontOptions(11.0f));
        g.drawText(oneShot ? "Source waveform / "+sampleFile.getFileName()
                           : recorded ? "Source waveform / Sample"
                           : settings.synthPatch.enabled && settings.synthPatch.resonator.enabled
                               ? "Source waveform / Resonator" : "Source waveform / Synth",
                   area.removeFromTop(18).reduced(5,0),Justification::centredLeft);
        area=area.reduced(5,3);
        g.setColour(Colour(0xff5e4534));
        g.drawHorizontalLine(roundToInt(area.getCentreY()),area.getX(),area.getRight());
        g.setColour(Colour(0xffe6bc67));
        std::array<std::pair<float,float>,Studio::waveformBins> values{};
        float peak=.10f;
        for (int bin=0;bin<Studio::waveformBins;++bin) {
            float low=0,high=0;
            if (oneShot && !oneShot->empty()) {
                const auto first=oneShot->size()*size_t(bin)/Studio::waveformBins;
                const auto last=std::max(first+1,oneShot->size()*size_t(bin+1)/Studio::waveformBins);
                const auto [lo,hi]=std::minmax_element(oneShot->begin()+first,oneShot->begin()+last);
                low=*lo;
                high=*hi;
            } else if (recorded) {
                std::tie(low,high)=studio.recordedWaveforms[index][size_t(bin)];
            } else {
                for (int j=0;j<4;++j) {
                    const double age=.03+(bin*4+j)/12000.0;
                    const auto sample=float(bgp::renderVoice(settings,bgp::synth,60,age,0,.85,48000));
                    low=std::min(low,sample);
                    high=std::max(high,sample);
                }
            }
            peak=std::max({peak,-low,high});
            values[size_t(bin)]={low,high};
        }
        const float centre=area.getCentreY();
        const float scale=area.getHeight()*.46f/peak;
        for (size_t bin=0;bin<values.size();++bin) {
            const auto [low,high]=values[bin];
            const float x=area.getX()+area.getWidth()*float(bin)/values.size();
            g.drawLine(x,centre-high*scale,x,centre-low*scale+1.f);
        }
    }
private:
    Studio& studio;
};

class Editor final : public AudioProcessorEditor, public FileDragAndDropTarget, public DragAndDropContainer, private ListBoxModel, private MidiKeyboardStateListener, private Timer {
public:
    void syncMidiDisplayForTest() { updateMidiKeyDisplay(); }
    explicit Editor(Studio& p) : AudioProcessorEditor(p), studio(p), roll(p), drumGrid(p), chops(p.library) {
        switch (studio.workspace) {
            case -1: look.setAccent(Colour(0xffce262e)); break;
            case 1: look.setAccent(Colour(0xff9874dc)); break;
            case 2: look.setAccent(Colour(0xff36b6d3)); break;
            case Studio::melodyWorkspace: look.setAccent(Colour(0xff79adff)); break;
            case 6: look.setAccent(Colour(0xffe53359)); break;
            case 8: look.setAccent(Colour(0xffffaa24)); break;
            case 11: look.setAccent(Colour(0xff27bf9b)); break;
            case 17: look.setAccent(Colour(0xffff7828)); break;
            case 19: look.setAccent(Colour(0xff78eb27)); break;
            default: look.setAccent(look.accent); break;
        }
        defaultPluginAccent=look.accent;
        setLookAndFeel(&look);
        if (studio.workspace!=17) {
            addAndMakeVisible(pluginColors);
            pluginColors.changed=[this](Colour) {
                refreshPluginAccent();
                sendLookAndFeelChange();
                resized();
                repaint();
            };
            refreshPluginAccent();
        }
        setupRollPitchControls();
        addChildComponent(chops);
        addChildComponent(drumOutput);
        for (auto* menu : {&drumOutput,&chops.output}) {
            menu->setName(menu==&drumOutput ? "Drum pad output" : "Chop pad output");
            menu->addItem("Out: Main",1);
            for (int i=1;i<=Studio::padOutputs;++i) menu->addItem("Pad Out "+String(i),i+1);
        }
        chops.selectedPadChanged=[this] { syncPadOutput(); };
        chops.output.onChange=[this] { setPadOutput(true); };
        drumOutput.onChange=[this] { setPadOutput(false); };
        syncPadOutput();
        addChildComponent(granularView);
        granularView.play = [this](const bgp::GranularStack& patch) {
            studio.publishGranular(patch,true);
            hostSync.setToggleState(false,dontSendNotification);
            generate.hit();
            status.setText("Playing granular texture",dontSendNotification);
        };
        granularView.stop = [this] { stopPlayback(); };
        granularView.prepareKeys = [this](const bgp::GranularStack& patch) { studio.publishGranular(patch,false); };
        granularView.key = [this](int note,int velocity) {
            studio.granularUiKeys[size_t(note)].store(velocity);
        };
        addChildComponent(synthDesigner);
        if (studio.workspace==17) {
            addAndMakeVisible(forgeLayerPage);
            addChildComponent(forgeLayers);
            forgeLayerPage.onClick=[this] {
                if (activeTab!=17 || showsStarterPage()) synthDesignPage.onClick();
                forgeLayerPage.setToggleState(!forgeLayerPage.getToggleState(),dontSendNotification);
                if (forgeLayerPage.getToggleState()) {
                    synthFxToggle.setToggleState(false,dontSendNotification);
                    setWorkspace(5);
                    showForgeLayers();
                } else setWorkspace(5);
            };
            forgeLayers.beforeEdit=[this] { checkpoint(); };
            forgeLayers.changed=[this](int index,const bgp::ForgeLayer& layer) {
                publishForgeLayer(index,layer);
            };
            forgeLayers.browse=[this](int index) { chooseForgeLayerFile(index,false); };
            forgeLayers.exportTable=[this](int index) { chooseForgeLayerFile(index,true); };
            forgeLayers.dropped=[this](int index,const File& file) { loadForgeLayerFile(index,file); };
        }

        addChildComponent(soundDescription);
        addChildComponent(synthDesignPage);
        if (studio.workspace==17) {

            granularView.usePreset=[this] { setGranularPresetSource(); };
            granularView.useFactoryPresets();
        }
        addChildComponent(synthPromptPage);
        synthDesignPage.onClick=[this] {
            forgeLayerPage.setToggleState(false,dontSendNotification);
            if (studio.workspace==17 && showsStarterPage()) {
                const int bank=studio.synthRiffBank.exchange(0);
                if (bank>=Studio::customRiffBank) studio.rememberedForgeStarter.store(bank);
                studio.previewRiffRoot.store(-1);
                synthRiffMode.setSelectedId(1,dontSendNotification);
            }
            synthRollToggle.setToggleState(false,dontSendNotification);
            synthFxToggle.setToggleState(false,dontSendNotification);
            roll.showRiff(false);
            selectTab(17);
        };
        synthPromptPage.onClick=[this] { selectTab(soundPromptTab); };
        addChildComponent(promptResult);
        addChildComponent(aiSound);
        aiSound.setTooltip("Use OpenAI to design an editable patch from any description.");
        aiSound.setButtonText("Generate Sound");
        aiSound.onClick=[this] { buildPromptSound(); };
        addChildComponent(promptVariationButton);
        promptVariationButton.onClick=[this] { varyPromptCategory(); };
        soundDescription.setName("Sound description");
        soundDescription.setTextToShowWhenEmpty("Try: trap flute sound with bells",Colour(0xffada6a0));
        soundDescription.onReturnKey=[this] { buildPromptSound(); };
        promptResult.setColour(Label::textColourId,Colour(0xfff4d697));
        promptResult.setText("Describe a sound, then press Generate Sound.",dontSendNotification);
        addChildComponent(starterLength);
        starterLength.setName("Starter length");
        starterLength.addItem("4 Bars",4);
        starterLength.addItem("8 Bars",8);
        starterLength.onChange=[this] { editStarterLength(starterLength.getSelectedId()); };
        addChildComponent(starterTranspose);
        starterTranspose.setName("Starter transpose");
        starterTranspose.setTextWhenNothingSelected("Transpose");
        for (int shift=-12;shift<=12;++shift) {
            if (shift!=0) starterTranspose.addItem((shift>0 ? "+" : "")+String(shift)+" st",shift+13);
        }
        starterTranspose.onChange=[this] {
            const int selected=starterTranspose.getSelectedId();
            starterTranspose.setSelectedId(0,dontSendNotification);
            if (selected!=0) transposeStarter(selected-13);
        };
        addChildComponent(synthRollToggle);
        synthRollToggle.setClickingTogglesState(studio.workspace!=17);
        addChildComponent(synthFxToggle);
        addChildComponent(synthRackView);
        if (personalLibraryCategory()) {
            addAndMakeVisible(personalLibraryButton);
            personalLibraryButton.onClick=[this] { openPersonalLibrary(); };
        }
        if (studio.workspace==17) {
            addChildComponent(forgeGrain);
            addChildComponent(forgeAllFx);
            forgeAllFx.onClick=[this] {
                auto& rack=studio.settings.synthRack;
                const bool enable=!forgeAllFx.getToggleState();
                for (size_t i=0;i<forgeFx.size();++i) setForgeEffect(rack,i,enable);
                studio.publish(false);
                syncSynthRack(rack);
            };
            for (size_t i=0;i<forgeFx.size();++i) {
                auto& button=forgeFx[i];
                button.setButtonText(i<bgp::SynthRackSettings::size ? bgp::SynthRackSettings::names[i] : "Atmosphere");
                addChildComponent(button);
                button.onClick=[this,i] {
                    auto& rack=studio.settings.synthRack;
                    setForgeEffect(rack,i,!forgeFx[i].getToggleState());
                    studio.publish(false);
                    syncSynthRack(rack);
                };
            }
            forgeGrain.onEdit=[this](int grain,int mix) {
                auto& rack=studio.settings.synthRack;
                rack.amount[bgp::SynthRackSettings::granular]=grain;
                rack.wet[bgp::SynthRackSettings::granular]=mix;
                syncSynthRack(rack);
                studio.publish(false);
            };
            syncSynthRack(studio.settings.synthRack);
        }
        addChildComponent(synthKeyboard);
        synthKeys.addListener(this);
        synthKeyboard.setAvailableRange(36,84);
        synthKeyboard.setLowestVisibleKey(48);
        synthKeyboard.setWantsKeyboardFocus(true);
        if (studio.workspace==17) {
            for (auto* control:std::initializer_list<Component*>{&synthOctaveDown,&synthOctaveUp,&synthKeyRange})
                addChildComponent(control);
            synthOctaveDown.setName("Keyboard octave down");
            synthOctaveUp.setName("Keyboard octave up");
            synthKeyRange.setJustificationType(Justification::centred);
            synthKeyboard.setName("Forge piano keyboard");
            synthKeyboard.setScrollButtonsVisible(false);
            synthOctaveDown.onClick=[this] { setSynthKeyboardRange(synthKeyboardLow-12); };
            synthOctaveUp.onClick=[this] { setSynthKeyboardRange(synthKeyboardLow+12); };
            setSynthKeyboardRange(synthKeyboardLow);
        }
        synthRollToggle.onClick = [this] {
            if (studio.workspace==17) {
                if (showsStarterPage()) return;
                if (activeTab!=17) selectTab(17);
                if (studio.rememberedForgeStarter.load()==Studio::customRiffBank && !studio.userRiff.notes.empty())
                    openRiffRoll(Studio::customRiffBank);
                else if (studio.songStarter.notes.empty()) loadBuiltInStarter(0);
                else openRiffRoll(Studio::songStarterBank);
                return;
            }
            roll.showRiff(false);
            synthFxToggle.setToggleState(false,dontSendNotification);
            setWorkspace(5);
        };
        synthFxToggle.onClick = [this] {
            forgeLayerPage.setToggleState(false,dontSendNotification);
            synthRollToggle.setToggleState(false,dontSendNotification);
            setWorkspace(5);
        };
        synthRackView.onEdit=[this](const bgp::SynthRackSettings& rack) {
            studio.settings.synthRack=rack;
            syncSynthRack(rack);
            studio.publish(false);
        };
        if (studio.workspace==17) {
            synthDesigner.useFullPanel();
            synthRollToggle.setButtonText("Beat Starters");
            synthDesignPage.setButtonText("Synth");
            synthKeyboard.setColour(MidiKeyboardComponent::whiteNoteColourId,Colour(0xffe6d5ad));
            synthKeyboard.setColour(MidiKeyboardComponent::blackNoteColourId,Colour(0xff1a1614));
        }
        synthDesigner.onEdit = [this](const bgp::SynthPatch& patch) {
            if (patch.enabled && patch.resonator.enabled) selectedFactory=-1;
            studio.settings.synthPatch = patch;
            if (patch.resonator.enabled) studio.settings.synthPatch.category={};
            if (patch.enabled) studio.settings.promptPatch={};
            studio.publish(false);
        };
        chops.publish = [this](const bgp::ChopBank& bank) {
            studio.publishChops(bank,chops.loadedFile());
            if (activeTab == 19) {
                generate.setEnabled(chops.hasSample());
                variation.setEnabled(chops.canVaryChops());
            }
        };
        chops.trigger = [this](int pad) { studio.chopTrigger.store(pad); };
        chops.auditionFlip=[this](bgp::Sample sample) { studio.previewLoopFlip(std::move(sample)); };
        if (studio.workspace==19) {
            chops.useHeaderTabs();
            addAndMakeVisible(loopFlipTab);
            addAndMakeVisible(beatHeadTab);
            beatHeadTab.onClick=[this] { chops.showBeatHeadPage(); };
            loopFlipTab.onClick=[this] { chops.showFlipPage(true); };
        }
        chops.pageChanged=[this] { syncChopPage(); };

        addChildComponent(arrangementMode);
        arrangementMode.setClickingTogglesState(true);
        arrangementMode.setToggleState(true,dontSendNotification);
        arrangementMode.setTooltip("Switch between the track arrangement with mixer and the editable piano roll.");
        arrangementMode.onClick=[this] { setWorkspace(workspace); };
        genreBrowser.setModel(this);
        genreBrowser.setName("Genre browser");
        addAndMakeVisible(genreBrowser);
        for (auto* component : std::initializer_list<Component*>{&roll,&generate,&play,&stop,&loop,&hostSync,&key,
             &scale,&bars,&tempo,&mode,&genre,&undo,&redo,&save,&load,&midi,&wave,&status,&master}) addAndMakeVisible(component);
        for (auto* component : std::initializer_list<Component*>{&libraryTitle,&installLibrary,&downloadLibrary,&location,&rescan,&verify,&factoryKit,&loadKit,&clearKit,&samplePad,&importSample,&preview,&libraryStatus})
            addChildComponent(component);
        for (auto* component : std::initializer_list<Component*>{&sound,&octaveMenu,&soundLock,&search,
                 &browserLibrary,&variation,&regenerate,&playTop,&stopTop,&loopTop,&draw,&select,&erase,
                 &quantize,&snap,&grid,&sampleDrop,&sampleTempo,&sampleTarget,&sampleGenerate})
            addAndMakeVisible(component);
        for (auto* control : {&chordMode,&chordType,&strumDirection}) addAndMakeVisible(*control);
        addChildComponent(playAll);
        playAll.setColour(TextButton::buttonColourId,Colour(0xff98140f));
        const int sectionTabs[]{11,9,10,17};
        for (size_t i=0;i<beatSections.size();++i) {
            addChildComponent(beatSections[i]);
            beatSections[i].onClick=[this,tab=sectionTabs[i]] { selectTab(tab); };
        }
        for (auto* component : std::initializer_list<Component*>{&synthPatch,&synthRegen,&effectEnable,&effectDrive,&effectTone,
             &drumEffectEnable,&drumEffectDrive,&drumEffectTone,&auditionDrums})
            addChildComponent(component);
        for (int category=0;category<int(bgp::synthCategoryNames.size());++category) {
            synthPatch.addSectionHeading(bgp::synthCategoryNames[size_t(category)]);
            for (int preset=0;preset<int(bgp::synthPresetNames.size());++preset)
                if (bgp::synthPresetCategory(preset)==category)
                    synthPatch.addItem(bgp::synthPresetNames[size_t(preset)],preset+1);
        }
        addChildComponent(genreSynthPreset);
        addChildComponent(synthDesignGenre);
        addChildComponent(synthDesignType);
        synthDesignGenre.setName("Sound generation genre");
        synthDesignType.setName("Sound type");
        for (auto* name:bgp::genreNames)
            synthDesignGenre.addItem(name,synthDesignGenre.getNumItems()+1);
        for (auto* name:bgp::SynthPatch::soundTypeNames)
            synthDesignType.addItem(name,synthDesignType.getNumItems()+1);
        synthDesignGenre.setSelectedId(1,dontSendNotification);
        if (studio.workspace==17) {
            synthDesignType.addSectionHeading("Procedural DSP Categories");
            for (int i=0;i<int(bgp::CategorySynth::count);++i)
                synthDesignType.addItem(bgp::CategorySynth::names[size_t(i)],dspCategoryBase+i);
            synthDesignType.onChange=[this] { updateCategoryGenerateLabel(); };
        }
        synthDesignType.setSelectedId(bgp::SynthPatch::keysSound+1,dontSendNotification);
        if (studio.workspace==17) {
            setupForgeSkins();
            addChildComponent(smartPresets);
            addChildComponent(smartCategory);
            addChildComponent(smartSource);
            smartCategory.setName("Smart preset category");
            for (auto* label:bgp::SmartPreset::categories)
                smartCategory.addItem(label,smartCategory.getNumItems()+1);
            smartCategory.setSelectedId(bgp::SmartPreset::keys+1,dontSendNotification);
            smartSource.setName("Smart preset source");
            smartSource.addItemList({"Synth","Recorded","Resonator","Synth + Granular FX"},1);
            smartSource.setSelectedId(1,dontSendNotification);
            const bgp::SmartPreset defaults;
            for (size_t i=0;i<smartDials.size();++i) {
                auto& dial=smartDials[i];
                dial.setName(bgp::SmartPreset::labels[i]);
                dial.setSliderStyle(Slider::RotaryHorizontalVerticalDrag);
                dial.setTextBoxStyle(Slider::TextBoxBelow,false,48,16);
                dial.setRange(0,100,1);
                dial.setValue(defaults.values[i],dontSendNotification);
                dial.setDoubleClickReturnValue(true,defaults.values[i]);
                smartLabels[i].setText(bgp::SmartPreset::labels[i],dontSendNotification);
                smartLabels[i].setJustificationType(Justification::centred);
                addChildComponent(dial);
                addChildComponent(smartLabels[i]);
            }
            smartPresets.onClick=[this] { showSmartPresets(); resized(); };
        }
        genreSynthPreset.onClick=[this] { changeSynth(bgp::genreSynthPreset(genre.getSelectedId()-1)); };
        synthPatch.setName("Synth preset");
        synthPatch.onChange=[this] { changeSynth(synthPatch.getSelectedId()-1); };
        synthRegen.onClick=[this] { regenerateSynth(); };
        for (auto* control : {&effectDrive,&effectTone,&drumEffectDrive,&drumEffectTone}) {
            control->setRange(0,100,1);
            control->setTextValueSuffix("%");
            control->setSliderStyle(Slider::RotaryHorizontalVerticalDrag);
            control->setTextBoxStyle(Slider::TextBoxBelow,false,64,20);
        }
        effectDrive.setName("Synth drive");
        effectTone.setName("Synth tone");
        auto updateEffects=[this] {
            studio.settings.effects=effectEnable.getToggleState();
            studio.settings.drive=int(effectDrive.getValue());
            studio.settings.tone=int(effectTone.getValue());
            studio.publish(false);
        };
        effectEnable.onClick=updateEffects;
        effectDrive.onValueChange=updateEffects;
        effectTone.onValueChange=updateEffects;
        drumEffectDrive.setName("Drum drive");
        drumEffectTone.setName("Drum tone");
        auto updateDrumEffects=[this] {
            studio.settings.drumEffects=drumEffectEnable.getToggleState();
            studio.settings.drumDrive=int(drumEffectDrive.getValue());
            studio.settings.drumTone=int(drumEffectTone.getValue());
            studio.publish(false);
        };
        drumEffectEnable.onClick=updateDrumEffects;
        drumEffectDrive.onValueChange=updateDrumEffects;
        drumEffectTone.onValueChange=updateDrumEffects;
        auditionDrums.onClick=[this] { startPlayback(bgp::roleBit(bgp::drums)); };
        strumDirection.setName("Strum direction");
        strumDirection.addItemList({"Strum Off","Strum Low to High","Strum High to Low"},1);
        strumDirection.onChange=[this] {
            checkpoint();
            studio.settings.strumDirection=strumDirection.getSelectedId()-1;
            strumTime.setEnabled(studio.workspace==1 || studio.settings.strumDirection!=0);
            studio.publish(studio.workspace==1);
        };
        addAndMakeVisible(strumTime);
        strumTime.setName(studio.workspace==1 ? "Strum / Humanize" : "Strum spacing");
        strumTime.setRange(studio.workspace==1 ? 0 : 4,studio.workspace==1 ? 40 : 45,1);
        if (studio.workspace==1)
            strumTime.setTooltip("Strum from bottom to top across 0–40 ms with subtle velocity variation.");
        strumTime.setSliderStyle(Slider::LinearHorizontal);
        strumTime.setTextBoxStyle(Slider::TextBoxRight,false,62,24);
        strumTime.setTextValueSuffix(" ms");
        strumTime.onValueChange=[this] {
            studio.settings.strumMs=int(strumTime.getValue());
            studio.publish(studio.workspace==1);
        };
        addChildComponent(polyRandom);
        polyRandom.setName("Poly Randomizer");
        polyRandom.setTooltip("Independent timbre, level and fine tuning for each newly played synth note.");
        polyRandom.setRange(0,100,1);
        polyRandom.setTextValueSuffix("%");
        polyRandom.setSliderStyle(Slider::LinearHorizontal);
        polyRandom.setTextBoxStyle(Slider::TextBoxRight,false,52,24);
        polyRandom.onValueChange=[this] {
            studio.settings.polyRandom=int(polyRandom.getValue());
            studio.publish(false);
        };
        addChildComponent(polyRandomLabel);
        polyRandomLabel.setText("Poly Randomizer",dontSendNotification);
        addChildComponent(portamento);
        portamento.setClickingTogglesState(true);
        portamento.setTooltip("Enable glide and pitch motion. Set the glide time beside the voice modes.");
        for (size_t mode=0;mode<synthVoiceModes.size();++mode) {
            auto& button=synthVoiceModes[mode];
            addChildComponent(button);
            button.setClickingTogglesState(true);
            button.setRadioGroupId(2317,dontSendNotification);
            button.onClick=[this,mode] {
                if (studio.settings.synthVoiceMode==int(mode)) return;
                checkpoint();
                studio.settings.synthVoiceMode=int(mode);
                studio.publish(false);
            };
        }
        synthVoiceModes[0].setTooltip("Polyphonic playing. Sound multiple notes at once.");
        synthVoiceModes[1].setTooltip("One voice, with a fresh envelope for every note.");
        synthVoiceModes[2].setTooltip("One voice. Overlapping notes change pitch without restarting the amp envelope.");
        portamento.onClick=[this] {
            checkpoint();
            studio.settings.pitchMotion.enabled=portamento.getToggleState();
            studio.publish(false);
        };
        for (size_t i=0;i<pitchControls.size();++i) {
            auto& slider=pitchControls[i];
            const auto& spec=pitchSpecs[i];
            addChildComponent(slider);
            addChildComponent(pitchLabels[i]);
            pitchLabels[i].setText(spec.name,dontSendNotification);
            pitchLabels[i].setJustificationType(Justification::centred);
            slider.setName(spec.name);
            slider.setRange(spec.min,spec.max,1);
            const char* units[]{" ms"," Hz"," ms","%"," ms"," ct"," st"};
            slider.setTextValueSuffix(units[i]);
            slider.setSliderStyle(Slider::LinearHorizontal);
            slider.setTextBoxStyle(Slider::TextBoxRight,false,52,22);
            slider.onValueChange=[this,i] {
                studio.settings.pitchMotion.*(pitchSpecs[i].field)=int(pitchControls[i].getValue());
                studio.publish(false);
            };
        }
        if (studio.workspace==17)
            for (auto* slider : {&pitchControls[0],&strumTime,&polyRandom}) {
                slider->setSliderStyle(Slider::RotaryHorizontalVerticalDrag);
                slider->setTextBoxStyle(Slider::TextBoxBelow,false,64,16);
            }
        for (auto* button : {&midiFullChords,&midiRhythmChords,&midiLead,&midiPluck}) {
            addChildComponent(*button);
            button->setClickingTogglesState(true);
            const bool chordButton=button==&midiFullChords || button==&midiRhythmChords;
            button->setRadioGroupId(chordButton ? 2319 : 2320,dontSendNotification);
            button->onClick=[this,button,chordButton] {
                if (chordButton) studio.settings.rhythmicChords=button==&midiRhythmChords;
                else studio.settings.pluckMelody=button==&midiPluck;
                studio.publish(false);
            };
        }
        midiFullChords.setTooltip("Generate sustained chord voicings.");
        midiRhythmChords.setTooltip("Generate syncopated chord hits and rests.");
        midiLead.setTooltip("Generate lead phrases with longer notes.");
        midiPluck.setTooltip("Generate shorter, syncopated pluck phrases.");
        addChildComponent(chordPerformance);
        chordPerformance.setName("Chord performance");
        chordPerformance.addItemList({"Sustain / Original","Syncopated Stabs","Strum","Arpeggio",
            "8th-Note Stabs","House Offbeats","Tresillo Stabs","Genre Rhythm"},1);
        addChildComponent(chordBassRoot);
        chordBassRoot.setTooltip("Double the chord root in the MIDI 36–48 bass register on the next generation.");
        chordBassRoot.onClick=[this] {
            checkpoint();
            studio.settings.chordBassRoot=chordBassRoot.getToggleState();
            studio.publish(false);
        };
        chordPerformance.setTooltip("Change playback and MIDI export while keeping the editable progression and Live Link harmony.");
        chordPerformance.onChange=[this] {
            checkpoint();
            studio.settings.chordPerformance=chordPerformance.getSelectedId()-1;
            studio.publish();
            status.setText("Chord playback: "+chordPerformance.getText(),dontSendNotification);
        };
        addChildComponent(recordChords);
        recordChords.setTooltip("Capture notes played on your MIDI keyboard or pads into the piano roll.");
        recordChords.onClick=[this] { toggleChordRecording(); };
        chordMode.addItemList({"Basic","Advanced"},1);
        chordType.addItemList({"Short","Long","Sustained"},1);
        chordMode.onChange = [this] { parameters[0].setValue(chordMode.getSelectedId()==2 ? 75 : 45); };
        chordType.onChange = [this] {
            constexpr int lengths[]{35,75,100};
            parameters[7].setValue(lengths[jlimit(0,2,chordType.getSelectedId()-1)]);
        };
        for (int i = 0; i < int(nav.size()); ++i) {
            auto& tab = nav[size_t(i)];
            tab.setButtonText(navNames[size_t(i)]);
            addAndMakeVisible(tab);
            tab.onClick = [this,i] {
                if (i==19 && studio.workspace==19) chops.showFlipPage(false);
                else selectTab(i);
            };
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
        addChildComponent(synthCategory);
        addChildComponent(auditionPreset);
        addChildComponent(installSynthBank);
        addChildComponent(synthRiffMode);
        addChildComponent(presetWaveform);
        addChildComponent(chordScaleMenu);
        addChildComponent(chordPlayMenu);
        addChildComponent(learnChord);
        addChildComponent(resetChord);
        chordScaleMenu.addItem("Chords Off",1);
        chordScaleMenu.addItem("C Major",2);
        chordScaleMenu.addItem("C Minor",3);
        chordScaleMenu.setTooltip("Play one key to trigger a chord. Notes snap down to the selected C scale.");
        chordScaleMenu.onChange=[this] {
            studio.chordScale.store(chordScaleMenu.getSelectedId()-1);
            studio.chordLearning.store(false);
            updateChordControls();
        };
        chordPlayMenu.addItem("Block",1);
        chordPlayMenu.addItem("Strum",2);
        chordPlayMenu.addItem("Arp",3);
        chordPlayMenu.setTooltip("Play the chord together, strum it upward, or repeat its notes in tempo.");
        chordPlayMenu.onChange=[this] { studio.chordPlay.store(chordPlayMenu.getSelectedId()-1); };
        learnChord.setTooltip("Press Learn, play up to eight notes, then press Lock. Play C to hear your voicing in the selected scale.");
        learnChord.onClick=[this] {
            if (studio.chordLearning.exchange(false)) {
                const auto captured=studio.chordCapture.load();
                if (captured) studio.chordVoicing.store(captured);
            } else {
                studio.chordCapture.store(0);
                studio.chordLearning.store(true);
            }
            updateChordControls();
        };
        resetChord.setButtonText("Triad");
        resetChord.setTooltip("Clear the learned voicing and use the scale's triad.");
        resetChord.onClick=[this] {
            studio.chordLearning.store(false);
            studio.chordVoicing.store(0);
            updateChordControls();
        };
        addChildComponent(editRiff);
        addChildComponent(importRiff);
        addChildComponent(riffTakeMenu);
        addChildComponent(loadMelody);
        addChildComponent(loadSongStarter);
        loadMelody.onClick=[this] { loadFactoryMelody(); };
        loadSongStarter.onClick=[this] { loadBuiltInStarter(nextStarter++%int(bgp::songStarterClips.size())); };
        riffTakeMenu.onChange=[this] {
            if (studio.synthRiffBank.load()!=Studio::songStarterBank) return;
            const int id=riffTakeMenu.getSelectedId();
            if (id==starterLocateLibrary) {
                riffTakeMenu.setSelectedId(0,dontSendNotification);
                locateStarterLibrary();
                return;
            }
            const int category=id-starterFirstCategory;
            if (isPositiveAndBelow(category,int(starterCategories.size()))) {
                riffTakeMenu.setSelectedId(0,dontSendNotification);
                chooseSynthRiff(starterLibraryFolder.getChildFile(starterCategories[size_t(category)]));
                return;
            }
            const int index=id-1;
            if (!isPositiveAndBelow(index,int(bgp::songStarterClips.size()))) return;
            loadBuiltInStarter(index);
        };
        editRiff.onClick=[this] { editSelectedRiff(); };
        importRiff.onClick=[this] { chooseSynthRiff(); };
        synthRiffMode.setName("One-key riff bank");
        synthRiffMode.addItem("Riffs Off",1);
        for (int i=0;i<bgp::originalGenreCount;++i)
            synthRiffMode.addItem(bgp::genreNames[i],int(i)+2);
        synthRiffMode.addItem("My MIDI Riff",Studio::customRiffBank+1);
        synthRiffMode.addItem("Beat Starters",Studio::songStarterBank+1);
        synthRiffMode.setSelectedId(studio.synthRiffBank.load()+1,dontSendNotification);
        synthRiffMode.setTooltip("Choose a genre and hold one note to play a transposed riff. Retrigger to cycle 15 riffs.");
        synthRiffMode.onChange=[this] {
            const int bank=std::max(0,synthRiffMode.getSelectedId()-1);
            if (bank==Studio::customRiffBank && studio.userRiff.notes.empty()) {
                synthRiffMode.setSelectedId(studio.synthRiffBank.load()+1,dontSendNotification);
                return;
            }
            if (bank==Studio::songStarterBank) {
                if (studio.songStarter.notes.empty()) loadBuiltInStarter(0);
                else openRiffRoll(bank);
                return;
            }
            roll.showRiff(false);
            if (bank>0 && bank<Studio::customRiffBank) Studio::synthRiffs();
            if (bank>=Studio::customRiffBank) studio.publishCustomRiff(bank);
            studio.synthRiffBank.store(bank);
            updatePhraseControls();
        };
        if (bgp::contentRoot()!=File{}) installSynthBank.setButtonText("Content Location");
        else if (bgp::installedContentArchive().existsAsFile()) installSynthBank.setButtonText("Install Content");
        installSynthBank.onClick=[this] { chooseFactoryBank(); };
        synthCategory.setName("Synth preset category");
        updateSynthCategoryMenu();
        if (!studio.isDemo() && factoryBankFile().existsAsFile()) readFactoryBank(factoryBankFile(),false);
        synthCategory.onChange=[this] { updatePresets(); };
        auditionPreset.onClick=[this] {
            if (studio.workspace==17 && activeTab==granularTab) {
                granularView.preview();
                return;
            }
            studio.audition.store(bgp::roleBit(bgp::synth));
            studio.previewSynth.store(true);
        };
        sound.setName("Factory Sounds");
        sound.setTooltip("Choose the instrument used to preview MIDI.");
        addChildComponent(monitorMidi);
        monitorMidi.setTooltip("Hear the selected factory sound in the DAW alongside outgoing MIDI.");
        monitorMidi.setToggleState(studio.monitorMidiSound.load(),dontSendNotification);
        monitorMidi.onClick=[this] { studio.monitorMidiSound.store(monitorMidi.getToggleState()); };
        sound.onChange = [this] {
            studio.settings.sound = sound.getSelectedId()-1;
            studio.publish(false);
            if (studio.isMidiWorkspace() || studio.workspace==11) {
                soundLock.setToggleState(true,dontSendNotification);
                const int pitch=60+std::clamp(studio.settings.key,0,11);
                if (studio.workspace==11 || JUCEApplicationBase::isStandaloneApp()) studio.theoryPreview.store(pitch);
                else if (!studio.playing.load() || !studio.monitorMidiSound.load()) studio.previewMidiSound.store(pitch);
            }
            updatePresets();
        };
        for (int i = 2; i <= 6; ++i) octaveMenu.addItem(String(i),i);
        octaveMenu.onChange = [this] { parameters[6].setValue(octaveMenu.getSelectedId()); };
        browserLibrary.onClick = [this] {
            selectTab(isDedicatedDrumEditor() && activeTab==12 ? studio.initialTab() : 12);
        };
        for (int i=0; i<int(parameters.size()); ++i) {
            auto& knob = parameters[size_t(i)];
            knob.setName(studio.workspace==1 && i==0 ? "Complexity / Extension" : parameterNames[size_t(i)]);
            if (studio.workspace==1 && i==0)
                knob.setTooltip("0% triads, 50% sevenths, 100% higher extensions and genre-specific passing chords.");
            knob.setSliderStyle(Slider::RotaryHorizontalVerticalDrag);
            const int lows[] = {0,0,0,0,0,1,2,25,0,0};
            const int highs[] = {100,100,100,100,100,100,6,100,100,100};
            knob.setRange(lows[i],highs[i],1);
            knob.setTextBoxStyle(Slider::TextBoxBelow,false,64,19);
            if (i != 6) knob.setTextValueSuffix("%");
            if (i==2 && studio.workspace==8) {
                knob.setTextValueSuffix({});
                knob.textFromValueFunction=[this](double value) {
                    return value>0 ? String(bgp::drumSwingPercent(int(value)))+"%"
                        : String(bgp::drumProfileSwing(std::max(0,genre.getSelectedId()-1)))+"% (Genre)";
                };
                knob.valueFromTextFunction=[](const String& value) {
                    if (value.containsIgnoreCase("Genre")) return 0.0;
                    const auto percent=jlimit(50,65,value.getIntValue());
                    return double(1+((percent-50)*99+14)/15);
                };
                knob.setTooltip("50% is straight. Increase to 65% for heavier swing on even subdivisions.");
            }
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
        grid.setName("MIDI Grid Size");
        midiGrid::populate(grid,1);
        for (size_t i=0;i<midiGrid::ticks.size();++i)
            if (midiGrid::ticks[i]==studio.generatedGrid.load()) grid.setSelectedId(int(i)+1,dontSendNotification);
        roll.gridTicks=midiGrid::selection(grid);
        grid.onChange=[this] {
            roll.gridTicks=midiGrid::selection(grid);
            studio.generatedGrid.store(roll.gridTicks);
            roll.repaint();
        };
        addChildComponent(drumGridSize);
        drumGridSize.setName("Drum Grid Size");
        if (studio.workspace==8) {
            drumGridSize.addItemList({"Auto Grid","16 Steps","32 Steps","12 Triplet","24 Triplet"},1);
            drumGridSize.setSelectedId(1,dontSendNotification);
            drumGridSize.setTooltip("Auto follows the genre. Choose a binary or triplet grid to override it.");
        } else midiGrid::populate(drumGridSize,2);
        drumGridSize.onChange=[this] {
            if (studio.workspace==8) {
                checkpoint();
                studio.settings.drumGridSteps=drumGridChoices[size_t(jlimit(0,4,drumGridSize.getSelectedId()-1))];
                studio.publish(false);
            }
            updateDrumGridTiming();
        };
        setTool(Roll::draw);
        sampleDrop.onClick = [this] { chooseReferenceSample(); };
        sampleDrop.setButtonText("Browse or drop audio / MIDI");
        sampleTempo.setName("Sample BPM");
        sampleTarget.setName("Sample output");
        sampleTempo.setRange(40,240,1);
        sampleTempo.setTextValueSuffix(" BPM");
        sampleTempo.onValueChange=[this] { repaint(); };
        sampleTempo.setTextBoxStyle(Slider::TextBoxLeft,false,70,24);
        sampleTempo.setValue(96,dontSendNotification);
        sampleTarget.addItemList({"Melody","Bassline","Drum pattern","Percussion","Chords","Arpeggio"},1);
        sampleTarget.setSelectedId(1);
        sampleGenerate.setEnabled(false);
        sampleGenerate.onClick = [this] { generateFromReference(); };
        for (int i = 0; i < 16; ++i) {
            auto& pad = pads[i];
            pad.setButtonText(String(i + 1) + "  " + padNames[i]);
            pad.number=i+1;
            pad.voice=padNames[i];
            pad.setTooltip("Play pad "+String(i+1)+" or drop a WAV / AIFF sample here.");
            pad.onClick = [this,i] { selectDrumPad(i); triggerPad(i); };
            pad.onSampleDrop=[this,i](const File& file) {
                selectDrumPad(i);
                importPad(file,i);
            };
            addChildComponent(pad);
            samplePad.addItem(padNames[i], i + 1);
        }
        samplePad.setSelectedId(1);
        addChildComponent(installPrompt);
        installLibrary.onClick=[this] { chooseFactoryArchive(); };
        installPrompt.onClick=[this] { selectTab(12); chooseFactoryArchive(); };
        downloadLibrary.setTooltip("Download the factory drum kits, then extract the ZIP and use Locate / Change.");
        downloadLibrary.onClick = [this] {
            const URL archive("https://github.com/barrygraybeatz/bgp-music-generator-studio#download-the-latest-verified-desktop-bundle");
            libraryStatus.setText(archive.launchInDefaultBrowser()
                ? "Extract the ZIP, then use Locate / Change to select the Factory Sound Library folder."
                : "Open the Factory Sound Library link in the HITMAKER GitHub README.",dontSendNotification);
        };
        location.onClick = [this] { chooseLibrary(); };
        rescan.onClick = [this] { scanLibrary(); };
        verify.onClick = [this] {
            auto id = factoryKit.getSelectedId();
            if (id < 1 || id > int(kits.size())) return;
            String error;
            auto result = studio.library.readKit(kits[size_t(id - 1)].directory,error);
            libraryStatus.setText(result ? "Selected kit verified. All 16 pads decoded." : error,dontSendNotification);
        };
        factoryKit.setName("Factory drum kit");
        loadKit.setTooltip("Open one drum kit folder, or choose a WAV or AIFF for the selected pad.");
        loadKit.onClick = [this] { chooseKitFolder(); };
        factoryKit.onChange = [this] { automaticKitFolder=File{}; loadSelectedKit(); };
        clearKit.onClick = [this] {
            studio.settings.drumSound=0;
            updateDrumKitName();
            drumSounds.setSelectedId(1,dontSendNotification);
            studio.publish(false);
            studio.selectedKit.reset();
            assembledKitName.clear();
            studio.kitFolder = File{};
            studio.customSamples = {};
            studio.publishKit();
            updateDrumKitName();
            libraryStatus.setText("Using built-in drum synthesis.",dontSendNotification);
            repaint();
        };
        samplePad.onChange = [this] {
            const int selected=samplePad.getSelectedId()-1;
            syncPadOutput();
            if (isPositiveAndBelow(selected,int(pads.size()))) {
                changeDrumLaneBank(1+selected/8);
                drumGrid.selectPad(selected);
            }
            for (size_t i=0;i<pads.size();++i) {
                pads[i].selected=samplePad.getSelectedId()==int(i)+1;
                pads[i].repaint();
            }
            repaint();
        };
        pads.front().selected=true;
        addChildComponent(drumSounds);
        addChildComponent(kitGenre);
        addChildComponent(kitStyle);
        addChildComponent(drumGenerateMode);
        drumGenerateMode.setName("Drum Generate mode");
        drumGenerateMode.addItemList({"Groove only","Kit only","Kit + Groove"},1);
        drumGenerateMode.setSelectedId(1,dontSendNotification);
        drumGenerateMode.setTooltip("Choose what the Generate bell changes: the groove, kit sounds, or both.");
        addChildComponent(generateKit);
        addChildComponent(layeredKits);
        layeredKits.setTooltip("Layer same-type one-shots from a folder, lock favorite pads, and save new WAV hits.");
        layeredKits.onClick=[this] { openLayeredKits(); };
        addChildComponent(aiDrums);
        aiDrums.setTooltip("Describe a groove to select the matching local genre rules.");
        aiDrums.onClick=[this] { openAiDrums(); };
        kitGenre.setName("Kit genre");
        kitStyle.setName("Kit style");
        for (auto* name:bgp::genreNames) kitGenre.addItem(name,kitGenre.getNumItems()+1);
        kitGenre.setSelectedId(1,dontSendNotification);
        kitStyle.addItemList({"Genre Blend","Electronic","Recorded Live"},1);
        kitStyle.setSelectedId(1,dontSendNotification);
        generateKit.setTooltip("Build a fresh 16-pad kit from the installed sound library.");
        generateKit.onClick=[this] {
            if (studio.workspace==8 && cloudGenerationConnected()) openCloudDrums("Design a new kit for the selected genre.",true,false,true);
            else buildDrumKit();
        };
        addChildComponent(drumGrid);
        addChildComponent(drumLaneBank);
        drumLaneBank.setName("Drum Lane Bank");
        drumLaneBank.addItemList({"Pads 01-08","Pads 09-16","Hi-Hats"},1);
        drumLaneBank.setSelectedId(1);
        drumLaneBank.onChange=[this] { changeDrumLaneBank(drumLaneBank.getSelectedId()); };
        addChildComponent(drumMakerTab);
        addChildComponent(hiHatPatternsTab);
        drumMakerTab.onClick=[this] { changeDrumLaneBank(lastDrumPadBank); };
        hiHatPatternsTab.onClick=[this] {
            changeDrumLaneBank(3);
            if (isShowing()) grabKeyboardFocus();
        };
        setWantsKeyboardFocus(true);
        addChildComponent(hatVoice);
        addChildComponent(loadHatSound);
        addChildComponent(clearHatSound);
        loadHatSound.setTooltip("Load a WAV or AIFF one-shot. Drop a MIDI file to import its pattern.");
        clearHatSound.setTooltip("Use the built-in preview sound again.");
        loadHatSound.onClick=[this] {
            chooser=std::make_unique<FileChooser>("Load Hat One-Shot",File{},"*.wav;*.aif;*.aiff");
            const Component::SafePointer<Editor> editor(this);
            chooser->launchAsync(FileBrowserComponent::openMode|FileBrowserComponent::canSelectFiles,
                [editor](const FileChooser& dialog) {
                    if (editor && dialog.getResult()!=File{}) editor->importHatOneShot(dialog.getResult());
                });
        };
        clearHatSound.onClick=[this] {
            if (!studio.hatOneShot) return;
            checkpoint();
            studio.useHatOneShot({},{});
            clearHatSound.setEnabled(false);
            repaint();
        };
        addChildComponent(hatKey);
        addChildComponent(hatScale);
        hatKey.setName("Hi-hat Key");
        hatScale.setName("Hi-hat Scale");
        for (int pitch=0;pitch<12;++pitch)
            hatKey.addItem(MidiMessage::getMidiNoteName(60+pitch,true,false,4),pitch+1);
        for (auto* name:bgp::scaleNames) hatScale.addItem(name,hatScale.getNumItems()+1);
        hatKey.setSelectedId(studio.settings.hatKey+1,dontSendNotification);
        hatScale.setSelectedId(studio.settings.hatScale+1,dontSendNotification);
        hatKey.onChange=[this] {
            if (hatKey.getSelectedId()==0) return;
            checkpoint();
            studio.settings.hatKey=hatKey.getSelectedId()-1;
            studio.publish(false);
            drumGrid.repaint();
        };
        hatScale.onChange=[this] {
            if (hatScale.getSelectedId()==0) return;
            checkpoint();
            studio.settings.hatScale=hatScale.getSelectedId()-1;
            studio.publish(false);
            drumGrid.repaint();
        };
        addChildComponent(hatOctave);
        addChildComponent(drumLaneRhythm);
        hatOctave.setName("Generated lane octave");
        hatOctave.addItemList({"Octave: Vary","Octave: Lower","Octave: Upper"},1);
        hatOctave.setSelectedId(1,dontSendNotification);
        hatOctave.setTooltip("Set the octave for the next generated hi-hat, cymbal or tom lane.");
        drumLaneRhythm.setName("Generated drum lane spacing");
        drumLaneRhythm.addItemList({"Spacing: Auto","Straight 8ths","Sixteenths","Offbeats","Syncopated",
            "Rolls and Fills","Eighth-note Triplets","Trap Mix","Stutters","Spaces"},1);
        drumLaneRhythm.setSelectedId(1,dontSendNotification);
        drumLaneRhythm.setTooltip("Choose the rhythm used by a hat, cymbal or tom row's Generate button.");
        addChildComponent(hatRhythm);
        hatVoice.setName("Hi-hat Type");
        hatVoice.addItem("Closed Hat",int(bgp::HatVoice::closed)+1);
        hatVoice.addItem("Open Hat",int(bgp::HatVoice::open)+1);
        hatVoice.addItem("Pedal Hat",int(bgp::HatVoice::pedal)+1);
        hatVoice.addSeparator();
        hatVoice.addItem("Shaker",int(bgp::HatVoice::shaker)+1);
        hatVoice.addItem("Cowbell",int(bgp::HatVoice::cowbell)+1);
        hatVoice.addItem("Tambourine",int(bgp::HatVoice::tambourine)+1);
        hatVoice.addItem("Rim Tick",int(bgp::HatVoice::rim)+1);
        hatVoice.addSeparator();
        hatVoice.addItem("Crash Cymbal",int(bgp::HatVoice::crash)+1);
        hatVoice.addItem("Ride Cymbal",int(bgp::HatVoice::ride)+1);
        hatVoice.addItem("Low Tom",int(bgp::HatVoice::lowTom)+1);
        hatVoice.addItem("High Tom",int(bgp::HatVoice::highTom)+1);
        hatVoice.setSelectedId(int(studio.settings.hatVoice)+1,dontSendNotification);
        drumGrid.setHatVoice(studio.settings.hatVoice);
        hatVoice.onChange=[this] {
            if (hatVoice.getSelectedId()==0) return;
            studio.settings.hatVoice=bgp::HatVoice(hatVoice.getSelectedId()-1);
            studio.publish(false);
            hatPreset.setSelectedId(0,dontSendNotification);
            syncHatSound();
            updateHatAudition();
            drumGrid.setHatVoice(studio.settings.hatVoice);
        };
        addChildComponent(hatPreset);
        hatPreset.setName("Hi-hat preset");
        hatPreset.setTextWhenNothingSelected("Hi-hat presets");
        hatPreset.addItemList({"Dry Pocket","Open Club","Triplet Pressure","Tape Echo"},1);
        hatPreset.onChange=[this] {
            if (hatPreset.getSelectedId()==0) return;
            struct Preset { bgp::HatRhythm rhythm; bgp::HatSound sound; };
            constexpr Preset presets[]{
                {bgp::HatRhythm::sixteenths,{0,0,0,94}},
                {bgp::HatRhythm::offbeats,{2,16,0,90}},
                {bgp::HatRhythm::triplets,{-2,0,0,89}},
                {bgp::HatRhythm::syncopated,{-3,22,24,92}}
            };
            const auto& preset=presets[hatPreset.getSelectedId()-1];
            checkpoint();
            hatRhythm.setSelectedId(int(preset.rhythm)+1,sendNotificationSync);
            studio.settings.hatSounds[size_t(hatVoice.getSelectedId()-1)]=preset.sound;
            syncHatSound();
            studio.publish(false);
        };
        for (size_t i=0;i<hatSoundControls.size();++i) {
            auto& slider=hatSoundControls[i];
            addChildComponent(slider);
            slider.setName(hatSoundLabels[i]);
            slider.setTooltip(String(hatSoundLabels[i])+" for the selected hi-hat only.");
            slider.setSliderStyle(Slider::LinearHorizontal);
            slider.setRange(i==0 ? -12 : 0,i==0 ? 12 : i==3 ? 150 : 100,1);
            slider.setTextBoxStyle(Slider::TextBoxRight,false,54,20);
            slider.setTextValueSuffix(i==0 ? " st" : "%");
            slider.onDragStart=[this] { checkpoint(); };
            slider.onValueChange=[this,i,&slider] {
                studio.settings.hatSounds[size_t(hatVoice.getSelectedId()-1)].*hatSoundFields[i]=int(slider.getValue());
                hatPreset.setSelectedId(0,dontSendNotification);
                studio.publish(false);
            };
        }
        hatRhythm.setName("Hi-hat Rhythm");
        hatRhythm.addItemList({"Straight 8ths","Sixteenths","Offbeats","Syncopated","Rolls and Fills",
                               "Eighth-note Triplets","Trap Mix","Stutters","Spaces"},1);
        hatRhythm.onChange=[this] {
            updateDrumGridTiming();
        };
        hatRhythm.setSelectedId(int(bgp::HatRhythm::trapMix)+1);
        drumGrid.onGenerate=[this](int pitch,const char* name) {
            auto rhythm=bgp::HatRhythm::syncopated;
            if (studio.settings.drumTriplets) rhythm=bgp::HatRhythm::triplets;
            else if (pitch==42) rhythm=bgp::HatRhythm::rolls;
            else if (pitch==46) rhythm=bgp::HatRhythm::offbeats;
            generateIndividualDrum(pitch,name,rhythm);
        };
        for (auto* menu : {&drumTime,&kick808Lock,&hatFill,&hatFillPitch,&hatFillRamp}) addChildComponent(*menu);
        drumTime.setName("Drum timing mode");
        drumTime.addItemList({"Genre Backbeat","Half-Time","Standard Time"},1);
        drumTime.setTooltip("Half-Time puts the backbeat on step 17. Standard Time uses steps 9 and 25. Generate to apply.");
        drumTime.onChange=[this] {
            checkpoint();
            studio.settings.drumTimeMode=std::max(0,drumTime.getSelectedId()-1);
            studio.publish(false);
        };
        addChildComponent(drumDensity);
        drumDensity.setName("Complexity / Density");
        drumDensity.setTooltip("0% keeps the genre template. Higher values add ghost notes, off-beat kicks and hat rolls.");
        drumDensity.setRange(0,100,1);
        drumDensity.setSliderStyle(Slider::LinearHorizontal);
        drumDensity.setTextBoxStyle(Slider::TextBoxRight,false,51,25);
        drumDensity.setTextValueSuffix("%");
        drumDensity.onDragStart=[this] { checkpoint(); };
        drumDensity.onValueChange=[this] { studio.settings.density=int(drumDensity.getValue()); };
        addChildComponent(drumDensityLabel);
        drumDensityLabel.setText("Complexity / Density",dontSendNotification);
        addChildComponent(drumLinear);
        drumLinear.setTooltip("Keep kick, snare and hi-hat on separate steps. Accented backbeats take priority.");
        drumLinear.onClick=[this] {
            checkpoint();
            studio.settings.drumLinear=drumLinear.getToggleState();
            studio.publish();
            drumGrid.repaint();
        };
        kick808Lock.setName("Kick/808 Lock");
        kick808Lock.addItemList({"808 Lock Off","Layer with Kick","Leave Kick Space"},1);
        kick808Lock.setTooltip("Shares kick timing with Undertone's 808 mode in the same DAW process.");
        kick808Lock.onChange=[this] {
            checkpoint();
            studio.settings.kick808Lock=std::max(0,kick808Lock.getSelectedId()-1);
            studio.publish();
        };
        hatFill.setName("Hi-hat fill interval");
        hatFill.addItemList({"Fills Off","32nds / 2 Bars","32nds / 4 Bars","Triplets / 2 Bars","Triplets / 4 Bars"},1);
        hatFillPitch.setName("Hi-hat fill pitch");
        hatFillPitch.addItemList({"Roll Pitch Off","Roll -2 st","Roll -3 st","Roll -4 st","Roll -5 st"},1);
        hatFillPitch.setTooltip("Pitch down the built-in sample on roll hits. General MIDI still uses the selected hat voice.");
        hatFillRamp.setName("Hi-hat fill velocity");
        hatFillRamp.addItemList({"Alternate Ramp","Ramp Up","Ramp Down"},1);
        const auto updateHatFill=[this] {
            checkpoint();
            studio.settings.hatFillMode=std::max(0,hatFill.getSelectedId()-1);
            studio.settings.hatFillTune=hatFillPitch.getSelectedId()>1 ? -hatFillPitch.getSelectedId() : 0;
            studio.settings.hatFillRamp=std::max(0,hatFillRamp.getSelectedId()-1);
            studio.publish(false);
        };
        hatFill.onChange=hatFillPitch.onChange=hatFillRamp.onChange=updateHatFill;
        drumGrid.setName("Drum Sequencer");
        addChildComponent(drumBar);
        drumBar.setName("Drum Grid Bar");
        drumBar.setSliderStyle(Slider::IncDecButtons);
        drumBar.setTextBoxStyle(Slider::TextBoxLeft,false,72,24);
        drumBar.setTextValueSuffix(" / bar");
        drumBar.onValueChange=[this] {
            drumGrid.bar=int(drumBar.getValue())-1;
            drumGrid.repaint();
        };
        drumGrid.beforeEdit=[this] { checkpoint(); };
        drumSounds.setName("Drum Sound");
        drumSounds.setTooltip("Shows the active kit or built-in voice. Open a kit folder for named kits.");
        drumSounds.addItemList({"Built-in Classic Kit","Built-in Sub Kick Kit","Built-in 808 Kit","Built-in Drum Machine"},1);
        if (studio.workspace==8) {
            drumSounds.addItemList({"Genre Kit 1 · Tight","Genre Kit 2 · Dry","Genre Kit 3 · Balanced",
                "Genre Kit 4 · Deep","Genre Kit 5 · Long","Generated Genre Kit"},5);
            addChildComponent(padVoiceControls);
            padVoiceControls.onClick=[this] { editDrumPadVoice(); };
        }
        drumSounds.onChange=[this] {
            if (drumSounds.getSelectedId()==0) return;
            checkpoint();
            studio.settings.drumSound=drumSounds.getSelectedId()-1;
            if (studio.settings.drumSound==9) ++studio.settings.drumKitTake;
            studio.publish(false);
            status.setText("Drum sound: "+drumSounds.getText(),dontSendNotification);
        };
        preview.onClick = [this] { triggerPad(samplePad.getSelectedId() - 1); };
        importSample.onClick = [this] { chooseSample(); };
        if (studio.libraryRoot==File{}) {
            const auto saved=Studio::defaultSoundPath();
            if (File::isAbsolutePath(saved) && File(saved).isDirectory()) {
                studio.libraryRoot=File(saved);
                studio.publishKit();
            }
        }
        scanLibrary();
        addChildComponent(houseMidi);
        addChildComponent(importHouseMidi);
        houseMidi.setName("Drum MIDI pattern");
        houseMidi.setTooltip("Choose a MIDI pattern or use Generator, then press Generate Drums.");
        importHouseMidi.onClick=[this] { chooseHouseMidi(); };
        refreshHouseMidiBank();
        genre.setName("Genre");
        key.setName(studio.workspace==1 ? "Root Note" : "Key");
        scale.setName("Scale");
        bars.setName("Bars");
        addChildComponent(midiLoopLength);
        midiLoopLength.setName("MIDI loop length");
        midiLoopLength.addItem("4 Bars",4);
        midiLoopLength.addItem("8 Bars",8);
        midiLoopLength.addSeparator();
        for (int count=4;count<=32;++count)
            if (count!=4 && count!=8) midiLoopLength.addItem(String(count)+" Bars",count);
        midiLoopLength.setSelectedId(4,dontSendNotification);
        midiLoopLength.setTooltip("Choose the length of the next generated MIDI loop.");
        midiLoopLength.onChange=[this] { selectMidiLoopLength(midiLoopLength.getSelectedId()); };
        for (auto* button : {&midiFourBars,&midiEightBars,&midiDownOctave,&midiUpOctave}) addChildComponent(*button);
        for (auto* button : {&midiFourBars,&midiEightBars}) {
            button->setClickingTogglesState(true);
            button->setRadioGroupId(2318,dontSendNotification);
        }
        midiFourBars.onClick=[this] { selectMidiLoopLength(4); };
        midiEightBars.onClick=[this] { selectMidiLoopLength(8); };
        midiDownOctave.setTooltip("Transpose all editable notes shown in the piano roll down one octave.");
        midiUpOctave.setTooltip("Transpose all editable notes shown in the piano roll up one octave.");
        midiDownOctave.onClick=[this] { transposeMidiLoop(-12); };
        midiUpOctave.onClick=[this] { transposeMidiLoop(12); };
        key.addItemList({"C","C# / Db","D","D# / Eb","E","F",
                         "F# / Gb","G","G# / Ab","A","A# / Bb","B / Cb"},1);
        if (studio.workspace==1) {
            scale.addItem("Major (Ionian)",1);
            scale.addItem("Natural Minor (Aeolian)",2);
            scale.addItem("Harmonic Minor",3);
            scale.addItem("Dorian",8);
            scale.addItem("Mixolydian",11);
        }
        else for (auto* name : bgp::scaleNames) scale.addItem(name, scale.getNumItems() + 1);
        mode.addItemList({"Full Beat","Chords","Melody","Hybrid","Bass and 808","Drum Generator",
                          "Percussion Generator"}, 1);
        mode.setSelectedId(1);
        updateGenreMenu();
        genre.onChange = [this] {
            if (studio.workspace==8) {
                parameters[2].updateText();
                updateDrumGridTiming();
            }
            studio.settings.genre=std::max(0,genre.getSelectedId()-1);
            if (studio.workspace==8) {
                studio.settings.drumSound=9;
                ++studio.settings.drumKitTake;
                drumSounds.setSelectedId(10,dontSendNotification);
            }
            updateHouseMidiVisibility();
            const int selectedGenre=genre.getSelectedId()-1;
            tempo.setValue(selectedGenre==28 && studio.workspace==8 && hasDustyLoFiKit() ? 73 : bgp::genreTempo(selectedGenre));
            refreshBrowserSelection();
            if ((scopeForTab() & bgp::midiRoles) && !soundLock.getToggleState()) {
                studio.settings.sound=bgp::genreSound(genre.getSelectedId()-1);
                sound.setSelectedId(studio.settings.sound+1,dontSendNotification);
                updatePresets();
            }
            repaint();
            if (studio.workspace==6) syncBassTab();
            studio.publish(false);
        };
        const char* trackNames[]{"Chords","Melody","Counter","Bass","Drums","Percussion","Synth"};
        addChildComponent(mixerViewport);
        addChildComponent(masterStrip);
        addChildComponent(groupStrip);
        for (int effect=0;effect<bgp::SynthRackSettings::size;++effect) {
            auto& tile=mixerEffects[effect];
            addChildComponent(tile);
            tile.effect=effect+1;
            tile.setButtonText(bgp::SynthRackSettings::names[effect]);
            tile.setTooltip("Drag this effect to an insert slot.");
        }
        addChildComponent(addMixerChannel);
        for (auto* control : std::initializer_list<Component*>{&arpSource,&arpDirection,&arpRate,&arpRhythm,&midiGenerator}) addChildComponent(control);
        addChildComponent(bassRhythmDensity);
        addChildComponent(bassRuleGlide);
        bassRhythmDensity.setName("Rhythm Density");
        bassRhythmDensity.addItemList({"Sparse","Medium","Busy"},1);
        bassRhythmDensity.setTooltip("Change the number of passing hits while keeping root anchors.");
        bassRhythmDensity.onChange=[this] {
            checkpoint();
            studio.settings.bassRhythmDensity=std::max(0,bassRhythmDensity.getSelectedId()-1);
            studio.publish(false);
        };
        bassRuleGlide.setTooltip("Write short octave glide notes at the end of two- and four-bar phrases.");
        bassRuleGlide.onClick=[this] {
            checkpoint();
            studio.settings.bassRuleGlide=bassRuleGlide.getToggleState();
            studio.publish(false);
        };
        arpSource.setName("Arp source");
        arpSource.addItemList({"From Chords","From Scratch"},1);
        if (studio.workspace==11) arpSource.addItem("Held MIDI Chord",3);
        arpSource.setSelectedId(1,dontSendNotification);
        arpDirection.addItemList({"Up","Down","Up-Down Exclusive","Inside Out","Random","Order Played",
            "Up-Down Inclusive","Converge","Diverge","Thumb / Pedal"},1);
        arpDirection.setSelectedId(1,dontSendNotification);
        arpDirection.setName("Arp direction");
        arpRate.addItemList({"1/8","1/16","1/8 Triplets","1/32","1/16T","1/4"},1);
        arpRate.setSelectedId(2,dontSendNotification);
        arpRate.setName("Arp rate");
        arpRhythm.setName("Arp rhythm");
        arpRhythm.addItemList({"Straight","Syncopated","Stutter"},1);
        arpRhythm.setSelectedId(1,dontSendNotification);
        addChildComponent(arpOctaves);
        addChildComponent(arpGate);
        addChildComponent(arpSwingControl);
        addChildComponent(arpProfile);
        arpOctaves.setName("Octave Range");
        arpOctaves.addItemList({"1 Octave","2 Octaves","3 Octaves","4 Octaves"},1);
        arpGate.setName("Arp Gate");
        arpGate.setRange(10,120,1);
        arpGate.setTooltip("Gate length. Arp output remains monophonic at long settings.");
        arpSwingControl.setName("Arp Swing");
        arpSwingControl.setRange(50,65,1);
        arpSwingControl.setTooltip("50% is straight. Higher values delay alternating steps.");
        for (auto* slider : {&arpGate,&arpSwingControl}) {
            slider->setTextValueSuffix("%");
            slider->setSliderStyle(Slider::LinearHorizontal);
            slider->setTextBoxStyle(Slider::TextBoxRight,false,52,24);
        }
        const auto arpShape=[this] {
            studio.settings.arpOctaves=std::max(1,arpOctaves.getSelectedId());
            studio.settings.arpGate=int(arpGate.getValue());
            studio.settings.arpSwingPercent=int(arpSwingControl.getValue());
            studio.settings.arpGenreProfile=arpProfile.getToggleState();
            studio.publish(false);
            if (!studio.heldArp.load() && studio.currentLiveHarmony()) generateMidiArp(false);
        };
        arpOctaves.onChange=arpGate.onValueChange=arpSwingControl.onValueChange=arpProfile.onClick=arpShape;
        const auto syncArp=[this] {
            studio.arpOrder.store(std::max(0,arpDirection.getSelectedId()-1));
            studio.arpClock.store(selectedArpSpacing());
            studio.arpFigure.store(std::max(0,arpRhythm.getSelectedId()-1));
            studio.heldArp.store(studio.workspace==11 && arpSource.getSelectedId()==3);
            if (studio.workspace==11 && !studio.heldArp.load() && studio.currentLiveHarmony()) generateMidiArp(false);
        };
        arpSource.onChange=arpRate.onChange=arpDirection.onChange=arpRhythm.onChange=syncArp;
        midiGenerator.setName("MIDI generator");
        midiGenerator.addItemList({"Arpeggio", "MIDI Pattern"}, 1);
        midiGenerator.setSelectedId(1, dontSendNotification);
        midiGenerator.onChange = [this] { updateMidiGeneratorButton(); };
        mixerViewport.setViewedComponent(&mixerBank,false);
        mixerViewport.setScrollBarsShown(false,true);
        addMixerChannel.onClick=[this] {
            if (studio.settings.mixerPadChannels>=Studio::padOutputs) return;
            checkpoint();
            ++studio.settings.mixerPadChannels;
            studio.publish(false);
            layoutMixer();
            mixerViewport.setViewPosition(mixerBank.getWidth(),0);
        };
        for (int i=0;i<Studio::mixerTracks;++i) {
            auto& strip=mixer[i];
            mixerBank.addAndMakeVisible(strip);
            strip.name.setText(i<bgp::tracks ? String(trackNames[i]) : "Pad Out "+String(i-bgp::tracks+1),dontSendNotification);
            strip.meter=&studio.mixerPeaks[i];
            strip.gain.setRange(0,150,1);
            strip.gain.setTextValueSuffix("%");
            strip.gain.setName("Volume");
            strip.pan.setRange(-100,100,1);
            strip.pan.setName("Pan");
            if (i>=bgp::tracks) strip.solo.setTooltip("Solo among Pad Out channels");
            strip.accent=Colour(i<bgp::tracks ? 0xffd4a047 : 0xff8da6be);
            setupMixerInserts(strip,i);
            auto update=[this,i] {
                const auto& controls=mixer[i];
                auto& s=studio.settings;
                const bool pad=i>=bgp::tracks;
                const auto channel=pad ? i-bgp::tracks : i;
                const unsigned bit=1u<<channel;
                (pad ? s.padGain[channel] : s.gain[channel])=int(controls.gain.getValue());
                (pad ? s.padPan[channel] : s.pan[channel])=int(controls.pan.getValue());
                auto& muted=pad ? s.padMute : s.muted;
                auto& solo=pad ? s.padSolo : s.solo;
                muted=(muted & ~bit) | (controls.mute.getToggleState() ? bit : 0);
                solo=(solo & ~bit) | (controls.solo.getToggleState() ? bit : 0);
                s.channelFx[i].group=controls.route.getToggleState();
                studio.publish(false);
            };
            strip.gain.onValueChange=update;
            strip.pan.onValueChange=update;
            strip.mute.onClick=update;
            strip.solo.onClick=update;
            strip.route.onClick=update;
        }
        groupStrip.name.setText("GROUP",dontSendNotification);
        groupStrip.accent=Colour(0xffef8c38);
        groupStrip.gain.setRange(0,150,1);
        groupStrip.gain.setTextValueSuffix("%");
        groupStrip.pan.setRange(-100,100,1);
        groupStrip.route.setVisible(false);
        groupStrip.solo.setVisible(false);
        groupStrip.meter=&studio.mixerPeaks[bgp::groupChannel];
        auto updateGroup=[this] {
            studio.settings.groupGain=int(groupStrip.gain.getValue());
            studio.settings.groupPan=int(groupStrip.pan.getValue());
            studio.settings.groupMute=groupStrip.mute.getToggleState();
            studio.publish(false);
        };
        groupStrip.gain.onValueChange=updateGroup;
        groupStrip.pan.onValueChange=updateGroup;
        groupStrip.mute.onClick=updateGroup;
        setupMixerInserts(groupStrip,bgp::groupChannel);
        masterStrip.name.setText("MASTER",dontSendNotification);
        masterStrip.gain.setLookAndFeel(nullptr);
        masterStrip.gain.setSliderStyle(Slider::RotaryHorizontalVerticalDrag);
        masterStrip.route.setVisible(false);
        masterStrip.accent=Colour(0xffffca69);
        setupMixerInserts(masterStrip,bgp::masterChannel);
        masterStrip.gain.setTextValueSuffix(" dB");
        masterStrip.gain.setName("Master Volume");
        masterStrip.gain.setTooltip("Master Volume");
        masterStrip.pan.setVisible(false);
        masterStrip.mute.setVisible(false);
        masterStrip.solo.setVisible(false);
        masterStrip.meter=&studio.mixerPeaks[bgp::masterChannel];
        mixerMasterAttachment=std::make_unique<SliderParameterAttachment>(*studio.masterVolume,masterStrip.gain);
        master.setSliderStyle(Slider::RotaryHorizontalVerticalDrag);
        master.setTextBoxStyle(Slider::TextBoxBelow,false,57,15);
        master.setTextValueSuffix(" dB");
        master.setName("Master Volume");
        master.setTooltip("Master Volume in dB. Controls the plugin's audio output.");
        master.setDoubleClickReturnValue(true,0.0);
        masterAttachment = std::make_unique<SliderParameterAttachment>(*studio.masterVolume,master);
        bars.setRange(4,32,1); bars.setTextValueSuffix(" bars");
        tempo.setRange(40,240,1); tempo.setTextValueSuffix(" BPM");
        for (auto* slider : {&bars,&tempo}) {
            slider->setSliderStyle(Slider::IncDecButtons);
            slider->setTextBoxStyle(Slider::TextBoxLeft,false,78,25);
            slider->onValueChange = [this] { repaint(); };
        }
        tempo.onValueChange=[this] {
            if (studio.hostTempo.load()<=0.0) {
                studio.settings.tempo=int(tempo.getValue());
                studio.publish(false);
            }
            repaint();
        };
        const char* flexNames[]{"Chords","Melody","Counter","Bass","Drums","Percussion","Synth"};
        for (int role=0;role<bgp::tracks;++role) {
            auto& part=flexParts[size_t(role)];
            addChildComponent(part);
            part.setButtonText(flexNames[role]);
            part.onClick=[this,role] {
                auto& mask=studio.settings.flexMask;
                checkpoint();
                mask^=bgp::roleBit(role);
                studio.publish(false);
                updateFlex();
            };
        }
        for (auto* control : {&primaryStyle,&secondaryStyle}) {
            addChildComponent(*control);
            for (auto* name : bgp::styleNames) control->addItem(name,control->getNumItems()+1);
            control->onChange=[this] { updateStyle(); };
        }
        primaryStyle.setName("Primary style");
        secondaryStyle.setName("Secondary style");
        addChildComponent(styleBlend);
        styleBlend.setName("Style blend");
        styleBlend.setRange(0,100,1);
        styleBlend.setTextValueSuffix("%");
        styleBlend.onValueChange=[this] { updateStyle(); };
        const StringArray noteNames{"C","C#","D","Eb","E","F","F#","G","Ab","A","Bb","B"};
        for (int pitch=0;pitch<12;++pitch) {
            auto& note=theoryKeys[size_t(pitch)];
            addChildComponent(note);
            note.setButtonText(noteNames[pitch]);
            note.setTooltip(key.getItemText(pitch));
            note.onClick=[this,pitch] { studio.theoryPreview.store(60+pitch); };
        }
        addAndMakeVisible(keyLock);
        keyLock.setTooltip("Keep the selected key when generating new music.");
        keyLock.onClick=[this] {
            checkpoint();
            studio.settings.keyLocked=keyLock.getToggleState();
            studio.settings.key=std::max(0,key.getSelectedId()-1);
            studio.publish(false);
        };
        key.onChange=[this] {
            if (studio.workspace!=1 && studio.settings.keyLocked && key.getSelectedId()>0) {
                studio.settings.key=key.getSelectedId()-1;
                studio.publish(false);
            }
            updateTheory();
        };
        addAndMakeVisible(scaleLock);
        scaleLock.setTooltip("Keep the selected scale when generating new music.");
        scaleLock.onClick=[this] {
            checkpoint();
            studio.settings.scaleLocked=scaleLock.getToggleState();
            studio.settings.scale=std::max(0,scale.getSelectedId()-1);
            studio.publish(false);
        };
        scale.onChange=[this] {
            if (studio.workspace!=1 && studio.settings.scaleLocked && scale.getSelectedId()>0) {
                studio.settings.scale=scale.getSelectedId()-1;
                studio.publish(false);
            }
            updateTheory();
        };
        syncSettings();
        loop.setToggleState(true,dontSendNotification);
        loop.onClick = [this] { studio.loop.store(loop.getToggleState()); };
        const bool standalone=JUCEApplicationBase::isStandaloneApp();
        hostSync.setVisible(!standalone);
        if (standalone) {
            addAndMakeVisible(midiActivity);
            addAndMakeVisible(controllerProfiles);
            controllerProfiles.setTooltip("Choose a built-in controller profile or learn the first pad of a chromatic bank.");
            controllerProfiles.onClick=[this] { showControllerProfiles(); };
            midiActivity.setName("MIDI input activity");
            midiActivity.setJustificationType(Justification::centred);
            midiActivity.setColour(Label::backgroundColourId,Colour(0xe8101014));
            midiActivity.setColour(Label::textColourId,Colour(0xffefcf96));
            midiActivity.setText("MIDI IN  /  WAITING",dontSendNotification);
            midiActivity.setTooltip("Enable your controller in Options > Audio/MIDI Settings > Active MIDI Inputs.");
        }
        studio.drumPadHits.exchange(0,std::memory_order_relaxed);
        studio.chopPadHits.exchange(0,std::memory_order_relaxed);
        startTimerHz(30);
        hostSync.setTooltip("Follow the DAW playhead and transport. BPM follows the DAW automatically.");
        hostSync.onClick = [this] {
            const bool enabled=hostSync.getToggleState();
            studio.stopAudition(playbackScope());
            studio.hostSync.store(enabled);
        };
        addChildComponent(saveSynthPreset);
        saveSynthPreset.setTooltip("Save the current synth sound as a named preset.");
        saveSynthPreset.onClick=[this] { chooseSynthPreset(false); };
        addAndMakeVisible(dragMidi);
        addAndMakeVisible(dragAudio);
        dragMidi.setTooltip("Hold and drag the current pattern to your DAW, or click to save MIDI.");
        dragAudio.setTooltip("Hold and drag a rendered WAV to your DAW, or click to save audio.");
        dragMidi.exportDrag=[this] { dragExport(false); };
        dragAudio.exportDrag=[this] { dragExport(true); };
        dragMidi.onClick=[this] { selectFile(&midi); };
        dragAudio.onClick=[this] { selectFile(&wave); };
        generate.setColour(TextButton::buttonColourId,Colour(0xffb61f13));
        roll.beforeEdit = [this] { checkpoint(); };
        roll.regenerateBars = [this] {
            if (usesCloudMidiGeneration()) requestAiMidi("Recompose only the selected unlocked bars.");
            else generateSelectedBars();
        };
        undo.onClick = [this] { restoreHistory(history, future); };
        redo.onClick = [this] { restoreHistory(future, history); };
        if (studio.workspace==1) generate.setTooltip("Build an in-key progression from fixed chord intervals.");
        else if (!studio.isDemo() && (studio.isMidiWorkspace() || studio.workspace==6 || studio.workspace==11)) {
            generate.setTooltip("Generate MIDI. Right-click for optional Cloud AI setup.");
            generate.onOptions=[this] { openMidiConnection(); };
        }
        generate.onClick = [this] {
            if (isHiHatMaker()) { generateHatLanes(); return; }
            if (activeTab==13) return;
            if (usesCloudMidiGeneration()) { requestAiMidi("Compose a new phrase."); return; }
            if (studio.workspace==8 && activeTab==8) {
                const int mode=drumGenerateMode.getSelectedId();
                if (mode==2) {
                    buildDrumKit();
                    generate.hit();
                    return;
                }
                if (mode==3 && generationMask()!=0) {
                    checkpoint(true);
                    buildDrumKit(false);
                    generatePattern(1,-1,false,false,false,true,false);
                    return;
                }
                generatePattern(1,-1,false,false,false,true);
                return;
            }
            if (shouldGenerateSelectedBars()) { generateSelectedBars(); return; }
            if (showsStarterPage()) { generateStarterVariation(); return; }
            if (showsForgeLayers()) { forgeLayers.generateFrame(); return; }
            if (activeTab==17 && studio.workspace==17) { generateSynthSound(); return; }
            if (activeTab == 11 && midiGenerator.getSelectedId() == 1) {
                generateMidiArp();
                return;
            }
            if (activeTab == soundPromptTab) {
                buildPromptSound();
                return;
            }
            if (activeTab == granularTab) {
                granularView.generate(studio.workspace==17);
                return;
            }
            if (studio.workspace==6 && referenceSample!=File{}) { generateReferenceBass(); return; }
            if (activeTab != 19) {
                generatePattern(1);
                return;
            }
            if (chops.generateChops()) generate.hit();
        };
        regenerate.onClick = [this] {
            if (usesCloudMidiGeneration()) { requestAiMidi("Recompose the phrase, using a new rhythm and motif."); return; }
            if (activeTab==19) return;
            if (shouldGenerateSelectedBars()) { generateSelectedBars(); return; }
            if (isHiHatMaker()) { generateHatLanes(); return; }
            if (studio.workspace==6 && referenceSample!=File{}) { generateReferenceBass(); return; }
            if (activeTab==17) { regenerateSynth(); return; }
            const auto scope=scopeForTab();
            if (studio.workspace==11) { generateMidiArp(false); return; }
            if (activeTab==4 || activeTab==5 || scope!=bgp::midiRoles) {
                generatePattern(1,-1,false);
                return;
            }
            if (std::none_of(studio.pattern.begin(),studio.pattern.end(),[](auto n) {
                    return (bgp::midiRoles & bgp::roleBit(n.role))!=0;
                })) return;
            checkpoint();
            bgp::rearrangeMidi(studio.pattern,studio.settings.bars,generationMask());
            snapGeneratedMidi(studio.pattern,studio.settings.bars,roll.gridTicks,generationMask());
            studio.publish();
            generate.hit();
            roll.repaint();
            status.setText("MIDI rearranged in the original key and scale",dontSendNotification);
        };
        variation.onClick = [this] {
            if (usesCloudMidiGeneration()) { requestAiMidi("Write a distinct variation that develops the existing motif."); return; }
            if (activeTab==19) {
                if (chops.varyChops()) generate.hit();
                return;
            }
            if (shouldGenerateSelectedBars()) { generateSelectedBars(); return; }
            if (isHiHatMaker()) { generateHatLanes(true); return; }
            if (activeTab==17) { regenerateSynth(); return; }
            if (studio.workspace==6 && referenceSample!=File{}) { generateReferenceBass(true); return; }
            if (studio.workspace==11) generateMidiArp(false,true);
            else generatePattern(2 + uint32_t(parameters[8].getValue()),-1,false,false,true);
        };
        play.onClick = [this] {
            if (activeTab==19) {
                const auto host=studio.hostTempo.load();
                chops.playChops(host>0 ? host : studio.settings.tempo);
                return;
            }
            if (activeTab==granularTab) granularView.preview();
            else if (studio.workspace==17 && roll.editingRiff) {
                const int bank=studio.synthRiffBank.load();
                if (bank<Studio::customRiffBank || studio.userPhrase(bank).notes.empty()) return;
                studio.audition.store(bgp::roleBit(bgp::synth));
                studio.previewRiffRoot.store(studio.userPhrase(bank).root);
                status.setText(bank==Studio::songStarterBank ? "Playing Song Starter" : "Playing melody",dontSendNotification);
            } else startPlayback(playbackScope());
        };
        playAll.onClick = [this] {
            if (activeTab==19) { if (play.onClick) play.onClick(); }
            else startPlayback(bgp::allRoles);
        };
        stop.onClick = [this] { stopPlayback(); };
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
            button->onClick = [this,button] {
                if (activeTab==granularTab && button==&wave) granularView.exportWav();
                else selectFile(button);
            };
        setResizable(true,true);
        if (studio.pedalboard) {
            pedalView=std::make_unique<bgp::PedalboardView>(*studio.pedalboard,true);
            addChildComponent(*pedalView);
            pedalView->back.onClick=[this] {
                pedalView->setVisible(false);
                if (activeTab==granularTab) {
                    granularView.keyboardActive(true);
                    studio.granularKeyboardEnabled.store(true);
                }
            };
        } else if (!studio.isDemo() && !studio.canLiveLink()) {
            addAndMakeVisible(linkGroup);
            addAndMakeVisible(sendLink);
            addAndMakeVisible(receiveLink);
            linkGroup.addItemList({"Link A","Link B","Link C","Link D","Link E","Link F","Link G","Link H"},1);
            linkGroup.setSelectedId(studio.linkGroup,dontSendNotification);
            linkGroup.onChange=[this] { studio.linkGroup=linkGroup.getSelectedId(); };
            sendLink.onClick=[this] {
                const auto ok=bgp::SuiteLink::send(bgp::SuiteLink::location(linkGroup.getText()),studio.settings,studio.pattern);
                status.setText(ok ? "Musical context sent to "+linkGroup.getText() : "Could not send suite link",dontSendNotification);
            };
            receiveLink.onClick=[this] { receiveSuiteLink(); };
        }
        if (isDedicatedDrumEditor()) {
            playTop.setVisible(false);
            stopTop.setVisible(false);
            loopTop.setVisible(false);
        }
        const int designHeight=isDedicatedDrumEditor() ? 900 : 1000;
        setResizeLimits(640,designHeight*2/5,3200,designHeight*2);
       #if JUCE_MAC
        if (const auto* display=Desktop::getInstance().getDisplays().getPrimaryDisplay()) {
            const auto available=display->userArea;
            const auto scale=std::clamp(std::min(available.getWidth()/1600.0,
                                                 (available.getHeight()-72)/double(designHeight)),.4,1.);
            setSize(roundToInt(1600*scale),roundToInt(designHeight*scale));
        } else
       #endif
        setSize(1600,designHeight);
        if (studio.workspace==2) midiGenerator.setSelectedId(2,dontSendNotification);
        if (studio.workspace==19) {
            shownChopRecall=studio.chopRecall.load();
            auto [file,bank]=studio.currentChops();
            if (!bank.count) chops.setDefaultSliceCount(8);
            chops.restoreBank(bank,file);
        }
        if (studio.workspace==6) {
            addAndMakeVisible(bassVoice);
            addAndMakeVisible(bassReferenceMode);
            bassReferenceMode.addItemList({"Root Notes","Genre Pattern","Sustained Sub"},1);
            bassReferenceMode.setSelectedId(2,dontSendNotification);
            bassReferenceMode.setName("Bass from reference mode");
            addChildComponent(uploadedBassPatterns);
            uploadedBassPatterns.setName("Uploaded 808 patterns");
            uploadedBassPatterns.setTooltip("Select a MIDI pattern from the installed 808 bank, then press Generate.");
            sound.setVisible(false);
            addAndMakeVisible(basslineTab);
            addAndMakeVisible(eightOhEightTab);
            addChildComponent(bassSlideMode);
            addChildComponent(bassSlideTime);
            bassSlideMode.setName("808 glide mode");
            bassSlideMode.addItemList({"Glide: Auto (Drill)","Glide: On","Glide: Off"},1);
            bassSlideMode.onChange=[this] {
                checkpoint();
                studio.settings.bassSlideMode=std::max(0,bassSlideMode.getSelectedId()-1);
                bgp::addBassSlides(studio.settings,studio.pattern);
                studio.publish(false);
                roll.repaint();
            };
            bassSlideTime.setName("808 glide time");
            bassSlideTime.setSliderStyle(Slider::LinearHorizontal);
            bassSlideTime.setTextBoxStyle(Slider::TextBoxRight,false,64,23);
            bassSlideTime.setRange(40,240,1);
            bassSlideTime.setTextValueSuffix(" ms");
            bassSlideTime.onValueChange=[this] {
                studio.settings.bassSlideMs=int(bassSlideTime.getValue());
                studio.publish(false);
            };
            constexpr std::array<int,4> minimum{-100,10,0,0};
            constexpr std::array<int,4> maximum{100,100,100,150};
            for (size_t i=0;i<bassKnobs.size();++i) {
                auto& knob=bassKnobs[i];
                knob.setName(bassKnobLabels[i]);
                knob.setTooltip("Bass "+String(bassKnobLabels[i]).toLowerCase());
                knob.setSliderStyle(Slider::RotaryHorizontalVerticalDrag);
                knob.setTextBoxStyle(Slider::NoTextBox,false,0,0);
                knob.setRange(minimum[i],maximum[i],1);
                knob.setDoubleClickReturnValue(true,bgp::Settings{}.*bassKnobFields[i]);
                knob.onValueChange=[this,i] {
                    studio.settings.*bassKnobFields[i]=int(bassKnobs[i].getValue());
                    studio.publish(false);
                };
                addAndMakeVisible(knob);
            }
            basslineTab.onClick=[this] { selectBassMode(false); };
            eightOhEightTab.onClick=[this] { selectBassMode(true); };
            bassVoice.setName("Bass sound");
            bassVoice.onChange=[this] {
                if (const auto choice=bassVoice.getSelectedId(); choice>0) {
                    studio.settings.bassVoicing=choice==1 ? bgp::automaticGenreBass : choice-2;
                    studio.publish(false);
                }
            };
            syncBassTab();
        }
        selectTab(studio.initialTab(),false);
        if (studio.workspace<0) {
            addAndMakeVisible(rackView);
            rackView.onClick=[this] { setRackView(!compactRack); };
            setRackView(true);
        }
    }
    ~Editor() override {
        closingEditor=true;
        closePersonalLibrary();
        stopTimer();
        if (forgeSkinDialog) forgeSkinDialog->exitModalState(0);
        if (aiDrumStream) aiDrumStream->cancel();
        if (aiMidiStream) aiMidiStream->cancel();
        chooser.reset();
        granularView.shutdown();
        chops.shutdown();
        synthKeys.allNotesOff(0);
        synthKeys.removeListener(this);
        studio.chopWorkspace.store(studio.workspace==19);
        studio.granularPlaying.store(false);
        studio.granularKeyboardEnabled.store(false);
        granularView.keyboardActive(false);
        genreBrowser.setModel(nullptr);
        setLookAndFeel(nullptr);
    }
    bool keyPressed(const KeyPress& pressed) override {
        if (pressed.getKeyCode()!=KeyPress::escapeKey || !isHiHatMaker()) return false;
        changeDrumLaneBank(lastDrumPadBank);
        return true;
    }
    void loadSynthOneShot(const File& file) {
        String error;
        if (!studio.setSynthOneShot(file,error,[this] { checkpoint(); })) {
            status.setText(error,dontSendNotification);
            return;
        }
        auto& patch=studio.settings;
        selectedFactory=-1;
        studio.publishForgeLayers(nullptr);
        patch.synthPatch.enabled=false;
        patch.promptPatch={};
        patch.synthVariation=0;
        studio.matchSynthPresetLevel();
        studio.publish(false);
        studio.audition.store(bgp::roleBit(bgp::synth));
        studio.previewSynth.store(true);
        presetWaveform.repaint();
        synthDesigner.sync(patch.synthPatch);
        status.setText("Sample: "+file.getFileName(),dontSendNotification);
    }

    bool isInterestedInFileDrag(const StringArray& files) override {
        if (showsForgeLayers()) return forgeLayers.isInterestedInFileDrag(files);
        if (showsStarterPage())
            return !studio.isDemo() && files.size()==1 && File::isAbsolutePath(files[0]) &&
                   File(files[0]).hasFileExtension("mid;midi");
        if (studio.workspace==17 && (activeTab==granularTab || activeTab==17))
            return files.size()==1 && File::isAbsolutePath(files[0]) && File(files[0]).existsAsFile();
        if (isHiHatMaker())
            return !studio.isDemo() && files.size()==1 && File::isAbsolutePath(files[0])
                && File(files[0]).hasFileExtension("wav;aif;aiff;mid;midi");
        if (activeTab==19)
            return !studio.isDemo() && files.size()==1 && File::isAbsolutePath(files[0])
                && (File(files[0]).isDirectory() || (File(files[0]).existsAsFile()
                    && File(files[0]).hasFileExtension("wav;aif;aiff;mp3;flac;ogg")));
        if (studio.workspace==8 && files.size()==1 && File::isAbsolutePath(files[0]) && File(files[0]).isDirectory())
            return true;
        return !studio.isDemo() && (!pedalView || !pedalView->isVisible()) && activeTab!=7 && files.size() == 1 && File::isAbsolutePath(files[0])
            && (File(files[0]).hasFileExtension("wav;aif;aiff") ||
               ((studio.workspace==1 || usesReferenceSample(activeTab) || isSynthWorkspace()) &&
                    File(files[0]).hasFileExtension("mid;midi")));
    }
    void fileDragEnter(const StringArray&,int,int) override {
        sampleDrop.setColour(TextButton::buttonColourId,Colour(0xff790c09));
    }
    void fileDragExit(const StringArray&) override {
        sampleDrop.setColour(TextButton::buttonColourId,Colour(0xff171717));
    }
    void filesDropped(const StringArray& files,int x,int y) override {
        if (studio.isDemo()) return;
        fileDragExit(files);
        if (!isInterestedInFileDrag(files)) return;
        if (showsForgeLayers()) {
            forgeLayers.filesDropped(files,x,y);
            return;
        }
        if (isHiHatMaker()) {
            const File input(files[0]);
            if (input.hasFileExtension("mid;midi")) importHatMidi(input);
            else importHatOneShot(input);
            return;
        }
        if (activeTab!=granularTab && isSynthWorkspace() && File(files[0]).hasFileExtension("mid;midi")) {
            loadSynthRiff(File(files[0]));
            return;
        }
        if (activeTab == granularTab) {
            granularView.load(File(files[0]));
            return;
        }
        if (studio.workspace==17 && activeTab==17) {
            loadSynthOneShot(File(files[0]));
            return;
        }
        if (activeTab == 19) {
            chops.load(File(files[0]));
            return;
        }
        if (studio.workspace==8 && File(files[0]).isDirectory()) {
            openDrumSounds(File(files[0]));
            return;
        }
        for (int pad=0; pad<16; ++pad)
            if (!File(files[0]).hasFileExtension("mid;midi") && workspace==2 && pads[pad].getBounds().contains(x,y)) {
                selectDrumPad(pad);
                importPad(File(files[0]),pad);
                return;
            }
        loadReference(File(files[0]));
    }
    bool hasRhythmRack() const {
        return studio.workspace==6 || studio.workspace==8 || studio.workspace==19;
    }
    bool hasMidiRack() const {
        return studio.workspace==2 || studio.workspace==Studio::melodyWorkspace ||
               studio.workspace==1 || studio.workspace==11;
    }
    bool rackLayoutActive() const {
        return compactRack && (hasMidiRack() ? workspace==0 :
                              hasRhythmRack() ? activeTab==studio.initialTab() : studio.workspace<0 && activeTab==0);
    }
    void setRackView(bool enabled) {
        compactRack=enabled;
        rackView.setButtonText(enabled ? "Full Controls" : "Rack View");
        if (studio.workspace<0) masterStrip.gain.setSliderStyle(
            enabled ? Slider::LinearVertical : Slider::RotaryHorizontalVerticalDrag);
        if (enabled && studio.workspace<0) {
            arrangementMode.setToggleState(true,dontSendNotification);
            setWorkspace(workspace);
        }
        setResizeLimits(800,enabled ? 240 : 500,3200,2000);
        setSize(getWidth(),enabled ? (hasRhythmRack() ? 340 : 450) : (isDedicatedDrumEditor() ? 900 : 1000));
        resized();
        repaint();
    }
    Rectangle<int> rackBounds(Rectangle<int> area) const {
        return area.toFloat().transformedBy(AffineTransform::scale(getWidth()/1600.f,getHeight()/450.f))
                    .getSmallestIntegerContainer();
    }
    void paintCompactRack(Graphics& g) {
        Graphics::ScopedSaveState clip(g);
        g.addTransform(AffineTransform::scale(getWidth()/1600.f,getHeight()/450.f));
        panel(g,{5,5,1590,440});
        g.setColour(look.accent.withAlpha(.85f));
        g.fillRoundedRectangle(Rectangle<float>(1578,20,7,408),2.f);
        if (hasMidiRack()) {
            bgp::drawRingsidePlate(g,{22,12,322,424});
            Path face;
            face.startNewSubPath(16,15);
            face.lineTo(326,15);
            face.lineTo(253,303);
            face.lineTo(16,335);
            face.closeSubPath();
            ColourGradient coating(Colour(0xff25201b),18,16,Colour(0xff100e0d),290,331,false);
            g.setGradientFill(coating);
            g.fillPath(face);
            panel(g,{353,50,1229,380});
            bgp::drawRackWordmark(g,{66,18,200,28},look.accent);
            bgp::drawPluginTitle(g,studio.productName.fromFirstOccurrenceOf(" ",false,false).toUpperCase(),
                                 {29,54,270,88},47.f,Colour(0xfff3dcb3),look.accent,true);
            caption(g,"OUT",{309,402,36,20},10);
            if (showsReferenceWaveform()) {
                Graphics::ScopedSaveState strip(g);
                g.addTransform(AffineTransform::translation(-240,-837).scaled(1215.f/1338,39.f/45).translated(360,339));
                drawReferenceWaveform(g);
            }
            return;
        }
        if (hasRhythmRack()) {
            bgp::drawRingsidePlate(g,{20,10,380,430});
            Path face;
            face.startNewSubPath(17,14);
            face.lineTo(387,14);
            face.lineTo(308,296);
            face.lineTo(17,296);
            face.closeSubPath();
            g.setColour(Colour(0xff151411));
            g.fillPath(face);
            bgp::drawRackWordmark(g,{25,25,177,27},look.accent);
            const auto title=studio.workspace==8 && isHiHatMaker() ? String("HATROLL")
                : studio.productName.fromFirstOccurrenceOf(" ",false,false).toUpperCase();
            bgp::drawPluginTitle(g,title,{22,67,181,146},40.f,Colour(0xfff3dcb3),look.accent,true);
            caption(g,"OUTPUT",{309,392,68,20},11);
            panel(g,{414,49,1168,380});
            if (studio.workspace==6) {
                panel(g,{1165,10,413,109});
                for (size_t i=0;i<bassKnobLabels.size();++i)
                    caption(g,bassKnobLabels[i],{1170+int(i)*101,12,94,22},16);
            }
            return;
        }
        bgp::drawRingsidePlate(g,{31,10,250,430});
        g.setColour(Colour(0xff181410));
        Path blackPlate;
        blackPlate.startNewSubPath(10,11);
        blackPlate.lineTo(243,11);
        blackPlate.lineTo(175,128);
        blackPlate.lineTo(10,128);
        blackPlate.closeSubPath();
        g.fillPath(blackPlate);
        bgp::drawRackWordmark(g,{28,17,195,27},look.accent);
        bgp::drawPluginTitle(g,"STUDIO",{17,53,214,66},48.f,Colour(0xfff3dcb3),look.accent,true);
        Graphics::ScopedSaveState timeline(g);
        g.addTransform(AffineTransform::translation(-242,-508)
                 .scaled(1292.f/1336.f,245.f/185.f).translated(293,47));
        paintStudioArrangement(g);
    }
    void layoutCompactRack() {
        for (auto* item : getChildren())
            if (dynamic_cast<ResizableCornerComponent*>(item)==nullptr &&
                item!=&personalLibraryButton && item!=personalLibrary.get()) item->setBounds({});
        auto put=[this](Component& control,Rectangle<int> bounds) { control.setBounds(rackBounds(bounds)); };
        if (hasMidiRack()) {
            layoutMidiRack();
            return;
        }
        if (hasRhythmRack()) {
            layoutRhythmRack();
            return;
        }
        put(generate,{21,96,228,233});
        put(play,{30,333,64,40}); put(stop,{100,333,64,40}); put(loop,{170,333,76,40});
        put(rackView,{44,391,181,36});
        rackView.toFront(false);
        put(bars,{1314,12,123,28}); put(tempo,{1444,12,130,28});
        put(master,{234,375,59,54});
        auto area=rackBounds({293,300,1292,130});
        masterStrip.setCompact(true);
        masterStrip.setBounds(area.removeFromRight(area.getWidth()/8).reduced(2,0));
        groupStrip.setBounds({});
        mixerViewport.setBounds(area);
        const auto width=area.getWidth()/bgp::tracks;
        mixerViewport.setViewPosition(0,0);
        mixerBank.setSize(width*bgp::tracks,area.getHeight());
        for (int i=0;i<bgp::tracks;++i) {
            mixer[i].setCompact(true);
            mixer[i].setBounds(i*width,0,width,area.getHeight());
        }
    }

    bool showsStarterPage() const {
        return studio.workspace==17 && activeTab==17 && synthRollToggle.getToggleState();
    }

    using ForgeFinish=bgp::StudioLook::PanelFinish;
    struct ForgeSkin {
        String name;
        Colour accent, chassis;
        ForgeFinish finish=ForgeFinish::original;
        int layout=0;
        Image background;
        String imageFile;
    };
    static StringArray forgeLayoutNames() {
        return {"Classic","Right Console","Keys First","Stage","Studio Desk","Split Console"};
    }
    size_t factoryForgeSkinCount=0;
    static constexpr size_t maxCustomForgeSkins=32;
    std::vector<ForgeSkin> forgeSkins;
    ComboBox forgeSkin;
    TextButton makeForgeSkin{"Skin Maker"};
    Colour forgeChassis;
    ForgeFinish forgeFinish=ForgeFinish::original;
    int forgeLayout=0;
    Image forgeBackground;
    Component::SafePointer<AlertWindow> forgeSkinDialog;
    static File forgeSkinImages() { return forgeSkinFile().getSiblingFile("forge-skin-images"); }
    static File forgeSkinFile() {
        return Studio::libraryLocationFile().getSiblingFile("forge-skins.xml");
    }
    void applyForgeSkin(int id) {
        if (!isPositiveAndBelow(id-1,int(forgeSkins.size()))) return;
        applyForgeLook(forgeSkins[size_t(id-1)]);
    }
    void applyForgeLook(const ForgeSkin& skin) {
        forgeLayout=skin.layout;
        forgeBackground=skin.background;
        forgeChassis=skin.chassis;
        forgeFinish=skin.finish;
        look.setAccent(skin.accent);
        generate.setAccent(skin.accent);
        sendLookAndFeelChange();
        if (getWidth()>0) resized();
        repaint();
    }
    bool saveForgeSkins(int selected,bool saveColors=false) const {
        InterProcessLock lock("HITMAKER FORGE skin settings");
        const InterProcessLock::ScopedLockType locked(lock);
        if (!locked.isLocked()) return false;
        const auto file=forgeSkinFile();
        auto data=XmlDocument::parse(file);
        if (!data || !data->hasTagName("ForgeSkins")) data=std::make_unique<XmlElement>("ForgeSkins");
        const auto& skin=forgeSkins[size_t(selected-1)];
        data->setAttribute("selected",skin.name);
        if (saveColors) {
            XmlElement* entry=nullptr;
            for (auto* item:data->getChildIterator())
                if (item->hasTagName("Skin") && item->getStringAttribute("name").equalsIgnoreCase(skin.name)) {
                    entry=item;
                    break;
                }
            if (!entry) {
                if (size_t(data->getNumChildElements())>=maxCustomForgeSkins) return false;
                entry=data->createNewChildElement("Skin");
            }
            entry->setAttribute("name",skin.name);
            entry->setAttribute("accent",skin.accent.toString());
            entry->setAttribute("chassis",skin.chassis.toString());
            entry->setAttribute("finish",int(skin.finish));
            entry->setAttribute("layout",skin.layout);
            entry->setAttribute("image",skin.imageFile);
        }
        return file.getParentDirectory().createDirectory().wasOk() && data->writeTo(file);
    }
    void setupForgeSkins() {
        forgeSkins={{"Forge Orange",Colour(0xffff7828),{}},
                    {"Midnight Blue",Colour(0xff58aaff),Colour(0xff14243d)},
                    {"Ultraviolet",Colour(0xffb991ff),Colour(0xff2d1b3e)},
                    {"Forest Jade",Colour(0xff54e4b1),Colour(0xff17372c)},
                    {"Black & Gold",Colour(0xffe8bc69),Colour(0xff322819)},
                    {"Ice Alloy",Colour(0xff9fe3ff),Colour(0xff64788c),ForgeFinish::brushed,1},
                    {"Copper Oxide",Colour(0xfff4a579),Colour(0xff176054),ForgeFinish::brushed,2},
                    {"Cherry Smoke",Colour(0xffffc6ad),Colour(0xff741e32),ForgeFinish::satin,3},
                    {"After Hours",Colour(0xfffc75da),Colour(0xff272463),ForgeFinish::carbon,4},
                    {"Signal Lime",Colour(0xffd3ff56),Colour(0xff303730),ForgeFinish::carbon,5},
                    {"Desert Radio",Colour(0xffffcd75),Colour(0xff755f42),ForgeFinish::satin}};
        factoryForgeSkinCount=forgeSkins.size();
        String selected;
        if (const auto data=XmlDocument::parse(forgeSkinFile()); data && data->hasTagName("ForgeSkins")) {
            selected=data->getStringAttribute("selected");
            for (auto* item:data->getChildIterator()) {
                if (!item->hasTagName("Skin") || forgeSkins.size()>=factoryForgeSkinCount+maxCustomForgeSkins) continue;
                const auto name=item->getStringAttribute("name").trim().substring(0,40);
                const auto accent=Colour::fromString(item->getStringAttribute("accent"));
                const auto chassis=Colour::fromString(item->getStringAttribute("chassis"));
                if (name.isNotEmpty() && accent.isOpaque() && chassis.isOpaque() &&
                    std::none_of(forgeSkins.begin(),forgeSkins.end(),[&](const auto& skin) { return skin.name.equalsIgnoreCase(name); }))
                {
                    ForgeSkin skin{name,accent,chassis,ForgeFinish(jlimit(0,3,item->getIntAttribute("finish"))),
                                   jlimit(0,5,item->getIntAttribute("layout"))};
                    const auto filename=item->getStringAttribute("image");
                    if (filename.endsWithIgnoreCase(".png") && !filename.containsAnyOf("/\\:")) {
                        skin.imageFile=filename;
                        skin.background=ImageFileFormat::loadFrom(forgeSkinImages().getChildFile(filename));
                    }
                    forgeSkins.push_back(std::move(skin));
                }
            }
        }
        int id=1;
        for (size_t i=0;i<forgeSkins.size();++i) {
            forgeSkin.addItem(forgeSkins[i].name,int(i)+1);
            if (forgeSkins[i].name==selected) id=int(i)+1;
        }
        forgeSkin.setName("FORGE skin");
        addAndMakeVisible(forgeSkin);
        addAndMakeVisible(makeForgeSkin);
        forgeSkin.setSelectedId(id,dontSendNotification);
        applyForgeSkin(id);
        forgeSkin.onChange=[this] {
            const int next=forgeSkin.getSelectedId();
            if (!isPositiveAndBelow(next-1,int(forgeSkins.size()))) return;
            applyForgeSkin(next);
            if (!saveForgeSkins(next)) status.setText("Could not remember the selected skin.",dontSendNotification);
        };
        makeForgeSkin.onClick=[this] { showForgeSkinMaker(); };
    }
    void showForgeSkinMaker() {
        if (forgeSkinDialog) return;
        struct Pickers final : Component {
            Label accentLabel,chassisLabel,imageLabel;
            ComboBox finish,layout;
            TextButton browse{"Upload Picture"},remove{"Remove Picture"},apply{"Apply"};
            std::unique_ptr<FileChooser> chooser;
            Image background;
            String imageFile;
            static constexpr int pickerFlags() {
                return ColourSelector::showColourAtTop | ColourSelector::showSliders | ColourSelector::showColourspace;
            }
            ColourSelector accent{pickerFlags()},chassis{pickerFlags()};
            explicit Pickers(const ForgeSkin& initial) : background(initial.background),imageFile(initial.imageFile) {
                finish.setName("Chassis finish");
                finish.addItemList({"Original Metal","Satin","Brushed Metal","Carbon Weave"},1);
                finish.setSelectedId(int(initial.finish)+1,dontSendNotification);
                layout.setName("Forge layout");
                layout.addItemList(forgeLayoutNames(),1);
                layout.setSelectedId(initial.layout+1,dontSendNotification);
                accentLabel.setText("Accent and Generate bell",dontSendNotification);
                chassisLabel.setText("Chassis",dontSendNotification);
                imageLabel.setText(background.isValid() ? "Custom picture" : "No picture selected",dontSendNotification);
                accent.setName("Accent and Generate bell colour");
                chassis.setName("Chassis colour");
                for (auto* child:std::initializer_list<Component*>{&accentLabel,&chassisLabel,&accent,&chassis,
                        &finish,&layout,&browse,&remove,&apply,&imageLabel})
                    addAndMakeVisible(child);
                accent.setCurrentColour(initial.accent);
                chassis.setCurrentColour(initial.chassis.isTransparent() ? Colour(0xff27272a) : initial.chassis);
                browse.onClick=[this] { choosePicture(); };
                remove.onClick=[this] {
                    background={};
                    imageFile.clear();
                    imageLabel.setText("No picture selected",dontSendNotification);
                };
                setSize(620,388);
            }
            ForgeSkin skin(String name) const {
                return {std::move(name),accent.getCurrentColour().withAlpha(1.f),chassis.getCurrentColour().withAlpha(1.f),
                        ForgeFinish(finish.getSelectedId()-1),layout.getSelectedId()-1,background,imageFile};
            }
            void choosePicture() {
                chooser=std::make_unique<FileChooser>("Choose a Forge background",File{},"*.png;*.jpg;*.jpeg");
                const SafePointer<Pickers> safe(this);
                chooser->launchAsync(FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles,
                    [safe](const FileChooser& dialog) {
                        if (!safe || dialog.getResult()==File{}) return;
                        const auto file=dialog.getResult();
                        const auto pic=file.getSize()<=12000000 ? ImageFileFormat::loadFrom(file) : Image{};
                        if (!pic.isValid()) {
                            safe->imageLabel.setText("Choose a readable PNG or JPG under 12 MB",dontSendNotification);
                            return;
                        }
                        const float scale=std::min(1.f,1600.f/std::max(pic.getWidth(),pic.getHeight()));
                        safe->background=pic.rescaled(std::max(1,roundToInt(pic.getWidth()*scale)),
                                                       std::max(1,roundToInt(pic.getHeight()*scale)));
                        safe->imageFile.clear();
                        safe->imageLabel.setText(file.getFileName(),dontSendNotification);
                    });
            }
            void resized() override {
                auto area=getLocalBounds();
                auto buttons=area.removeFromBottom(34).reduced(5,3);
                browse.setBounds(buttons.removeFromLeft(124));
                remove.setBounds(buttons.removeFromLeft(124).reduced(3,0));
                apply.setBounds(buttons.removeFromRight(94));
                imageLabel.setBounds(buttons.reduced(4,0));
                auto choices=area.removeFromBottom(33).reduced(5,3);
                layout.setBounds(choices.removeFromLeft(choices.getWidth()/2).reduced(3,0));
                finish.setBounds(choices.reduced(3,0));
                auto left=area.removeFromLeft(getWidth()/2).reduced(5);
                auto right=area.reduced(5);
                accentLabel.setBounds(left.removeFromTop(24));
                chassisLabel.setBounds(right.removeFromTop(24));
                accent.setBounds(left);
                chassis.setBounds(right);
            }
        };
        const int id=std::max(1,forgeSkin.getSelectedId());
        auto* dialog=new AlertWindow("FORGE Skin Maker","Choose a layout, colors, and a background picture.",
                                     MessageBoxIconType::NoIcon,this);
        forgeSkinDialog=dialog;
        dialog->addTextEditor("name",id>int(factoryForgeSkinCount) ? forgeSkin.getText() : String(),"Skin name");
        auto* pickers=new Pickers(forgeSkins[size_t(id-1)]);
        const Component::SafePointer<Editor> safe(this);
        pickers->apply.onClick=[safe,pickers] { if (safe && !safe->closingEditor) safe->applyForgeLook(pickers->skin({})); };
        dialog->addCustomComponent(pickers);
        dialog->addButton("Save Skin",1);
        dialog->addButton("Cancel",0);
        dialog->enterModalState(true,ModalCallbackFunction::create([safe,dialog,pickers,id](int choice) {
            if (safe && !safe->closingEditor) {
                safe->forgeSkinDialog=nullptr;
                safe->applyForgeSkin(id);
                if (choice==1)
                    safe->saveCustomForgeSkin(pickers->skin(dialog->getTextEditorContents("name").trim().substring(0,40)));
            }
            dialog->removeCustomComponent(0);
            delete pickers;
        }),true);
    }
    void saveCustomForgeSkin(ForgeSkin skin) {
        if (skin.name.isEmpty()) {
            status.setText("Enter a name for the custom skin.",dontSendNotification);
            return;
        }
        auto existing=std::find_if(forgeSkins.begin(),forgeSkins.end(),[&](const auto& item) {
            return item.name.equalsIgnoreCase(skin.name);
        });
        const auto index=size_t(existing-forgeSkins.begin());
        if (index<factoryForgeSkinCount || (existing==forgeSkins.end() && forgeSkins.size()>=factoryForgeSkinCount+maxCustomForgeSkins)) {
            status.setText(index<factoryForgeSkinCount ? "Choose a name different from the factory skins."
                                   : "Edit an existing custom skin to save more colors.",dontSendNotification);
            return;
        }
        File newPicture;
        if (skin.background.isValid() && skin.imageFile.isEmpty()) {
            const auto folder=forgeSkinImages();
            if (folder.createDirectory().failed()) {
                status.setText("Could not create the skin picture folder.",dontSendNotification);
                return;
            }
            newPicture=folder.getChildFile(Uuid().toString()+".png");
            auto stream=newPicture.createOutputStream();
            if (!stream || !PNGImageFormat().writeImageToStream(skin.background,*stream)) {
                stream.reset();
                newPicture.deleteFile();
                status.setText("Could not save the skin picture.",dontSendNotification);
                return;
            }
            skin.imageFile=newPicture.getFileName();
        }
        const bool isNew=existing==forgeSkins.end();
        const auto previous=isNew ? ForgeSkin{} : *existing;
        if (isNew) forgeSkins.push_back(skin);
        else *existing=skin;
        const int id=int(index)+1;
        if (!saveForgeSkins(id,true)) {
            if (isNew) forgeSkins.pop_back();
            else forgeSkins[index]=previous;
            if (newPicture!=File{}) newPicture.deleteFile();
            status.setText("Could not save the custom skin.",dontSendNotification);
            return;
        }
        if (isNew) forgeSkin.addItem(skin.name,id);
        else forgeSkin.changeItemText(id,skin.name);
        forgeSkin.setSelectedId(id,dontSendNotification);
        applyForgeSkin(id);
        status.setText("Saved skin: "+skin.name,dontSendNotification);
    }

    enum ForgePanel { browserPanel, transportPanel, generatePanel, editorPanel, keysPanel };
    Rectangle<int> forgeRect(Rectangle<int> box,int group=-1) const {
        if (forgeLayout==0 || activeTab==granularTab || box.isEmpty()) return box;
        if (group<0) {
            if (box.getCentreY()<61) return box;
            group=box.getX()<300 ? browserPanel : box.getCentreY()<280 ? transportPanel
                : box.getCentreY()>=790 ? keysPanel : editorPanel;
        }
        static const std::array<Rectangle<int>,5> reference{{
            {13,65,282,920},{300,65,985,215},{1290,57,294,231},{300,280,1284,509},{300,785,1284,201}
        }};
        static const std::array<std::array<Rectangle<int>,5>,5> layout{{
            // Right Console
            {{{1286,65,298,921},{256,65,1023,211},{14,62,235,215},{14,283,1265,503},{14,793,1265,193}}},
            // Keys First
            {{{14,65,282,921},{303,258,984,193},{1292,253,292,204},{303,456,1281,530},{303,65,1281,186}}},
            // Stage
            {{{14,271,282,512},{303,65,1281,199},{40,63,230,201},{303,270,1281,512},{14,789,1570,197}}},
            // Studio Desk
            {{{14,258,325,728},{14,65,1269,185},{1290,60,294,190},{346,255,1238,522},{346,784,1238,202}}},
            // Split Console
            {{{1273,65,311,709},{14,643,1252,147},{1293,780,271,206},{14,65,1252,570},{14,796,1252,190}}}
        }};
        const auto from=reference[size_t(group)];
        const auto to=layout[size_t(forgeLayout-1)][size_t(group)];
        const auto x=[&](int edge) { return to.getX()+roundToInt((edge-from.getX())*double(to.getWidth())/from.getWidth()); };
        const auto y=[&](int edge) { return to.getY()+roundToInt((edge-from.getY())*double(to.getHeight())/from.getHeight()); };
        return {x(box.getX()),y(box.getY()),x(box.getRight())-x(box.getX()),y(box.getBottom())-y(box.getY())};
    }

    void paintFullSynth(Graphics& g) {
        const auto accent=workstationAccent();
        bgp::StudioLook::workstationPanel(g,{5,5,1590,990},accent,forgeChassis,forgeFinish);
        if (forgeBackground.isValid()) {
            Graphics::ScopedSaveState imageState(g);
            g.reduceClipRegion(Rectangle<int>{14,64,1572,919});
            g.setOpacity(.56f);
            g.drawImageWithin(forgeBackground,14,64,1572,919,RectanglePlacement::fillDestination);
        }
        const auto drawPanel=[&](Rectangle<int> box,int group=-1) {
            const auto area=forgeRect(box,group).toFloat();
            if (!forgeBackground.isValid()) {
                panel(g,area);
                return;
            }
            g.setColour(Colour(0xff101216).withAlpha(.62f));
            g.fillRoundedRectangle(area,8.f);
            g.setColour(accent.withAlpha(.34f));
            g.drawRoundedRectangle(area.reduced(.5f),8.f,1.f);
        };
        const auto drawCaption=[&](const String& label,Rectangle<int> box,int size,
                                   Justification alignment=Justification::centred) {
            caption(g,label,forgeRect(box),size,alignment);
        };
        bgp::drawWorkstationMasthead(g,{0,0,1600,61},"FORGE",accent);
        drawPanel({13,65,282,720},browserPanel);
        drawPanel({302,65,983,215},transportPanel);
        drawPanel({302,788,1282,198},keysPanel);
        if (activeTab!=granularTab) {
            bgp::StudioLook::railArtwork(g,forgeRect({305,267,980,15},transportPanel).toFloat(),accent);
            bgp::StudioLook::diagonalHousing(g,forgeRect({1290,64,294,224},generatePanel).toFloat(),accent);
        }
        if (!showsStarterPage()) drawCaption("FACTORY PRESETS",{27,107,248,29},19,Justification::centredLeft);
        if (activeTab==granularTab) {
            drawCaption("OUTPUT",{1450,112,94,17},12);
            return;
        }
        if (showsForgeLayers()) {
            drawPanel({300,280,1284,501});
            drawCaption("OUTPUT",{1174,181,112,20},14);
            return;
        }
        if (showsStarterPage()) {
            drawPanel({300,293,1284,489});
            drawCaption("BEAT STARTERS",{30,117,234,30},22,Justification::centredLeft);
            drawCaption("PIANO ROLL",{313,298,181,31},20,Justification::centredLeft);
            const auto& phrase=studio.userPhrase(studio.synthRiffBank.load());
            const auto selection=riffTakeMenu.getSelectedId();
            const auto title=studio.synthRiffBank.load()==Studio::songStarterBank && isPositiveAndBelow(selection-1,int(bgp::songStarterClips.size()))
                ? starterName(selection-1) : String("Imported Melody");
            constexpr std::array<const char*,12> pitchNames{"C","C#","D","D#","E","F","F#","G","G#","A","A#","B"};
            drawCaption(title.toUpperCase(),{314,112,307,44},31,Justification::centredLeft);
            drawCaption(String(phrase.bpm)+" BPM   •   "+String(phrase.bars)+" BARS   •   ROOT "+pitchNames[size_t(jlimit(0,127,phrase.root)%12)],
                    {315,161,360,26},15,Justification::centredLeft);
            drawCaption("ONE-KEY CHORDS",{718,131,321,28},18,Justification::centredLeft);
            drawCaption("OUTPUT",{176,793,110,18},14);
            return;
        }
        drawPanel({300,610,1284,71});
        drawPanel({300,685,1284,99});
        drawCaption("ONE-KEY CHORDS",{317,687,365,23},17,Justification::centredLeft);
        drawCaption("OUTPUT",{1460,690,110,20},14);
    }

    static int forgeEffectMix(const bgp::SynthRackSettings& rack,size_t effect) {
        return effect<rack.wet.size() ? rack.wet[effect] : rack.atmosphere[3];
    }

    static void setForgeEffect(bgp::SynthRackSettings& rack,size_t effect,bool enabled) {
        auto& mix=effect<rack.wet.size() ? rack.wet[effect] : rack.atmosphere[3];
        mix=enabled ? jmax(mix, effect==bgp::SynthRackSettings::distortion ? 16 : 25) : 0;
    }

    static void preserveForgeEffectSelection(const bgp::SynthRackSettings& previous,bgp::SynthRackSettings& next) {
        for (size_t effect=0;effect<=next.wet.size();++effect)
            if (!forgeEffectMix(previous,effect) || !forgeEffectMix(next,effect))
                setForgeEffect(next,effect,forgeEffectMix(previous,effect)>0);
    }

    void syncSynthRack(const bgp::SynthRackSettings& rack) {
        bool all=true;
        for (size_t i=0;i<forgeFx.size();++i) {
            const bool enabled=forgeEffectMix(rack,i)>0;
            forgeFx[i].setToggleState(enabled,dontSendNotification);
            all=all && enabled;
        }
        forgeAllFx.setToggleState(all,dontSendNotification);
        synthRackView.sync(rack);
        forgeGrain.sync(rack);
    }

    std::optional<bgp::PersonalLibraryView::Kind> personalLibraryCategory() const {
        using Kind=bgp::PersonalLibraryView::Kind;
        if (studio.workspace==8) return Kind::drums;
        if (studio.workspace==17) return Kind::oneShots;
        if (studio.workspace==19) return Kind::samples;
        if (studio.isMidiWorkspace() || studio.workspace==6 || studio.workspace==11) return Kind::midi;
        return std::nullopt;
    }

    void layoutPersonalLibrary() {
        if (!personalLibraryCategory()) return;
        personalLibraryButton.setBounds(studio.workspace==17 ? scaled({1035,14,119,32})
            : rackLayoutActive() ? rackBounds({294,12,108,34}) : scaled({260,17,107,31}));
        if (personalLibrary) {
            personalLibrary->setBounds(getLocalBounds().withSizeKeepingCentre(
                std::min(740,getWidth()-30),std::min(490,getHeight()-26)));
            if (personalLibrary->isVisible()) personalLibrary->toFront(false);
        }
    }

    void closePersonalLibrary() {
        if (personalLibrary) personalLibrary->setVisible(false);
        if (personalPreview) studio.previewLoopFlip({},true);
        personalPreview=false;
    }

    void openPersonalLibrary() {
        using Kind=bgp::PersonalLibraryView::Kind;
        const auto kind=personalLibraryCategory();
        if (!kind) return;
        if (!personalLibrary) {
            const auto shared=Studio::libraryLocationFile().getSiblingFile(
                "personal-library-"+String(int(*kind))+".txt");
            auto settingsFile=shared;
            File defaultFolder;
            if (*kind==Kind::midi) {
                String category;
                switch (studio.workspace) {
                    case 1: category="Chords"; break;
                    case Studio::melodyWorkspace: category="Melody"; break;
                    case 11: category="Arp"; break;
                    default: break;
                }
                if (category.isNotEmpty()) {
                    settingsFile=shared.getSiblingFile("personal-library-midi-"+category.toLowerCase()+".txt");
                    const auto content=bgp::contentRoot();
                    if (content!=File{}) {
                        const auto candidate=content.getChildFile("MIDIs/Starter Library").getChildFile(category);
                        if (candidate.isDirectory()) defaultFolder=candidate;
                    }
                    for (const auto& root:Studio::starterLibraryRoots()) {
                        if (defaultFolder!=File{}) break;
                        if (root==File{}) continue;
                        const auto candidate=root.getChildFile("MIDI").getChildFile(category);
                        if (!candidate.isDirectory()) continue;
                        defaultFolder=candidate;
                        break;
                    }
                    if (defaultFolder==File{}) {
                        const auto saved=shared.loadFileAsString().trim();
                        if (File::isAbsolutePath(saved)) defaultFolder=File(saved);
                    }
                }
            }
            personalLibrary=std::make_unique<bgp::PersonalLibraryView>(*kind,settingsFile,defaultFolder);
            addChildComponent(*personalLibrary);
            personalLibrary->onClose=[this] { closePersonalLibrary(); };
            personalLibrary->onPreview=[this](const File& file) {
                bgp::Sample sample;
                String error;
                if (!studio.library.readSampleWindow(file,sample,error,0.,8.)) {
                    status.setText(error,dontSendNotification);
                    return;
                }
                personalPreview=true;
                studio.previewLoopFlip(std::move(sample),true);
            };
            personalLibrary->onLoad=[this,kind=*kind](const File& file) {
                closePersonalLibrary();
                switch (kind) {
                    case Kind::midi:
                        if (studio.workspace==6) loadUploadedBassPattern(file,0);
                        else if (studio.workspace==1) loadChordMidi(file);
                        else loadChordMidi(file,bgp::melody);
                        break;
                    case Kind::drums:
                        if (isHiHatMaker()) importHatOneShot(file);
                        else importPad(file,jlimit(0,15,samplePad.getSelectedId()-1));
                        break;
                    case Kind::oneShots:
                        synthDesignPage.onClick();
                        loadSynthOneShot(file);
                        break;
                    case Kind::samples:
                        chops.load(file);
                        break;
                }
            };
        }
        layoutPersonalLibrary();
        personalLibrary->open();
    }

    void layoutFullSynth() {
        for (auto* child : getChildren())
            if (dynamic_cast<ResizableCornerComponent*>(child)==nullptr &&
                child!=&personalLibraryButton && child!=personalLibrary.get()) child->setBounds({});
        auto put=[this](Component& control,int x,int y,int w,int h) {
            const int group=&control==&generate ? generatePanel : -1;
            control.setBounds(scaled(forgeRect({x,y,w,h},group)));
        };
        const bool starter=showsStarterPage();
        const auto active=workstationAccent().interpolatedWith(Colours::black,.32f);
        const auto idle=Colour(0xff19191a);
        synthDesignPage.setColour(TextButton::buttonColourId,activeTab==17 && !starter ? active : idle);
        synthRollToggle.setColour(TextButton::buttonColourId,starter ? active : idle);
        put(forgeSkin,1162,14,244,32); put(makeForgeSkin,1417,14,150,32);
        put(synthDesignPage,25,74,91,27); put(synthRollToggle,122,74,160,27);
        put(synthPromptPage,25,676,121,31);
        forgeGrain.setVisible(activeTab==17 && !starter && !showsForgeLayers());
        if (forgeGrain.isVisible()) {
            put(forgeGrain,895,690,555,89);
            forgeGrain.setAccent(workstationAccent());
        }
        const bool showFx=forgeGrain.isVisible();
        forgeAllFx.setVisible(showFx);
        for (size_t i=0;i<forgeFx.size();++i) {
            forgeFx[i].setVisible(showFx);
            if (showFx) put(forgeFx[i],393+int(i)*87,269,84,18);
        }
        if (showFx) put(forgeAllFx,308,269,80,18);
        put(synthFxToggle,27,716,124,25); put(forgeLayerPage,155,716,125,25);
        put(saveSynthPreset,26,748,253,30);
        put(status,26,799,250,50);
        put(generate,1330,57,239,231);
        put(load,309,76,110,30); put(undo,425,76,62,30); put(redo,493,76,62,30);
        put(linkGroup,562,76,86,30); put(sendLink,656,76,110,30); put(receiveLink,774,76,122,30);
        put(hostSync,915,76,107,30); put(tempo,1029,76,101,30);
        put(controllerProfiles,1137,76,137,30); put(midiActivity,1110,240,160,29);
        put(play,311,238,72,30); put(stop,390,238,72,30); put(loop,468,238,72,30);
        put(master,1475,706,79,71);
        if (activeTab==granularTab) {
            put(generate,48,325,213,205);
            put(granularView,305,112,1273,869);
            put(master,1451,70,92,41);
            granularView.toFront(false);
            updatePresets();
            return;
        }

        put(search,26,144,253,30); put(synthCategory,26,182,253,30);
        put(genreBrowser,26,220,253,372); put(auditionPreset,26,606,124,30);
        put(installSynthBank,157,606,122,30);
        if (starter) {
            put(synthRiffMode,710,199,198,29);
            put(editRiff,918,199,114,29);
        }
        put(chordScaleMenu,313,727,137,34); put(chordPlayMenu,456,727,129,34);
        put(learnChord,592,727,133,34); put(resetChord,731,727,143,34);
        if (starter) {
            put(search,26,156,253,32);
            put(genreBrowser,26,196,253,404);
            put(riffTakeMenu,26,605,253,30);
            put(loadSongStarter,26,642,123,28); put(loadMelody,155,642,124,28);
            put(importRiff,26,716,123,26); put(dragMidi,155,716,124,26);
            put(draw,500,298,85,33); put(select,592,298,85,33); put(erase,684,298,85,33);
            put(snap,777,298,82,33); put(grid,865,298,129,33); put(quantize,1002,298,112,33);
            put(rollPitch,1122,298,96,33); put(rollOctave,1225,298,105,33);
            put(applyRollPitch,1338,298,117,33);
            put(starterLength,313,786,115,29); put(starterTranspose,435,786,132,29);
            put(roll,307,338,1268,440);
            put(chordScaleMenu,713,164,131,30); put(chordPlayMenu,851,164,118,30);
            put(learnChord,977,164,128,30); put(resetChord,1113,164,146,30);
            put(status,26,808,155,47);
            put(master,193,812,81,76);
        } else {
            put(presetWaveform,312,110,701,122);
            put(smartPresets,550,242,131,23); put(smartCategory,686,239,132,28);
            put(smartSource,824,239,138,28);
            for (size_t i=0;i<smartDials.size();++i) {
                put(smartLabels[i],320+int(i)*136,112,127,22);
                put(smartDials[i],324+int(i)*136,137,119,86);
            }
            put(synthDesigner,302,287,1276,320);
            put(synthRackView,307,291,1267,388);
            put(synthDesignGenre,1020,111,123,23); put(synthDesignType,1149,111,124,23);
            put(synthPatch,1020,139,253,24); put(synthRegen,1020,169,253,24);
            put(strumDirection,1132,201,140,25);
            for (size_t mode=0;mode<synthVoiceModes.size();++mode)
                put(synthVoiceModes[mode],313+int(mode)*86,615,81,28);
            put(pitchLabels[0],576,617,52,24); put(pitchControls[0],631,615,117,28);
            put(polyRandomLabel,759,617,99,24); put(polyRandom,859,615,99,28);
            put(strumTime,971,615,133,28); put(portamento,1115,615,119,28);
            for (size_t i=1;i<pitchControls.size();++i) {
                const int column=int(i-1)%6;
                put(pitchLabels[i],313+column*203,650,81,23);
                put(pitchControls[i],396+column*203,650,112,23);
            }
            put(soundDescription,312,300,858,46); put(aiSound,1180,300,200,46);
            put(promptResult,312,356,858,90);
            put(promptVariationButton,1180,356,200,38);
        }
        if (showsForgeLayers()) {
            for (auto* control:std::initializer_list<Component*>{&presetWaveform,&synthPatch,&synthRegen,
                 &chordScaleMenu,&chordPlayMenu,&learnChord,&resetChord,&synthDesigner,&smartPresets,
                 &smartCategory,&smartSource,&strumDirection,&master}) control->setBounds({});
            put(master,1190,200,79,71);
            put(forgeLayers,307,278,1267,512);
            forgeLayers.toFront(false);
        }
        put(synthKeyboard,310,starter ? 825 : 800,1263,starter ? 149 : 174);
        if (starter) synthKeyboard.setVisible(true);
        if (forgeLayout==0) {
            put(synthOctaveDown,26,896,79,30);
            put(synthKeyRange,108,898,89,26);
            put(synthOctaveUp,201,896,79,30);
        } else {
            put(synthKeyboard,310,starter ? 830 : 820,1263,154);
            put(synthOctaveDown,1278,791,82,24);
            put(synthKeyRange,1363,791,106,24);
            put(synthOctaveUp,1472,791,101,24);
        }
        for (auto* control:std::initializer_list<Component*>{&synthOctaveDown,&synthOctaveUp,&synthKeyRange})
            control->setVisible(synthKeyboard.isVisible());
        sizeSynthKeyboardKeys();
        genreBrowser.setRowHeight(std::max(16,roundToInt(getHeight()*.026f)));
        updatePresets();
        if (starter) {
            for (auto* control : std::initializer_list<Component*>{&synthCategory,&auditionPreset,&synthRiffMode,&synthFxToggle,
                &installSynthBank,&presetWaveform,&smartPresets,&smartCategory,&smartSource,&editRiff})
                control->setBounds({});
            for (auto* button : {&loadSongStarter,&loadMelody,&importRiff}) button->setVisible(true);
            dragMidi.setVisible(true);
        } else dragMidi.setVisible(false);
    }

    void layoutMidiRack() {
        auto put=[this](Component& control,Rectangle<int> box) { control.setBounds(rackBounds(box)); };
        put(generate,{45,106,240,233});
        put(play,{37,341,71,42}); put(stop,{115,341,71,42}); put(loop,{193,341,86,42});
        put(rackView,{44,391,184,38}); put(master,{246,385,68,51});
        put(sound,{364,49,170,31}); put(monitorMidi,{542,49,129,31});
        rackView.toFront(false);
        if (studio.workspace==Studio::melodyWorkspace) {
            for (int i=2;i<=5;++i) put(nav[size_t(i)],{360+(i-2)*141,12,133,32});
        }
        put(undo,{984,12,63,32}); put(redo,{1053,12,65,32});
        put(grid,{1125,12,123,32}); put(snap,{1254,12,87,32}); put(quantize,{1347,12,109,32});
        put(bars,{1462,12,113,32});
        put(midiFourBars,{1462,12,54,32}); put(midiEightBars,{1521,12,54,32});
        put(midiDownOctave,{679,49,94,31}); put(midiUpOctave,{780,49,94,31});
        put(midiFullChords,{891,49,100,31}); put(midiRhythmChords,{999,49,122,31});
        put(chordPerformance,{899,49,181,31}); put(recordChords,{1090,49,151,31});
        if (studio.workspace==1) {
            put(chordBassRoot,{1247,49,105,31}); put(strumTime,{1358,49,106,31});
            put(parameters[0],{1470,46,105,35});
        }
        put(midiLead,{1130,49,78,31}); put(midiPluck,{1216,49,78,31});
        if (studio.workspace==11) {
            put(arpSource,{675,49,135,31}); put(arpDirection,{817,49,138,31}); put(arpRate,{961,49,85,31});
            put(arpOctaves,{1052,49,100,31}); put(arpGate,{1158,49,93,31}); put(arpSwingControl,{1257,49,95,31});
            put(arpProfile,{1358,49,180,31});
        }
        put(roll,{360,86,1215,showsReferenceWaveform() ? 249 : 292});
        put(sampleDrop,{363,389,233,33});
        put(key,{604,389,83,33}); put(scale,{694,389,143,33});
        put(tempo,{844,389,103,33}); put(sampleTarget,{954,389,144,33}); put(sampleGenerate,{1105,389,150,33});
        put(rollPitch,{1261,389,62,33}); put(rollOctave,{1328,389,62,33});
        applyRollPitch.setBounds({});
        put(dragMidi,{1395,389,177,33});
    }

    void layoutRhythmRack() {
        auto put=[this](Component& control,Rectangle<int> box) { control.setBounds(rackBounds(box)); };
        put(generate,{177,47,225,254});
        put(play,{26,314,61,53});
        put(stop,{94,314,61,53});
        put(loop,{162,314,67,53});
        put(rackView,{26,383,203,40}); put(master,{241,373,68,58});
        rackView.toFront(false);
        if (studio.workspace==6) {
            put(basslineTab,{425,13,135,42}); put(eightOhEightTab,{567,13,114,42});
            put(bassVoice,{687,13,174,42});
            put(bassSlideMode,{867,13,142,42}); put(bassSlideTime,{1016,13,142,42});
            for (size_t i=0;i<bassKnobs.size();++i)
                put(bassKnobs[i],{1178+int(i)*101,35,78,76});
            put(grid,{425,381,111,42}); put(snap,{542,381,91,42});
            put(uploadedBassPatterns,{644,381,254,42});
            put(rollPitch,{909,381,95,42}); put(rollOctave,{1011,381,98,42});
            put(applyRollPitch,{1116,381,129,42});
            put(dragMidi,{1378,381,198,42});
            put(midiFourBars,{425,70,80,37}); put(midiEightBars,{512,70,80,37});
            put(midiLoopLength,{599,70,93,37});
            put(midiDownOctave,{706,70,96,37}); put(midiUpOctave,{809,70,96,37});
            put(bassRhythmDensity,{911,70,125,36}); put(bassRuleGlide,{1042,70,127,36});
            put(roll,{425,122,1150,250});
        } else if (studio.workspace==19) {
            put(chops,{424,53,1154,372});
        } else if (isHiHatMaker()) {
            put(hatVoice,{424,12,181,43}); put(loadHatSound,{612,12,149,43});
            put(dragMidi,{767,12,131,43}); put(dragAudio,{904,12,130,43});
            put(hatKey,{1040,12,90,43}); put(hatScale,{1136,12,139,43});
            put(drumGridSize,{1281,12,116,43}); put(hatRhythm,{1403,12,173,43});
            put(hatFill,{425,60,190,33}); put(hatFillPitch,{623,60,145,33}); put(hatFillRamp,{777,60,156,33});
            put(drumGrid,{424,102,1152,322});
        } else {
            put(factoryKit,{424,13,220,43}); put(loadKit,{650,13,89,43});
            put(parameters[2],{771,8,112,51}); put(tempo,{918,13,104,43});
            put(drumBar,{1032,13,151,43});
            put(drumMakerTab,{1186,13,115,43}); put(hiHatPatternsTab,{1307,13,126,43});
            put(drumGridSize,{1439,13,137,43});
            put(hatOctave,{425,57,120,25});
            put(padVoiceControls,{1052,58,122,26}); put(drumSounds,{1180,58,246,26});
            put(drumLaneRhythm,{551,57,127,25}); put(drumTime,{685,58,175,26}); put(kick808Lock,{868,58,181,26});
            put(drumDensityLabel,{1056,58,144,25}); put(drumDensity,{1203,58,190,25});
            put(drumLinear,{1403,58,160,25});
            for (int i=0;i<16;++i)
                put(pads[size_t(i)],{425+(i%4)*62,75+(3-i/4)*86,55,78});
            put(drumGrid,{683,67,892,357});
        }
    }

    TextButton rackView{"Rack View"};
    bool compactRack=false;

    bool showsStudioArrangement() const {
        return studio.workspace<0 && activeTab==0 && arrangementMode.getToggleState();
    }

    void paintStudioArrangement(Graphics& g) const {
        const Rectangle<float> face(242,508,1336,185);
        const auto trackWidth=123.f;
        const auto time=face.withTrimmedLeft(trackWidth).withTrimmedTop(22);
        const float row=time.getHeight()/bgp::tracks;
        const auto barCount=std::max(1,studio.settings.bars);
        const float tickWidth=time.getWidth()/(barCount*bgp::ticksPerBar);
        g.setColour(Colour(0xff10100f));
        g.fillRect(face);
        constexpr std::array<const char*,bgp::tracks> titles{
            "CHORDS","MELODY","COUNTER","BASS","DRUMS","PERCUSSION","SYNTH"};
        constexpr std::array<uint32_t,bgp::tracks> tones{
            0xffa94043,0xffeba951,0xffd5a877,0xffcb784d,0xffd4aa57,0xff81a9a7,0xffb59ac3};
        for (int lane=0;lane<bgp::tracks;++lane) {
            g.setColour(Colour(lane%2 ? 0xff171614 : 0xff1c1915));
            g.fillRect(face.getX(),time.getY()+lane*row,face.getWidth(),row-1);
            caption(g,titles[size_t(lane)],{250,roundToInt(time.getY()+lane*row),105,roundToInt(row)},11,Justification::centredLeft);
        }
        for (int i=0;i<barCount;++i) {
            const auto x=time.getX()+time.getWidth()*i/barCount;
            g.setColour(Colour(0xff524435));
            g.drawVerticalLine(roundToInt(x),face.getY(),face.getBottom());
            if (barCount<=16 || i%2==0)
                caption(g,String(i+1),{roundToInt(x)+4,roundToInt(face.getY()),30,21},12,Justification::centredLeft);
        }
        Graphics::ScopedSaveState clipped(g);
        g.reduceClipRegion(time.toNearestInt());
        for (const auto& note : studio.pattern) {
            if (note.role<0 || note.role>=bgp::tracks) continue;
            const auto y=time.getY()+note.role*row+4.f+(1.f-float(note.pitch%12)/11.f)*(row-12.f);
            g.setColour(Colour(tones[size_t(note.role)]).withAlpha(.40f+note.velocity/220.f));
            g.fillRoundedRectangle(time.getX()+note.startTick()*tickWidth,y,
                                   std::max(2.f,note.durationTicks()*tickWidth-1),4.f,1.f);
        }
    }

    bool showsReferenceWaveform() const {
        return studio.workspace==2 && workspace==0 && roll.isVisible();
    }

    void drawReferenceWaveform(Graphics& g) const {
        const float y=showWorkstationFinish() ? 502.f : 837.f;
        const Rectangle<float> strip(240,y,1338,43);
        g.setColour(Colour(0xff11100e));
        g.fillRect(strip);
        g.setColour(Colour(0xff574737));
        g.drawRect(strip,.8f);
        caption(g,"REFERENCE",{246,int(y),101,43},12);
        const auto timeline=strip.withTrimmedLeft(111);
        for (int bar=0;bar<int(bars.getValue());++bar) {
            g.setColour(Colour(0xff40352b));
            const auto x=timeline.getX()+timeline.getWidth()*bar/bars.getValue();
            g.drawLine(float(x),timeline.getY(),float(x),timeline.getBottom(),.7f);
        }
        if (referencePeaks.empty()) {
            g.setColour(Colour(0xffbeaa90));
            g.setFont(FontOptions(14.f));
            g.drawText(referenceSample==File{} ? "Drop audio to see its waveform" : "MIDI reference loaded",
                       timeline.toNearestInt().reduced(11,0),Justification::centredLeft);
            return;
        }
        const double visibleSeconds=4.0*bars.getValue()*60.0/sampleTempo.getValue();
        if (visibleSeconds<=0) return;
        const float shown=float(std::min(1.0,referenceSeconds/visibleSeconds))*timeline.getWidth();
        const auto points=std::min(referencePeaks.size(),
            size_t(std::ceil(referencePeaks.size()*visibleSeconds/referenceSeconds)));
        const auto middle=timeline.getCentreY();
        g.setColour(Colour(0xffd2ad73));
        for (size_t i=0;i<points;++i) {
            const auto x=timeline.getX()+shown*float(i)/std::max<size_t>(1,points);
            const auto range=referencePeaks[i];
            const auto height=timeline.getHeight()*.47f;
            g.drawLine(x,middle-range.second*height,x,middle-range.first*height,1.f);
        }
    }

    bool usesRingsideControls() const {
        return !isHiHatMaker() && usesGenerationOptions(activeTab)
            && (workspace==0 || workspace==2);
    }

    void paint(Graphics& g) override {
        g.fillAll(look.surface(Colour(0xff050505),.10f));
        if (rackLayoutActive()) { paintCompactRack(g); return; }
        Graphics::ScopedSaveState state(g);
        g.addTransform(layoutTransform());
        if (studio.workspace==17) { paintFullSynth(g); return; }
        const bool dedicatedDrums=isDedicatedDrumEditor();
        const bool dedicatedSampler=studio.workspace==19;
        const bool hats=isHiHatMaker();
        const float workspaceX=dedicatedSampler || hats ? 12.f : 230.f;
        const float workspaceWidth=1588.f-workspaceX;
        if (dedicatedDrums) {
            panel(g,{5,105,1590,130});
            drawHeader(g);
            panel(g,{12,237,1576,56});
            if (!hats) panel(g,{12,302,211,590});
            caption(g,"DRUM GENERATOR",{26,248,245,32},25,Justification::centredLeft);
            caption(g,"MASTER",{1490,274,94,16},12);
        } else {
            panel(g,{5,5,1590,130});
            if (!dedicatedSampler && !hats) panel(g,{12,214,211,678});
            panel(g,{workspaceX,214,showWorkstationFinish() ? 1282.f-workspaceX : workspaceWidth,81});
            drawHeader(g);
            caption(g,"MASTER",{1490,95,94,22},14);
            caption(g,"4 / 4",{1252,94,66,23},15);
        }
        panel(g,{workspaceX,302,showWorkstationFinish() ? 1282.f-workspaceX : workspaceWidth,157});
        if (showWorkstationFinish()) {
            const float top=dedicatedDrums ? 295.f : 210.f;
            bgp::StudioLook::railArtwork(g,{workspaceX+1,437,1284.f-workspaceX,20},workstationAccent());
            bgp::StudioLook::diagonalHousing(g,{1285,top,296,459.f-top},workstationAccent());
        } else {
            if (usesRingsideControls() && studio.workspace!=2 && !showsStudioArrangement())
                bgp::drawRingsidePlate(g,{245,289,222,185});
            if (studio.workspace==2 || showsStudioArrangement() || isSynthWorkspace() && studio.workspace==17)
                bgp::drawRingsidePlate(g,{12,207,210,245});
            if (hats) bgp::drawRingsidePlate(g,{37,289,220,185});
        }
        panel(g,{workspaceX,465,workspaceWidth,427});
        if (showsReferenceWaveform()) drawReferenceWaveform(g);
        panel(g,{12,900,1576,49});
        panel(g,{12,955,1576,34});
        const char* captions[]={"GENRE","SOUND","KEY","SCALE","BARS","OCTAVE","SOUND LOCK"};
        for (int i=0;showsGenerationHeader() && i<7;++i) {
            panel(g,{12+i*226.0f,145,220,60});
            caption(g,captions[i],{25+i*226,147,190,22},16,Justification::centredLeft);
        }
        if (!dedicatedSampler && !hats)
            caption(g,isSynthWorkspace() ? "SYNTH PRESETS" : studio.workspace==1 ? "PROGRESSIONS" :
                studio.workspace==11 ? "ARP MODES" : studio.workspace==6 ? "808 PRESETS" :
                studio.workspace==Studio::melodyWorkspace ? "PHRASE BROWSER" :
                studio.workspace==2 ? "MIDI GENERATORS" : dedicatedDrums ? "DRUM KITS" : "GENRE BROWSER",
                {23,(studio.workspace==2 && !showWorkstationFinish()) || showsStudioArrangement() || studio.workspace==17 ? 454 : dedicatedDrums ? 307 : 217,188,30},20);
        if (!dedicatedDrums)
            caption(g,studio.workspace<0 ? String("WORKSPACES") : studio.productName.fromFirstOccurrenceOf(" ",false,false).toUpperCase(),{dedicatedSampler ? 24 : 244,216,365,20},15,Justification::centredLeft);
        if (dedicatedDrums && bars.isVisible())
            caption(g,"BARS",{529,252,54,26},14,Justification::centredLeft);
        if (usesChordOptions(activeTab)) {
            caption(g,"CHORD MODE",{248,466,126,36},15,Justification::centredLeft);
            caption(g,"CHORD TYPE",{579,466,126,36},15,Justification::centredLeft);
        }
        if (studio.workspace==1 && showWorkstationFinish()) {
            const auto page=std::clamp(studio.settings.bars,1,4);
            for (int bar=0;bar<page;++bar) {
                const int tick=bar*bgp::ticksPerBar;
                std::array<bool,12> pitches{};
                for (const auto& note : studio.pattern)
                    if (note.role==bgp::chords && note.startTick()<tick+bgp::ticksPerBar && note.endTick()>tick)
                        pitches[size_t(note.pitch%12)]=true;
                static constexpr const char* names[]{"C","C#","D","Eb","E","F","F#","G","Ab","A","Bb","B"};
                StringArray notes;
                for (size_t pitch=0;pitch<pitches.size();++pitch)
                    if (pitches[pitch]) notes.add(names[pitch]);
                const int width=1320/page;
                const Rectangle<int> card{248+bar*width,546,width-8,56};
                panel(g,card.toFloat());
                caption(g,"BAR "+String(bar+1),card.reduced(12,0).withHeight(21),12,Justification::centredLeft);
                caption(g,notes.isEmpty() ? String("—") : notes.joinIntoString("   "),card.withTrimmedTop(19),18);
            }
        }
        if (!dedicatedSampler && !isSynthWorkspace() && !hats) caption(g,"SOUNDS",{23,678,188,29},17);
        if (showsStudioArrangement()) {
            paintStudioArrangement(g);
        }
        if (isSynthWorkspace() && !studio.isDemo()) {
            panel(g,{242,309,330,144});
            caption(g,"ONE-KEY CHORDS",{255,317,300,24},18,Justification::centredLeft);
            caption(g,"Choose a scale, then play one key",{255,421,300,20},13,Justification::centredLeft);
        } else if (usesGenerationOptions(activeTab) && !hats)
            caption(g,"PARAMETERS",{!showWorkstationFinish() && usesRingsideControls() && studio.workspace!=2 && !showsStudioArrangement() ? 485 : 244,304,350,19},15,Justification::centredLeft);
        if (activeTab==5) {
            caption(g,"PRIMARY",{250,550,120,38},16);
            caption(g,"SECONDARY",{630,550,119,38},16);
            caption(g,"BLEND",{1009,550,112,38},16);
        }
        if (hats) {
            if (!dedicatedDrums) caption(g,"BARS",{890,156,51,29},15,Justification::centredLeft);
            caption(g,"HI-HAT PIANO ROLL",{34,484,375,30},20,Justification::centredLeft);
            const auto previewName=hatVoice.getText().toUpperCase();
            caption(g,studio.hatOneShot ? "ONE-SHOT  /  "+studio.hatOneShotFile.getFileNameWithoutExtension()
                      : "PREVIEW SOUND  /  "+previewName,{340,484,485,30},15,Justification::centredLeft);
            caption(g,"BAR",{1300,484,71,30},14);
            caption(g,"KEY",{790,536,60,36},13);
            caption(g,"SCALE",{1005,536,70,36},13);
            caption(g,"Click to add  /  Double-click to delete  /  Drag note edge",{1075,833,480,32},12);
            for (size_t i=0;i<hatSoundLabels.size();++i)
                caption(g,hatSoundLabels[i],{34+int(i)*290,833,75,32},15,Justification::centredLeft);
        } else if (workspace==2) {
            panel(g,{243,509,371,374});
            panel(g,{626,509,948,104});
            panel(g,{626,620,948,263});
            caption(g,"PAD BANK",{258,515,260,26},17,Justification::centredLeft);
            caption(g,"DRUM SEQUENCER",{643,626,375,28},18,Justification::centredLeft);
            caption(g,"BAR",{1326,623,71,26},14);
        }
        if (workspace==7) {
            caption(g,"SCALE & THEORY",{244,514,1322,40},30);
            caption(g,key.getText()+" "+scale.getText()+"  •  Tap notes to audition",
                    {245,558,1310,46},22);
            if (scale.getSelectedId()>0 && key.getSelectedId()>0) {
                const auto& intervals=bgp::scales[size_t(scale.getSelectedId()-1)];
                StringArray triads;
                for (size_t degree=0;degree<intervals.size();++degree) {
                    StringArray tones;
                    for (size_t offset : {0u,2u,4u})
                        tones.add(theoryKeys[size_t((key.getSelectedId()-1+intervals[(degree+offset)%intervals.size()])%12)].getButtonText());
                    triads.add(tones.joinIntoString(" – "));
                }
                caption(g,"Scale-degree triads",{245,738,1310,35},21);
                caption(g,triads.joinIntoString("    |    "),{260,776,1290,58},20);
            }
        } else if (workspace == 0 && activeTab!=19 && !showsStudioArrangement()) {
            caption(g,activeTab==allTogetherTab ? "ALL TOGETHER" : activeTab==7 ? "ARRANGEMENT" : "PIANO ROLL",{242,showsReferenceWaveform() && showWorkstationFinish() ? 546 : 503,161,34},17);
        } else if (workspace == 3) {
            caption(g,"MIX CONSOLE",{246,503,245,35},22,Justification::centredLeft);
            caption(g,"3 inserts per channel",{493,503,566,35},15,Justification::centredLeft);
            panel(g,{244,318,340,120});
            caption(g,"SIGNAL FLOW",{258,331,312,32},19);
            caption(g,"CHANNEL  >  GROUP  >  MASTER",{254,375,320,30},14);
            caption(g,"Enable GROUP on the channels you want to mix together.",{256,404,316,24},12);
            panel(g,{1360,504,215,375});
            caption(g,"EFFECTS",{1366,510,202,34},20);
            caption(g,"Drag to an insert",{1367,544,200,25},14);
        } else if (workspace == 4) {
            caption(g,"PROJECT SETTINGS",{243,503,1330,35},22);
        } else if (workspace == 5 && studio.workspace!=17) {
            caption(g,synthRollToggle.getToggleState() ? (roll.editingRiff ? "RIFF PIANO ROLL" : "SYNTH PIANO ROLL") : synthFxToggle.getToggleState() ? "SYNTH EFFECTS" : "SYNTH DESIGNER",{242,503,161,34},17);
        } else if (workspace == 8) {
            caption(g,"SOUND PROMPT",{244,506,177,32},17,Justification::centredLeft);
        } else if (workspace == 6) {
            caption(g,"SYNTH EFFECTS",{245,507,560,32},21,Justification::centredLeft);
            caption(g,"Drive",{265,614,150,33},17);
            caption(g,"Tone",{445,614,150,33},17);
            caption(g,"DRUM EFFECTS",{786,507,550,32},21,Justification::centredLeft);
            caption(g,"Drive",{792,614,150,33},17);
            caption(g,"Tone",{972,614,150,33},17);
        }
        if (hats) {
            caption(g,"Swing",{320,325,102,19},14);
            caption(g,"Velocity",{440,325,102,19},14);
        } else if (usesGenerationOptions(activeTab))
            for (int i=0;i<int(parameters.size());++i) {
                const int x=(!showWorkstationFinish() && usesRingsideControls() && studio.workspace!=2 && !showsStudioArrangement() ? 480 : 240)+i%5*70, y=325+i/5*65;
                caption(g,studio.workspace==1 && i==0 ? "Extension" : parameterNames[size_t(i)],{x,y,69,19},12);
            }
        String footer;
        if (dedicatedSampler) {
            footer=chops.hasSample() ? chops.loadedFile().getFileName() : "No sample loaded";
        } else {
            footer=hats ? "HI HAT MAKER" : genre.getText().toUpperCase();
            if (!dedicatedDrums && !hats)
                footer+="   |   "+key.getText()+" "+scale.getText().toUpperCase()
                    +"   |   "+(studio.workspace==6 ? bassVoice.getText() : sound.getText()).toUpperCase();
            footer+="   |   "+String(int(bars.getValue()))+" BARS";
        }
        caption(g,footer,{30,956,790,31},17,Justification::centredLeft);
        caption(g,studio.isDemo() ? "FREE DEMO" : studio.isMidiWorkspace() ? "MIDI OUT" : "V1.5",{1380,956,188,31},17,Justification::centredRight);
        if (workspace==1 || (workspace==2 && !hats)) {
            g.addTransform(layoutTransform().inverted());
            drawWaveform(g);
        }
    }
    void resized() override {
        layoutPersonalLibrary();
        refreshPluginAccent();
        const auto accent=workstationAccent();
        generate.setAccent(accent);
        look.setFullWindowFinish(showWorkstationFinish() || studio.workspace==17);
        const bool useTransportSymbols=rackLayoutActive() || studio.workspace==17 || showWorkstationFinish();
        play.getProperties().set("rackTransport",useTransportSymbols ? 1 : 0);
        stop.getProperties().set("rackTransport",useTransportSymbols ? 2 : 0);
        loop.getProperties().set("rackTransport",useTransportSymbols ? 3 : 0);
        if (studio.workspace==17) {
            layoutFullSynth();
            return;
        }
        chops.setRackLayout(studio.workspace==19);
        drumGrid.setRackSteps(rackLayoutActive() && studio.workspace==8 && !isHiHatMaker());
        if (pedalView) pedalView->setBounds(getLocalBounds());
        chops.setBounds(scaled(studio.workspace==19 ? Rectangle<int>{12,470,1576,422} : Rectangle<int>{230,503,1358,389}));
        granularView.setBounds(scaled({230, 503, 1358, 445}));
        synthDesigner.setBounds(scaled({235, 544, 1348, 280}));
        synthRackView.setBounds(synthDesigner.getBounds());
        synthFxToggle.setBounds(scaled(studio.workspace==17 ? Rectangle<int>{1480,470,94,28} : Rectangle<int>{1300,431,74,28}));
        synthKeyboard.setBounds(scaled({247, 830, 1324, 53}));
        soundDescription.setBounds(scaled({248,566,620,36}));
        synthDesignPage.setBounds(scaled({244,470,149,28}));
        synthPromptPage.setBounds(scaled({400,470,159,28}));
        aiSound.setBounds(scaled({882,566,165,36}));
        promptResult.setBounds(scaled({248,615,950,34}));
        promptVariationButton.setBounds(scaled({1200,615,250,34}));
        synthKeyboard.setKeyWidth(std::max(14.0f,synthKeyboard.getWidth()/29.0f));
        synthRollToggle.setBounds(scaled(studio.workspace==17 ? Rectangle<int>{1341,470,129,28} : Rectangle<int>{1175,431,124,28}));
        auto put = [this](Component& c,int x,int y,int w,int h) { c.setBounds(scaled({x,y,w,h})); };
        put(save,18,17,68,31); put(load,91,17,68,31);
        put(pluginColors,165,17,88,31);
        put(playTop,1125,94,52,29); put(stopTop,1182,94,52,29); put(loopTop,1320,94,65,29);
        put(tempo,1389,90,98,34); put(master,1512,28,53,62);
        if (hostSync.isVisible()) put(hostSync,1400,42,103,29);
        if (isDedicatedDrumEditor()) {
            put(controllerProfiles,1125,190,179,26);
            put(midiActivity,1314,190,230,26);
        } else {
            put(controllerProfiles,1060,56,160,26);
            put(midiActivity,1225,56,245,26);
        }
        put(genre,24,169,194,31); put(sound,250,169,194,31); put(bassVoice,250,169,194,31); put(key,476,169,194,31);
        put(scale,702,169,194,31); put(bars,928,169,194,31);
        put(midiFourBars,928,169,61,31); put(midiEightBars,994,169,61,31); put(midiLoopLength,1060,169,62,31);
        put(midiDownOctave,928,203,93,25); put(midiUpOctave,1028,203,94,25);
        put(midiFullChords,478,203,107,25); put(midiRhythmChords,590,203,106,25);
        put(chordPerformance,478,203,218,25); put(recordChords,711,203,153,25); put(chordBassRoot,868,203,153,25);
        put(midiLead,710,203,95,25); put(midiPluck,810,203,95,25);
        put(keyLock,563,146,110,23);
        put(scaleLock,789,146,110,23);

        put(octaveMenu,1154,169,194,31); put(soundLock,1380,169,194,31);
        put(monitorMidi,250,199,194,25);
        put(mode,0,0,0,0);
        const auto arrangeTabs = [&](std::initializer_list<int> tabs,int y) {
            int x=242, remainingWidth=1334;
            int remainingWeight=0;
            const auto weight=[](int tab) {
                return tab==11 || tab==15 || tab==allTogetherTab ? 15 : tab==8 || tab==19 ? 13 : 10;
            };
            for (const int tab : tabs) remainingWeight+=weight(tab);
            for (const int tab : tabs) {
                const int width=remainingWidth*weight(tab)/remainingWeight;
                put(nav[size_t(tab)],x,y,width-4,26);
                x+=width;
                remainingWidth-=width;
                remainingWeight-=weight(tab);
            }
        };
        if (studio.workspace<0) {
            arrangeTabs({0,11,1,2,3,4,5,6,7,allTogetherTab},237);
            arrangeTabs({17,14,18,19,granularTab,8,9,10,13,12,15,16},264);
        } else {
            const auto putTabs=[&](std::initializer_list<int> tabs) {
                int x=studio.workspace==19 ? 24 : 243;
                for (int tab : tabs) { put(nav[size_t(tab)],x,251,170,31); x+=180; }
            };
            if (studio.workspace==Studio::melodyWorkspace) putTabs({2,3,4,5});
            else if (studio.workspace==6) {
                put(basslineTab,243,251,170,31);
                put(eightOhEightTab,423,251,170,31);
                put(bassSlideMode,607,251,176,31);
                put(uploadedBassPatterns,614,906,266,36);
                put(bassSlideTime,794,251,193,31);
                for (size_t i=0;i<bassKnobs.size();++i) put(bassKnobs[i],1000+int(i)*73,231,67,70);
            } else if (!isDedicatedDrumEditor()) {
                putTabs({studio.initialTab()});
                if (studio.workspace==19) {
                    put(loopFlipTab,204,251,170,31);
                    put(beatHeadTab,382,251,170,31);
                }
            }
        }
        put(chordMode,370,470,188,28);
        put(chordType,701,470,208,28);
        put(strumDirection,922,470,197,28); put(strumTime,1130,470,196,28);
        put(midiGenerator,242,470,190,28);
        put(arpSource,442,470,148,28);
        put(arpDirection,600,470,134,28);
        if (studio.workspace==6) { put(bassRhythmDensity,402,470,153,28); put(bassRuleGlide,565,470,139,28); }
        put(arpRate,744,470,134,28);
        put(arpRhythm,888,470,140,28);
        put(arpOctaves,1036,470,102,28); put(arpGate,1145,470,93,28);
        put(arpSwingControl,1246,470,96,28); put(arpProfile,1352,470,175,28);
        genreBrowser.setRowHeight(std::max(16,roundToInt(getHeight()*0.024f)));
        const bool synthBrowser=isSynthWorkspace();
        const int genreTop=studio.workspace==17 || (studio.workspace==2 && !showWorkstationFinish()) || showsStudioArrangement()
            ? 485 : synthBrowser ? 324 : isDedicatedDrumEditor() ? 339 : 248;
        put(genreBrowser,22,genreTop,191,synthBrowser ? (studio.workspace==17 ? 356 : 442) : 666-genreTop);
        put(synthCategory,22,studio.workspace==17 ? 178 : 286,191,29);
        if (studio.workspace==17) put(presetWaveform,578,309,993,111);
        else put(presetWaveform,22,772,191,64);
        put(chordScaleMenu,255,348,145,29);
        put(chordPlayMenu,410,348,148,29);
        put(learnChord,255,384,145,29);
        put(resetChord,410,384,148,29);
        put(auditionPreset,22,850,97,29);
        put(installSynthBank,122,850,91,29);
        put(synthRiffMode,22,882,191,24);
        put(editRiff,22,910,89,25);
        put(importRiff,115,910,98,25);
        put(riffTakeMenu,22,940,191,24);
        put(search,22,studio.workspace==17 ? 147 : synthBrowser ? 248 : 707,191,30); put(browserLibrary,22,743,191,28);
        updatePresets();
        for (int i=0;i<int(parameters.size());++i)
            put(parameters[size_t(i)],(!showWorkstationFinish() && usesRingsideControls() && studio.workspace!=2 && !showsStudioArrangement() ? 480 : 240)+i%5*70,343+i/5*65,69,48);
        if (isHiHatMaker()) {
            put(parameters[2],320,347,102,64);
            put(parameters[5],440,347,102,64);
        }
        if (isHiHatMaker()) put(generate,54,286,189,189);
        else if (studio.workspace==2 || showsStudioArrangement() || studio.workspace==17) put(generate,9,207,215,214);
        else if (usesRingsideControls()) put(generate,261,286,189,189);
        else put(generate,595,286,410,189);
        if (studio.workspace==17) {
            put(undo,1426,218,64,27); put(redo,1499,218,64,27);
        } else {
            put(undo,1018,315,77,54); put(redo,1104,315,77,54);
        }
        put(regenerate,1190,315,177,54); put(variation,1376,315,195,54);
        if (showsStudioArrangement() || studio.workspace==17) {
            put(play,25,422,54,28); put(stop,85,422,54,28); put(loop,145,422,62,28);
        } else {
            put(play,1018,384,83,41); put(stop,1110,384,83,41); put(loop,1202,384,81,41);
        }
        put(midi,1292,384,139,41); put(wave,1440,384,131,41);
        put(playAll,595,327,410,102);
        put(polyRandomLabel,572,470,126,28);
        put(polyRandom,699,470,207,28);
        put(portamento,242,507,114,28);
        for (size_t i=0;i<pitchControls.size();++i) {
            put(pitchLabels[i],361+int(i)*93,492,90,17);
            put(pitchControls[i],361+int(i)*93,509,90,26);
        }
        put(synthPatch,1016,506,172,32); put(synthRegen,1195,506,180,32);
        put(genreSynthPreset,1016,433,155,24);
        put(synthDesignGenre,1016,433,190,28);
        put(synthDesignType,1212,433,155,28);
        put(drumSounds,1016,431,230,28);
        put(kitGenre,641,471,200,30);
        put(kitStyle,849,471,172,30);
        put(generateKit,1029,471,isDedicatedDrumEditor() ? 115 : 205,30);
        if (isDedicatedDrumEditor()) put(layeredKits,1148,471,88,30);
        put(aiDrums,1244,471,128,30);
        put(drumGenerateMode,1380,471,188,30);
        put(drumBar,1320,508,245,29);
        put(houseMidi,641,621,246,29);
        put(importHouseMidi,895,621,144,29);
        if (workspace==2) {
            const int x=isDedicatedDrumEditor() ? 273 : 244;
            put(drumMakerTab,x,248,99,32);
            put(hiHatPatternsTab,x+105,248,181,32);
        }
        if (isHiHatMaker()) {
            put(loadHatSound,844,484,148,30);
            put(clearHatSound,1001,484,73,30);
            put(hatOctave,1085,484,185,30);
            put(hatVoice,34,536,190,36);
            put(hatRhythm,236,536,239,36);
            put(hatPreset,487,536,250,36);
            put(hatKey,851,536,130,36);
            put(hatScale,1080,536,270,36);
            put(drumGridSize,1363,536,195,36);
            put(drumBar,1370,484,188,30);
            for (size_t i=0;i<hatSoundControls.size();++i)
                put(hatSoundControls[i],112+int(i)*290,833,194,32);
            put(hatFill,34,575,190,29); put(hatFillPitch,234,575,145,29); put(hatFillRamp,389,575,156,29);
            put(drumGrid,34,609,1524,205);
        } else if (workspace==2) {
            put(drumGrid,641,705,919,162);
            put(drumLaneBank,1045,621,267,29);
            put(drumDensityLabel,651,587,162,27); put(drumDensity,818,587,211,27); put(drumLinear,1045,587,161,27);
            put(drumTime,850,621,181,29); put(padVoiceControls,1246,587,152,28); put(kick808Lock,1419,662,141,30);
            put(drumGridSize,790,662,195,30);
            put(hatOctave,991,662,185,30);
            put(drumLaneRhythm,1182,662,235,30);
            put(drumBar,1399,620,161,30);
        }
        put(effectEnable,265,570,250,38);
        put(effectDrive,265,650,150,134); put(effectTone,445,650,150,134);
        put(drumEffectEnable,792,570,250,38); put(auditionDrums,1060,570,167,38);
        put(drumEffectDrive,792,650,150,134); put(drumEffectTone,972,650,150,134);
        for (size_t i=0;i<beatSections.size();++i)
            put(beatSections[i],414+int(i)*255,506,243,32);
        put(arrangementMode,1429,468,143,33);
        put(draw,411,506,107,32); put(select,528,506,107,32); put(erase,645,506,107,32);
        put(quantize,762,506,128,32); put(snap,900,506,110,32); put(grid,1382,506,194,32);
        put(rollPitch,1021,506,97,32); put(rollOctave,1125,506,105,32);
        put(applyRollPitch,1237,506,132,32);
        const bool hasOptions=activeTab==4 || activeTab==5;
        put(roll,240,hasOptions ? 597 : 544,1338,hasOptions ? 284 : studio.workspace==2 ? 288 : 337);
        for (int role=0;role<bgp::tracks;++role)
            put(flexParts[size_t(role)],252+role*181,550,176,38);
        put(primaryStyle,378,550,246,38);
        put(secondaryStyle,755,550,246,38);
        put(styleBlend,1125,550,412,38);
        for (int pitch=0;pitch<12;++pitch)
            put(theoryKeys[size_t(pitch)],263+pitch*106,615,100,100);
        put(sampleDrop,21,906,345,36); put(sampleTempo,375,904,177,38);
        put(sampleTarget,562,906,166,36); put(sampleGenerate,737,906,210,36);
        put(bassReferenceMode,562,906,166,36);
        put(saveSynthPreset,650,906,300,36);
        if (isHiHatMaker()) {
            put(dragMidi,405,906,380,36);
            put(dragAudio,815,906,380,36);
        } else {
            put(dragMidi,960,906,175,36);
            put(dragAudio,1145,906,185,36);
        }
        put(status,820,956,550,29);
        put(linkGroup,1000,251,125,31);
        put(sendLink,1133,251,160,31);
        put(receiveLink,1301,251,172,31);
        if (isDedicatedDrumEditor()) {
            put(bars,584,247,104,34);
            put(linkGroup,708,247,100,34);
            put(sendLink,817,247,119,34);
            put(receiveLink,945,247,119,34);
            put(save,1080,247,67,34);
            put(load,1155,247,67,34);
            put(hostSync,1231,247,95,34);
            put(tempo,1340,247,123,34);
            put(master,1518,240,38,36);
        }
        put(installPrompt,1343,906,229,36);
        if (showWorkstationFinish()) {
            if (studio.workspace==1) put(roll,240,607,1338,274);
            if (showsReferenceWaveform()) {
                put(draw,411,550,107,32); put(select,528,550,107,32); put(erase,645,550,107,32);
                put(quantize,762,550,128,32); put(snap,900,550,110,32); put(grid,1382,550,194,32);
                put(rollPitch,1021,550,97,32); put(rollOctave,1125,550,105,32);
                put(applyRollPitch,1237,550,132,32);
                put(roll,240,588,1338,293);
            }
            put(generate,isDedicatedDrumEditor() ? 1352 : 1314,
                isDedicatedDrumEditor() ? 288 : 212,isDedicatedDrumEditor() ? 183 : 247,isDedicatedDrumEditor() ? 177 : 239);
            put(undo,831,314,73,37); put(redo,911,314,73,37);
            put(regenerate,991,314,136,37); put(variation,1134,314,140,37);
            put(play,831,358,73,39); put(stop,911,358,73,39); put(loop,991,358,73,39);
            put(midi,1071,358,95,39); put(wave,1173,358,101,39);
            put(drumSounds,831,414,240,28);
            if (!isDedicatedDrumEditor()) {
                put(save,879,18,73,32); put(load,958,18,76,32);
                put(pluginColors,1041,18,88,32);
                put(playTop,0,0,0,0); put(stopTop,0,0,0,0); put(loopTop,0,0,0,0);
                put(linkGroup,883,96,101,29); put(sendLink,991,96,127,29); put(receiveLink,1125,96,144,29);
            }
        }
        if (!isHiHatMaker() && (workspace==1 || workspace==2)) layoutLibrary(scaled({240,506,1338,377}));
        if (workspace==3 || showsStudioArrangement()) layoutMixer();
        if (rackLayoutActive()) layoutCompactRack();
        else if (rackView.getParentComponent()==this) {
            put(rackView,913,92,142,30);
            rackView.toFront(false);
        }
    }

    void setupMixerInserts(bgp::MixerStrip& strip,int channel) {
        auto* const target=&strip;
        for (int slot=0;slot<int(strip.inserts.size());++slot) {
            auto& insert=strip.inserts[slot];
            insert.assign=[this,target,channel,slot](int id) {
                if (id<0 || id>bgp::SynthRackSettings::size) return;
                auto& settings=studio.settings.channelFx[channel];
                if (settings.inserts[slot]==id) return;
                checkpoint();
                if (id) for (auto& other : settings.inserts) if (other==id) other=0;
                settings.inserts[slot]=id;
                target->showInserts(settings);
                studio.publish(false);
            };
            insert.onClick=[button=&insert] {
                PopupMenu menu;
                menu.addItem(1,"Clear insert");
                for (int effect=0;effect<bgp::SynthRackSettings::size;++effect)
                    menu.addItem(effect+2,bgp::SynthRackSettings::names[effect]);
                Component::SafePointer<bgp::MixerInsert> safe(button);
                menu.showMenuAsync(PopupMenu::Options().withTargetComponent(button),
                    [safe](int id) { if (safe && id) safe->assign(id-1); });
            };
        }
        strip.showInserts(studio.settings.channelFx[channel]);
    }

    void layoutMixer() {
        const bool compact=showsStudioArrangement();
        auto area=compact ? scaled({240,700,1338,180}) : scaled({240,545,1113,329});
        masterStrip.setCompact(compact);
        groupStrip.setCompact(compact);
        masterStrip.setBounds(area.removeFromRight(scaled({0,0,104,1}).getWidth()).reduced(2,0));
        groupStrip.setBounds(area.removeFromRight(scaled({0,0,89,1}).getWidth()).reduced(2,0));
        mixerViewport.setBounds(area);
        addMixerChannel.setBounds(scaled({1132,507,214,31}));
        for (int effect=0;effect<bgp::SynthRackSettings::size;++effect)
            mixerEffects[effect].setBounds(scaled({1371,577+effect*34,192,29}));
        addMixerChannel.setEnabled(studio.settings.mixerPadChannels<Studio::padOutputs);
        const int count=bgp::tracks+(compact ? 0 : studio.settings.mixerPadChannels);
        const int stripWidth=compact ? area.getWidth()/bgp::tracks : std::max(48,area.getWidth()/16);
        if (compact) mixerViewport.setViewPosition(0,0);
        const int contentWidth=count*stripWidth;
        mixerBank.setSize(contentWidth,std::max(40,area.getHeight()-(contentWidth>area.getWidth() ? mixerViewport.getScrollBarThickness() : 0)));
        for (int i=0;i<Studio::mixerTracks;++i) {
            mixer[i].setVisible(i<count);
            if (i<count) {
                mixer[i].setCompact(compact);
                mixer[i].setBounds(i*stripWidth,0,stripWidth,mixerBank.getHeight());
            }
        }
    }

private:
    // Keep the engine IDs stable for saved projects and library folders.
    struct DrumGenreGroup { int parent; const char* name; std::array<int,2> grooves; };
    static constexpr DrumGenreGroup drumGenreGroups[]{
        {20,"House",{21,22}}, {26,"Drum & Bass",{27,-1}},
        {14,"Latin",{15,16}}, {33,"Rock / Metal",{34,35}}
    };
    bool usesDrumGenreMenu() const { return activeTab==8 || activeTab==9 || activeTab==10; }
    static int drumGenreParent(int index) {
        for (const auto& group:drumGenreGroups)
            if (index>=0 && std::find(group.grooves.begin(),group.grooves.end(),index)!=group.grooves.end())
                return group.parent;
        return index;
    }
    static const DrumGenreGroup* drumGenreGroup(int index) {
        for (const auto& group:drumGenreGroups)
            if (group.parent==index) return &group;
        return nullptr;
    }
    static bool isMainDrumGenre(int index) {
        return index!=37 && index!=38 && index!=39 && drumGenreParent(index)==index;
    }
    static PopupMenu drumGrooveMenu(const DrumGenreGroup& group) {
        PopupMenu menu;
        menu.addItem(group.parent+1,bgp::genreNames[size_t(group.parent)]);
        for (const int groove:group.grooves)
            if (groove>=0) menu.addItem(groove+1,bgp::genreNames[size_t(groove)]);
        return menu;
    }
    void updateGenreMenu() {
        const bool grouped=usesDrumGenreMenu();
        const int selected=studio.settings.genre;
        genre.clear(dontSendNotification);
        genreRows.clear();
        for (int index=0;index<int(bgp::genreNames.size());++index) {
            if (grouped && !isMainDrumGenre(index)) continue;
            genreRows.push_back(index);
            if (const auto* group=grouped ? drumGenreGroup(index) : nullptr)
                genre.getRootMenu()->addSubMenu(group->name,drumGrooveMenu(*group));
            else
                genre.addItem(bgp::genreNames[size_t(index)],index+1);
        }
        if (grouped && (selected==37 || selected==38 || selected==39)) {
            genre.addItem(bgp::genreNames[size_t(selected)],selected+1);
            genre.setItemEnabled(selected+1,false);
        }
        genre.setSelectedId(selected+1,dontSendNotification);
    }
    static String starterName(int index) {
        return "Starter "+String(index+1).paddedLeft('0',2);
    }
    struct KitFolder { String name; std::vector<int> indices; };
    struct KitRow { String text; int folder, kit; };
    std::vector<KitFolder> kitFolders;
    std::vector<KitRow> kitRows;
    StringArray openKitFolders;
    bool showsKitFolders() const { return isDedicatedDrumEditor() && !isHiHatMaker(); }
    static String visibleKitFolder(String folder) {
        if (folder.length()>3 && folder[2]==' ' && CharacterFunctions::isDigit(folder[0])
            && CharacterFunctions::isDigit(folder[1])) return folder.substring(3);
        return folder;
    }
    void refreshKitRows() {
        kitRows.clear();
        const auto filter=search.getText().trim();
        for (size_t f=0;f<kitFolders.size();++f) {
            const auto& folder=kitFolders[f];
            std::vector<int> matches;
            for (int kit:folder.indices)
                if (folder.name.containsIgnoreCase(filter) || kits[size_t(kit)].name.containsIgnoreCase(filter))
                    matches.push_back(kit);
            if (matches.empty()) continue;
            const bool expanded=filter.isNotEmpty() || openKitFolders.contains(folder.name);
            kitRows.push_back({(expanded ? "▾  " : "▸  ")+folder.name+" ("+String(int(matches.size()))+")",int(f),-1});
            if (expanded)
                for (int kit:matches) {
                    const auto& name=kits[size_t(kit)].name;
                    kitRows.push_back({name.contains(" / ") ? name.fromLastOccurrenceOf(" / ",false,false) : name,int(f),kit});
                }
        }
        if (kitRows.empty()) kitRows.push_back({kits.empty() ? "No kits installed" : "No matching kits",-1,-1});
    }
    void openKitRow(int row) {
        const auto item=kitRows[size_t(row)];
        if (item.kit>=0) {
            checkpoint(true);
            automaticKitFolder=File{};
            factoryKit.setSelectedId(item.kit+1,dontSendNotification);
            loadSelectedKit();
            refreshBrowserSelection();
        } else if (item.folder>=0) {
            const auto& folder=kitFolders[size_t(item.folder)].name;
            if (openKitFolders.contains(folder)) openKitFolders.removeString(folder);
            else openKitFolders.add(folder);
            refreshKitRows();
            refreshBrowserSelection(true);
        }
    }
    std::vector<int> starterBrowserRows;
    int getNumRows() override {
        if (showsKitFolders()) return int(kitRows.size());
        if (showsStarterPage()) return int(starterBrowserRows.size());
        return isSynthWorkspace() ? int(synthBrowserRows.size()) : int(genreRows.size());
    }
    void paintListBoxItem(int row,Graphics& g,int width,int height,bool selected) override {
        if (!isPositiveAndBelow(row,getNumRows())) return;
        if (selected) {
            const auto fill=workstationAccent().darker(.50f);
            g.setGradientFill(ColourGradient(fill.brighter(.25f),0,0,fill.darker(.70f),float(width),float(height),false));
            g.fillRoundedRectangle(Rectangle<float>(1,1,float(width-2),float(height-2)),4);
            g.setColour(look.accent);
            g.fillRoundedRectangle(Rectangle<float>(2,3,2,float(height-6)),1);
        }
        g.setColour(Colour(0xffe6bc67));
        g.drawRoundedRectangle(Rectangle<float>(7,height*0.36f,12,height*0.43f),1,1);
        g.drawLine(8,height*0.35f,14,height*0.35f,2);
        g.setColour(Colour(0xfff7f2ed));
        g.setFont(FontOptions(float(std::min(17,height-4))));
        if (showsStarterPage()) {
            const int index=starterBrowserRows[size_t(row)];
            g.drawFittedText(starterName(index),26,0,std::max(0,width-90),height,Justification::centredLeft,1);
            g.setColour(workstationAccent().brighter());
            g.setFont(FontOptions(12.f));
            g.drawText(String(bgp::songStarterClips[size_t(index)].bpm)+" BPM",width-63,0,56,height,Justification::centredRight);
            return;
        }
        if (isSynthWorkspace()) {
            const int index=synthBrowserRows[size_t(row)];
            g.drawFittedText(browserPresetName(index),26,0,std::max(0,width-84),height,Justification::centredLeft,1);
            g.setColour(Colour(0xffe6bc67));
            g.setFont(FontOptions(float(std::min(11,height-4))));
            const auto* patch=index<builtInPresets ? nullptr : &factoryPatches[size_t(index-builtInPresets)];
            const bool sampled=patch ? !patch->patch.enabled && studio.recordedSources[size_t(patch->source)]
                                     : studio.recordedSources[size_t(index)];
            g.drawText(sampled ? "Sampled" : "Synth",width-56,0,51,height,Justification::centredRight);
            return;
        }
        if (showsKitFolders()) {
            const auto& item=kitRows[size_t(row)];
            const int inset=item.kit>=0 ? 35 : 25;
            g.drawFittedText(item.text,inset,0,std::max(0,width-inset-5),height,Justification::centredLeft,1);
            return;
        }
        const int index=genreRows[size_t(row)];
        const auto* group=usesDrumGenreMenu() ? drumGenreGroup(index) : nullptr;
        g.drawFittedText(group ? String(group->name)+"  ›" : String(bgp::genreNames[size_t(index)]),
                         26,0,width-29,height,Justification::centredLeft,1);
    }
    void selectedRowsChanged(int row) override {
        if (updatingBrowser || !isPositiveAndBelow(row,getNumRows()) || showsKitFolders()) return;
        if (showsStarterPage()) { loadBuiltInStarter(starterBrowserRows[size_t(row)]); return; }
        if (isSynthWorkspace()) selectBrowserPreset(synthBrowserRows[size_t(row)]);
        else {
            const int index=genreRows[size_t(row)];
            if (!usesDrumGenreMenu() || !drumGenreGroup(index)) genre.setSelectedId(index+1);
        }
    }
    void listBoxItemClicked(int row,const MouseEvent&) override {
        activateGenreBrowserRow(row);
    }
    void activateGenreBrowserRow(int row) {
        if (!isPositiveAndBelow(row,getNumRows())) return;
        if (showsKitFolders()) { openKitRow(row); return; }
        if (showsStarterPage()) {
            if (riffTakeMenu.getSelectedId()!=starterBrowserRows[size_t(row)]+1) loadBuiltInStarter(starterBrowserRows[size_t(row)]);
            return;
        }
        if (isSynthWorkspace()) selectBrowserPreset(synthBrowserRows[size_t(row)]);
        else if (usesDrumGenreMenu()) {
            if (const auto* group=drumGenreGroup(genreRows[size_t(row)])) {
                auto menu=drumGrooveMenu(*group);
                menu.showMenuAsync(PopupMenu::Options().withTargetComponent(&genreBrowser),
                    [editor=Component::SafePointer<Editor>(this)](int id) {
                        if (!editor || !editor->usesDrumGenreMenu()) return;
                        if (id>0) editor->genre.setSelectedId(id);
                        editor->refreshBrowserSelection();
                    });
            }
        }
    }
    void returnKeyPressed(int row) override { activateGenreBrowserRow(row); }

    void drawHeader(Graphics& g) {
        const bool dedicatedDrums=isDedicatedDrumEditor();
        const Rectangle<float> area{0,dedicatedDrums ? 100.f : 0.f,1600,140};
        auto moduleName=studio.productName;
        if (moduleName.startsWithIgnoreCase("HITMAKR ") || moduleName.startsWithIgnoreCase("HITMAKER "))
            moduleName=moduleName.fromFirstOccurrenceOf(" ",false,false);
        const bool hiHatMaker=dedicatedDrums && isHiHatMaker();
        const auto subtitle=hiHatMaker ? String("HATROLL")
                                       : studio.workspace<0 ? String("STUDIO") : moduleName.toUpperCase();
        if (showWorkstationFinish()) bgp::drawWorkstationMasthead(g,area,subtitle,workstationAccent());
        else bgp::drawRingsideMasthead(g,area,subtitle,look.accent);
    }
    ComboBox chordMode, chordType, strumDirection, chordPerformance;
    ToggleButton chordBassRoot{"Bass Root"};
    TextButton recordChords{"Record Chords"};
    Slider strumTime,polyRandom;
    Label polyRandomLabel;
    TextButton portamento{"Portamento"};
    std::array<TextButton,3> synthVoiceModes{TextButton{"Poly"},TextButton{"Mono"},TextButton{"Legato"}};
    struct PitchSpec { const char* name; int min,max; int bgp::PitchMotion::* field; };
    static constexpr std::array<PitchSpec,7> pitchSpecs{{
        {"Glide",1,2000,&bgp::PitchMotion::glideMs},
        {"S&H Rate",1,40,&bgp::PitchMotion::holdRate},
        {"Attack",1,1000,&bgp::PitchMotion::attackMs},
        {"Sustain",0,100,&bgp::PitchMotion::sustain},
        {"Release",1,2000,&bgp::PitchMotion::releaseMs},
        {"S&H Range",0,bgp::PitchMotion::maxHoldCents,&bgp::PitchMotion::holdCents},
        {"Env Range",0,24,&bgp::PitchMotion::range},
    }};
    std::array<Slider,pitchSpecs.size()> pitchControls;
    std::array<Label,pitchSpecs.size()> pitchLabels;
    std::vector<int> synthBrowserRows;
    ComboBox synthCategory,synthRiffMode,riffTakeMenu,chordScaleMenu,chordPlayMenu;
    TextButton learnChord,resetChord;
    bool starterMenuVisible=false;
    static constexpr int starterLocateLibrary=1001, starterFirstCategory=1002;
    static constexpr std::array<const char*,3> starterCategories{"Major","Minor","Trap"};
    File starterLibraryFolder;
    static File starterLibraryLocation() {
        return Studio::libraryLocationFile().getSiblingFile("beat-starter-library-path.txt");
    }
    TextButton editRiff{"Edit Riff"},importRiff{"Import MIDI"};
    TextButton loadMelody{"Load Melody"},loadSongStarter{"Load Song Starter"};
    int nextMelody=0,nextStarter=0;
    TextButton auditionPreset{"Preview Preset"},installSynthBank{"Install Bank"};
    struct FactoryPatch {
        String name, bank, tags;
        bgp::SynthPatch patch;
        bgp::SynthRackSettings rack;
        int source=0;
    };
    std::vector<FactoryPatch> factoryPatches;
    StringArray factoryBanks;
    int selectedFactory=-1;
    static constexpr int builtInPresets=int(bgp::synthPresetNames.size());

    static File factoryBankFile(bool preferInstalled=true) {
        const auto root=bgp::contentRoot();
        if (preferInstalled) {
            const auto imported=factoryBankFile(false);
            if (imported.existsAsFile()) return imported;
        }
        if (preferInstalled && root!=File{}) {
            const auto bank=root.getChildFile("Presets/Factory Synthesis.json");
            if (bank.existsAsFile()) return bank;
        }
        auto directory=File::getSpecialLocation(File::userApplicationDataDirectory);
       #if JUCE_LINUX
        const auto configured=SystemStats::getEnvironmentVariable("XDG_CONFIG_HOME",{});
        if (File::isAbsolutePath(configured)) directory=File(configured);
       #endif
        return directory.getChildFile("HITMAKER").getChildFile("Factory Synthesis.json");
    }

    String browserPresetName(int index) const {
        return index<builtInPresets ? String(bgp::synthPresetNames[size_t(index)])
            : factoryPatches[size_t(index-builtInPresets)].name;
    }

    void chooseFactoryBank() {
        if (bgp::contentRoot()!=File{} && installSynthBank.getButtonText()=="Content Location") {
            PopupMenu menu;
            menu.addItem(1,"Use an existing content folder");
            menu.addItem(2,"Copy factory content to another drive or folder");
            menu.addItem(3,"Install a synth preset bank");
            const Component::SafePointer<Editor> safe(this);
            menu.showMenuAsync(PopupMenu::Options{}.withTargetComponent(&installSynthBank),[safe](int choice) {
                if (!safe) return;
                if (choice==1) safe->chooseLibrary();
                if (choice==2) safe->chooseContentCopy();
                if (choice==3) safe->chooseSynthBankFile();
            });
            return;
        }
        if (bgp::contentRoot()==File{} && bgp::installedContentArchive().existsAsFile()) {
            chooseFactoryArchive();
            return;
        }
        chooseSynthBankFile();
    }

    void chooseSynthBankFile() {
        chooser=std::make_unique<FileChooser>("Install HITMAKER factory synth bank",File{}, "*.json");
        const Component::SafePointer<Editor> safe(this);
        chooser->launchAsync(FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles,
            [safe](const FileChooser& browser) {
                if (safe && browser.getResult().existsAsFile()) safe->readFactoryBank(browser.getResult(),true);
            });
    }

    void readFactoryBank(const File& file,bool install) {
        std::vector<FactoryPatch> patches;
        StringArray banks, names;
        const auto text=file.getSize()>0 && file.getSize()<=8'000'000 ? file.loadFileAsString() : String{};
        const auto data=JSON::parse(text);
        const auto* entries=data.getArray();
        if (entries && (entries->size()>0 && entries->size()<=10'000)) {
            for (const auto& entry : *entries) {
                const auto name=entry.getProperty("name",{}).toString().trim();
                const auto bank=entry.getProperty("bank",{}).toString().trim();
                const auto values=entry.getProperty("values",{});
                const auto* controls=values.getArray();
                if (name.isEmpty() || name.length()>80 || bank.isEmpty() || bank.length()>60 ||
                    names.contains(name,true) || !controls ||
                    (controls->size()!=bgp::SynthPatch::lfoShape1 && controls->size()!=bgp::SynthPatch::size)) break;
                StringArray tags;
                const auto tagList=entry.getProperty("tags",{});
                if (const auto* items=tagList.getArray())
                    for (const auto& tag : *items) tags.add(tag.toString());
                FactoryPatch patch;
                patch.name=name;
                patch.bank=bank;
                patch.tags=tags.joinIntoString(" ");
                const auto source=entry.getProperty("source",0);
                const auto designer=entry.getProperty("designer",true);
                if (!source.isInt() || int(source)<0 || int(source)>=builtInPresets || !designer.isBool()) break;
                patch.source=int(source);
                patch.patch.enabled=bool(designer);
                bool valid=true;
                for (int i=0;i<controls->size();++i) {
                    const auto& control=controls->getReference(i);
                    const int value=int(control);
                    if (!control.isInt() || value<bgp::SynthPatch::minimum[size_t(i)] ||
                        value>bgp::SynthPatch::maximum[size_t(i)]) { valid=false; break; }
                    patch.patch.values[size_t(i)]=value;
                }
                const auto readRack=[&](const char* property,auto& destination,int max) {
                    if (!entry.hasProperty(property)) return true;
                    const auto array=entry.getProperty(property,{});
                    const auto* values=array.getArray();
                    if (!values || (values->size()!=int(destination.size()) &&
                                    values->size()!=bgp::SynthRackSettings::granular)) return false;
                    for (int i=0;i<values->size();++i) {
                        const auto item=values->getReference(i);
                        if (!item.isInt() || int(item)<0 || int(item)>max) return false;
                        destination[size_t(i)]=int(item);
                    }
                    return true;
                };
                if (!valid || !readRack("wet",patch.rack.wet,100) ||
                    !readRack("amount",patch.rack.amount,100)) break;
                names.add(name);
                banks.addIfNotAlreadyThere(bank);
                patches.push_back(patch);
            }
        }
        if (!entries || patches.empty() || patches.size()!=size_t(entries->size())) {
            if (install) status.setText("Invalid HITMAKER factory synth bank",dontSendNotification);
            return;
        }
        if (install) {
            const auto target=factoryBankFile(false);
            if (target.getParentDirectory().createDirectory().failed() || !target.replaceWithText(text)) {
                status.setText("Could not install the factory synth bank",dontSendNotification);
                return;
            }
        }
        factoryPatches=std::move(patches);
        factoryBanks=std::move(banks);
        selectedFactory=-1;
        updateSynthCategoryMenu();
        if (install) {
            updatePresets();
            status.setText("Installed "+String(int(factoryPatches.size()))+" factory synth presets",dontSendNotification);
        }
    }

    void updateSynthCategoryMenu() {
        synthCategory.clear(dontSendNotification);
        synthCategory.addItem("All preset banks",1);
        const int categories=int(bgp::synthCategoryNames.size());
        for (int i=0;i<categories;++i)
            synthCategory.addItem(bgp::synthCategoryNames[size_t(i)],i+2);
        for (int i=0;i<factoryBanks.size();++i)
            synthCategory.addItem(factoryBanks[i],i+categories+2);
        synthCategory.setSelectedId(1,dontSendNotification);
    }

    void selectBrowserPreset(int index) {
        if (index<builtInPresets) { changeSynth(index); return; }
        const auto& preset=factoryPatches[size_t(index-builtInPresets)];
        checkpoint();
        studio.clearSynthOneShot();
        selectedFactory=index;
        studio.settings.promptPatch={};
        studio.settings.synthVariation=0;
        studio.settings.synthSound=preset.source;
        studio.settings.synthLevel=1000;
        studio.settings.synthPatch=preset.patch;
        auto presetRack=preset.rack;
        if (studio.workspace==17) preserveForgeEffectSelection(studio.settings.synthRack,presetRack);
        studio.settings.synthRack=presetRack;
        studio.publishForgeLayers(nullptr);
        bypassSynthExtras();
        studio.matchSynthPresetLevel();
        syncSynthRack(studio.settings.synthRack);
        synthDesigner.sync(studio.settings.synthPatch);
        studio.publish(false);
        synthPatch.setSelectedId(0,dontSendNotification);
        showPromptPatch();
        status.setText(preset.name+" / "+preset.bank,dontSendNotification);
        presetWaveform.repaint();
        if (studio.workspace==17 && activeTab==granularTab) setGranularPresetSource();
    }
    bool updatingBrowser=false;
    ListBox genreBrowser;
    std::vector<int> genreRows;
    bgp::StudioLook look;
    static constexpr int granularTab = 20, allTogetherTab = 21, soundPromptTab = 22;
    const std::array<const char*,22> navNames{"HOME","CHORDS","MELODY","HYBRID","FLEX","TYPE BEAT","BASS/808","LIGHT BEAT",
        "DRUM MACHINE","DRUM GEN","PERCUSSION","MIDI / PIANO ROLL","LIBRARY","MIXER","EFFECTS","SCALE & THEORY","SETTINGS","SYNTH","FX GENERATOR","SAMPLE CHOPS","GRANULAR","ALL TOGETHER"};
    const std::array<const char*,4> soundNames{"Warm Keys","Dark Keys","Vintage Organ","Wide Pad"};
    const std::array<const char*,10> parameterNames{"Complexity","Density","Swing","Groove","Humanize","Velocity",
        "Octave","Length","Variation","Random"};
    std::array<TextButton,22> nav;
    std::unique_ptr<bgp::PedalboardView> pedalView;
    ComboBox linkGroup;
    TextButton sendLink{"Send context"},receiveLink{"Receive context"};
    std::array<TextButton,4> presets;
    std::array<Slider,10> parameters;
    TextEditor search;
    TextButton playAll{"Play All"}, synthRegen{"Regenerate Sound"};
    std::array<TextButton,4> beatSections{TextButton{"Edit MIDI"},TextButton{"Edit Drums"},
                                         TextButton{"Edit Percussion"},TextButton{"Edit Synth"}};
    TextButton genreSynthPreset{"Genre Preset"};
    ComboBox synthDesignGenre,synthDesignType, smartCategory, smartSource;
    ToggleButton smartPresets{"Smart Presets"};
    std::array<Slider,bgp::SmartPreset::controls> smartDials;
    std::array<Label,bgp::SmartPreset::controls> smartLabels;
    ComboBox synthPatch, primaryStyle, secondaryStyle;
    Slider styleBlend;
    std::array<ToggleButton,bgp::tracks> flexParts;
    std::array<TextButton,12> theoryKeys;
    ToggleButton effectEnable{"Enable Synth Effects"};
    Slider effectDrive,effectTone;
    ToggleButton drumEffectEnable{"Enable Drum Effects"};
    TextButton auditionDrums{"Audition Drums"};
    Slider drumEffectDrive,drumEffectTone;
    TextButton browserLibrary{"FACTORY LIBRARY"}, variation{"VARIATION"}, regenerate{"REGEN MIDI"},
        playTop{"Play"}, stopTop{"Stop"}, loopTop{"Loop"}, draw{"Draw"}, select{"Select"}, erase{"Erase"},
        quantize{"Quantize"}, sampleDrop{"Drop audio or MIDI here"}, sampleGenerate{"Generate from sample"};
    ToggleButton keyLock{"Lock Key"}, scaleLock{"Lock Scale"}, soundLock{"Sound Lock"}, snap{"Snap"}, monitorMidi{"Monitor Sound"};
    ComboBox sound, octaveMenu, grid, sampleTarget, midiLoopLength;
    TextButton midiFullChords{"Full Chords"}, midiRhythmChords{"Rhythm Chords"},
               midiLead{"Lead"}, midiPluck{"Pluck"};
    TextButton midiFourBars{"4 Bars"}, midiEightBars{"8 Bars"},
               midiDownOctave{"−1 Octave"}, midiUpOctave{"+1 Octave"};
    Slider sampleTempo;
    bgp::SampleAnalysis analysis;
    std::vector<std::pair<float,float>> referencePeaks;
    double referenceSeconds=0;
    uint32_t referenceHarmonySeed=1;
    File referenceSample;
    int activeTab = 0;

    bool isDedicatedDrumEditor() const { return studio.workspace==8; }
    AffineTransform layoutTransform() const {
        if (isDedicatedDrumEditor())
            return AffineTransform::translation(0,-100).scaled(getWidth()/1600.0f,getHeight()/900.0f);
        return AffineTransform::scale(getWidth()/1600.0f,getHeight()/1000.0f);
    }
    Rectangle<int> scaled(Rectangle<int> box) const {
        return box.toFloat().transformedBy(layoutTransform()).getSmallestIntegerContainer();
    }
    bool showWorkstationFinish() const {
        return studio.workspace>=0 && studio.workspace!=17 && !studio.isDemo() && !rackLayoutActive();
    }
    bgp::PluginColors pluginColors;
    Colour defaultPluginAccent;
    String activeColorContext;
    void refreshPluginAccent() {
        if (studio.workspace==17) return;
        const bool hats=isHiHatMaker();
        const auto context=hats ? String("Hi-Hat Maker") : studio.productName;
        if (activeColorContext!=context) {
            activeColorContext=context;
            pluginColors.setContext(context,hats ? Colour(0xff25c7ff) : defaultPluginAccent);
        }
        if (look.accent!=pluginColors.accent()) look.setAccent(pluginColors.accent());
    }
    Colour workstationAccent() const { return look.accent; }
    void panel(Graphics& g,Rectangle<float> box) const {
        if (showWorkstationFinish() || studio.workspace==17) bgp::StudioLook::workstationPanel(g,box,workstationAccent(),forgeChassis,forgeFinish);
        else bgp::StudioLook::metalPanel(g,box,look.accent);
    }
    static void caption(Graphics& g,const String& text,Rectangle<int> box,float height,
                        Justification align = Justification::centred) {
        g.setColour(Colour(0xfff1eee9));
        g.setFont(FontOptions(height).withStyle("Bold"));
        g.drawFittedText(text,box,align,1);
    }
    ComboBox rollPitch,rollOctave;
    TextButton applyRollPitch{"Set Note Pitch"};
    void setupRollPitchControls() {
        addChildComponent(rollPitch);
        addChildComponent(rollOctave);
        addChildComponent(applyRollPitch);
        rollPitch.setName("Piano roll pitch");
        rollOctave.setName("Piano roll octave");
        rollPitch.setTooltip("Choose the pitch to reveal on the piano roll.");
        rollOctave.setTooltip("Choose the octave to reveal on the piano roll. Middle C is C4.");
        applyRollPitch.setTooltip("Apply this pitch and octave to the selected MIDI note.");
        for (int pitch=0;pitch<12;++pitch)
            rollPitch.addItem(MidiMessage::getMidiNoteName(pitch,true,false,4),pitch+1);
        for (int octave=-1;octave<=9;++octave)
            rollOctave.addItem("Oct "+String(octave),octave+2);
        const auto sync=[this](int pitch) {
            rollPitch.setSelectedId(pitch%12+1,dontSendNotification);
            rollOctave.setSelectedId(pitch/12+1,dontSendNotification);
        };
        sync(roll.viewPitch());
        roll.onPitchViewChanged=sync;
        const auto selected=[this] {
            return jlimit(0,127,(rollOctave.getSelectedId()-1)*12+rollPitch.getSelectedId()-1);
        };
        const auto navigate=[this,selected,sync] {
            const auto pitch=selected();
            roll.revealPitch(pitch);
            sync(pitch);
        };
        rollPitch.onChange=navigate;
        rollOctave.onChange=navigate;
        applyRollPitch.onClick=[this,selected] {
            if (!roll.setSelectedPitch(selected()))
                status.setText("Select a MIDI note first.",dontSendNotification);
        };
    }
    void setTool(Roll::Tool selected) {
        roll.tool=selected;
        int index=0;
        for (auto* control : {&draw,&select,&erase})
            control->setColour(TextButton::buttonColourId,Colour(index++==selected ? 0xff790c09 : 0xff171717));
    }
    void updateChordControls() {
        const bool visible=isSynthWorkspace() && !studio.isDemo();
        const bool enabled=studio.chordScale.load()!=0;
        chordScaleMenu.setVisible(visible);
        chordPlayMenu.setVisible(visible);
        learnChord.setVisible(visible);
        resetChord.setVisible(visible);
        chordPlayMenu.setEnabled(enabled);
        learnChord.setEnabled(enabled);
        resetChord.setEnabled(enabled);
        learnChord.setButtonText(studio.chordLearning.load() ? "Lock Chord" :
                                 studio.chordVoicing.load() ? "Relearn Chord" : "Learn Chord");
        synthRiffMode.setEnabled(!enabled);
        const bool starter=showsStarterPage();
        starterLength.setVisible(starter);
        starterTranspose.setVisible(starter);
        if (studio.workspace==17 && activeTab==17) {
            generate.setButtonText(starter ? "GENERATE MIDI" : showsForgeLayers() ? "GENERATE FRAME" : "GENERATE SOUND");
            generate.setTooltip(starter ? "Create a new MIDI variation of the starter on the piano roll."
                                        : "Generate an editable synth sound.");
        }
        if (starter) {
            const auto length=studio.userPhrase(studio.synthRiffBank.load()).bars;
            starterLength.setSelectedId(length==4 || length==8 ? length : 0,dontSendNotification);
            starterLength.setTextWhenNothingSelected(String(length)+" Bars");
        }
        const bool phrases=visible && (studio.workspace!=17 || starter);
        synthRiffMode.setVisible(phrases);
        editRiff.setVisible(phrases && !enabled);
        importRiff.setVisible(phrases && !enabled);
        riffTakeMenu.setVisible(phrases && !enabled);
        loadMelody.setVisible(showsStarterPage() && !enabled);
        loadSongStarter.setVisible(showsStarterPage() && !enabled);
    }

    void updatePresets() {
        const bool synthBrowser=isSynthWorkspace();
        const bool showBrowser=studio.workspace!=19 && !isHiHatMaker();
        genreBrowser.setVisible(showBrowser);
        search.setVisible(showBrowser);
        browserLibrary.setVisible(showBrowser && !synthBrowser && !studio.isDemo());
        if (isDedicatedDrumEditor())
            browserLibrary.setButtonText(activeTab==12 ? "BACK TO DRUMS" : "FACTORY LIBRARY");
        synthCategory.setVisible(synthBrowser);
        presetWaveform.setVisible(synthBrowser && !(activeTab==17 && smartPresets.getToggleState()));
        presetWaveform.repaint();
        auditionPreset.setVisible(synthBrowser);
        installSynthBank.setVisible(synthBrowser && !studio.isDemo());
        synthRiffMode.setVisible(synthBrowser && !studio.isDemo());
        editRiff.setVisible(synthRiffMode.isVisible());
        importRiff.setVisible(synthRiffMode.isVisible());
        updateChordControls();
        search.setTextToShowWhenEmpty(showsKitFolders() ? "Search kits..." : showsStarterPage() ? "Search starters..." : synthBrowser ? "Search presets..." : "Search sounds...",Colour(0xffada6a0));
        if (showsStarterPage()) {
            starterBrowserRows.clear();
            const auto term=search.getText().trim();
            for (int i=0;i<int(bgp::songStarterClips.size());++i)
                if ((starterName(i)+" "+String(bgp::songStarterClips[size_t(i)].bpm)+" BPM").containsIgnoreCase(term))
                    starterBrowserRows.push_back(i);
        } else if (synthBrowser) {
            synthBrowserRows.clear();
            const auto filter=search.getText().trim();
            const auto bank=synthCategory.getSelectedId()-2;
            for (int i=0;i<int(bgp::synthPresetNames.size());++i) {
                const auto category=bgp::synthPresetCategory(i);
                if ((bank<0 || category==bank) &&
                    (String(bgp::synthPresetNames[size_t(i)]).containsIgnoreCase(filter) ||
                     String(bgp::synthCategoryNames[size_t(category)]).containsIgnoreCase(filter)))
                    synthBrowserRows.push_back(i);
            }
            const int expansion=bank-int(bgp::synthCategoryNames.size());
            for (size_t i=0;i<factoryPatches.size();++i) {
                const auto& preset=factoryPatches[i];
                if ((bank<0 || (isPositiveAndBelow(expansion,factoryBanks.size()) && preset.bank==factoryBanks[expansion])) &&
                    (preset.name.containsIgnoreCase(filter) || preset.bank.containsIgnoreCase(filter) ||
                     preset.tags.containsIgnoreCase(filter)))
                    synthBrowserRows.push_back(builtInPresets+int(i));
            }
        }
        if (showsKitFolders()) refreshKitRows();
        refreshBrowserSelection(true);
        int row=0;
        for (int i=0;i<int(presets.size());++i) {
            auto& button=presets[size_t(i)];
            const bool match=showBrowser && !synthBrowser && !showsKitFolders() && button.getButtonText().containsIgnoreCase(search.getText());
            button.setVisible(match);
            if (match) button.setBounds(scaled({22,777+row++*26,191,24}));
            button.setColour(TextButton::buttonColourId,Colour(sound.getSelectedId()==i+1 ? 0xff790c09 : 0xff171717));
        }
        repaint();
    }
    void refreshBrowserSelection(bool refreshContent=false) {
        const ScopedValueSetter<bool> guard(updatingBrowser,true);
        if (refreshContent) {
            genreBrowser.setName(showsKitFolders() ? "Drum kit browser" : showsStarterPage() ? "Song starter browser" : isSynthWorkspace() ? "Synth preset browser" : "Genre browser");
            genreBrowser.updateContent();
        }
        if (showsKitFolders()) {
            const auto loaded=std::find_if(kitRows.begin(),kitRows.end(),[this](const auto& item) {
                return item.kit>=0 && studio.settings.drumSound==0 && kits[size_t(item.kit)].directory==studio.kitFolder;
            });
            if (loaded==kitRows.end()) genreBrowser.deselectAllRows();
            else genreBrowser.selectRow(int(loaded-kitRows.begin()));
            return;
        }
        if (showsStarterPage()) {
            const int index=studio.synthRiffBank.load()==Studio::songStarterBank ? riffTakeMenu.getSelectedId()-1 : -1;
            const auto row=std::find(starterBrowserRows.begin(),starterBrowserRows.end(),index);
            if (row==starterBrowserRows.end()) genreBrowser.deselectAllRows();
            else genreBrowser.selectRow(int(row-starterBrowserRows.begin()));
            return;
        }
        if (isSynthWorkspace()) {
            if (selectedFactory>=builtInPresets) {
                const auto& preset=factoryPatches[size_t(selectedFactory-builtInPresets)];
                if (studio.settings.promptPatch.active() || studio.settings.synthSound!=preset.source ||
                    studio.settings.synthPatch.enabled!=preset.patch.enabled)
                    selectedFactory=-1;
            }
            const auto found=std::find(synthBrowserRows.begin(),synthBrowserRows.end(),selectedFactory>=0 ? selectedFactory : studio.settings.synthSound);
            if (found==synthBrowserRows.end()) genreBrowser.deselectAllRows();
            else genreBrowser.selectRow(int(found-synthBrowserRows.begin()));
        } else {
            const int index=genre.getSelectedId()-1;
            const int parent=usesDrumGenreMenu() ? drumGenreParent(index) : index;
            const auto found=std::find(genreRows.begin(),genreRows.end(),parent);
            if (found==genreRows.end()) genreBrowser.deselectAllRows();
            else genreBrowser.selectRow(int(found-genreRows.begin()));
        }
    }
    unsigned scopeForTab() const {
        if (studio.isMidiWorkspace() && (activeTab==4 || activeTab==5))
            return activeTab==4 ? studio.settings.flexMask & bgp::midiRoles : bgp::midiRoles;
        if ((studio.workspace==Studio::melodyWorkspace && activeTab==2) || studio.isDemo()) return bgp::roleBit(bgp::melody);
        if (studio.workspace==3 || (studio.workspace==Studio::melodyWorkspace && activeTab==3)) return Studio::hybridRoles;
        if (studio.workspace==1) return bgp::roleBit(bgp::chords);
        if (studio.workspace==6) return bgp::roleBit(bgp::bass);
        if (studio.workspace==11) return bgp::roleBit(bgp::melody);
        switch (activeTab) {
            case 4: return studio.settings.flexMask;
            case 5: case 7: case allTogetherTab: return bgp::allRoles;
            case 8: case 9: return bgp::roleBit(bgp::drums);
            case 10: return bgp::roleBit(bgp::percussion);
            case 19: case granularTab: return 0;
            case 14: case 17: case soundPromptTab: return bgp::roleBit(bgp::synth);
            default: return bgp::midiRoles;
        }
    }

    unsigned playbackScope() const {
        if (studio.isMidiWorkspace()) return scopeForTab() & bgp::midiRoles;
        if (activeTab==13) return studio.audition.load();
        return activeTab==5 || activeTab==7 ? bgp::midiRoles : scopeForTab();
    }

    void startPlayback(unsigned scope) {
        studio.audition.store(scope);
        studio.playing.store(true);
        const auto label=scope==bgp::allRoles ? "Playing all tracks"
            : scope==bgp::roleBit(bgp::drums) ? "Playing drums"
            : scope==bgp::roleBit(bgp::percussion) ? "Playing percussion"
            : scope==bgp::roleBit(bgp::synth) ? "Playing synth" : "Playing MIDI";
        status.setText(label,dontSendNotification);
    }

    void stopPlayback() {
        if (activeTab==19) chops.stopFlipPreview();
        studio.stopAudition(playbackScope());
        hostSync.setToggleState(false,dontSendNotification);
        status.setText("Stopped",dontSendNotification);
    }

    void changeSynth(int patch) {
        selectedFactory=-1;
        if (!isPositiveAndBelow(patch,int(bgp::synthPresetNames.size())) || (patch==studio.settings.synthSound && !studio.synthOneShotSnapshot().second && studio.settings.synthVariation==0 && !studio.settings.synthPatch.enabled && !studio.settings.promptPatch.active() && !studio.settings.synthRack.enabled() && !studio.settings.effects && !studio.forgeLayerSnapshot())) return;
        checkpoint();
        studio.clearSynthOneShot();
        studio.settings.synthSound=patch;
        studio.settings.synthVariation=0;
        studio.settings.promptPatch={};
        studio.settings.synthLevel=1000;
        studio.settings.synthPatch.enabled=false;
        studio.settings.synthPatch.resonator.enabled=false;
        bgp::SynthRackSettings rack;
        if (studio.workspace==17) preserveForgeEffectSelection(studio.settings.synthRack,rack);
        studio.settings.synthRack=rack;
        if (studio.workspace==17) studio.publishForgeLayers(nullptr);
        bypassSynthExtras();
        syncSynthRack(studio.settings.synthRack);
        studio.matchSynthPresetLevel();
        synthDesigner.sync(studio.settings.synthPatch);
        studio.publish(false);
        synthPatch.setSelectedId(patch+1,dontSendNotification);
        refreshBrowserSelection();
        showPromptPatch();
        showSynthSound();
        if (studio.workspace==17 && activeTab==granularTab) setGranularPresetSource();
    }
    void bypassSynthExtras() {
        if (studio.workspace!=17) return;
        studio.settings.effects=false;
        effectEnable.setToggleState(false,dontSendNotification);
    }

    void showSynthSound() {
        presetWaveform.repaint();
        const auto& s=studio.settings;
        const auto label=String("Synth sound: ")+bgp::synthPresetNames[size_t(s.synthSound)];
        status.setText(s.synthVariation==0 ? label : label+" / Variation "+String(s.synthVariation),
                       dontSendNotification);
    }

    bool showsGenerationHeader() const {
        return !isHiHatMaker() && studio.workspace!=17 && studio.workspace!=8 && studio.workspace!=19;
    }

    bool isSynthWorkspace() const {
        return activeTab==17 || activeTab==soundPromptTab || (studio.workspace==17 && activeTab==granularTab);
    }

    static bool usesChordOptions(int tab) {
        return tab==0 || tab==1 || tab==3 || tab==4 || tab==5 || tab==7;
    }
    static bool usesGenerationOptions(int tab) { return tab<=11; }
    static bool usesReferenceSample(int tab) { return tab==0 || tab==1 || tab==2 || tab==3 || tab==4 || tab==6 || tab==8 || tab==9 || tab==10 || tab==11; }

    void selectTab(int tab,bool stopOnChange=true) {
        if (tab!=17 && showsStarterPage()) {
            const int bank=studio.synthRiffBank.exchange(0);
            if (bank>=Studio::customRiffBank) studio.rememberedForgeStarter.store(bank);
            studio.previewRiffRoot.store(-1);
            synthRollToggle.setToggleState(false,dontSendNotification);
            roll.showRiff(false);
        }
        if (studio.workspace>=0 && tab!=studio.initialTab() &&
            !(studio.workspace==Studio::melodyWorkspace && (tab==3 || tab==4 || tab==5)) &&
            !(studio.workspace==8 && (tab==9 || tab==10 || tab==12)) &&
            !(studio.workspace==17 && tab==soundPromptTab)) return;
        if (tab==18) {
            if (!pedalView) return;
            if (activeTab==granularTab) {
                stopPlayback();
                studio.granularKeyboardEnabled.store(false);
                granularView.keyboardActive(false);
            }
            pedalView->setVisible(true);
            pedalView->toFront(false);
            return;
        }
        const bool changed=tab!=activeTab;
        if (changed) roll.clearBarSelection();
        const bool wasGrouped=usesDrumGenreMenu();
        activeTab=tab;
        if (wasGrouped!=usesDrumGenreMenu()) {
            updateGenreMenu();
            refreshBrowserSelection(true);
        }
        updateGenerationHeader();
        if (changed && stopOnChange && tab!=13) stopPlayback();
        for (int i=0;i<int(nav.size());++i)
        {
            nav[size_t(i)].setColour(TextButton::buttonColourId,Colour(i==(tab==soundPromptTab ? 17 : activeTab) ? 0xff790c09 : 0xff171717));
            if (studio.workspace>=0)
                nav[size_t(i)].setVisible(!isDedicatedDrumEditor() &&
                    ((i==studio.initialTab() && studio.workspace!=2 && studio.workspace!=6) ||
                     (studio.workspace==2 && i==11) ||
                     (studio.workspace==Studio::melodyWorkspace && (i==3 || i==4 || i==5))));
        }
        const int modes[]={1,2,3,4,0,0,5,1,6,6,7,1,0,0,0,0,0,0,0,0,0,0,0};
        if (modes[tab]) mode.setSelectedId(modes[tab],dontSendNotification);
        const auto scope=scopeForTab();
        const bool wholeBeat=tab==7;
        const bool allTogether=tab==allTogetherTab;
        playAll.setVisible(allTogether);
        generate.setVisible(!allTogether);
        regenerate.setVisible(!allTogether);
        undo.setVisible(!allTogether);
        redo.setVisible(!allTogether);
        chordMode.setVisible(usesChordOptions(tab));
        const bool canStrum=usesChordOptions(tab) || isSynthWorkspace();
        strumDirection.setVisible(canStrum);
        strumTime.setVisible(canStrum);
        for (auto* control : std::initializer_list<Component*>{&arpSource,&arpDirection,&arpRate,&arpRhythm,&midiGenerator,
                 &arpOctaves,&arpGate,&arpSwingControl,&arpProfile})
            control->setVisible(tab==11 && (studio.workspace==11 || control==&arpSource || control==&arpDirection ||
                control==&arpRate || control==&arpRhythm || control==&midiGenerator));
        chordType.setVisible(usesChordOptions(tab));
        const bool canShapeChords=studio.workspace==Studio::melodyWorkspace && tab==3;
        chordPerformance.setVisible(studio.workspace==1);
        chordBassRoot.setVisible(studio.workspace==1);
        bassRhythmDensity.setVisible(studio.workspace==6 && tab==6);
        bassRuleGlide.setVisible(studio.workspace==6 && tab==6);
        recordChords.setVisible(studio.workspace==1);
        const bool canShapeMelody=studio.workspace==Studio::melodyWorkspace && (tab==2 || tab==3);
        midiFullChords.setVisible(canShapeChords);
        midiRhythmChords.setVisible(canShapeChords);
        midiLead.setVisible(canShapeMelody);
        midiPluck.setVisible(canShapeMelody);
        for (auto& control : parameters) control.setVisible(usesGenerationOptions(tab));
        roll.shownRoles=(tab==1 || tab==2 || tab==3 || tab==6) ? generationMask() : scope;
        roll.readOnly=allTogether;
        for (auto& button : beatSections) button.setVisible(wholeBeat || allTogether);
        for (auto* control : std::initializer_list<Component*>{&sampleDrop,&sampleTempo,&sampleTarget,&sampleGenerate})
            control->setVisible(usesReferenceSample(tab) && !studio.isDemo());
        if (studio.workspace==6) sampleTarget.setVisible(false);
        if (usesReferenceSample(tab) && (changed || !stopOnChange)) {
            const int target=tab==6 ? 2 : (tab==8 || tab==9) ? 3 : tab==10 ? 4 : 1;
            sampleTarget.setSelectedId(target,dontSendNotification);
        }
        roll.editRole=scope==bgp::roleBit(bgp::drums) ? bgp::drums
                     : scope==bgp::roleBit(bgp::percussion) ? bgp::percussion
                     : scope==bgp::roleBit(bgp::synth) ? bgp::synth
                     : tab==1 ? bgp::chords : tab==6 ? bgp::bass : bgp::melody;
        regenerate.setEnabled(tab!=14 && tab!=17 && tab!=15);
        regenerate.setButtonText(tab==17 ? "REGEN SOUND" : tab==4 ? "REGEN FLEX" : tab==5 ? "REGEN TYPE BEAT" : wholeBeat ? "REGEN FULL BEAT"
            : scope==bgp::roleBit(bgp::drums) ? "REGEN DRUMS"
            : scope==bgp::roleBit(bgp::percussion) ? "REGEN PERCUSSION" : "REGEN MIDI");
        variation.setVisible(!wholeBeat && !allTogether);
        variation.setButtonText("VARIATION");
        generate.setEnabled(tab!=13 && tab!=15 && (tab!=4 || scope!=0));
        regenerate.setEnabled(regenerate.isEnabled() && (tab!=4 || scope!=0));
        variation.setEnabled(generate.isEnabled());
        generate.setButtonText(tab==6 ? "GENERATE BASSLINE/808" : tab==4 ? "GENERATE FLEX" : tab==5 ? "GENERATE TYPE BEAT" : scope==bgp::roleBit(bgp::drums) ? "GENERATE DRUMS"
            : scope==bgp::roleBit(bgp::percussion) ? "GENERATE PERCUSSION"
            : scope==bgp::roleBit(bgp::synth) ? "GENERATE SYNTH"
            : scope==bgp::allRoles ? "GENERATE FULL BEAT" : "GENERATE MIDI");
        generate.setTooltip(tab==6 ? "Generate a bassline in the selected key and scale."
                                   : "The gloves clash when a new pattern is generated.");
        if (tab == 11) {
            updateMidiGeneratorButton();
            midiGenerator.setVisible(studio.workspace!=11 && studio.workspace!=2);
        }
        if (studio.workspace==1 && tab==1) generate.setButtonText("GENERATE CHORDS");
        if ((studio.workspace==Studio::melodyWorkspace && tab==2) || studio.isDemo()) generate.setButtonText("GENERATE MELODY");
        if (studio.workspace==3 || (studio.workspace==Studio::melodyWorkspace && tab==3)) generate.setButtonText("GENERATE HYBRID");
        if (studio.workspace==6) syncBassTab();
        if (studio.workspace==11) {
            regenerate.setButtonText("REGEN ARP");
            variation.setVisible(false);
        }
        const bool synthWorkspace=isSynthWorkspace();
        if (synthWorkspace) {
            regenerate.setVisible(false);
            variation.setVisible(false);
        }
        const bool canExportAudio=!isHiHatMaker() && !synthWorkspace && !studio.isMidiWorkspace() && !studio.isDemo();
        const bool canExportMidi=!synthWorkspace && tab!=19 && tab!=granularTab && !studio.isDemo();
        wave.setVisible(canExportAudio);
        dragAudio.setVisible(canExportAudio);
        dragMidi.setVisible(canExportMidi);
        midi.setVisible(canExportMidi);
        saveSynthPreset.setVisible(synthWorkspace && tab!=granularTab);
        save.setVisible(!synthWorkspace);
        load.setButtonText(synthWorkspace ? "Load Preset" : "Load");
        if (tab == 13) {
            generate.setButtonText("MIX THAT HIT");
            generate.setTooltip("Mixer workspace");
            regenerate.setVisible(false);
            variation.setVisible(false);
        }
        setWorkspace(tab==soundPromptTab ? 8 : tab==12 ? 1 : (tab==8 || tab==9) ? 2 : tab==13 ? 3 : tab==16 ? 4 : tab==17 ? 5 : tab==14 ? 6 : tab==15 ? 7 : 0);
        const bool chopping = tab == 19;
        studio.chopWorkspace.store(chopping);
        chops.setVisible(chopping);
        granularView.setVisible(tab==granularTab);
        if (studio.workspace==17) {
            synthDesignPage.setVisible(true);
            synthPromptPage.setVisible(true);
            synthRollToggle.setVisible(true);
            if (tab==granularTab && !granularView.hasSourceInLayer()) setGranularPresetSource();
        }
        granularView.keyboardActive(tab==granularTab);
        studio.granularKeyboardEnabled.store(tab==granularTab);
        midi.setEnabled(tab!=granularTab);
        if (tab==17 && studio.workspace==17) {
            generate.setButtonText("GENERATE SOUND");
            generate.setTooltip("Create an editable synth patch for the selected genre and sound type.");
        }
        if (tab==soundPromptTab) {
            generate.setButtonText("GENERATE SOUND");
            generate.setTooltip("Build a playable synth patch from the description.");
            regenerate.setEnabled(false);
            variation.setEnabled(false);
            showPromptPatch();
        }
        if (tab==granularTab) {
            granularView.toFront(false);
            generate.setButtonText("GENERATE TEXTURE");
            generate.setTooltip("Generate a new texture from the current frame and mode.");
            regenerate.setEnabled(false);
            variation.setEnabled(false);
            status.setText("Granular | Choose a mode or generate a variation",dontSendNotification);
        }
        if (chopping) {
            chops.setTempo(tempo.getValue());
            chops.toFront(false);
            syncChopPage();
        }
    }

    void syncChopPage() {
        if (activeTab!=19) return;
        const bool flip=chops.isFlipPage();
        const bool beatHead=chops.isBeatHeadPage();
        regenerate.setVisible(false);
        regenerate.setEnabled(false);
        variation.setVisible(true);
        variation.setEnabled(chops.canVaryChops());
        variation.setButtonText("AUDIO VARIATION");
        variation.setTooltip(beatHead ? "Roll a different beat drop." : "Change the playback order of the loaded chops.");
        generate.setButtonText(beatHead ? "ROLL DROP" : flip ? "GENERATE FLIP" : "GENERATE CHOPS");
        generate.setEnabled(chops.hasSample());
        generate.setTooltip(beatHead ? "Roll a stack of moves for your beat drop." : flip ? "Generate a new arrangement of the loop."
                                 : "Slice the loaded sample using the selected chopping mode.");
        status.setText(beatHead ? "Beat Head | Drop in audio, roll or stack moves, then press Play." : flip ? "Loop Flip | Generate a variation, then press Play."
                            : "Chop Deck | Drop an audio sample and play its slices from the pads.",dontSendNotification);
        if (studio.workspace==19) {
            const auto active=workstationAccent().interpolatedWith(Colours::black,.26f);
            const auto inactive=look.surface(Colour(0xff141716),.5f);
            nav[19].setColour(TextButton::buttonColourId,flip || beatHead ? inactive : active);
            beatHeadTab.setColour(TextButton::buttonColourId,beatHead ? active : inactive);
            loopFlipTab.setColour(TextButton::buttonColourId,flip ? active : inactive);
        }
    }

    unsigned generationMask() const {
        const unsigned masks[]{bgp::midiRoles,1,2,7,8,16,32};
        if (activeTab==4) return studio.isMidiWorkspace() ? studio.settings.flexMask & bgp::midiRoles : studio.settings.flexMask;
        const auto scope=scopeForTab();
        return scope==bgp::midiRoles && activeTab!=5 ? masks[jlimit(0,6,mode.getSelectedId()-1)] : scope;
    }
    void updateFlex() {
        const auto mask=studio.settings.flexMask;
        for (int role=0;role<bgp::tracks;++role)
            flexParts[size_t(role)].setToggleState((mask & bgp::roleBit(role))!=0,dontSendNotification);
        if (activeTab==4) {
            stopPlayback();
            const auto available=scopeForTab();
            roll.shownRoles=available;
            generate.setEnabled(available!=0);
            regenerate.setEnabled(available!=0);
            variation.setEnabled(available!=0);
            roll.repaint();
        }
    }
    void updateStyle() {
        auto& s=studio.settings;
        const int a=primaryStyle.getSelectedId()-1, b=secondaryStyle.getSelectedId()-1;
        if (a<0 || b<0) return;
        s.primaryStyle=a;
        s.secondaryStyle=b;
        s.styleBlend=int(styleBlend.getValue());
        studio.publish(false);
    }
    void updateTheory() {
        if (key.getSelectedId()<1 || scale.getSelectedId()<1) return;
        const int root=key.getSelectedId()-1;
        const auto& intervals=bgp::scales[size_t(scale.getSelectedId()-1)];
        for (int pitch=0;pitch<12;++pitch) {
            const auto member=std::find(intervals.begin(),intervals.end(),(pitch+12-root)%12)!=intervals.end();
            theoryKeys[size_t(pitch)].setColour(TextButton::buttonColourId,
                Colour(pitch==root ? 0xff790c09 : member ? 0xff715222 : 0xff171717));
        }
        repaint();
    }
    void updateMidiGeneratorButton() {
        if (activeTab != 11) return;
        const auto arp = midiGenerator.getSelectedId() == 1;
        generate.setButtonText(arp ? "GENERATE ARP" : "GENERATE MIDI");
        generate.setTooltip(arp ? "Generate an arpeggio using the selected source, direction, rate and rhythm."
                                : "Generate a MIDI pattern.");
        for (auto* option : {&arpSource, &arpDirection, &arpRate, &arpRhythm}) option->setEnabled(arp);
    }
    void receiveSuiteLink() {
        auto message=bgp::SuiteLink::receive(bgp::SuiteLink::location(linkGroup.getText()));
        if (!message) {
            status.setText("No context in "+linkGroup.getText(),dontSendNotification);
            return;
        }
        checkpoint();
        auto& s=studio.settings;
        s.key=message->settings.key;
        s.scale=message->settings.scale;
        s.tempo=message->settings.tempo;
        s.genre=message->settings.genre;
        s.bars=message->settings.bars;
        auto& notes=studio.pattern;
        const bool useHarmony=studio.workspace==6 || studio.workspace==11;
        notes.erase(std::remove_if(notes.begin(),notes.end(),[&](const auto& note) {
            return !bgp::valid(s,note) || (useHarmony && note.role==bgp::chords);
        }),notes.end());
        if (useHarmony) {
            const auto count=std::min(message->chords.size(),size_t(maxNotes)-notes.size());
            notes.insert(notes.end(),message->chords.begin(),message->chords.begin()+count);
        }
        studio.publish();
        syncSettings();
        roll.repaint();
        status.setText("Context received from "+linkGroup.getText(),dontSendNotification);
    }
    static void randomizeTonality(bgp::Settings& settings) {
        std::mt19937 random(settings.seed);
        const auto next=[&](int current,int choices) {
            const int offset=std::uniform_int_distribution<int>(1,choices-1)(random);
            return (current+offset)%choices;
        };
        // Draw both values so applying one lock cannot change the other draw.
        const int nextKey=next(settings.key,12);
        const int nextScale=next(settings.scale,int(bgp::scaleNames.size()));
        if (!settings.keyLocked) settings.key=nextKey;
        if (!settings.scaleLocked) settings.scale=nextScale;
    }
    int selectedArpSpacing() const {
        constexpr std::array<int,6> divisions{2*bgp::ticksPerStep,bgp::ticksPerStep,bgp::ticksPerTriplet,
            bgp::ticksPerStep/2,bgp::ticksPerTriplet/2,bgp::ticksPerQuarter};
        return divisions[size_t(jlimit(0,int(divisions.size())-1,arpRate.getSelectedId()-1))];
    }
    bgp::Pattern buildArp(const bgp::Settings& settings,const bgp::Pattern& chords,bool vary) const {
        const auto direction=bgp::ArpDirection(jlimit(0,int(bgp::ArpDirection::pedal),arpDirection.getSelectedId()-1));
        const auto spacing=selectedArpSpacing();
        return bgp::makeArpeggio(settings,chords,direction,spacing,vary ? int(settings.seed%24) : 0,vary,
                                 bgp::ArpRhythm(jlimit(0,2,arpRhythm.getSelectedId()-1)));
    }

    void generateMidiArp(bool =true,bool variationTake=false) {
        if (studio.heldArp.load()) {
            status.setText("Hold a chord on your MIDI keyboard.",dontSendNotification);
            return;
        }
        auto chords=studio.pattern;
        const auto& linked=studio.currentLiveHarmony();
        if (linked) chords=linked->chords;
        const bool fresh=!linked && (arpSource.getSelectedId()==2 ||
            std::none_of(chords.begin(),chords.end(),[](const auto& note) { return note.role==bgp::chords; }));
        auto settings=studio.settings;
        if (linked) linked->applyContext(settings);
        else settings.bars=int(bars.getValue());
        if (fresh) {
            settings.key=key.getSelectedId()-1;
            settings.scale=scale.getSelectedId()-1;
        }
        ++settings.seed;
        if (fresh) {
            settings.mask=bgp::roleBit(bgp::chords);
            settings.complexity=50;
            chords=bgp::isChordScale(settings.scale) ? bgp::generateChordProgression(settings)
                : bgp::generate(settings,variationTake);
        } else if (!linked) {
            chords.erase(std::remove_if(chords.begin(),chords.end(),
            [](const auto& note) { return note.role!=bgp::chords; }),chords.end());
            fitMidiLoop(chords,studio.settings.bars,settings.bars);
        }
        auto arpeggio=buildArp(settings,chords,variationTake);
        if (arpeggio.empty()) return;
        checkpoint();
        studio.settings.seed=settings.seed;
        studio.settings.bars=settings.bars;
        if (fresh) {
            studio.settings.key=settings.key;
            studio.settings.scale=settings.scale;
            key.setSelectedId(settings.key+1,dontSendNotification);
            scale.setSelectedId(settings.scale+1,dontSendNotification);
            updateTheory();
        }
        auto& pattern=studio.pattern;
        pattern.erase(std::remove_if(pattern.begin(),pattern.end(),
            [](const auto& note) { return note.role==bgp::melody; }),pattern.end());
        trimMidiLoop(pattern,settings.bars);
        if (pattern.size()<size_t(maxNotes))
            pattern.insert(pattern.end(),arpeggio.begin(),arpeggio.begin()+std::min(arpeggio.size(),size_t(maxNotes)-pattern.size()));
        studio.publish();
        generate.hit();
        status.setText("Arpeggio generated on the Melody lane",dontSendNotification);
        roll.repaint();
    }

    void generatePattern(uint32_t seedChange,int referenceRole=-1,bool newKey=true,bool referenceArp=false,bool variationTake=false,
                         bool keepKit=false,bool recordUndo=true) {
        if (studio.workspace==6 && studio.settings.bass808 && referenceRole<0
            && uploadedBassPatterns.getSelectedId()>1 && !uploadedBassFiles.isEmpty()) {
            const int choice=uploadedBassPatterns.getSelectedId();
            const int index=choice==2 ? int((studio.settings.seed+seedChange)%unsigned(uploadedBassFiles.size()))
                                      : choice-3;
            if (isPositiveAndBelow(index,uploadedBassFiles.size()))
                loadUploadedBassPattern(uploadedBassFiles[index],seedChange,true);
            return;
        }
        if (referenceRole<0 && generationMask()==0) return;
        const bool usingAutomaticKit=automaticKitFolder!=File{} && studio.kitFolder==automaticKitFolder
            && std::none_of(studio.customSamples.begin(),studio.customSamples.end(),[](const auto& file) {
                return file!=File{};
            });
        const bool drumTake=studio.workspace==8 && referenceRole<0
            && (generationMask() & bgp::roleBit(bgp::drums))!=0;
        const int drumGenre=genre.getSelectedId()-1;
        const bool ruleTake=drumTake && (!houseMidi.isVisible() || houseMidi.getSelectedId()<=1);
        const bool keepDrumPalette=(drumGenre==4 || drumGenre==bgp::reggaetonGenre) &&
            (studio.selectedKit || studio.settings.drumSound>0);
        int nextFactoryKit=0;
        std::unique_ptr<bgp::Kit> nextKit;
        if (!keepKit && drumTake && !keepDrumPalette && (studio.settings.drumSound==0 || studio.settings.drumSound==automaticStockSound)
            && (!studio.selectedKit || usingAutomaticKit))
            std::tie(nextFactoryKit,nextKit)=differentFactoryDrumKit(genre.getSelectedId()-1,usingAutomaticKit);
        const bool stockTake=!keepKit && drumTake && !keepDrumPalette && !nextKit && !studio.selectedKit
            && (studio.settings.drumSound==0 || studio.settings.drumSound==automaticStockSound);
        if (recordUndo) checkpoint(nextKit!=nullptr);
        auto& s=studio.settings;
        const int previousKey=s.key, previousScale=s.scale, previousSound=s.sound;
        const int previousBars=s.bars, previousTempo=s.tempo;
        s.key=key.getSelectedId()-1; s.scale=scale.getSelectedId()-1;
        s.bars=int(bars.getValue());
        const auto dawBpm=studio.hostTempo.load();
        s.tempo=dawBpm>0 ? jlimit(40,240,roundToInt(dawBpm)) : int(tempo.getValue());
        s.genre=genre.getSelectedId()-1; s.sound=sound.getSelectedId()-1;
        s.density=int((studio.workspace==8 ? drumDensity : parameters[1]).getValue());
        s.complexity=studio.workspace==8 ? s.density : int(parameters[0].getValue());
        s.swing=int(parameters[2].getValue()); s.groove=int(parameters[3].getValue());
        s.humanize=int(parameters[4].getValue()); s.velocity=int(parameters[5].getValue());
        s.octave=int(parameters[6].getValue()); s.length=int(parameters[7].getValue());
        s.randomness=int(parameters[9].getValue());
        s.mask=generationMask();
        if (activeTab==5 && referenceRole<0) bgp::applyTypeBeatStyle(s);
        if (referenceRole>=0) {
            s.mask=bgp::roleBit(referenceRole);
            s.tempo=int(sampleTempo.getValue());

        }
        const bool hasOtherParts=std::any_of(studio.pattern.begin(),studio.pattern.end(),[&s](auto n) {
            return (s.mask & bgp::roleBit(n.role))==0;
        });
        if (hasOtherParts) {
            if (!studio.isMidiWorkspace() && studio.workspace!=6) s.bars=previousBars;
            if (referenceRole<0) s.tempo=previousTempo;
        }
        if (!(s.mask & bgp::midiRoles)) {
            s.key=previousKey;
            s.scale=previousScale;
            s.sound=previousSound;
        }
        s.seed+=seedChange+(seedChange%4==0 ? 1u : 0u);
        constexpr auto keyChangingRoles=bgp::roleBit(bgp::chords)|bgp::roleBit(bgp::melody)|bgp::roleBit(bgp::counter);
        const bool unaccompaniedBass=s.mask==bgp::roleBit(bgp::bass) &&
            std::none_of(studio.pattern.begin(),studio.pattern.end(),[](const auto& note) {
                return note.role==bgp::chords;
            });
        const auto& linked=studio.currentLiveHarmony();
        if (linked) linked->applyContext(s);
        if (ruleTake) {
            s.bars=4;
            s.genre=drumGenre;
            s.tempo=dawBpm>0 ? jlimit(40,240,roundToInt(dawBpm)) : int(tempo.getValue());
        }
        if (!linked && studio.workspace!=1 && studio.workspace!=6 &&
            !(studio.workspace==Studio::melodyWorkspace && activeTab==2) &&
            newKey && referenceRole<0 && ((s.mask & keyChangingRoles) || unaccompaniedBass))
            randomizeTonality(s);
        if (studio.workspace==17 && activeTab==17 && newKey) {
            varySynthSound();
            studio.matchSynthPresetLevel();
        }
        const bool variedMidi=variationTake && (studio.workspace==1 || studio.workspace==2 ||
            studio.workspace==Studio::melodyWorkspace || studio.workspace==6);
        const bool rulesMelody=referenceRole<0 && studio.workspace==Studio::melodyWorkspace &&
            s.mask==bgp::roleBit(bgp::melody);
        const bool rulesBass=referenceRole<0 && studio.workspace==6 && s.mask==bgp::roleBit(bgp::bass);
        bgp::Pattern generated;
        if (studio.workspace==1 && referenceRole<0) generated=bgp::generateChordProgression(s);
        else if (rulesMelody || rulesBass) {
            const auto harmonicGuide=linked ? linked->chords : bgp::generateChordProgression(s);
            generated=rulesMelody ? bgp::generateTopLine(s,harmonicGuide)
                : bgp::generateRootBass(s,harmonicGuide,studio.linkedKickTicks(s.bars));
        } else generated=bgp::generate(s,variedMidi);
        if (studio.workspace==1 && referenceRole<0 && generated.empty()) {
            status.setText("This scale contains none of the six supported chord types.",dontSendNotification);
            return;
        }
        if (studio.workspace==2 && referenceRole<0 && !generated.empty()) {
            const auto notesInScope=[&](const bgp::Pattern& pattern) {
                std::vector<std::tuple<int,int,int,int>> notes;
                for (const auto& n:pattern)
                    if (s.mask & bgp::roleBit(n.role))
                        notes.emplace_back(n.startTick(),n.durationTicks(),n.pitch,n.role);
                std::sort(notes.begin(),notes.end());
                return notes;
            };
            const auto previous=notesInScope(studio.pattern);
            for (int retry=0;retry<6 && notesInScope(generated)==previous;++retry) {
                ++s.seed;
                generated=bgp::generate(s,variedMidi);
            }
            if (notesInScope(generated)==previous) {
                auto& note=generated.front();
                note.gateTicks=note.durationTicks()>bgp::ticksPerStep
                    ? note.durationTicks()-bgp::ticksPerStep : std::max(1,note.durationTicks()-1);
                if (note.length>1) --note.length;
                else if (note.durationTicks()==1 && note.startTick()+2<=s.bars*bgp::stepsPerBar*bgp::ticksPerStep)
                    note.gateTicks=2;
            }
        }
        if (referenceRole<0 && (s.mask & bgp::roleBit(bgp::drums))) {
            const int id=houseMidi.getSelectedId();
            if (id>=2 && chartMenuGenre==s.genre && houseMidi.isVisible()) {
                const auto index=id==2 ? size_t(s.seed) : size_t(id-3);
                const auto total=chartOptions.size()+(isHouseGenre() ? houseGrooves.size() : 0);
                if (total>0 && (id==2 || index<total)) {
                    const auto choice=index%total;
                    if (choice<chartOptions.size()) bgp::applyFactoryDrumChart(generated,*chartOptions[choice],s);
                    else bgp::applyHouseMidi(generated,houseGrooves[choice-chartOptions.size()],s.bars);
                }
            }
        }
        if (referenceRole==bgp::chords || referenceRole==bgp::bass || referenceArp) {
            auto harmonySettings=s;
            harmonySettings.mask=bgp::roleBit(bgp::chords);
            harmonySettings.seed=referenceHarmonySeed;
            const auto harmony=bgp::generate(harmonySettings);
            if (referenceArp) generated=buildArp(s,harmony,true);
            else if (referenceRole==bgp::chords) generated=harmony;
            else {
                const auto usedHarmony=std::any_of(studio.pattern.begin(),studio.pattern.end(),[](const auto& note) {
                    return note.role==bgp::chords;
                });
                bgp::fitBassToChords(generated,usedHarmony ? studio.pattern : harmony);
            }
        }
        if (referenceRole>=0) applyReferenceGroove(generated,s.bars,s.tempo);
        if (!rulesMelody && !rulesBass && (studio.isMidiWorkspace() || studio.workspace==6 || referenceRole>=0))
            snapGeneratedMidi(generated,s.bars,referenceArp ? selectedArpSpacing() : roll.gridTicks,s.mask & bgp::midiRoles);
        if (linked) {
            if (s.mask & bgp::roleBit(bgp::chords)) {
                generated.erase(std::remove_if(generated.begin(),generated.end(),
                    [](const auto& note) { return note.role==bgp::chords; }),generated.end());
                generated.insert(generated.end(),linked->chords.begin(),linked->chords.end());
            }
            if (!rulesMelody && !rulesBass) linked->fitPattern(generated);
        }
        if (linked && referenceRole<0) {
            if (!rulesMelody && !rulesBass) linked->fitPattern(generated);
            if (s.mask & bgp::roleBit(bgp::chords)) {
                generated.erase(std::remove_if(generated.begin(),generated.end(),
                    [](const auto& note) { return note.role==bgp::chords; }),generated.end());
                generated.insert(generated.end(),linked->chords.begin(),linked->chords.end());
            }
        }
        if (studio.workspace==6) {
            if (!linked && !rulesBass) bgp::fitBassToChords(generated,studio.pattern);
            if (!rulesBass) bgp::addBassSlides(s,generated);
        }
        auto& fullPattern=studio.pattern;
        fullPattern.erase(std::remove_if(fullPattern.begin(),fullPattern.end(),
            [&](auto n) { return (s.mask & bgp::roleBit(n.role))!=0; }),fullPattern.end());
        trimMidiLoop(fullPattern,s.bars);
        const auto available=size_t(maxNotes)-fullPattern.size();
        fullPattern.insert(fullPattern.end(),generated.begin(),generated.begin()+std::min(available,generated.size()));
        if (nextKit) {
            factoryKit.setSelectedId(nextFactoryKit,dontSendNotification);
            loadSelectedKit(std::move(nextKit));
            automaticKitFolder=studio.kitFolder;
            automaticStockSound=-1;
        } else if (stockTake) {
            automaticStockSound=(s.drumSound+1)%drumSounds.getNumItems();
            s.drumSound=automaticStockSound;
            drumSounds.setSelectedId(s.drumSound+1,dontSendNotification);
        }
        studio.publish();
        if (ruleTake || referenceRole>=0 || hasOtherParts || activeTab==5 || activeTab==9) syncSettings();
        else if (key.getSelectedId()!=s.key+1 || scale.getSelectedId()!=s.scale+1) {
            key.setSelectedId(s.key+1,dontSendNotification);
            scale.setSelectedId(s.scale+1,dontSendNotification);
            updateTheory();
        }
        generate.hit();
        if (s.mask==bgp::roleBit(bgp::drums)) {
            if (drumLaneBank.getSelectedId()==3) changeDrumLaneBank(1);
            const auto kitName=factoryKit.getText();
            status.setText((ruleTake ? "Four-bar genre groove • " : "New drum pattern • ")+(s.drumSound==0 && kitName.isNotEmpty() ? kitName : drumSounds.getText()),
                           dontSendNotification);
        }
        drumGrid.repaint();
        roll.repaint();
        repaint();
    }
    ComboBox houseMidi;
    TextButton importHouseMidi{"Import MIDI…"};
    std::vector<bgp::HouseGroove> houseGrooves;
    std::vector<const bgp::DrumChart*> chartOptions;
    int chartMenuGenre=-1;
    File automaticKitFolder;
    int automaticStockSound=-1;

    bool isHouseGenre() const {
        const auto id=genre.getSelectedId();
        return isPositiveAndBelow(id-1,int(bgp::genreNames.size()))
            && String(bgp::genreNames[size_t(id-1)])=="House";
    }

    void updateHouseMidiVisibility() {
        if (chartMenuGenre!=genre.getSelectedId()-1) updateDrumChartMenu();
        const bool show=!isHiHatMaker() && (isHouseGenre() || !chartOptions.empty())
            && (activeTab==8 || activeTab==9);
        houseMidi.setVisible(show);
        importHouseMidi.setVisible(show && isHouseGenre() && !studio.isDemo());
    }

    static File legacyHouseMidiDirectory() {
        return Studio::libraryLocationFile().getSiblingFile("House MIDI");
    }
    static File houseMidiDirectory() {
        return bgp::contentRoot()!=File{} ? bgp::userContentFolder("MIDIs").getChildFile("House")
                                         : legacyHouseMidiDirectory();
    }

    static std::optional<bgp::HouseGroove> readHouseMidi(const File& file) {
        if (file.getSize()<=0 || file.getSize()>2*1024*1024) return {};
        auto stream=file.createInputStream();
        MidiFile midi;
        if (!stream || !midi.readFrom(*stream) || midi.getTimeFormat()<=0) return {};
        constexpr int maxTicks=16*bgp::ticksPerBar;
        bgp::HouseGroove groove{file.getFileNameWithoutExtension().toStdString(),1,{}};
        for (int track=0;track<midi.getNumTracks();++track) {
            for (const auto* event : *midi.getTrack(track)) {
                const auto& note=event->message;
                const double time=note.getTimeStamp()*bgp::ticksPerQuarter/midi.getTimeFormat();
                if (!note.isNoteOn() || !std::isfinite(time) || time<0 || time>=maxTicks) continue;
                const int tick=roundToInt(time);
                if (tick>=maxTicks || groove.hits.size()>=4096) return {};
                groove.hits.push_back({tick,note.getNoteNumber(),note.getVelocity()});
                groove.bars=std::max(groove.bars,1+tick/bgp::ticksPerBar);
            }
        }
        if (groove.hits.empty()) return {};
        std::stable_sort(groove.hits.begin(),groove.hits.end(),
                         [](const auto& a,const auto& b) { return a.tick<b.tick; });
        return groove;
    }

    void refreshHouseMidiBank() {
        houseGrooves=bgp::houseMidiBank;
        Array<File> files;
        const auto content=bgp::contentRoot();
        if (content!=File{} && (studio.workspace<0 || studio.workspace==8)) {
            const auto installed=content.getChildFile("MIDIs/Uploaded MIDI/House");
            files.addArray(installed.findChildFiles(File::findFiles,false,"*.mid;*.midi"));
        }
        files.addArray(legacyHouseMidiDirectory().findChildFiles(File::findFiles,false,"*.mid;*.midi"));
        if (content!=File{} && (studio.workspace<0 || studio.workspace==8))
            files.addArray(houseMidiDirectory().findChildFiles(File::findFiles,false,"*.mid;*.midi"));
        for (const auto& file:files) {
            if (auto groove=readHouseMidi(file)) {
                const auto prior=std::find_if(houseGrooves.begin(),houseGrooves.end(),
                    [&](const auto& entry) { return entry.name==groove->name; });
                if (prior==houseGrooves.end()) houseGrooves.push_back(std::move(*groove));
                else *prior=std::move(*groove);
            }
        }
        std::stable_sort(houseGrooves.begin(),houseGrooves.end(),[](const auto& a,const auto& b) {
            return String(a.name).compareNatural(String(b.name))<0;
        });
        updateDrumChartMenu();
    }

    void updateDrumChartMenu() {
        const int selectedGenre=genre.getSelectedId()-1;
        const String selected=chartMenuGenre==selectedGenre ? houseMidi.getText() : String{};
        chartMenuGenre=selectedGenre;
        chartOptions.clear();
        for (const auto& chart:bgp::factoryDrumCharts)
            if (chart.genre==selectedGenre) chartOptions.push_back(&chart);
        houseMidi.clear(dontSendNotification);
        houseMidi.addItem("Pattern / Generator",1);
        houseMidi.addItem("Pattern / Random MIDI",2);
        for (size_t i=0;i<chartOptions.size();++i)
            houseMidi.addItem(chartOptions[i]->name,int(i)+3);
        if (isHouseGenre())
            for (size_t i=0;i<houseGrooves.size();++i)
                houseMidi.addItem(String(houseGrooves[i].name),int(chartOptions.size()+i)+3);
        int selection=1;
        for (int i=0;i<houseMidi.getNumItems();++i)
            if (houseMidi.getItemText(i)==selected) selection=houseMidi.getItemId(i);
        houseMidi.setSelectedId(selection,dontSendNotification);
    }

    void chooseHouseMidi() {
        chooser=std::make_unique<FileChooser>("Import House drum MIDI",File{},"*.mid;*.midi");
        const Component::SafePointer<Editor> safe(this);
        chooser->launchAsync(FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles |
                             FileBrowserComponent::canSelectMultipleItems,
            [safe](const FileChooser& browser) {
                if (!safe) return;
                const auto directory=houseMidiDirectory();
                if (directory.createDirectory().failed()) {
                    safe->status.setText("Could not create the House MIDI bank",dontSendNotification);
                    return;
                }
                int count=0;
                for (const auto& file:browser.getResults()) {
                    if (!readHouseMidi(file)) continue;
                    const auto target=directory.getChildFile(file.getFileName());
                    if (file==target || file.copyFileTo(target)) ++count;
                }
                safe->refreshHouseMidiBank();
                safe->status.setText("Imported "+String(count)+" House MIDI grooves",dontSendNotification);
            });
    }
    void chooseReferenceSample() {
        const auto root=bgp::contentRoot();
        const auto library=root==File{} ? File{} : root.getChildFile("MIDIs");
        chooser=std::make_unique<FileChooser>("Choose an audio or MIDI reference",library,"*.wav;*.aif;*.aiff;*.mid;*.midi");
        chooser->launchAsync(FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles,
            [safe=Component::SafePointer<Editor>(this)](const FileChooser& fc) {
                if (safe && !safe->closingEditor && fc.getResult().existsAsFile()) safe->loadReference(fc.getResult());
            });
    }
    void updatePhraseControls() {
        const bool starter=studio.synthRiffBank.load()==Studio::songStarterBank;
        editRiff.setButtonText(starter ? "Edit Starter" : "Edit Riff");
        if (starter!=starterMenuVisible || riffTakeMenu.getNumItems()==0) {
            starterMenuVisible=starter;
            riffTakeMenu.clear(dontSendNotification);
            if (starter) {
                riffTakeMenu.setTextWhenNothingSelected("Choose a Beat Starter");
                const auto content=bgp::contentRoot();
                if (content!=File{} && content.getChildFile("MIDIs/Beat Starters").isDirectory())
                    starterLibraryFolder=content.getChildFile("MIDIs/Beat Starters");
                const auto savedPath=starterLibraryLocation().loadFileAsString().trim();
                if (starterLibraryFolder==File{} && File::isAbsolutePath(savedPath))
                    starterLibraryFolder=File(savedPath);
                riffTakeMenu.addItem("Locate MIDI Library",starterLocateLibrary);
                for (size_t category=0;category<starterCategories.size();++category)
                    if (starterLibraryFolder.getChildFile(starterCategories[category]).isDirectory())
                        riffTakeMenu.addItem("Browse "+String(starterCategories[category]),starterFirstCategory+int(category));
                riffTakeMenu.addSeparator();
                for (int i=0;i<int(bgp::songStarterClips.size());++i)
                    riffTakeMenu.addItem("Starter "+String(i+1)+" · "+String(bgp::songStarterClips[size_t(i)].bpm)+" BPM",i+1);
            } else {
                for (int take=0;take<Studio::riffsPerGenre;++take) {
                    String label="Riff "+String(take+1);
                    if (Studio::riffHasSwing(take)) label+=" · Swing";
                    if (Studio::riffHasStrum(take)) label+=" · Strum";
                    riffTakeMenu.addItem(label,take+1);
                }
                riffTakeMenu.setSelectedId(1,dontSendNotification);
            }
        }
        riffTakeMenu.setEnabled(starter || studio.synthRiffBank.load()<Studio::customRiffBank);
    }
    void openRiffRoll(int bank) {
        roll.showRiff(false);
        studio.publishCustomRiff(bank);
        studio.synthRiffBank.store(bank);
        if (studio.workspace==17) studio.rememberedForgeStarter.store(bank);
        synthRiffMode.setSelectedId(bank+1,dontSendNotification);
        updatePhraseControls();
        synthFxToggle.setToggleState(false,dontSendNotification);
        synthRollToggle.setToggleState(true,dontSendNotification);
        if (activeTab==soundPromptTab) selectTab(17);
        roll.showRiff(true);
        setWorkspace(5);
    }
    void refreshStarterPhrase(const String& message) {
        studio.publishCustomRiff(studio.synthRiffBank.load());
        const int length=studio.userPhrase(studio.synthRiffBank.load()).bars;
        starterLength.setSelectedId(length==4 || length==8 ? length : 0,dontSendNotification);
        roll.repaint();
        repaint();
        status.setText(message,dontSendNotification);
    }

    void editStarterLength(int count) {
        if (!showsStarterPage() || (count!=4 && count!=8)) return;
        auto& phrase=studio.userPhrase(studio.synthRiffBank.load());
        if (phrase.notes.empty() || phrase.bars==count) return;
        checkpoint();
        const int sourceTicks=phrase.bars*bgp::ticksPerBar;
        const int targetTicks=count*bgp::ticksPerBar;
        constexpr size_t noteLimit=4096;
        bgp::Pattern resized;
        for (int offset=0;offset<targetTicks;offset+=sourceTicks) {
            for (auto note:phrase.notes) {
                const int start=note.startTick()+offset;
                if (start>=targetTicks || resized.size()>=noteLimit) continue;
                note.step=start/bgp::ticksPerStep;
                note.tickOffset=start%bgp::ticksPerStep;
                note.gateTicks=std::min(note.durationTicks(),targetTicks-start);
                note.length=(note.gateTicks+bgp::ticksPerStep-1)/bgp::ticksPerStep;
                resized.push_back(note);
            }
        }
        phrase.notes=std::move(resized);
        phrase.bars=count;
        refreshStarterPhrase(String(count)+"-bar starter");
    }

    void transposeStarter(int shift) {
        if (!showsStarterPage()) return;
        auto& phrase=studio.userPhrase(studio.synthRiffBank.load());
        if (phrase.notes.empty()) return;
        if (std::any_of(phrase.notes.begin(),phrase.notes.end(),[shift](auto note) {
                return !isPositiveAndBelow(note.pitch+shift,128);
            })) {
            status.setText("Transposition would exceed the MIDI note range.",dontSendNotification);
            return;
        }
        checkpoint();
        for (auto& note:phrase.notes) note.pitch+=shift;
        phrase.root=jlimit(0,127,phrase.root+shift);
        refreshStarterPhrase("Starter transposed "+String(shift)+" semitones");
    }

    void toggleChordRecording() {
        if (!recordChords.getToggleState()) {
            studio.stopAudition(playbackScope());
            studio.beginChordRecording();
            recordChords.setToggleState(true,dontSendNotification);
            recordChords.setButtonText("Finish Capture");
            status.setText("Play a chord on your MIDI controller to start recording.",dontSendNotification);
            return;
        }
        recordChords.setToggleState(false,dontSendNotification);
        recordChords.setButtonText("Record Chords");
        auto captured=studio.finishChordRecording();
        if (captured.empty()) {
            status.setText("No MIDI notes were recorded.",dontSendNotification);
            return;
        }
        MidiBars editable{};
        for (int bar=0;bar<studio.settings.bars;++bar)
            editable[size_t(bar)]=(studio.barHarmony[size_t(bar)].load()&1)==0;
        auto merged=replaceMidiBars(studio.pattern,captured,studio.settings.bars,bgp::roleBit(bgp::chords),editable);
        if (merged.size()>size_t(maxNotes) || merged.empty()) return;
        checkpoint();
        studio.pattern=std::move(merged);
        studio.publish();
        roll.repaint();
        status.setText("Chord performance captured in the piano roll.",dontSendNotification);
    }

    bool shouldGenerateSelectedBars() const {
        return roll.isVisible() && roll.hasBarConstraints()
            && (showsStarterPage() || studio.isMidiWorkspace() || studio.workspace==6 || studio.workspace==11);
    }
    void generateSelectedBars() {
        if (!shouldGenerateSelectedBars()) return;
        const auto replace=roll.barsToGenerate();
        if (std::none_of(replace.begin(),replace.end(),[](bool value) { return value; })) {
            status.setText("The selected bars are locked.",dontSendNotification);
            return;
        }
        if (showsStarterPage()) { generateStarterVariation(&replace); return; }
        auto settings=studio.settings;
        if (studio.workspace==1) {
            settings.key=key.getSelectedId()-1;
            settings.scale=scale.getSelectedId()-1;
            settings.complexity=int(parameters[0].getValue());
            settings.genre=genre.getSelectedId()-1;
        }
        settings.mask=generationMask() & bgp::midiRoles;
        if (!settings.mask) return;
        ++settings.seed;
        bgp::Pattern generated;
        const auto& linked=studio.currentLiveHarmony();
        const auto& chords=linked ? linked->chords : studio.pattern;
        const bool arp=activeTab==11 && midiGenerator.getSelectedId()==1;
        if (arp) {
            settings.mask=bgp::roleBit(bgp::melody);
            if (std::none_of(chords.begin(),chords.end(),[](const auto& note) { return note.role==bgp::chords; })) {
                auto harmony=settings;
                harmony.mask=bgp::roleBit(bgp::chords);
                generated=buildArp(settings,bgp::generate(harmony),true);
            } else generated=buildArp(settings,chords,true);
        } else if (studio.workspace==Studio::melodyWorkspace && settings.mask==bgp::roleBit(bgp::melody)) {
            generated=bgp::generateTopLine(settings,linked ? chords : bgp::generateChordProgression(settings));
        } else if (studio.workspace==6) {
            generated=bgp::generateRootBass(settings,linked ? chords : bgp::generateChordProgression(settings),
                studio.linkedKickTicks(settings.bars));
        } else {
            generated=studio.workspace==1 ? bgp::generateChordProgression(settings) : bgp::generate(settings,true);
            if (linked) linked->fitPattern(generated);
            else if (studio.workspace==6) bgp::fitBassToChords(generated,chords);
        }
        if (generated.empty()) return;
        if (studio.workspace!=1) roll.applyBarScales(generated);
        if (!arp && studio.workspace!=6 && studio.workspace!=Studio::melodyWorkspace)
            snapGeneratedMidi(generated,settings.bars,roll.gridTicks,settings.mask);
        auto merged=replaceMidiBars(studio.pattern,generated,settings.bars,settings.mask,replace);
        if (merged.size()>size_t(maxNotes)) return;
        if (studio.workspace==1 && (settings.key!=studio.settings.key || settings.scale!=studio.settings.scale)) {
            const auto& intervals=bgp::scales[size_t(settings.scale)];
            if (std::any_of(merged.begin(),merged.end(),[&](const auto& note) {
                return note.role==bgp::chords && !replace[size_t(note.startTick()/bgp::ticksPerBar)]
                    && std::find(intervals.begin(),intervals.end(),
                    (note.pitch-settings.key+12)%12)==intervals.end();
            })) {
                status.setText("Preserved bars contain notes outside the chosen key. Unlock and regenerate them too.",dontSendNotification);
                return;
            }
        }
        checkpoint();
        studio.settings.key=settings.key;
        studio.settings.scale=settings.scale;
        studio.settings.seed=settings.seed;
        if (studio.workspace==1) {
            studio.settings.complexity=settings.complexity;
            studio.settings.genre=settings.genre;
        }
        studio.pattern=std::move(merged);
        studio.publish();
        roll.repaint();
        generate.hit();
        status.setText("Regenerated unlocked bars in range.",dontSendNotification);
    }

    void generateStarterVariation(const MidiBars* replace=nullptr) {
        auto& phrase=studio.userPhrase(studio.synthRiffBank.load());
        if (phrase.notes.empty()) return;
        checkpoint();
        Random random{int64(Random::getSystemRandom().nextInt64())};
        const int grid=std::max(1,roll.gridTicks);
        struct Rhythm {
            std::array<int,6> positions;
            size_t count;
        };
        // Phrase rhythms share a strong beat, with contrasting pickups and rests.
        constexpr std::array<Rhythm,8> rhythms{{
            {{{0,4,8,14}},4}, {{{0,3,6,8,12}},5},
            {{{0,6,8,11,14}},5}, {{{0,4,7,10,12,15}},6},
            {{{0,2,6,10,14}},5}, {{{0,4,8,11,13,15}},6},
            {{{0,5,8,12}},4}, {{{0,6,10,12,14}},5}
        }};
        bgp::Pattern notes;
        const auto motif=size_t(random.nextInt(int(rhythms.size())));
        const auto answer=(motif+1+size_t(random.nextInt(int(rhythms.size())-1)))%rhythms.size();
        int lastPitch=phrase.root;
        for (int bar=0;bar<phrase.bars;++bar) {
            const int begin=bar*bgp::ticksPerBar, end=begin+bgp::ticksPerBar;
            std::vector<int> tones,original;
            for (const auto& note:phrase.notes) {
                const int onset=note.startTick();
                if (onset>=end || onset+note.durationTicks()<=begin) continue;
                tones.push_back(note.pitch);
                if (onset>=begin) original.push_back(onset);
            }
            if (tones.empty()) continue;
            std::sort(tones.begin(),tones.end());
            tones.erase(std::unique(tones.begin(),tones.end()),tones.end());
            std::sort(original.begin(),original.end());
            original.erase(std::unique(original.begin(),original.end()),original.end());
            const auto onsets=[&](const Rhythm& rhythm) {
                std::vector<int> row;
                for (size_t i=0;i<rhythm.count;++i) {
                    const int position=begin+rhythm.positions[i]*bgp::ticksPerStep;
                    const int last=((end-1)/grid)*grid;
                    const int tick=std::min(last,((position+grid/2)/grid)*grid);
                    if (tick<begin) continue;
                    if (row.empty() || row.back()!=tick) row.push_back(tick);
                }
                return row;
            };
            const size_t groove=bar%2==0 ? motif : answer;
            auto row=onsets(rhythms[groove]);
            if (row==original) {
                for (size_t alternative=1;alternative<rhythms.size() && row==original;++alternative)
                    row=onsets(rhythms[(groove+alternative)%rhythms.size()]);
            }
            const auto nearest=std::min_element(tones.begin(),tones.end(),[&](int x,int y) {
                return std::abs(x-lastPitch)<std::abs(y-lastPitch);
            });
            const int anchor=int(nearest-tones.begin());
            constexpr std::array<int,6> rise{0,1,2,1,0,1}, fall{0,-1,-2,-1,0,-1};
            const auto& contour=bar%2==0 ? rise : fall;
            for (size_t i=0;i<row.size();++i) {
                const int onset=row[i];
                int tone=std::clamp(anchor+contour[i],0,int(tones.size())-1);
                if (i>0 && tones.size()>1 && tones[size_t(tone)]==lastPitch && i+1<row.size())
                    tone=(tone+1)%int(tones.size());
                const int window=(i+1<row.size() ? row[i+1] : end)-onset;
                const int duration=std::max(1,window*(i+1==row.size() ? 91 : 78)/100);
                const int velocity=onset%bgp::ticksPerQuarter==0 ? 92 : 78;
                lastPitch=tones[size_t(tone)];
                notes.push_back({onset/bgp::ticksPerStep,(duration+bgp::ticksPerStep-1)/bgp::ticksPerStep,
                                 lastPitch,velocity+random.nextInt(7)-3,bgp::melody,
                                 onset%bgp::ticksPerStep,duration});
            }
        }
        if (replace) {
            roll.applyBarScales(notes);
            notes=replaceMidiBars(phrase.notes,notes,phrase.bars,bgp::roleBit(bgp::melody),*replace);
        }
        if (notes.size()>size_t(maxNotes)) return;
        phrase.notes=std::move(notes);
        refreshStarterPhrase("New MIDI phrase • rhythm and melody regenerated");
        generate.hit();
    }

    void loadFactoryMelody() {
        const int bank=studio.synthRiffBank.load();
        const int genre=bank>0 && bank<Studio::customRiffBank ? bank-1 : studio.settings.genre;
        const int take=nextMelody++%Studio::riffsPerGenre;
        studio.userRiff={Studio::synthRiffs()[size_t(genre)][size_t(take)],4,bgp::genreTempo(genre),60};
        openRiffRoll(Studio::customRiffBank);
        status.setText("Melody "+String(take+1)+" loaded",dontSendNotification);
    }

    void loadBuiltInStarter(int index) {
        const auto& clip=bgp::songStarterClips[size_t(index)];
        studio.songStarter={clip.notes,4,clip.bpm,clip.root};
        openRiffRoll(Studio::songStarterBank);
        riffTakeMenu.setSelectedId(index+1,dontSendNotification);
        refreshBrowserSelection();
        status.setText("Song Starter "+String(index+1)+" | "+String(clip.bpm)+" BPM",dontSendNotification);
    }

    void editSelectedRiff() {
        const int bank=studio.synthRiffBank.load();
        if (!bank) {
            loadFactoryMelody();
            return;
        }
        if (bank==Studio::songStarterBank && studio.songStarter.notes.empty()) {
            loadBuiltInStarter(0);
            return;
        }
        if (bank<Studio::customRiffBank) {
            const auto take=std::clamp(riffTakeMenu.getSelectedId()-1,0,Studio::riffsPerGenre-1);
            studio.userRiff={Studio::synthRiffs()[size_t(bank-1)][size_t(take)],
                            4,bgp::genreTempo(bank-1),60};
        }
        openRiffRoll(std::max(bank,Studio::customRiffBank));
    }
    void locateStarterLibrary() {
        chooser=std::make_unique<FileChooser>("Select the extracted HITMAKER Beat Starters folder",starterLibraryFolder);
        chooser->launchAsync(FileBrowserComponent::openMode | FileBrowserComponent::canSelectDirectories,
            [safe=Component::SafePointer<Editor>(this)](const FileChooser& fc) {
                if (!safe || !fc.getResult().isDirectory()) return;
                const auto folder=fc.getResult();
                if (std::none_of(starterCategories.begin(),starterCategories.end(),[&](const char* category) {
                    return folder.getChildFile(category).isDirectory();
                })) {
                    safe->status.setText("Choose the folder containing Major, Minor or Trap",dontSendNotification);
                    return;
                }
                safe->starterLibraryFolder=folder;
                const auto location=starterLibraryLocation();
                if (location.getParentDirectory().createDirectory().wasOk())
                    location.replaceWithText(folder.getFullPathName());
                safe->riffTakeMenu.clear(dontSendNotification);
                safe->updatePhraseControls();
            });
    }
    void chooseSynthRiff(const File& folder={}) {
        chooser=std::make_unique<FileChooser>("Import a MIDI riff",folder,"*.mid;*.midi");
        chooser->launchAsync(FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles,
            [safe=Component::SafePointer<Editor>(this)](const FileChooser& fc) {
                if (safe && fc.getResult().existsAsFile()) safe->loadSynthRiff(fc.getResult());
            });
    }
    void loadSynthRiff(const File& file) {
        const int bank=studio.synthRiffBank.load()==Studio::songStarterBank ? Studio::songStarterBank : Studio::customRiffBank;
        auto& phrase=studio.userPhrase(bank);
        auto input=file.getSize()>0 && file.getSize()<=2*1024*1024 ? file.createInputStream() : nullptr;
        MidiFile midi;
        if (!input || !midi.readFrom(*input) || midi.getTimeFormat()<=0) {
            status.setText("Choose a readable beat-based MIDI file",dontSendNotification);
            return;
        }
        bgp::Pattern notes;
        constexpr int limit=16*bgp::ticksPerBar;
        int finalTick=0;
        const auto tick=[&](double value) { return value*bgp::ticksPerQuarter/midi.getTimeFormat(); };
        for (int track=0;track<midi.getNumTracks();++track)
            for (const auto* event:*midi.getTrack(track)) {
                const auto& note=event->message;
                if (!note.isNoteOn() || note.getChannel()==10) continue;
                const double time=tick(note.getTimeStamp());
                if (!std::isfinite(time) || time<0 || time>=limit || notes.size()>=4096) {
                    status.setText("Riff limit: 16 bars and 4096 pitched notes",dontSendNotification);
                    return;
                }
                const int start=std::min(limit-1,roundToInt(time));
                const double rawEnd=event->noteOffObject ? tick(event->noteOffObject->message.getTimeStamp())
                                                        : start+bgp::ticksPerStep;
                const int end=roundToInt(std::clamp(rawEnd,double(start+1),double(limit)));
                const int length=end-start;
                notes.push_back({start/bgp::ticksPerStep,(length+bgp::ticksPerStep-1)/bgp::ticksPerStep,
                                 note.getNoteNumber(),note.getVelocity(),bgp::melody,start%bgp::ticksPerStep,length});
                finalTick=std::max(finalTick,end);
            }
        if (notes.empty()) {
            status.setText("No pitched notes found in this MIDI file",dontSendNotification);
            return;
        }
        MidiMessageSequence tempos;
        midi.findAllTempoEvents(tempos);
        if (showsStarterPage()) checkpoint();
        phrase.bpm=studio.settings.tempo;
        if (tempos.getNumEvents()>0) {
            const double seconds=tempos.getEventPointer(0)->message.getTempoSecondsPerQuarterNote();
            if (std::isfinite(seconds) && seconds>0) phrase.bpm=int(std::clamp(60/seconds,40.0,240.0));
        }
        const auto first=std::min_element(notes.begin(),notes.end(),[](const auto& a,const auto& b) {
            return std::make_tuple(a.startTick(),a.pitch)<std::make_tuple(b.startTick(),b.pitch);
        });
        phrase.root=first->pitch;
        phrase.bars=(finalTick+bgp::ticksPerBar-1)/bgp::ticksPerBar;
        phrase.notes=std::move(notes);
        openRiffRoll(bank);
        if (showsStarterPage()) {
            riffTakeMenu.setSelectedId(0,dontSendNotification);
            refreshBrowserSelection();
        }
        status.setText(file.getFileNameWithoutExtension()+" | "+String(phrase.bpm)+" BPM",dontSendNotification);
    }

    static std::optional<bgp::SampleAnalysis> analyseMidiReference(const File& file) {
        if (file.getSize()<=0 || file.getSize()>2*1024*1024) return {};
        auto input=file.createInputStream();
        MidiFile midi;
        if (!input || !midi.readFrom(*input) || midi.getTimeFormat()<=0) return {};
        bgp::SampleAnalysis result;
        MidiMessageSequence tempoEvents;
        midi.findAllTempoEvents(tempoEvents);
        if (tempoEvents.getNumEvents()>0) {
            const auto seconds=tempoEvents.getEventPointer(0)->message.getTempoSecondsPerQuarterNote();
            if (seconds>0) result.tempo=jlimit(40,240,roundToInt(60/seconds));
        }
        midi.convertTimestampTicksToSeconds();
        std::array<double,12> pitchClasses{};
        for (int i=0;i<midi.getNumTracks();++i)
            for (const auto* event : *midi.getTrack(i)) {
                const auto& note=event->message;
                if (!note.isNoteOn()) continue;
                if (note.getChannel()!=10) {
                    const double length=event->noteOffObject
                        ? event->noteOffObject->message.getTimeStamp()-note.getTimeStamp() : 0.15;
                    pitchClasses[note.getNoteNumber()%12]+=note.getVelocity()*std::clamp(length,0.06,2.0);
                }
                if (result.onsets.size()<4096 && std::isfinite(note.getTimeStamp()))
                    result.onsets.push_back(note.getTimeStamp());
            }
        if (result.onsets.empty()) return {};
        std::sort(result.onsets.begin(),result.onsets.end());
        const double offset=result.onsets.front();
        for (auto& onset : result.onsets) onset-=offset;
        const auto dominant=std::max_element(pitchClasses.begin(),pitchClasses.end());
        if (*dominant) result.pitch=int(dominant-pitchClasses.begin());
        bgp::estimateKey(result,pitchClasses);
        return result;
    }

    void applyReferenceGroove(bgp::Pattern& generated,int length,int bpm) const {
        const auto ticksPerSecond=bpm*bgp::ticksPerQuarter/60.0;
        std::vector<int> accents;
        for (const auto time : analysis.onsets) {
            const auto tick=int(std::llround(time*ticksPerSecond));
            if (tick>=0 && tick<32*bgp::ticksPerBar) accents.push_back(tick);
        }
        if (accents.empty()) return;
        const auto period=(1+accents.back()/bgp::ticksPerBar)*bgp::ticksPerBar;
        const auto end=length*bgp::ticksPerBar;
        for (auto& note : generated) {
            if (note.role==bgp::drums && (note.pitch==36 || note.pitch==38)) continue;
            const auto startTick=note.startTick();
            const auto local=startTick%period;
            const auto next=std::lower_bound(accents.begin(),accents.end(),local);
            auto move=next==accents.end() ? period : *next-local;
            if (next!=accents.begin() && local-*std::prev(next)<std::abs(move)) move=*std::prev(next)-local;
            if (std::abs(move)>bgp::ticksPerStep || startTick+move<0 || startTick+move>=end) continue;
            const auto duration=std::min(note.durationTicks(),end-startTick-move);
            note.step=(startTick+move)/bgp::ticksPerStep;
            note.tickOffset=(startTick+move)%bgp::ticksPerStep;
            note.length=(duration+bgp::ticksPerStep-1)/bgp::ticksPerStep;
            note.gateTicks=duration;
        }
        std::stable_sort(generated.begin(),generated.end(),[](const auto& a,const auto& b) { return a.startTick()<b.startTick(); });
    }

    void loadChordMidi(const File& file,int role=bgp::chords) {
        const auto reject=[this] {
            status.setText("Choose pitched chord MIDI up to 32 bars.",dontSendNotification);
        };
        auto input=file.getSize()>0 && file.getSize()<=2*1024*1024 ? file.createInputStream() : nullptr;
        MidiFile midi;
        if (!input || !midi.readFrom(*input) || midi.getTimeFormat()<=0) { reject(); return; }

        constexpr int limit=32*bgp::ticksPerBar;
        const auto toTick=[&midi](double time) { return time*bgp::ticksPerQuarter/midi.getTimeFormat(); };
        auto settings=studio.settings;
        bgp::Pattern chords;
        std::array<double,12> chroma{};
        int finalTick=0;
        for (int track=0;track<midi.getNumTracks();++track) {
            for (const auto* event:*midi.getTrack(track)) {
                const auto& note=event->message;
                if (!note.isNoteOn() || note.getChannel()==10) continue;
                const auto rawStart=toTick(note.getTimeStamp());
                if (!std::isfinite(rawStart) || rawStart<0 || rawStart>=limit || chords.size()>=size_t(maxNotes)) {
                    reject();
                    return;
                }
                const int start=std::min(limit-1,roundToInt(rawStart));
                const double rawEnd=event->noteOffObject ? toTick(event->noteOffObject->message.getTimeStamp())
                                                        : start+bgp::ticksPerStep;
                if (!std::isfinite(rawEnd) || rawEnd>limit) { reject(); return; }
                const int end=std::max(start+1,roundToInt(rawEnd));
                chords.push_back({start/bgp::ticksPerStep,1,note.getNoteNumber(),note.getVelocity(),role,
                                  start%bgp::ticksPerStep,end-start});
                chroma[size_t(note.getNoteNumber()%12)]+=double(note.getVelocity())*(end-start);
                finalTick=std::max(finalTick,end);
            }
        }
        if (chords.empty()) { reject(); return; }
        std::stable_sort(chords.begin(),chords.end(),[](const auto& a,const auto& b) {
            return std::make_pair(a.startTick(),a.pitch)<std::make_pair(b.startTick(),b.pitch);
        });
        for (int track=0;track<midi.getNumTracks();++track) {
            const auto end=toTick(midi.getTrack(track)->getEndTime());
            if (std::isfinite(end) && end>=0 && end<=limit)
                finalTick=std::max(finalTick,roundToInt(end));
        }
        const int clipBars=(finalTick+bgp::ticksPerBar-1)/bgp::ticksPerBar;
        settings.bars=std::max(4,clipBars);
        if (clipBars<4 && 4%clipBars==0) {
            const auto initialCount=chords.size();
            if (initialCount*size_t(4/clipBars)>size_t(maxNotes)) { reject(); return; }
            for (int repeat=clipBars;repeat<4;repeat+=clipBars) {
                for (size_t i=0;i<initialCount;++i) {
                    auto copy=chords[i];
                    copy.step+=repeat*bgp::stepsPerBar;
                    chords.push_back(copy);
                }
            }
        }
        MidiMessageSequence signatures;
        midi.findAllKeySigEvents(signatures);
        if (signatures.getNumEvents()>0) {
            const auto& key=signatures.getEventPointer(0)->message;
            const bool major=key.isKeySignatureMajorKey();
            settings.key=(7*key.getKeySignatureNumberOfSharpsOrFlats()+(major ? 60 : 69))%12;
            settings.scale=major ? 0 : 1;
        } else {
            bgp::SampleAnalysis estimated;
            bgp::estimateKey(estimated,chroma);
            if (estimated.key>=0) {
                settings.key=estimated.key;
                settings.scale=estimated.scale;
            }
        }
        MidiMessageSequence tempos;
        midi.findAllTempoEvents(tempos);
        if (tempos.getNumEvents()>0 && studio.hostTempo.load()<=0) {
            const auto seconds=tempos.getEventPointer(0)->message.getTempoSecondsPerQuarterNote();
            if (std::isfinite(seconds) && seconds>0) settings.tempo=int(std::clamp(60/seconds,40.,240.));
        }
        if (studio.workspace==6) {
            bassReferenceChords=std::move(chords);
            bassReferenceBars=settings.bars;
            bassReferenceAudio={};
            referencePeaks.clear();
            referenceSeconds=0;
            referenceSample=file;
            sampleDrop.setButtonText(file.getFileName());
            sampleTempo.setValue(settings.tempo,dontSendNotification);
            sampleGenerate.setEnabled(true);
            sampleGenerate.setButtonText("Match 808 to Reference");
            if (!studio.settings.keyLocked) key.setSelectedId(settings.key+1,sendNotificationSync);
            if (!studio.settings.scaleLocked) scale.setSelectedId(settings.scale+1,sendNotificationSync);
            generateReferenceBass();
            return;
        }
        checkpoint();
        studio.settings=settings;
        studio.pattern=std::move(chords);
        studio.publish();
        studio.publishImportedChords();
        syncSettings();
        roll.repaint();
        status.setText("Loaded "+file.getFileNameWithoutExtension(),dontSendNotification);
    }

    void loadReference(const File& file) {
        if (studio.workspace==1 && file.hasFileExtension("mid;midi")) {
            loadChordMidi(file);
            return;
        }
        if (studio.workspace==6 && file.hasFileExtension("mid;midi")) { loadChordMidi(file); return; }
        if (file.hasFileExtension("mid;midi")) {
            const auto midi=analyseMidiReference(file);
            if (!midi) {
                status.setText("Choose a readable MIDI file containing notes.",dontSendNotification);
                return;
            }
            analysis=*midi;
            referencePeaks.clear();
            referenceSeconds=0;
        } else {
            bgp::Sample sample;
            String error;
            const bool loaded=studio.workspace==6 ? studio.library.readSampleWindow(file,sample,error,0,60)
                                                  : studio.library.readSample(file,sample,error);
            if (!loaded) {
                status.setText(error,dontSendNotification);
                return;
            }
            analysis=bgp::analyseSample(sample);
            referenceSeconds=double(sample.mono.size())/sample.rate;
            referencePeaks.resize(std::min<size_t>(1024,sample.mono.size()));
            for (size_t i=0;i<referencePeaks.size();++i) {
                const auto first=sample.mono.begin()+i*sample.mono.size()/referencePeaks.size();
                const auto last=sample.mono.begin()+(i+1)*sample.mono.size()/referencePeaks.size();
                const auto limits=std::minmax_element(first,last);
                referencePeaks[i]={jlimit(-1.f,1.f,*limits.first),jlimit(-1.f,1.f,*limits.second)};
            }
            if (studio.workspace==6) {
                bassReferenceAudio=std::move(sample);
                bassReferenceChords.clear();
                sampleGenerate.setButtonText("Match 808 to Reference");
            }
        }
        referenceSample=file;
        referenceHarmonySeed=uint32_t(file.getFileName().hashCode());
        sampleDrop.setButtonText(file.getFileName());
        sampleTempo.setValue(analysis.tempo ? analysis.tempo : tempo.getValue(),dontSendNotification);
        sampleGenerate.setEnabled(true);
        auto message=analysis.tempo ? "Estimated "+String(analysis.tempo)+" BPM" : String("Set sample BPM");
        if (analysis.key>=0) {
            message+=" | "+key.getItemText(analysis.key)+" "+bgp::scaleNames[size_t(analysis.scale)];
            if (!studio.settings.keyLocked) key.setSelectedId(analysis.key+1,sendNotificationSync);
            if (!studio.settings.scaleLocked) scale.setSelectedId(analysis.scale+1,sendNotificationSync);
        } else {
            message+=" | Key uncertain. Set key and scale.";
            if (!studio.settings.keyLocked && analysis.pitch>=0)
                key.setSelectedId(analysis.pitch%12+1,sendNotificationSync);
        }
        sampleDrop.setTooltip(message);
        status.setText(message,dontSendNotification);
        repaint();
    }
    void generateReferenceBass(bool variationTake=false) {
        if (referenceSample==File{}) return;
        auto settings=studio.settings;
        settings.mask=bgp::roleBit(bgp::bass);
        settings.bass808=true;
        settings.seed+=1;
        const double detected=sampleTempo.getValue();
        if (studio.hostTempo.load()<=0) settings.tempo=jlimit(40,240,roundToInt(detected));
        auto harmony=bassReferenceChords;
        if (harmony.empty() && !bassReferenceAudio.mono.empty()) {
            const auto& audio=bassReferenceAudio;
            const auto framesPerBar=size_t(std::round(audio.rate*240/std::clamp(detected,40.,240.)));
            const auto count=std::clamp(int(std::lround(double(audio.mono.size())/framesPerBar)),1,32);
            settings.bars=std::max(4,count);
            for (int bar=0;bar<count;++bar) {
                bgp::Sample segment;
                segment.rate=audio.rate;
                const auto first=std::min(audio.mono.size(),size_t(bar)*framesPerBar);
                const auto end=std::min(audio.mono.size(),first+framesPerBar);
                segment.mono.assign(audio.mono.begin()+first,audio.mono.begin()+end);
                const int root=bgp::estimateChordRoot(segment,settings.key);
                harmony.push_back({bar*bgp::stepsPerBar,bgp::stepsPerBar,48+root,100,bgp::chords});
            }
            for (int bar=count;bar<settings.bars;++bar) {
                auto note=harmony[size_t(bar%count)];
                note.step=bar*bgp::stepsPerBar;
                harmony.push_back(note);
            }
        } else settings.bars=bassReferenceBars;
        if (harmony.empty()) return;
        bgp::Pattern result;
        const int mode=bassReferenceMode.getSelectedId();
        if (mode==2) {
            result=bgp::generate(settings,variationTake);
            bgp::fitBassToChords(result,harmony);
            bgp::addBassSlides(settings,result);
        } else {
            const int end=settings.bars*bgp::ticksPerBar;
            for (const auto& chord:harmony) {
                const int tick=chord.startTick();
                if (!result.empty() && result.back().startTick()==tick) continue;
                const int pitch=24+chord.pitch%12;
                if (mode==3 && !result.empty() && result.back().pitch==pitch) continue;
                if (!result.empty()) {
                    auto& previous=result.back();
                    previous.gateTicks=std::max(1,tick-previous.startTick()-(mode==1 ? 8 : 0));
                    previous.length=(previous.gateTicks+bgp::ticksPerStep-1)/bgp::ticksPerStep;
                }
                result.push_back({tick/bgp::ticksPerStep,1,pitch,100,bgp::bass,tick%bgp::ticksPerStep,end-tick});
            }
        }
        checkpoint();
        studio.settings=settings;
        snapGeneratedMidi(result,settings.bars,roll.gridTicks,bgp::roleBit(bgp::bass));
        studio.pattern=std::move(result);
        studio.publish();
        syncSettings();
        roll.repaint();
        generate.hit();
        status.setText(bassReferenceMode.getText()+" | "+key.getText()+" "+scale.getText(),dontSendNotification);
    }

    void generateFromReference() {
        if (referenceSample==File{}) return;
        if (studio.workspace==6) { generateReferenceBass(); return; }
        constexpr std::array<int,6> roles{bgp::melody,bgp::bass,bgp::drums,bgp::percussion,bgp::chords,bgp::melody};
        const auto index=jlimit(0,int(roles.size())-1,sampleTarget.getSelectedId()-1);
        const auto target=roles[size_t(index)];
        if (studio.workspace>=0 && ((scopeForTab() & bgp::roleBit(target))==0) &&
            !(studio.workspace==2 && target==bgp::melody)) {
            status.setText("Choose an output supported by this plugin or use Studio for all sample outputs.",dontSendNotification);
            return;
        }
        generatePattern(1,target,false,index==5);
        status.setText(sampleTarget.getText()+" suggestion | "+key.getText()+" "+scale.getText()
                           +" | "+String(int(sampleTempo.getValue()))+" BPM",dontSendNotification);
    }
    const std::array<const char*,16> padNames{"Kick","Snare","Clap","Closed Hat","Open Hat","Cymbal","Low Tom","High Tom","Rim","Shaker","Congas","Bongo","Cowbell","Clave","Woodblock","808"};
    std::array<bgp::DrumPad,16> pads;
    TextButton installLibrary{"Install Factory Sounds"}, installPrompt{"Install factory sounds?"},
               downloadLibrary{"Download Factory Kits"}, location{"Locate / Change"},
               rescan{"Rescan"}, verify{"Verify Selected"}, loadKit{"Open Kit / Sample"}, clearKit{"Built-in Drums"},
               importSample{"Import WAV / AIFF"}, preview{"Preview Pad"};
    Label libraryTitle, libraryStatus;
    ComboBox factoryKit, samplePad, drumSounds, drumOutput,kitGenre,kitStyle;
    TextButton generateKit{"Generate Drum Kit"},layeredKits{"Layer Kit"};
    File layerSourceFolder,lastLayeredFolder;
    unsigned lockedLayerPads=0;
    int layerCount=3;
    float layerBlend=.45f;
    bool keepLayerLead=false,renderingLayers=false;
    ComboBox drumGenerateMode;
    void syncPadOutput() {
        const int drum=samplePad.getSelectedId()-1;
        const int chop=chops.selectedPad();
        drumOutput.setEnabled(drum>=0);
        chops.output.setEnabled(chop>=0 && chop<16);
        drumOutput.setSelectedId(drum>=0 ? studio.settings.drumOutput[drum]+1 : 1,dontSendNotification);
        chops.output.setSelectedId(chop>=0 && chop<16 ? studio.settings.chopOutput[chop]+1 : 1,dontSendNotification);
    }
    void setPadOutput(bool chopping) {
        const int pad=chopping ? chops.selectedPad() : samplePad.getSelectedId()-1;
        if (pad<0 || pad>=16) return;
        const int selected=(chopping ? chops.output : drumOutput).getSelectedId();
        if (selected==0) return;
        auto& routes=chopping ? studio.settings.chopOutput : studio.settings.drumOutput;
        if (routes[pad]==selected-1) return;
        checkpoint();
        routes[pad]=selected-1;
        studio.publish(false);
    }
    Slider drumBar;
    ComboBox hatVoice,hatRhythm,hatPreset,hatKey,hatScale,hatOctave,drumLaneRhythm,drumLaneBank,drumGridSize;
    ComboBox drumTime,kick808Lock,hatFill,hatFillPitch,hatFillRamp;
    Slider drumDensity;
    Label drumDensityLabel;
    ToggleButton drumLinear{"Linear Mode"};
    TextButton padVoiceControls{"Pad Voice"};
    std::array<Slider,4> hatSoundControls;
    static constexpr std::array<const char*,4> hatSoundLabels{"Tune","Reverb","Delay","Level"};
    static constexpr std::array<int bgp::HatSound::*,4> hatSoundFields{
        &bgp::HatSound::tune,&bgp::HatSound::reverb,&bgp::HatSound::delay,&bgp::HatSound::level};
    TextButton drumMakerTab{"Drums"},hiHatPatternsTab{"Hi Hat Maker"},loadHatSound{"Load One-Shot"},clearHatSound{"Clear"};
    int lastDrumPadBank=1;
    std::vector<bgp::LibraryKit> kits;
    int workspace = 0;
    bool installingFactory=false;
    struct FactoryOperation { Result result; File destination; bool full,copy; };
    std::future<FactoryOperation> pendingFactoryOperation;
    File pendingFactoryArchive;
    bool closingEditor=false;
    Rectangle<int> waveform;

    void selectDrumPad(int pad) {
        samplePad.setSelectedId(pad+1,dontSendNotification);
        if (samplePad.onChange) samplePad.onChange();
    }

    void editDrumPadVoice() {
        const int pad=jlimit(0,15,samplePad.getSelectedId()-1);
        const auto& s=studio.settings;
        auto* dialog=new AlertWindow("Pad Voice",padNames[size_t(pad)],MessageBoxIconType::NoIcon,this);
        dialog->addTextEditor("volume",String(s.drumPadVolume[size_t(pad)]),"Volume (%)");
        dialog->addTextEditor("pan",String(s.drumPadPan[size_t(pad)]),"Pan (-100 to 100)");
        dialog->addTextEditor("pitch",String(s.drumPadPitch[size_t(pad)]),"Pitch (semitones)");
        dialog->addTextEditor("decay",String(s.drumPadDecay[size_t(pad)]),"Decay (%)");
        dialog->addButton("Apply",1);
        dialog->addButton("Cancel",0);
        dialog->enterModalState(true,ModalCallbackFunction::create(
            [safe=Component::SafePointer<Editor>(this),dialog,pad](int choice) {
                if (!safe || !choice) return;
                safe->checkpoint();
                auto& settings=safe->studio.settings;
                settings.drumPadVolume[size_t(pad)]=jlimit(0,150,dialog->getTextEditorContents("volume").getIntValue());
                settings.drumPadPan[size_t(pad)]=jlimit(-100,100,dialog->getTextEditorContents("pan").getIntValue());
                settings.drumPadPitch[size_t(pad)]=jlimit(-24,24,dialog->getTextEditorContents("pitch").getIntValue());
                settings.drumPadDecay[size_t(pad)]=jlimit(10,200,dialog->getTextEditorContents("decay").getIntValue());
                safe->studio.publish(false);
            }),true);
    }

    void triggerPad(int pad) {
        if (pad < 0 || pad >= 16) return;
        studio.previewPad.store(pad);
        pads[pad].flash();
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
        g.setColour(Colour(0xffffcd32));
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
        const bool midiEditor=page==0 && activeTab!=19 && activeTab!=allTogetherTab;
        if (page!=5) roll.showRiff(false);
        for (size_t role=0;role<flexParts.size();++role)
            flexParts[role].setVisible(activeTab==4 && (!studio.isMidiWorkspace() || (bgp::midiRoles & bgp::roleBit(int(role)))!=0));
        for (auto* component : std::initializer_list<Component*>{&primaryStyle,&secondaryStyle,&styleBlend})
            component->setVisible(activeTab==5);
        for (auto& note : theoryKeys) note.setVisible(page==7);
        for (auto* component : std::initializer_list<Component*>{&roll,&draw,&select,&erase,&quantize,&snap,&grid})
            component->setVisible(midiEditor || (page==5 && synthRollToggle.getToggleState()));

        const bool arrangement=showsStudioArrangement();
        arrangementMode.setVisible(studio.workspace<0 && activeTab==0);
        arrangementMode.setButtonText(arrangement ? "Piano Roll" : "Arrangement");
        roll.setVisible((midiEditor && !arrangement) || (page==5 && synthRollToggle.getToggleState()));
        const bool pitchControlsVisible=roll.isVisible() && activeTab!=allTogetherTab &&
                                         (studio.isMidiWorkspace() || studio.workspace==6 || studio.workspace==11 || studio.workspace==17);
        rollPitch.setVisible(pitchControlsVisible);
        rollOctave.setVisible(pitchControlsVisible);
        applyRollPitch.setVisible(pitchControlsVisible);

        for (auto* control : std::initializer_list<Component*>{&draw,&select,&erase,&quantize,&snap,&grid})
            control->setVisible(!arrangement && (midiEditor ||
                                                 (page==5 && synthRollToggle.getToggleState())));
        const bool layers=showsForgeLayers();
        forgeLayers.setVisible(layers);
        synthDesigner.setVisible(page==5 && !synthRollToggle.getToggleState() && !synthFxToggle.getToggleState() && !layers);
        portamento.setVisible(synthDesigner.isVisible());
        for (auto& button : synthVoiceModes) button.setVisible(studio.workspace==17 && synthDesigner.isVisible());
        polyRandom.setVisible(synthDesigner.isVisible());
        polyRandomLabel.setVisible(synthDesigner.isVisible());
        for (size_t i=0;i<pitchControls.size();++i) {
            pitchControls[i].setVisible(synthDesigner.isVisible());
            pitchLabels[i].setVisible(synthDesigner.isVisible());
        }
        synthFxToggle.setVisible(page==5);
        synthRackView.setVisible(page==5 && synthFxToggle.getToggleState());
        synthRollToggle.setVisible(page==5);
        synthDesignPage.setVisible(page==5 || page==8);
        synthPromptPage.setVisible(page==5 || page==8);
        synthDesignPage.setColour(TextButton::buttonColourId,Colour(page==5 ? 0xff790c09 : 0xff171717));
        synthPromptPage.setColour(TextButton::buttonColourId,Colour(page==8 ? 0xff790c09 : 0xff171717));
        soundDescription.setVisible(page==8);
        promptResult.setVisible(page==8);
        promptVariationButton.setVisible(page==8);
        aiSound.setVisible(page==8);
        synthKeyboard.setVisible(page==8 || synthDesigner.isVisible() || synthRackView.isVisible() || layers);
        if (!synthKeyboard.isVisible()) synthKeys.allNotesOff(0);
        for (auto* component : std::initializer_list<Component*>{&mixerViewport,&masterStrip,&groupStrip})
            component->setVisible(page==3 || arrangement);
        addMixerChannel.setVisible(page==3);
        for (auto& tile : mixerEffects) tile.setVisible(page==3);
        for (auto* component : std::initializer_list<Component*>{&libraryTitle,&libraryStatus,&samplePad,&preview})
            component->setVisible(page == 1 || page == 2);
        for (auto* component : std::initializer_list<Component*>{&installLibrary,&downloadLibrary,&location,&rescan,&verify,&clearKit})
            component->setVisible(page == 1);
        factoryKit.setVisible(page==1 || page==2);
        loadKit.setVisible(page==1 || page==2);
        synthPatch.setVisible(page==5);
        synthRegen.setVisible(page==5);
        genreSynthPreset.setVisible(page==5 && studio.workspace!=17);
        synthDesignGenre.setVisible(page==5 && studio.workspace==17);
        synthDesignType.setVisible(page==5 && studio.workspace==17);
        showSmartPresets();
        for (auto* component : std::initializer_list<Component*>{&effectEnable,&effectDrive,&effectTone,
             &drumEffectEnable,&drumEffectDrive,&drumEffectTone,&auditionDrums})
            component->setVisible(page==6);
        drumSounds.setVisible(activeTab==8 || activeTab==9);
        updateHouseMidiVisibility();
        kitGenre.setVisible(page==2);
        kitStyle.setVisible(page==2);
        generateKit.setVisible(page==2);
        layeredKits.setVisible(page==2 && studio.workspace==8 && !isHiHatMaker());
        drumGenerateMode.setVisible(page==2 && studio.workspace==8 && activeTab==8 && !isHiHatMaker());
        drumGrid.setVisible(page==2);
        drumBar.setVisible(page==2);
        drumGridSize.setVisible(page==2);
        importSample.setVisible(page == 2);
        drumOutput.setVisible(page==2);
        syncPadOutput();
        for (auto& pad : pads) pad.setVisible(page == 2);
        updateDrumPatternTabs();
        installPrompt.setVisible(activeTab==0 && kits.empty());
        libraryTitle.setText(page == 1 ? "Factory drum kits" : "Pad sampler",dontSendNotification);
        resized();
        repaint();
    }
    void layoutLibrary(Rectangle<int> area) {
        if (workspace==2) {
            libraryTitle.setBounds(scaled({641,514,185,24}));
            factoryKit.setBounds(scaled({833,511,392,26}));
            loadKit.setBounds(scaled({1243,511,150,26}));
            importSample.setBounds(scaled({641,541,181,30}));
            samplePad.setBounds(scaled({833,541,185,30}));
            preview.setBounds(scaled({1029,541,104,30}));
            libraryStatus.setBounds(scaled({1144,538,214,34}));
            drumOutput.setBounds(scaled({1370,541,189,30}));
            waveform=scaled({641,578,918,29});
            const auto padsArea=scaled({253,547,351,329});
            const int pitch=std::min(padsArea.getWidth(),padsArea.getHeight())/4;
            const auto bank=padsArea.withSizeKeepingCentre(pitch*4,pitch*4);
            const int gap=std::max(2,pitch/16);
            for (int i=0;i<16;++i) {
                const int x=bank.getX()+(i%4)*pitch;
                const int y=bank.getY()+(3-i/4)*pitch;
                pads[size_t(i)].setBounds(Rectangle<int>(x,y,pitch,pitch).reduced(gap));
            }
            return;
        }
        libraryTitle.setBounds(area.removeFromTop(36));
        auto row=area.removeFromTop(36);
        installLibrary.setBounds(row.removeFromLeft(190).reduced(2));
        downloadLibrary.setBounds(row.removeFromLeft(176).reduced(2));
        for (auto* control:{&location,&rescan,&verify,&loadKit,&clearKit})
            control->setBounds(row.removeFromLeft(128).reduced(2));
        factoryKit.setBounds(area.removeFromTop(36).reduced(2));
        row=area.removeFromTop(36);
        samplePad.setBounds(row.removeFromLeft(130).reduced(2));
        preview.setBounds(row.removeFromLeft(90).reduced(2));
        libraryStatus.setBounds(area.removeFromTop(32));
        waveform=area.removeFromTop(76).reduced(4);
    }
    void changeDrumLaneBank(int id) {
        if (!isPositiveAndBelow(id-1,3)) return;
        if (id!=3) lastDrumPadBank=id;
        drumLaneBank.setSelectedId(id,dontSendNotification);
        drumGrid.setLaneBank(id-1);
        updateDrumPatternTabs();
        updateDrumGridTiming();
        resized();
    }
    void syncHatSound() {
        if (hatVoice.getSelectedId()==0) return;
        const auto& shape=studio.settings.hatSounds[size_t(hatVoice.getSelectedId()-1)];
        for (size_t i=0;i<hatSoundControls.size();++i)
            hatSoundControls[i].setValue(shape.*hatSoundFields[i],dontSendNotification);
    }
    bool isHiHatMaker() const { return workspace==2 && drumLaneBank.getSelectedId()==3; }

    void updateHatAudition() {
        const int voice=isHiHatMaker() ? hatVoice.getSelectedId()-1 : -1;
        const int previous=studio.auditionHatVoice.exchange(voice);
        if (voice<0 && previous>=0) studio.stopAudition(playbackScope());
    }

    void selectMidiLoopLength(int length) {
        if (length<4) return;
        bars.setValue(length,dontSendNotification);
        midiLoopLength.setSelectedId(length,dontSendNotification);
        midiFourBars.setToggleState(length==4,dontSendNotification);
        midiEightBars.setToggleState(length==8,dontSendNotification);
        repaint();
    }

    void transposeMidiLoop(int semitones) {
        if (roll.readOnly) return;
        const bool followsChords=studio.currentLiveHarmony().has_value();
        auto& pattern=studio.pattern;
        const auto editable=[&](const auto& note) {
            return (roll.shownRoles & bgp::roleBit(note.role)) && !bgp::rhythmic(note.role) &&
                   !(followsChords && note.role==bgp::chords);
        };
        if (std::none_of(pattern.begin(),pattern.end(),editable)) return;
        if (std::any_of(pattern.begin(),pattern.end(),[&](const auto& note) {
            return editable(note) && (!isPositiveAndBelow(note.pitch+semitones,128) ||
                (note.slideFrom>=0 && !isPositiveAndBelow(note.slideFrom+semitones,128)));
        })) {
            status.setText("These notes are at the MIDI pitch limit.",dontSendNotification);
            return;
        }
        checkpoint();
        for (auto& note : pattern) {
            if (!editable(note)) continue;
            note.pitch+=semitones;
            if (note.slideFrom>=0) note.slideFrom+=semitones;
        }
        studio.publish();
        roll.revealPitch(jlimit(0,127,roll.viewPitch()+semitones));
        roll.repaint();
    }

    void updateGenerationHeader() {
        const bool showHeader=showsGenerationHeader();
        for (auto* control : std::initializer_list<Component*>{&genre,&key,&scale,&keyLock,&scaleLock,&octaveMenu,&soundLock})
            control->setVisible(showHeader);
        keyLock.setVisible(showHeader && studio.workspace!=1);
        scaleLock.setVisible(showHeader && studio.workspace!=1);
        sound.setVisible((showHeader && studio.workspace!=6) || studio.isMidiWorkspace());
        monitorMidi.setVisible(studio.isMidiWorkspace() && !JUCEApplicationBase::isStandaloneApp());
        const bool hasMidiLength=studio.isMidiWorkspace() || studio.workspace==6 || studio.workspace==11;
        midiLoopLength.setVisible(hasMidiLength);
        for (auto* button : {&midiFourBars,&midiEightBars,&midiDownOctave,&midiUpOctave})
            button->setVisible(hasMidiLength && roll.isVisible());
        bars.setVisible(!hasMidiLength && (isHiHatMaker() || showHeader ||
                        (studio.workspace==8 && (activeTab==8 || activeTab==9 || activeTab==10))));
    }

    void updateDrumPatternTabs() {
        const bool drumPage=drumGrid.isVisible();
        const bool hatsSelected=isHiHatMaker();
        const bool showPads=drumPage && !hatsSelected;
        aiDrums.setVisible(showPads && isDedicatedDrumEditor() && !rackLayoutActive());
        if (JUCEApplicationBase::isStandaloneApp()) {
            midiActivity.setVisible(!hatsSelected);
            controllerProfiles.setVisible(!hatsSelected);
        }
        updateGenerationHeader();
        for (auto* control : std::initializer_list<Component*>{&linkGroup,&sendLink,&receiveLink})
            control->setVisible(control->getParentComponent()==this && !hatsSelected && activeTab!=19);
        for (size_t i=0;i<parameters.size();++i)
            parameters[i].setVisible(hatsSelected ? i==2 || i==5 : usesGenerationOptions(activeTab));
        if (drumPage) {
            for (auto& pad : pads) pad.setVisible(showPads);
            for (auto* control : std::initializer_list<Component*>{
                     &libraryTitle,&libraryStatus,&samplePad,&preview,&factoryKit,&loadKit,
                     &importSample,&drumOutput,&kitGenre,&kitStyle,&generateKit,&layeredKits})
                control->setVisible(showPads);
        }
        drumSounds.setVisible(!hatsSelected && (activeTab==8 || activeTab==9));
        for (auto* control : std::initializer_list<Component*>{&sampleDrop,&sampleTempo,&sampleTarget,&sampleGenerate})
            control->setVisible(!hatsSelected && usesReferenceSample(activeTab) && !studio.isDemo());
        if (studio.workspace==6) sampleTarget.setVisible(false);
        updateHouseMidiVisibility();
        updateHatAudition();
        dragMidi.setTooltip(hatsSelected ? "Drag the selected hi-hat pattern to your DAW as MIDI, or click to save."
                                        : "Hold and drag the current pattern to your DAW, or click to save MIDI.");
        const bool showAudio=!isSynthWorkspace() && !studio.isMidiWorkspace() && !studio.isDemo();
        wave.setVisible(showAudio && !hatsSelected);
        dragAudio.setVisible(showAudio);
        dragAudio.setButtonText(hatsSelected ? "DRAG WAV" : "DRAG AUDIO");
        dragAudio.setTooltip(hatsSelected ? "Drag the selected hat pattern as a rendered WAV."
                                         : "Hold and drag a rendered WAV to your DAW, or click to save audio.");
        loadHatSound.setVisible(hatsSelected);
        clearHatSound.setVisible(hatsSelected);
        clearHatSound.setEnabled(bool(studio.hatOneShot));
        drumGenerateMode.setVisible(showPads && studio.workspace==8 && activeTab==8);
        drumMakerTab.setVisible(drumPage);
        hiHatPatternsTab.setVisible(drumPage);
        drumMakerTab.setToggleState(drumPage && !hatsSelected,dontSendNotification);
        hiHatPatternsTab.setToggleState(drumPage && hatsSelected,dontSendNotification);
        drumLaneBank.setVisible(drumPage && !hatsSelected);
        drumTime.setVisible(drumPage && !hatsSelected && studio.workspace==8);
        padVoiceControls.setVisible(drumTime.isVisible());
        kick808Lock.setVisible(drumTime.isVisible());
        drumDensity.setVisible(drumTime.isVisible());
        drumDensityLabel.setVisible(drumTime.isVisible());
        drumLinear.setVisible(drumTime.isVisible());
        if (drumTime.isVisible()) {
            parameters[0].setVisible(false);
            parameters[1].setVisible(false);
        }
        for (auto* menu : {&hatFill,&hatFillPitch,&hatFillRamp}) menu->setVisible(drumPage && hatsSelected);
        hatOctave.setVisible(drumPage);
        drumLaneRhythm.setVisible(drumPage && !hatsSelected);
        hatVoice.setVisible(drumPage && hatsSelected);
        hatKey.setVisible(drumPage && hatsSelected);
        hatScale.setVisible(drumPage && hatsSelected);
        hatRhythm.setVisible(drumPage && hatsSelected);
        if (drumPage) {
            generate.setButtonText(hatsSelected ? "GENERATE HI HATS" : "GENERATE DRUMS");
            regenerate.setButtonText(hatsSelected ? "REGEN HI HATS" : "REGEN DRUMS");
            generate.setTooltip(hatsSelected ? "Generate a pattern for the selected hi-hat lane."
                                              : "Generate a drum pattern.");
        }
        hatPreset.setVisible(drumPage && hatsSelected);
        for (auto& control:hatSoundControls) control.setVisible(drumPage && hatsSelected);
    }
    inline static constexpr std::array<int,5> drumGridChoices{0,16,32,12,24};
    void updateDrumGridTiming() {
        if (studio.workspace==8) {
            auto context=studio.settings;
            if (genre.getSelectedId()>0) context.genre=genre.getSelectedId()-1;
            const int steps=bgp::drumGridStepsFor(context);
            drumGrid.gridTicks=bgp::ticksPerBar/steps;
            drumGridSize.changeItemText(1,"Auto • "+String(steps));
        } else drumGrid.gridTicks=midiGrid::selection(drumGridSize);
        drumGrid.repaint();
    }
    void applyLaneOctave(bgp::Pattern& notes) const {
        const int octave=hatOctave.getSelectedId();
        if (octave!=2 && octave!=3) return;
        for (auto& hit:notes)
            if (hit.hatMidiPitch>=0)
                hit.hatMidiPitch=bgp::hatRootMidiPitch+(hit.hatMidiPitch-bgp::hatRootMidiPitch)%12+12*(octave-2);
    }
    void generateIndividualDrum(int pitch,const char* name,bgp::HatRhythm rhythm) {
        auto settings=studio.settings;
        settings.seed++;
        settings.genre=genre.getSelectedId()-1;
        settings.velocity=int(parameters[5].getValue());
        settings.swing=int(parameters[2].getValue());
        const bool pitched=pitch==42 || pitch==44 || pitch==46 || pitch==49 || pitch==51 || pitch==45 || pitch==47 || pitch==50;
        const bool customRhythm=pitched && drumLaneRhythm.getSelectedId()>1;
        const bool hat=pitch==42 || pitch==44 || pitch==46;
        auto generated=customRhythm || hat
            ? bgp::generateHatPhrase(settings,bgp::HatVoice(bgp::hatSoundLane(pitch==47 ? 50 : pitch)),
                customRhythm ? bgp::HatRhythm(drumLaneRhythm.getSelectedId()-2) : rhythm,true)
            : bgp::generateDrumLane(settings,pitch,rhythm);
        if (generated.empty()) return;
        if (pitched) {
            if (pitch==47) for (auto& hit:generated) hit.pitch=47;
            bgp::pitchHatPhrase(generated,settings);
            applyLaneOctave(generated);
        }
        auto& pattern=studio.pattern;
        const auto matches=[pitch](const auto& hit) { return hit.role==bgp::drums && hit.pitch==pitch; };
        const auto existing=std::count_if(pattern.begin(),pattern.end(),matches);
        if (pattern.size()-size_t(existing)+generated.size()>maxNotes) {
            status.setText("Not enough room for the complete drum lane.",dontSendNotification);
            return;
        }
        checkpoint();
        studio.settings.seed=settings.seed;
        pattern.erase(std::remove_if(pattern.begin(),pattern.end(),matches),pattern.end());
        pattern.insert(pattern.end(),generated.begin(),generated.end());
        studio.publish();
        drumGrid.repaint();
        status.setText("Regenerated "+String(name),dontSendNotification);
    }
    void importHatOneShot(const File& file) {
        auto sample=std::make_shared<bgp::Sample>();
        String error;
        if (!studio.library.readSample(file,*sample,error)) {
            status.setText(error,dontSendNotification);
            return;
        }
        checkpoint();
        studio.useHatOneShot(file,std::move(sample));
        clearHatSound.setEnabled(true);
        status.setText("One-shot loaded: "+file.getFileName(),dontSendNotification);
        repaint();
    }
    void importHatMidi(const File& file) {
        auto stream=file.getSize()<=2*1024*1024 ? file.createInputStream() : nullptr;
        MidiFile midiFile;
        if (!stream || !midiFile.readFrom(*stream) || midiFile.getTimeFormat()<=0) {
            status.setText("Choose a standard MIDI file with beat-based timing.",dontSendNotification);
            return;
        }
        const auto voice=bgp::HatVoice(hatVoice.getSelectedId()-1);
        const int sourcePitch=bgp::hatVoicePitch(voice);
        constexpr int maxTicks=32*bgp::ticksPerBar;
        auto toTick=[&](double value) {
            return roundToInt(std::clamp(value*bgp::ticksPerQuarter/midiFile.getTimeFormat(),0.0,double(maxTicks)));
        };
        bgp::Pattern imported;
        int lastTick=0;
        for (int track=0;track<midiFile.getNumTracks();++track)
            for (auto* event:*midiFile.getTrack(track)) {
                const auto& message=event->message;
                if (!message.isNoteOn()) continue;
                const int start=toTick(message.getTimeStamp());
                if (start>=maxTicks || imported.size()==maxNotes) {
                    status.setText("This MIDI pattern exceeds 32 bars or the note limit.",dontSendNotification);
                    return;
                }
                const int end=event->noteOffObject ? toTick(event->noteOffObject->message.getTimeStamp())
                    : start+bgp::ticksPerStep;
                const int noteNumber=message.getNoteNumber();
                const int pitched=message.getChannel()==10 ? bgp::hatRootMidiPitch+studio.settings.hatKey
                    : bgp::hatRootMidiPitch+noteNumber%bgp::hatPianoRollNotes;
                bgp::Note note{0,1,sourcePitch,message.getVelocity(),bgp::drums,0,0,-1,pitched};
                midiGrid::setStart(note,start);
                resizeMidiGate(note,end-start,maxTicks);
                lastTick=std::max(lastTick,note.endTick());
                imported.push_back(note);
            }
        if (imported.empty()) {
            status.setText("The MIDI file contains no notes.",dontSendNotification);
            return;
        }
        auto& pattern=studio.pattern;
        const auto selected=[voice](const auto& note) { return bgp::matchesHatVoice(note,voice); };
        const auto kept=std::count_if(pattern.begin(),pattern.end(),[&](const auto& note) { return !selected(note); });
        if (size_t(kept)+imported.size()>maxNotes) {
            status.setText("Not enough room for the full MIDI pattern.",dontSendNotification);
            return;
        }
        checkpoint();
        studio.settings.bars=std::max(studio.settings.bars,(lastTick+bgp::ticksPerBar-1)/bgp::ticksPerBar);
        pattern.erase(std::remove_if(pattern.begin(),pattern.end(),selected),pattern.end());
        pattern.insert(pattern.end(),imported.begin(),imported.end());
        studio.publish();
        syncSettings();
        status.setText("MIDI loaded: "+file.getFileName(),dontSendNotification);
    }

    void generateHatLanes(bool variation=false) {
        if (hatVoice.getSelectedId()==0 || hatRhythm.getSelectedId()==0) return;
        const auto voice=bgp::HatVoice(hatVoice.getSelectedId()-1);
        const auto rhythm=bgp::HatRhythm(hatRhythm.getSelectedId()-1);
        auto settings=studio.settings;
        settings.seed++;
        settings.swing=int(parameters[2].getValue());
        settings.velocity=int(parameters[5].getValue());
        auto hats=bgp::generateHatPhrase(settings,voice,rhythm,variation);
        bgp::pitchHatPhrase(hats,settings);
        applyLaneOctave(hats);
        drumGrid.setHatVoice(voice);
        auto& pattern=studio.pattern;
        const auto isTarget=[&](const auto& note) {
            return bgp::matchesHatVoice(note,voice);
        };
        const auto kept=std::count_if(pattern.begin(),pattern.end(),[&](const auto& note) { return !isTarget(note); });
        if (size_t(kept)+hats.size()>maxNotes) {
            status.setText("Not enough room for the complete hi-hat pattern.",dontSendNotification);
            return;
        }
        checkpoint();
        studio.settings.seed=settings.seed;
        studio.settings.swing=settings.swing;
        studio.settings.hatVoice=voice;
        pattern.erase(std::remove_if(pattern.begin(),pattern.end(),isTarget),pattern.end());
        pattern.insert(pattern.end(),hats.begin(),hats.end());
        studio.publish();
        changeDrumLaneBank(3);
        generate.hit();
        startPlayback(bgp::roleBit(bgp::drums));
        status.setText(hatVoice.getText()+" | "+hatRhythm.getText()+" | Take "+String(settings.seed),dontSendNotification);
    }
    TextButton aiDrums{"AI GENERATE"};
    bool aiKitOnly=false;
    std::future<bgp::AiDrumResult> pendingAiDrums;
    std::shared_ptr<WebInputStream> aiDrumStream;
    int aiOriginalGenre=0;
    std::pair<uint64_t,uint64_t> aiEditVersion{};
    int aiBars=4, aiGenre=0, aiTempo=120;
    static String normalizedDrumPrompt(const String& text) {
        String normalized=" ";
        StringArray words;
        words.addTokens(text.toLowerCase()," -_&.,/;:!?\\n\\r\\t",{});
        for (const auto& word:words)
            if (word.isNotEmpty()) normalized+=word+" ";
        return normalized;
    }
    static int drumPromptGenre(const String& prompt,int fallback) {
        if (prompt.contains(" dembow ")) return bgp::reggaetonGenre;
        if (prompt.contains(" hyphy ")) return bgp::hyphyGenre;
        if (prompt.contains(" dnb ") || prompt.contains(" d n b ")) return 26;
        if (prompt.contains(" rnb ")) return 4;
        if (prompt.contains(" hiphop ")) return 0;
        if (prompt.contains(" lofi ")) return 28;
        int best=0;
        for (int i=0;i<bgp::genreCount;++i) {
            const auto name=normalizedDrumPrompt(bgp::genreNames[size_t(i)]);
            if (name.length()>best && prompt.contains(name)) { fallback=i; best=name.length(); }
        }
        if (best==0) {
            if (prompt.contains(" trey songz ") || prompt.contains(" kehlani ") || prompt.contains(" usher ")) return 4;
            if (prompt.contains(" pop smoke ") || prompt.contains(" chief keef ")) return 3;
            if (prompt.contains(" drake ") || prompt.contains(" dr dre ") || prompt.contains(" 2pac ")) return 0;
            if (prompt.contains(" a tribe called quest ")) return 2;
        }
        return fallback;
    }
    void openAiDrums() {
        if (pendingAiDrums.valid()) return;
        auto* dialog=new AlertWindow("Drum Style",
            "Describe the style to select local genre rules and generate a four-bar groove.",
            MessageBoxIconType::NoIcon,this);
        dialog->addTextEditor("prompt",{},"Try: Drake type, drill at 140 BPM, or Trey Songz type");
        dialog->addButton("Generate groove",1);
        dialog->addButton("Cancel",0);
        dialog->enterModalState(true,ModalCallbackFunction::create(
            [safe=Component::SafePointer<Editor>(this),dialog](int choice) {
                if (!safe || safe->closingEditor || choice==0) return;
                const auto prompt=dialog->getTextEditorContents("prompt").trim().substring(0,1500);
                const auto current=safe->genre.getSelectedId()-1;
                const int style=drumPromptGenre(normalizedDrumPrompt(prompt),current);
                safe->genre.setSelectedId(style+1,sendNotificationSync);
                safe->generatePattern(1,-1,false,false,false,true);
            }),true);
    }
    void startDrumResearch(String secret,String prompt,bool withSounds,bool research,bool kitOnly) {
        if (closingEditor || pendingAiDrums.valid()) return;
        if (secret.isEmpty() || secret.containsAnyOf("\r\n")) {
            status.setText("Connect Cloud AI to research styles online.",dontSendNotification);
            return;
        }
        aiBars=jlimit(1,32,int(bars.getValue()));
        aiOriginalGenre=jlimit(0,bgp::genreCount-1,genre.getSelectedId()-1);
        aiGenre=drumPromptGenre(normalizedDrumPrompt(prompt),aiOriginalGenre);
        const auto host=studio.hostTempo.load();
        aiTempo=jlimit(40,240,host>0 ? roundToInt(host) : aiGenre!=aiOriginalGenre ? bgp::genreTempo(aiGenre)
            : roundToInt(tempo.getValue()));
        aiEditVersion=studio.drumEditVersion();
        aiKitOnly=kitOnly;
        aiDrumStream=bgp::openDrumResearch(secret,prompt,bgp::genreNames[size_t(aiGenre)],aiTempo,aiBars,withSounds,research);
        pendingAiDrums=std::async(std::launch::async,[stream=aiDrumStream,count=aiBars,withSounds,research] {
            return bgp::readDrumResearch(*stream,count,withSounds,research);
        });
        aiDrums.setEnabled(false);
        status.setText(research ? "Researching the drum style online…" : "Cloud AI is composing drums…",dontSendNotification);
    }

    void openCloudDrums(const String& prompt,bool sounds,bool research,bool kitOnly=false) {
        if (pendingAiDrums.valid()) return;
        const auto configured=cloudGenerationKey.isNotEmpty() ? cloudGenerationKey
            : SystemStats::getEnvironmentVariable("OPENAI_API_KEY",{}).trim();
        if (configured.isNotEmpty()) {
            startDrumResearch(configured,prompt,sounds,research,kitOnly);
            return;
        }
        auto* dialog=new AlertWindow("Connect Cloud AI",
            "Connect OpenAI to generate a drum groove. Your key is kept in this editor session.",
            MessageBoxIconType::NoIcon,this);
        dialog->addTextEditor("prompt",prompt,"Style reference");
        dialog->addTextEditor("key",{},"OpenAI API key",true);
        dialog->addButton("Connect and generate",1);
        dialog->addButton("Cancel",0);
        dialog->enterModalState(true,ModalCallbackFunction::create(
            [safe=Component::SafePointer<Editor>(this),dialog,sounds,research,kitOnly](int choice) {
                if (safe && !safe->closingEditor && choice>0) {
                    safe->cloudGenerationKey=dialog->getTextEditorContents("key").trim();
                    safe->startDrumResearch(safe->cloudGenerationKey,
                        dialog->getTextEditorContents("prompt").trim().substring(0,1500),sounds,research,kitOnly);
                }
            }),true);
    }

    String cloudGenerationKey;
    bgp::AiMidiContext aiMidiContext;
    std::future<bgp::AiMidiResult> pendingAiMidi;
    std::shared_ptr<WebInputStream> aiMidiStream;
    uint64_t aiMidiRevision=0;
    int aiMidiTab=0;

    String currentCloudGenerationKey() const {
        return cloudGenerationKey.isNotEmpty() ? cloudGenerationKey
            : SystemStats::getEnvironmentVariable("OPENAI_API_KEY",{}).trim();
    }

    bool cloudGenerationConnected() const {
        const auto key=currentCloudGenerationKey();
        return key.isNotEmpty() && !key.containsAnyOf("\r\n");
    }

    bool usesCloudMidiGeneration() const {
        return !studio.isDemo() && studio.workspace!=1 && studio.workspace!=6 && studio.workspace!=11 &&
            !(studio.workspace==Studio::melodyWorkspace && activeTab==2) && activeTab!=13 && activeTab!=19 &&
            (studio.isMidiWorkspace() || studio.workspace==6 || studio.workspace==11) &&
            cloudGenerationConnected();
    }

    void requestAiMidi(const String& instruction) {
        if (!pendingAiMidi.valid()) startAiMidi(currentCloudGenerationKey(),instruction);
    }

    void openMidiConnection() {
        if (pendingAiMidi.valid()) return;
        auto* dialog=new AlertWindow("MIDI Generation",
            "Generate works on this device. Connect Cloud AI here if you want the cloud model for this editor session.",
            MessageBoxIconType::NoIcon,this);
        dialog->addTextEditor("key",{},"OpenAI API key",true);
        dialog->addButton("Connect Cloud AI",1);
        if (cloudGenerationKey.isNotEmpty()) dialog->addButton("Forget session key",2);
        dialog->addButton("Close",0);
        dialog->enterModalState(true,ModalCallbackFunction::create(
            [safe=Component::SafePointer<Editor>(this),dialog](int choice) {
                if (!safe || safe->closingEditor || choice==0) return;
                if (choice==2) {
                    safe->cloudGenerationKey.clear();
                    safe->status.setText(safe->cloudGenerationConnected() ? "Using the configured Cloud AI connection."
                        : "Generating on this device.",dontSendNotification);
                    return;
                }
                const auto key=dialog->getTextEditorContents("key").trim();
                if (key.isEmpty() || key.containsAnyOf("\r\n")) {
                    safe->status.setText("Enter a valid Cloud AI key or use the built-in generator.",dontSendNotification);
                    return;
                }
                safe->cloudGenerationKey=key;
                safe->status.setText("Cloud AI key set for this editor. Press Generate to try it.",dontSendNotification);
            }),true);
    }

    void startAiMidi(const String& key,const String& instruction) {
        if (pendingAiMidi.valid()) return;
        if (key.isEmpty() || key.containsAnyOf("\r\n")) {
            status.setText("Connect Cloud AI to generate MIDI.",dontSendNotification);
            return;
        }
        auto& c=aiMidiContext;
        c=bgp::AiMidiContext{};
        c.roles=generationMask() & bgp::midiRoles;
        c.bars=jlimit(1,32,studio.settings.bars);
        c.grid=std::max(1,studio.workspace==11 ? selectedArpSpacing() : roll.gridTicks);
        c.editable=roll.barsToGenerate();
        if (!c.roles || std::none_of(c.editable.begin(),c.editable.end(),[](bool b) { return b; })) return;
        const auto& settings=studio.settings;
        String prompt="Compose original MIDI in 4/4. Return JSON {\"notes\":[[absoluteTick,durationTicks,MIDIpitch,velocity,role]]}. "
            "480 ticks per beat, 1920 per bar. Use only listed roles, editable bars, allowed pitch classes, and onsets on the requested grid. "
            "Role 0 chords, 1 melody, 2 counter melody, 3 bass. Include each requested role. "
            "Melody, counter and bass are monophonic. Keep note endings inside their bars. Use stable chord tones on strong beats, coherent motifs and a clear cadence. Leave breathing room. "
            "Use distinct phrases across the bars, and avoid doubling the bass with the melody. At most 2048 notes.\n";
        prompt+=instruction+" Workspace "+studio.productName+"; genre "+bgp::genreNames[size_t(settings.genre)]
            +"; tempo "+String(settings.tempo)+"; bars "+String(c.bars)+"; grid ticks "+String(c.grid)
            +"; density "+String(settings.density)+".\nRoles:";
        for (int role=0;role<=bgp::bass;++role) if (c.roles&bgp::roleBit(role)) prompt+=" "+String(role);
        for (int b=0;b<c.bars;++b) {
            const auto i=size_t(b);
            const auto [root,mode]=roll.harmonyForBar(b);
            c.keys[i]=root;
            c.scales[i]=mode;
            if (!c.editable[i]) continue;
            prompt+="\nBar "+String(b+1)+" pitch classes:";
            for (auto interval:bgp::scales[size_t(c.scales[i])]) prompt+=" "+String((c.keys[i]+interval)%12);
        }
        const auto linked=studio.currentLiveHarmony();
        const auto& harmony=linked ? linked->chords : studio.pattern;
        prompt+="\nExisting chord context [tick,pitch,duration]:";
        int count=0;
        for (const auto& n:harmony)
            if (n.role==bgp::chords && count++<160)
                prompt+=" ["+String(n.startTick())+","+String(n.pitch)+","+String(n.durationTicks())+"]";
        if (instruction.startsWith("Write a distinct variation")) {
            prompt+="\nExisting motif [tick,pitch,duration,role]:";
            count=0;
            for (const auto& n:studio.pattern)
                if ((c.roles&bgp::roleBit(n.role)) && count++<120)
                    prompt+=" ["+String(n.startTick())+","+String(n.pitch)+","+String(n.durationTicks())+","+String(n.role)+"]";
        }
        aiMidiRevision=studio.drumEditVersion().first;
        aiMidiTab=activeTab;
        aiMidiStream=bgp::openAiMidi(key,prompt);
        pendingAiMidi=std::async(std::launch::async,[stream=aiMidiStream,context=c] {
            return bgp::readAiMidi(*stream,context);
        });
        status.setText("Cloud AI is composing MIDI…",dontSendNotification);
    }

    void finishAiMidi() {
        if (!pendingAiMidi.valid() || pendingAiMidi.wait_for(std::chrono::seconds(0))!=std::future_status::ready) return;
        bgp::AiMidiResult result;
        try { result=pendingAiMidi.get(); }
        catch (const std::exception&) { result.error="Cloud AI generation failed. Try again."; }
        aiMidiStream.reset();
        if (result.error.isNotEmpty()) { status.setText(result.error,dontSendNotification); return; }
        const auto& c=aiMidiContext;
        if (studio.drumEditVersion().first!=aiMidiRevision || activeTab!=aiMidiTab || roll.barsToGenerate()!=c.editable) {
            status.setText("MIDI changed during generation. Generate again with the new settings.",dontSendNotification);
            return;
        }
        snapGeneratedMidi(result.notes,c.bars,c.grid,c.roles);
        if (studio.workspace==6) bgp::addBassSlides(studio.settings,result.notes);
        auto merged=replaceMidiBars(studio.pattern,result.notes,c.bars,c.roles,c.editable);
        if (merged.size()>size_t(maxNotes)) {
            status.setText("The AI phrase would exceed this project's MIDI note limit.",dontSendNotification);
            return;
        }
        checkpoint();
        studio.pattern=std::move(merged);
        studio.publish();
        roll.repaint();
        generate.hit();
        status.setText("Cloud AI MIDI ready. Key, grid and bar locks verified.",dontSendNotification);
    }

    void finishAiDrums() {
        if (!pendingAiDrums.valid() || pendingAiDrums.wait_for(std::chrono::seconds(0))!=std::future_status::ready)
            return;
        aiDrums.setEnabled(true);
        bgp::AiDrumResult result;
        try { result=pendingAiDrums.get(); }
        catch (const std::exception&) { result.error="Online drum generation failed. Try again."; }
        aiDrumStream.reset();
        if (result.error.isNotEmpty()) {
            status.setText(result.error,dontSendNotification);
            return;
        }
        if (studio.drumEditVersion()!=aiEditVersion || isHiHatMaker()
            || genre.getSelectedId()!=aiOriginalGenre+1 || int(bars.getValue())!=aiBars) {
            status.setText("Drum settings changed. Generate again to use the new settings.",dontSendNotification);
            return;
        }
        if (!aiKitOnly) {
            auto foundation=studio.settings;
            foundation.bars=aiBars;
            foundation.genre=aiGenre;
            foundation.tempo=aiTempo;
            foundation.mask=bgp::roleBit(bgp::drums);
            foundation.seed=0;
            foundation.density=int(drumDensity.getValue());
            foundation.swing=int(parameters[2].getValue());
            auto anchored=bgp::generate(foundation);
            std::vector<std::array<bool,128>> used(size_t(aiBars*bgp::stepsPerBar));
            for (const auto& note:anchored) used[size_t(note.step)][size_t(note.pitch)]=true;
            std::mt19937 variations(foundation.seed ^ 0x4cac347u);
            for (auto note:result.notes) {
                if (variations()%100u>=unsigned(foundation.density)) continue;
                const int step=roundToInt(double(note.startTick())/bgp::ticksPerStep);
                if (!isPositiveAndBelow(step,int(used.size())) || !bgp::drumOffbeat(step)
                    || used[size_t(step)][size_t(note.pitch)]) continue;
                used[size_t(step)][size_t(note.pitch)]=true;
                midiGrid::setStart(note,step*bgp::ticksPerStep);
                resizeMidiGate(note,std::min(note.durationTicks(),bgp::ticksPerStep),aiBars*bgp::ticksPerBar);
                bgp::shapeDrumGridHit(note,foundation);
                anchored.push_back(note);
            }
            bgp::applyDrumLinearMode(anchored,foundation);
            bgp::limitDrumGridVoices(anchored);
            result.notes=std::move(anchored);
        }
        auto& pattern=studio.pattern;
        const auto remaining=std::count_if(pattern.begin(),pattern.end(),[](const auto& note) {
            return note.role!=bgp::drums;
        });
        if (size_t(remaining)+result.notes.size()>size_t(maxNotes)) {
            status.setText("There is too little room for this pattern.",dontSendNotification);
            return;
        }
        std::array<File,16> files;
        const bool withSounds=!result.sounds.empty();
        if (withSounds) {
            const auto bank=bgp::userContentFolder("Sounds").getChildFile("AI Drums").getChildFile(Uuid().toString());
            if (bank.createDirectory().failed()) {
                status.setText("Could not create the AI sounds folder.",dontSendNotification);
                return;
            }
            WavAudioFormat format;
            for (auto& [pad,sample]:result.sounds) {
                auto file=bank.getChildFile("Pad "+String(pad+1)+".wav");
                std::unique_ptr<OutputStream> output=file.createOutputStream();
                if (!output) break;
                auto writer=format.createWriterFor(output,AudioFormatWriterOptions{}
                    .withSampleRate(sample.rate).withNumChannels(1).withBitsPerSample(24));
                if (!writer) break;
                AudioBuffer<float> audio(1,int(sample.mono.size()));
                audio.copyFrom(0,0,sample.mono.data(),audio.getNumSamples());
                if (!writer->writeFromAudioSampleBuffer(audio,0,audio.getNumSamples())) break;
                files[size_t(pad)]=file;
            }
            if (std::any_of(result.sounds.begin(),result.sounds.end(),[&files](const auto& sound) {
                    return files[size_t(sound.first)]==File{};
                })) {
                bank.deleteRecursively();
                status.setText("Could not write the AI drum sounds.",dontSendNotification);
                return;
            }
        }
        checkpoint(withSounds);
        if (withSounds) {
            if (!studio.selectedKit) studio.selectedKit=std::make_unique<bgp::Kit>();
            for (auto& [pad,sample]:result.sounds) {
                studio.selectedKit->pads[size_t(pad)]=std::move(sample);
                studio.customSamples[size_t(pad)]=files[size_t(pad)];
            }
            studio.settings.drumSound=0;
            assembledKitName="AI Drum Kit";
            updateDrumKitName();
            drumSounds.setSelectedId(1,dontSendNotification);
            studio.publishKit();
        }
        if (aiKitOnly) {
            studio.publish(false);
            status.setText("Cloud AI drum kit ready. The current groove is preserved.",dontSendNotification);
            generate.hit();
            repaint();
            return;
        }
        studio.settings.bars=aiBars;
        studio.settings.genre=aiGenre;
        studio.settings.tempo=aiTempo;
        studio.settings.swing=int(parameters[2].getValue());
        pattern.erase(std::remove_if(pattern.begin(),pattern.end(),[this](const auto& note) {
            return note.role==bgp::drums || note.endTick()>aiBars*bgp::ticksPerBar;
        }),pattern.end());
        pattern.insert(pattern.end(),result.notes.begin(),result.notes.end());
        studio.publish();
        drumGrid.repaint();
        syncSettings();
        generate.hit();
        startPlayback(bgp::roleBit(bgp::drums));
        status.setText(withSounds ? "Cloud AI pattern and drum sounds ready."
                                 : "Cloud AI drum pattern ready.",dontSendNotification);
    }

    static bool isDustyLoFiKit(const juce::File& folder) {
        const auto name=folder.getFileName();
        return name=="Kit 0 - Dusty Lo-Fi" || name=="Kit 0 - Beryl";
    }
    bool hasDustyLoFiKit() const {
        return std::any_of(kits.begin(),kits.end(),[](const auto& kit) {
            return isDustyLoFiKit(kit.directory);
        });
    }
    static int kitGenreIndex(int genreIndex) {
        if (genreIndex==bgp::detroitGenre) return 1;
        if (genreIndex==bgp::hyphyGenre) return 0;
        return genreIndex;
    }
    int defaultDrumKitForGenre(int genreIndex,const File& current={}) const {
        const auto prefix=String(kitGenreIndex(genreIndex)+1).paddedLeft('0',2)+" ";
        if (current!=File{}) {
            int first=0, currentIndex=0;
            for (size_t i=0;i<kits.size();++i) {
                if (!kits[i].name.startsWith(prefix)) continue;
                const int index=int(i)+1;
                if (first==0) first=index;
                if (currentIndex!=0) return index;
                if (kits[i].directory==current) currentIndex=index;
            }
            if (currentIndex!=0) return first;
        }
        const String preferred=[genreIndex]() -> const char* {
            switch (genreIndex) {
                case 2: return "Warm Tape";
                case 3: return "Concrete Snap";
                case 4: return "Dry Attack";
                case 17: case 18: return "Bright Snap";
                case 19: return "Dry Attack";
                case bgp::detroitGenre: return "Hard Trap";
                case bgp::hyphyGenre: return "West Coast";
                case bgp::reggaetonGenre: return "Bright Snap";
                default: return "";
            }
        }();
        if (preferred.isNotEmpty()) {
            const auto found=std::find_if(kits.begin(),kits.end(),[&](const auto& kit) {
                return kit.name.startsWith(prefix) && kit.name.endsWithIgnoreCase(preferred);
            });
            if (found!=kits.end()) return int(found-kits.begin())+1;
        }
        const auto found=std::find_if(kits.begin(),kits.end(),[&](const auto& kit) {
            return kit.name.startsWith(prefix);
        });
        return found==kits.end() ? 0 : int(found-kits.begin())+1;
    }
    std::pair<int,std::unique_ptr<bgp::Kit>> differentFactoryDrumKit(int genreIndex,bool automatic) {
        const auto prefix=String(kitGenreIndex(genreIndex)+1).paddedLeft('0',2)+" ";
        const int first=defaultDrumKitForGenre(genreIndex,automatic ? studio.kitFolder : File{});
        if (first<=0) return {};
        for (size_t offset=0;offset<kits.size();++offset) {
            const auto index=(size_t(first-1)+offset)%kits.size();
            const auto& candidate=kits[index];
            if (!candidate.name.startsWith(prefix) || candidate.directory==studio.kitFolder) continue;
            String error;
            auto loaded=studio.library.readKit(candidate.directory,error);
            if (!loaded) continue;
            if (!studio.selectedKit) return {int(index)+1,std::move(loaded)};
            for (int pitch:{36,38,39,42,46}) {
                const auto* before=studio.selectedKit->forNote(pitch);
                const auto* after=loaded->forNote(pitch);
                if (after && (!before || before->rate!=after->rate || before->mono!=after->mono))
                    return {int(index)+1,std::move(loaded)};
            }
        }
        return {};
    }

    void openLayeredKits() {
        PopupMenu menu,counts,blends;
        const int pad=samplePad.getSelectedId()-1;
        for (int count=1;count<=7;++count)
            counts.addItem(10+count,String(count)+(count==1 ? " layer" : " layers"),true,count==layerCount);
        constexpr std::array<float,3> blendOptions{.20f,.45f,.75f};
        for (int i=0;i<int(blendOptions.size());++i)
            blends.addItem(21+i,String(roundToInt(blendOptions[size_t(i)]*100.f))+"%",true,
                           layerBlend==blendOptions[size_t(i)]);
        menu.addItem(1,layerSourceFolder.isDirectory() ? "Source: "+layerSourceFolder.getFileName()+"…" : "Choose one-shot folder…");
        menu.addSubMenu("Layers",counts);
        menu.addSubMenu("Supporting layer strength",blends);
        menu.addItem(3,"Use current pad hit as lead",true,keepLayerLead);
        const bool hasPad=isPositiveAndBelow(pad,16);
        const unsigned padMask=hasPad ? 1u<<pad : 0u;
        menu.addItem(4,hasPad ? "Lock "+samplePad.getText() : "Lock selected pad",hasPad,(lockedLayerPads&padMask)!=0);
        menu.addItem(5,"Unlock all pads",lockedLayerPads!=0);
        menu.addSeparator();
        menu.addItem(2,"Generate layered hits",layerSourceFolder.isDirectory() && !renderingLayers);
        menu.addItem(6,"Show saved 24-bit WAVs",lastLayeredFolder.isDirectory());
        auto safe=Component::SafePointer<Editor>(this);
        menu.showMenuAsync(PopupMenu::Options().withTargetComponent(&layeredKits),[safe,padMask,blendOptions](int item) {
            if (!safe || safe->closingEditor) return;
            if (item==1) {
                safe->chooser=std::make_unique<FileChooser>("Choose a one-shot folder",safe->layerSourceFolder);
                safe->chooser->launchAsync(FileBrowserComponent::openMode | FileBrowserComponent::canSelectDirectories,
                    [safe](const FileChooser& result) {
                        if (!safe || safe->closingEditor || !result.getResult().isDirectory()) return;
                        safe->layerSourceFolder=result.getResult();
                        safe->status.setText("Layer source: "+safe->layerSourceFolder.getFileName(),dontSendNotification);
                    });
            } else if (item==2) safe->generateLayeredHits();
            else if (item==3) safe->keepLayerLead=!safe->keepLayerLead;
            else if (item==4) safe->lockedLayerPads^=padMask;
            else if (item==5) safe->lockedLayerPads=0;
            else if (item==6) safe->lastLayeredFolder.revealToUser();
            else if (item>=11 && item<=17) safe->layerCount=item-10;
            else if (item>=21 && item<=23) safe->layerBlend=blendOptions[size_t(item-21)];
        });
    }

    void generateLayeredHits() {
        if (renderingLayers || !layerSourceFolder.isDirectory()) return;
        const auto destination=bgp::userContentFolder("Sounds").getChildFile("Layered Kits").getChildFile(Uuid().toString());
        if (destination.createDirectory().failed()) {
            status.setText("Could not create the layered kit folder",dontSendNotification);
            return;
        }
        std::array<File,16> leads=studio.customSamples;
        if (studio.kitFolder.isDirectory()) {
            for (int pad=0;pad<int(leads.size());++pad)
                if (!leads[size_t(pad)].existsAsFile()) leads[size_t(pad)]=bgp::Library::padFile(studio.kitFolder,pad);
        }
        const auto version=studio.drumEditVersion().second;
        renderingLayers=true;
        status.setText("Rendering layered drum hits…",dontSendNotification);
        auto safe=Component::SafePointer<Editor>(this);
        if (Thread::launch([safe,destination,leads,version,source=layerSourceFolder,locks=lockedLayerPads,
                            count=layerCount,blend=layerBlend,keep=keepLayerLead] {
            auto result=std::make_shared<bgp::LayeredDrums>(
                bgp::renderDrumLayers(source,destination,leads,locks,count,blend,keep));
            const int rendered=int(std::count_if(result->files.begin(),result->files.end(),
                                                 [](const File& file) { return file!=File{}; }));
            if (rendered==0) destination.deleteRecursively();
            MessageManager::callAsync([safe,destination,version,result,rendered] {
                if (!safe || safe->closingEditor) return;
                safe->renderingLayers=false;
                if (rendered==0) {
                    safe->status.setText("No matching unlocked drums found. Use named kicks, snares, hats or other one-shots.",dontSendNotification);
                    return;
                }
                safe->lastLayeredFolder=destination;
                if (safe->studio.drumEditVersion().second!=version) {
                    safe->status.setText("WAVs saved. The active kit changed while rendering.",dontSendNotification);
                    return;
                }
                safe->checkpoint(true);
                auto& studio=safe->studio;
                if (!studio.selectedKit) studio.selectedKit=std::make_unique<bgp::Kit>();
                for (size_t pad=0;pad<result->files.size();++pad) {
                    if (result->files[pad]==File{}) continue;
                    studio.selectedKit->pads[pad]=std::move(result->kit.pads[pad]);
                    studio.customSamples[pad]=result->files[pad];
                }
                studio.settings.drumSound=0;
                studio.publishKit();
                studio.publish(false);
                safe->factoryKit.setSelectedId(0,dontSendNotification);
                safe->assembledKitName="Layered Kit";
                safe->updateDrumKitName();
                safe->drumSounds.setSelectedId(1,dontSendNotification);
                safe->status.setText(String(rendered)+" layered hits loaded and saved as WAV",dontSendNotification);
                safe->libraryStatus.setText("Layered Kit · "+String(rendered)+" pads updated",dontSendNotification);
                safe->repaint();
            });
        })) return;
        renderingLayers=false;
        destination.deleteRecursively();
        status.setText("Could not start the layer renderer",dontSendNotification);
    }

    void buildDrumKit(bool recordUndo=true) {
        const int index=kitGenre.getSelectedId()-1;
        const int style=kitStyle.getSelectedId();
        if (!isPositiveAndBelow(index,int(bgp::genreNames.size()))) return;
        const auto prefix=String(kitGenreIndex(index)+1).paddedLeft('0',2)+" ";
        const String genreName(bgp::genreNames[size_t(index)]);
        std::vector<const bgp::LibraryKit*> matches;
        for (const auto& kit:kits) {
            const auto group=kit.name.upToFirstOccurrenceOf(" / ",false,false);
            const bool electronic=group.startsWith("41 ") || group=="Analog Drum Machines" ||
                group=="Indexed Drum Machines";
            const bool live=group.startsWith("42 ") || group=="Live Acoustic";
            if ((style==1 && (group.startsWith(prefix) || group.equalsIgnoreCase(genreName))) ||
                (style==2 && electronic) || (style==3 && live)) {
                matches.push_back(&kit);
            }
        }
        if (matches.empty()) {
            applyStockDrumKit(index,style,recordUndo);
            return;
        }
        auto generated=std::make_unique<bgp::Kit>();
        std::array<File,16> sources;
        String error;
        bool changed=false;
        const auto* current=studio.settings.drumSound==0 ? studio.selectedKit.get() : nullptr;
        for (int pad=0;pad<int(sources.size());++pad) {
            Array<File> files;
            auto previous=studio.customSamples[size_t(pad)];
            if (previous==File{} && studio.kitFolder.isDirectory())
                previous=bgp::Library::padFile(studio.kitFolder,pad);
            for (const auto* kit:matches) {
                const auto file=bgp::Library::padFile(kit->directory,pad);
                if (file!=File{}) files.addIfNotAlreadyThere(file);
            }
            if (files.size()>1) files.removeFirstMatchingValue(previous);
            if (files.isEmpty()) continue;
            auto& sample=generated->pads[size_t(pad)];
            bool different=false;
            while (!files.isEmpty()) {
                const auto pick=Random::getSystemRandom().nextInt(files.size());
                const auto source=files[pick];
                files.remove(pick);
                bgp::Sample candidate;
                if (!studio.library.readSample(source,candidate,error)) continue;
                sample=std::move(candidate);
                sources[size_t(pad)]=source;
                different=!current || sample.rate!=current->pads[size_t(pad)].rate ||
                    sample.mono!=current->pads[size_t(pad)].mono;
                if (different) break;
            }
            changed|=different;
        }
        if (!changed) {
            applyStockDrumKit(index,style,recordUndo);
            return;
        }
        if (recordUndo) checkpoint(true);
        studio.settings.genre=index;
        genre.setSelectedId(index+1,dontSendNotification);
        studio.selectedKit=std::move(generated);
        studio.customSamples=sources;
        studio.kitFolder=File{};
        studio.settings.drumSound=0;
        studio.publishKit();
        studio.publish(false);
        factoryKit.setSelectedId(0,dontSendNotification);
        assembledKitName=genreName+" / "+kitStyle.getText()+" Kit";
        updateDrumKitName();
        drumSounds.setSelectedId(1,dontSendNotification);
        status.setText("Generated "+assembledKitName,dontSendNotification);
        libraryStatus.setText(assembledKitName,dontSendNotification);
        if (!studio.playing.load() && !studio.hostSync.load()) triggerPad(std::max(0,samplePad.getSelectedId()-1));
        repaint();
    }

    void applyStockDrumKit(int genreIndex,int style,bool recordUndo) {
        if (recordUndo) checkpoint(true);
        auto& settings=studio.settings;
        const int previous=settings.drumSound;
        const int preferred=style==2 ? 2 : style==3 ? 1 : 1+genreIndex%3;
        settings.drumSound=settings.genre==genreIndex && previous==preferred ? 1+preferred%3 : preferred;
        settings.genre=genreIndex;
        genre.setSelectedId(genreIndex+1,dontSendNotification);
        updateDrumKitName();
        drumSounds.setSelectedId(settings.drumSound+1,dontSendNotification);
        studio.publish(false);
        const auto label=String(bgp::genreNames[size_t(genreIndex)])+" / "+drumSounds.getText();
        libraryStatus.setText("Built-in kit: "+label,dontSendNotification);
        status.setText("Built-in kit: "+label,dontSendNotification);
        if (!studio.playing.load() && !studio.hostSync.load())
            triggerPad(std::max(0,samplePad.getSelectedId()-1));
    }

    void loadSelectedKit(std::unique_ptr<bgp::Kit> prepared={}) {
        const int selected=factoryKit.getSelectedId()-1;
        if (!isPositiveAndBelow(selected,int(kits.size()))) return;
        const auto& item=kits[size_t(selected)];
        String error;
        if (auto loaded=prepared ? std::move(prepared) : studio.library.readKit(item.directory,error)) {
            studio.selectedKit=std::move(loaded);
            assembledKitName.clear();
            studio.settings.drumSound=0;
            studio.kitFolder=item.directory;
            studio.customSamples={};
            updateDrumKitName();
            drumSounds.setSelectedId(1,dontSendNotification);
            studio.publishKit();
            studio.publish(false);
            libraryStatus.setText("Loaded "+item.name,dontSendNotification);
            status.setText("Drum kit: "+item.name,dontSendNotification);
            repaint();
        } else {
            const auto previous=std::find_if(kits.begin(),kits.end(),[this](const auto& kit) {
                return kit.directory==studio.kitFolder;
            });
            factoryKit.setSelectedId(previous==kits.end() ? 0 : int(previous-kits.begin())+1,dontSendNotification);
            libraryStatus.setText(error,dontSendNotification);
        }
    }

    String assembledKitName;
    void updateDrumKitName() {
        const auto currentFolder=studio.customSamples[0]==File{} ? File{} : studio.customSamples[0].getParentDirectory();
        const bool hasLayers=std::any_of(studio.customSamples.begin(),studio.customSamples.end(),[](const File& file) {
            return file!=File{} && file.getParentDirectory().getParentDirectory().getFileName()=="Layered Kits";
        });
        const String name=!studio.selectedKit ? "Built-in Classic Kit"
            : hasLayers ? "Layered Kit"
            : Studio::isBeatShiftStarterFolder(currentFolder) ? "Starter Kit"
            : studio.kitFolder.isDirectory() ? studio.kitFolder.getFileName()
            : assembledKitName.isNotEmpty() ? assembledKitName : "Custom Pad Kit";
        drumSounds.changeItemText(1,name);
    }
    void scanLibrary() {
        kits = studio.libraryRoot.isDirectory() ? bgp::Library::scan(studio.libraryRoot) : std::vector<bgp::LibraryKit>{};
        factoryKit.clear(dontSendNotification);
        factoryKit.setTextWhenNothingSelected(kits.empty() ? "Install kits in Library" : "Choose a factory kit");
        kitFolders.clear();
        KitFolder hats{"Hi-Hat Kits",{}};
        int selected=0;
        const auto closed=std::find(bgp::Kit::notes.begin(),bgp::Kit::notes.end(),42);
        for (size_t i=0;i<kits.size();++i) {
            const auto& kit=kits[i];
            if (kit.directory==studio.kitFolder) selected=int(i)+1;
            const auto group=visibleKitFolder(kit.name.upToFirstOccurrenceOf(" / ",false,false));
            const auto found=std::find_if(kitFolders.begin(),kitFolders.end(),[&](const auto& folder) { return folder.name==group; });
            if (found==kitFolders.end()) kitFolders.push_back({group,{int(i)}});
            else found->indices.push_back(int(i));
            if (closed!=bgp::Kit::notes.end() && !group.equalsIgnoreCase(hats.name) &&
                bgp::Library::padFile(kit.directory,int(closed-bgp::Kit::notes.begin()))!=File{}) hats.indices.push_back(int(i));
        }
        for (const auto& folder:kitFolders) {
            PopupMenu submenu;
            for (const int index:folder.indices) submenu.addItem(index+1,kits[size_t(index)].name);
            factoryKit.getRootMenu()->addSubMenu(folder.name,submenu);
        }
        if (!hats.indices.empty()) {
            const auto all=std::find_if(kitFolders.begin(),kitFolders.end(),[&](const auto& folder) { return folder.name==hats.name; });
            if (all==kitFolders.end()) kitFolders.push_back(std::move(hats));
            else all->indices.insert(all->indices.end(),hats.indices.begin(),hats.indices.end());
        }
        factoryKit.setSelectedId(selected,dontSendNotification);
        if (showsKitFolders()) { refreshKitRows(); refreshBrowserSelection(true); }
        updateDrumKitName();
        installPrompt.setVisible(activeTab==0 && kits.empty());
        libraryStatus.setText(kits.empty() ? "Install the factory ZIP, or locate an existing library. Built-in sounds are ready."
                             : String(int(kits.size())) + " kits available.",dontSendNotification);
    }
    void saveLibraryLocation() {
        const auto file=Studio::libraryLocationFile();
        if (file.getParentDirectory().createDirectory().wasOk())
            file.replaceWithText(studio.libraryRoot.getFullPathName());
    }
    void chooseFactoryArchive() {
        if (installingFactory) return;
        const auto bundled=bgp::installedContentArchive();
        if (bundled.existsAsFile()) {
            chooseFactoryDestination(bundled);
            return;
        }
        chooser=std::make_unique<FileChooser>("Choose the Factory Sound Library ZIP",
            File::getSpecialLocation(File::userDocumentsDirectory),"*.zip");
        chooser->launchAsync(FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles,
            [self=Component::SafePointer<Editor>(this)](const FileChooser& fc) {
                const auto archive=fc.getResult();
                if (self && !self->closingEditor && archive.existsAsFile()) self->pendingFactoryArchive=archive;
            });
    }
    void chooseContentCopy() {
        if (installingFactory) return;
        chooser=std::make_unique<FileChooser>("Choose where to copy HITMAKER factory content",
            File::getSpecialLocation(File::userDocumentsDirectory));
        chooser->launchAsync(FileBrowserComponent::openMode | FileBrowserComponent::canSelectDirectories,
            [self=Component::SafePointer<Editor>(this)](const FileChooser& fc) {
                const auto destination=fc.getResult();
                if (!self || self->closingEditor || !destination.isDirectory()) return;
                const auto source=bgp::contentRoot();
                if (source==File{} || destination==source || destination.isAChildOf(source)) return;
                const auto target=destination.getNonexistentChildFile("HITMAKER Content",{},false);
                self->installingFactory=true;
                self->installSynthBank.setEnabled(false);
                self->pendingFactoryOperation=std::async(std::launch::async,[source,target] {
                    const bool copied=target.createDirectory().wasOk()
                        && source.getChildFile("Sounds").copyDirectoryTo(target.getChildFile("Sounds"))
                        && source.getChildFile("MIDIs").copyDirectoryTo(target.getChildFile("MIDIs"))
                        && source.getChildFile("Presets").copyDirectoryTo(target.getChildFile("Presets"));
                    if (!copied) target.deleteRecursively();
                    return FactoryOperation{copied ? Result::ok() : Result::fail("Could not copy factory content."),
                                            target,true,true};
                });
            });
    }

    void chooseFactoryDestination(const File& archive) {
        chooser=std::make_unique<FileChooser>("Choose where to install HITMAKER content",
            File::getSpecialLocation(File::userDocumentsDirectory));
        chooser->launchAsync(FileBrowserComponent::openMode | FileBrowserComponent::canSelectDirectories,
            [self=Component::SafePointer<Editor>(this),archive](const FileChooser& fc) {
                const auto destination=fc.getResult();
                if (self && !self->closingEditor && destination.isDirectory()) self->installFactoryArchive(archive,destination);
            });
    }
    void installFactoryArchive(const File& archive,const File& destination) {
        installingFactory=true;
        installLibrary.setEnabled(false);
        libraryStatus.setText("Installing and verifying factory sounds…",dontSendNotification);
        pendingFactoryOperation=std::async(std::launch::async,[archive,destination] {
            const bool full=archive.getFileName()=="HITMAKER Content.zip";
            const auto result=full ? bgp::Library::installContentArchive(archive,destination)
                                   : bgp::Library::installFactoryArchive(archive,destination);
            return FactoryOperation{result,destination,full,false};
        });
    }
    void finishFactoryOperation() {
        if (pendingFactoryArchive!=File{}) {
            const auto archive=std::exchange(pendingFactoryArchive,File{});
            chooseFactoryDestination(archive);
        }
        if (!pendingFactoryOperation.valid() ||
            pendingFactoryOperation.wait_for(std::chrono::seconds(0))!=std::future_status::ready) return;
        installingFactory=false;
        installLibrary.setEnabled(true);
        installSynthBank.setEnabled(true);
        FactoryOperation operation{Result::fail("Factory content operation failed."),{},false,false};
        try { operation=pendingFactoryOperation.get(); } catch (const std::exception&) {}
        if (operation.result.failed()) {
            libraryStatus.setText(operation.result.getErrorMessage(),dontSendNotification);
            status.setText(operation.result.getErrorMessage(),dontSendNotification);
            return;
        }
        const auto root=operation.copy ? operation.destination : operation.destination.getChildFile("HITMAKER Content");
        if (operation.full && !activateContent(root)) return;
        studio.libraryRoot=operation.full ? root.getChildFile("Sounds")
                                           : operation.destination.getChildFile("Factory Sound Library");
        studio.publishKit();
        scanLibrary();
        saveLibraryLocation();
        if (operation.copy) status.setText("Factory content location updated.",dontSendNotification);
    }
    bool activateContent(const File& root) {
        const auto pointer=bgp::contentLocationFile();
        if (pointer.getParentDirectory().createDirectory().failed() ||
            !pointer.replaceWithText(root.getFullPathName())) {
            libraryStatus.setText("Could not save the content location",dontSendNotification);
            return false;
        }
        installSynthBank.setButtonText("Content Location");
        if (studio.workspace<0 || studio.workspace==8) refreshHouseMidiBank();
        if (isSynthWorkspace() && factoryBankFile().existsAsFile()) readFactoryBank(factoryBankFile(),false);
        riffTakeMenu.clear(dontSendNotification);
        updatePhraseControls();
        return true;
    }
    void chooseLibrary() {
        chooser = std::make_unique<FileChooser>("Locate HITMAKER Content or Factory Sound Library",studio.libraryRoot);
        chooser->launchAsync(FileBrowserComponent::openMode | FileBrowserComponent::canSelectDirectories,
            [this](const FileChooser& fc) {
                auto root = fc.getResult();
                if (!root.isDirectory()) return;
                if (studio.workspace==8 && !bgp::Library::kitAudioFiles(root,false).isEmpty()) {
                    openDrumSounds(root);
                    return;
                }
                if (root.getChildFile("Sounds").isDirectory() && root.getChildFile("MIDIs").isDirectory()
                        && root.getChildFile("Presets").isDirectory()) {
                    if (!activateContent(root)) return;
                    root=root.getChildFile("Sounds");
                }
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
                if (!kits.empty() || root.getChildFile("Recorded Instruments").isDirectory()) saveLibraryLocation();
            });
    }
    void chooseKitFolder() {
        chooser=std::make_unique<FileChooser>("Open a drum kit folder or a single sound",
            studio.kitFolder.isDirectory() ? studio.kitFolder : studio.libraryRoot,"*.wav;*.aif;*.aiff",false);
        const Component::SafePointer<Editor> safe(this);
        chooser->launchAsync(FileBrowserComponent::openMode | FileBrowserComponent::canSelectDirectories |
                             FileBrowserComponent::canSelectFiles,
            [safe](const FileChooser& fc) {
                if (safe && fc.getResult().exists()) safe->openDrumSounds(fc.getResult());
            });
    }

    void openDrumSounds(const File& input) {
        const auto loadOne=[this](const File& sound) {
            const int pad=std::clamp(samplePad.getSelectedId()-1,0,15);
            importPad(sound,pad);
        };
        if (input.existsAsFile() && input.hasFileExtension("wav;aif;aiff")) {
            loadOne(input);
            return;
        }
        if (!input.isDirectory()) return;
        loadUserKit(input);
    }

    void loadUserKit(const File& directory) {
        std::array<File,16> sources;
        String error;
        auto kit=studio.library.readUserKit(directory,sources,error);
        if (!kit) {
            libraryStatus.setText(error,dontSendNotification);
            status.setText(error,dontSendNotification);
            return;
        }
        const auto count=int(std::count_if(sources.begin(),sources.end(),[](const File& f) { return f.existsAsFile(); }));
        checkpoint(true);
        studio.kitFolder=File{};
        studio.selectedKit=std::move(kit);
        studio.customSamples=sources;
        studio.settings.drumSound=0;
        updateDrumKitName();
        drumSounds.setSelectedId(1,dontSendNotification);
        factoryKit.setSelectedId(0,dontSendNotification);
        studio.publishKit();
        studio.publish(false);
        const auto available=bgp::Library::kitAudioFiles(directory,true).size();
        studio.rememberBeatShiftStarter(directory);
        const auto displayName=Studio::isBeatShiftStarterFolder(directory) ? String("Starter Kit") : directory.getFileName();
        auto message=displayName+" • "+String(count)+" pads loaded";
        if (available>count) message+=" ("+String(available-count)+" hits without a free matching pad)";
        libraryStatus.setText(message,dontSendNotification);
        status.setText(message,dontSendNotification);
        repaint();
    }
    void chooseSample() {
        const int pad = samplePad.getSelectedId() - 1;
        if (pad < 0 || pad >= 16) return;
        auto folder=bgp::installedInstrumentFolder();
        const auto content=bgp::contentRoot();
        if (studio.workspace==8 && content!=File{}) {
            const auto starter=content.getChildFile("Sounds/Starter One-Shots");
            if (starter.isDirectory()) folder=starter;
        }
        chooser = std::make_unique<FileChooser>("Import drum sample",folder,"*.wav;*.aif;*.aiff");
        chooser->launchAsync(FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles,
            [safe=Component::SafePointer<Editor>(this),pad](const FileChooser& fc) {
                const auto file=fc.getResult();
                if (safe && !safe->closingEditor && file.existsAsFile()) safe->importPad(file,pad);
            });
    }
    void importPad(const File& file, int pad) {
        String error;
        bgp::Sample result;
        if (!studio.library.readSample(file,result,error)) {
            libraryStatus.setText(error,dontSendNotification);
            return;
        }
        checkpoint(true);
        if (!studio.selectedKit) studio.selectedKit = std::make_unique<bgp::Kit>();
        studio.selectedKit->pads[size_t(pad)]=std::move(result);
        studio.customSamples[size_t(pad)]=file;
        studio.settings.drumSound=0;
        updateDrumKitName();
        drumSounds.setSelectedId(1,dontSendNotification);
        studio.publishKit();
        studio.publish(false);
        pads[size_t(pad)].flash();
        libraryStatus.setText("Pad "+String(pad+1)+" loaded "+file.getFileName(),dontSendNotification);
    }
    TextButton personalLibraryButton{"Library"};
    std::unique_ptr<bgp::PersonalLibraryView> personalLibrary;
    bool personalPreview=false;
    TextButton arrangementMode{"Piano Roll"};
    Component mixerBank;
    Viewport mixerViewport;
    std::array<bgp::MixerStrip,Studio::mixerTracks> mixer;
    bgp::MixerStrip masterStrip,groupStrip;
    std::array<bgp::MixerEffectTile,bgp::SynthRackSettings::size> mixerEffects;
    TextButton addMixerChannel{"Add Channel"};
    ComboBox midiGenerator,arpSource,arpDirection,arpRate,arpRhythm,bassRhythmDensity;
    ToggleButton bassRuleGlide{"Slide / Glide"},arpProfile{"Genre Arp"};
    ComboBox arpOctaves;
    Slider arpGate,arpSwingControl;
    std::unique_ptr<SliderParameterAttachment> mixerMasterAttachment;
    struct KitEdit { File folder; std::array<File,16> sources; File automatic; };
    struct Edit { bgp::Settings settings; bgp::Pattern pattern; std::optional<KitEdit> kit; Studio::SynthSource source; std::optional<Studio::UserPhrase> phrase; int phraseBank=0;
                  std::shared_ptr<const bgp::ForgeLayers> soundLayers; std::array<int,32> harmony; };
    std::vector<Edit> history, future;
    std::optional<KitEdit> captureKit(bool capture) const {
        return capture ? std::optional<KitEdit>{{studio.kitFolder,studio.customSamples,automaticKitFolder}} : std::nullopt;
    }
    std::optional<Studio::UserPhrase> captureStarter(int bank) {
        if (bank<Studio::customRiffBank) return {};
        return studio.userPhrase(bank);
    }
    std::array<int,32> captureBarHarmony() const {
        std::array<int,32> snapshot{};
        for (size_t i=0;i<snapshot.size();++i) snapshot[i]=studio.barHarmony[i].load();
        return snapshot;
    }
    void checkpoint(bool includeKit=false) {
        if (history.size() == 64) history.erase(history.begin());
        const int bank=showsStarterPage() ? studio.synthRiffBank.load() : 0;
        history.push_back({studio.settings,studio.pattern,captureKit(includeKit),
                           studio.workspace==17 ? studio.synthOneShotSnapshot() : Studio::SynthSource{},
                           captureStarter(bank),bank,studio.forgeLayerSnapshot(),captureBarHarmony()});
        future.clear();
    }
    void restoreHistory(std::vector<Edit>& from, std::vector<Edit>& to) {
        if (from.empty()) return;
        const auto kit=from.back().kit;
        const int bank=from.back().phraseBank;
        to.push_back({studio.settings,studio.pattern,captureKit(kit.has_value()),
                      studio.workspace==17 ? studio.synthOneShotSnapshot() : Studio::SynthSource{},
                      captureStarter(bank),bank,studio.forgeLayerSnapshot(),captureBarHarmony()});
        for (size_t i=0;i<studio.barHarmony.size();++i) studio.barHarmony[i].store(from.back().harmony[i]);
        if (from.back().phrase) {
            studio.userPhrase(bank)=std::move(*from.back().phrase);
            if (bank==studio.synthRiffBank.load()) refreshStarterPhrase("Starter restored");
        }
        if (studio.workspace==17) {
            studio.publishSynthSource(from.back().source);
            studio.publishForgeLayers(from.back().soundLayers);
        }
        if (kit) {
            automaticKitFolder=kit->automatic;
            studio.kitFolder=kit->folder;
            studio.customSamples=kit->sources;
            String error;
            studio.selectedKit=kit->folder.isDirectory() ? studio.library.readKit(kit->folder,error) : nullptr;
            for (size_t pad=0;pad<kit->sources.size();++pad) {
                if (!kit->sources[pad].existsAsFile()) continue;
                if (!studio.selectedKit) studio.selectedKit=std::make_unique<bgp::Kit>();
                studio.library.readSample(kit->sources[pad],studio.selectedKit->pads[pad],error);
            }
            studio.publishKit();
            scanLibrary();
        }
        studio.settings = from.back().settings;
        studio.pattern = std::move(from.back().pattern);
        from.pop_back();
        studio.publish();
        syncSettings();
    }
    void selectBassMode(bool eight) {
        if (studio.settings.bass808==eight) return;
        checkpoint();
        studio.settings.bass808=eight;
        studio.settings.bassVoicing=bgp::automaticGenreBass;
        studio.publish(false);
        syncBassTab();
    }

    ComboBox uploadedBassPatterns;
    Array<File> uploadedBassFiles;

    void updateUploadedBassPatterns() {
        const auto root=bgp::contentRoot();
        const auto folder=root==File{} ? File{} : root.getChildFile("MIDIs/Uploaded MIDI/808 Bass");
        auto files=folder.isDirectory()
            ? folder.findChildFiles(File::findFiles,false,"*.mid;*.midi") : Array<File>{};
        struct CompareFiles {
            int compareElements(const File& a,const File& b) const {
                return a.getFileName().compareNatural(b.getFileName());
            }
        } compare;
        files.sort(compare);
        if (files!=uploadedBassFiles || uploadedBassPatterns.getNumItems()==0) {
            const auto previous=uploadedBassPatterns.getText();
            uploadedBassFiles=std::move(files);
            uploadedBassPatterns.clear(dontSendNotification);
            uploadedBassPatterns.addItem("Procedural generator",1);
            if (!uploadedBassFiles.isEmpty()) uploadedBassPatterns.addItem("Updated 808 MIDI bank",2);
            int selected=uploadedBassFiles.isEmpty() || previous=="Procedural generator" ? 1 : 2;
            for (int i=0;i<uploadedBassFiles.size();++i) {
                const auto title=uploadedBassFiles[i].getFileNameWithoutExtension();
                uploadedBassPatterns.addItem(title,i+3);
                if (title==previous) selected=i+3;
            }
            uploadedBassPatterns.setSelectedId(selected,dontSendNotification);
        }
        uploadedBassPatterns.setVisible(studio.settings.bass808 && !uploadedBassFiles.isEmpty());
    }

    void loadUploadedBassPattern(const File& file,uint32_t seedChange,bool onGrid=false) {
        const auto reject=[this] { status.setText("Could not load the selected 808 MIDI.",dontSendNotification); };
        if (file.getSize()<14 || file.getSize()>2*1024*1024) { reject(); return; }
        auto input=file.createInputStream();
        MidiFile midi;
        if (!input || !midi.readFrom(*input) || midi.getTimeFormat()<=0) { reject(); return; }
        constexpr int limit=32*bgp::ticksPerBar;
        const auto toTick=[&midi,limit](double time) {
            return roundToInt(std::clamp(time*bgp::ticksPerQuarter/midi.getTimeFormat(),0.,double(limit)));
        };
        bgp::Pattern notes;
        int endTick=1, sourceBpm=0;
        for (int i=0;i<midi.getNumTracks();++i) {
            for (const auto* event:*midi.getTrack(i)) {
                const auto& message=event->message;
                if (message.isTempoMetaEvent() && message.getTempoSecondsPerQuarterNote()>0 && sourceBpm==0)
                    sourceBpm=jlimit(40,240,roundToInt(60./message.getTempoSecondsPerQuarterNote()));
                if (!message.isNoteOn()) continue;
                const int start=toTick(message.getTimeStamp());
                if (start>=limit || notes.size()>=size_t(maxNotes)) { reject(); return; }
                const int end=event->noteOffObject ? toTick(event->noteOffObject->message.getTimeStamp())
                    : std::min(limit,start+bgp::ticksPerStep);
                const int length=std::max(1,end-start);
                notes.push_back({start/bgp::ticksPerStep,1,message.getNoteNumber(),message.getVelocity(),bgp::bass,
                    start%bgp::ticksPerStep,length});
                endTick=std::max(endTick,start+length);
            }
        }
        if (notes.empty()) { reject(); return; }
        const auto& linked=studio.currentLiveHarmony();
        const int targetBars=linked ? linked->settings.bars : int(bars.getValue());
        fitMidiLoop(notes,(endTick+bgp::ticksPerBar-1)/bgp::ticksPerBar,targetBars);
        if (notes.empty()) { reject(); return; }
        auto& pattern=studio.pattern;
        const auto remaining=std::count_if(pattern.begin(),pattern.end(),[](const auto& note) { return note.role!=bgp::bass; });
        if (size_t(remaining)+notes.size()>size_t(maxNotes)) { reject(); return; }
        checkpoint();
        auto& settings=studio.settings;
        settings.seed+=seedChange;
        settings.bars=targetBars;
        if (sourceBpm>0 && studio.hostTempo.load()<=0) settings.tempo=sourceBpm;
        pattern.erase(std::remove_if(pattern.begin(),pattern.end(),[](const auto& note) { return note.role==bgp::bass; }),
                      pattern.end());
        trimMidiLoop(pattern,settings.bars);
        if (onGrid) snapGeneratedMidi(notes,settings.bars,roll.gridTicks,bgp::roleBit(bgp::bass));
        if (linked) linked->fitPattern(notes);
        pattern.insert(pattern.end(),notes.begin(),notes.end());
        studio.publish();
        syncSettings();
        roll.repaint();
        generate.hit();
        status.setText("Loaded "+file.getFileNameWithoutExtension(),dontSendNotification);
    }

    void syncBassTab() {
        updateUploadedBassPatterns();
        const auto& settings=studio.settings;
        auto automatic=settings;
        automatic.bassVoicing=bgp::automaticGenreBass;
        const auto lit=Colour(0xff790c09), idle=Colour(0xff171717);
        basslineTab.setColour(TextButton::buttonColourId,settings.bass808 ? idle : lit);
        eightOhEightTab.setColour(TextButton::buttonColourId,settings.bass808 ? lit : idle);
        bassSlideMode.setVisible(settings.bass808);
        bassSlideTime.setVisible(settings.bass808);
        bassSlideMode.setSelectedId(settings.bassSlideMode+1,dontSendNotification);
        bassSlideTime.setValue(settings.bassSlideMs,dontSendNotification);
        for (size_t i=0;i<bassKnobs.size();++i)
            bassKnobs[i].setValue(settings.*bassKnobFields[i],dontSendNotification);
        generate.setButtonText(settings.bass808 ? "GENERATE 808" : "GENERATE BASSLINE");
        bassVoice.clear(dontSendNotification);
        bassVoice.addItem("Auto: "+String(bgp::synthPresetNames[bgp::bassPresetFor(automatic)]),1);
        const int low=settings.bass808 ? 2 : 0;
        for (int choice=low;choice<low+2;++choice) {
            auto temp=settings;
            temp.bassVoicing=choice;
            bassVoice.addItem(bgp::synthPresetNames[bgp::bassPresetFor(temp)],choice+2);
        }
        const int offset=settings.bass808 ? bgp::originalGenreCount : 0;
        for (int genreIndex=0;genreIndex<bgp::originalGenreCount;++genreIndex) {
            const int patchIndex=offset+genreIndex;
            bassVoice.addItem(bgp::synthPresetNames[bgp::genreBassStart+patchIndex],patchIndex+6);
        }
        const int id=settings.bassVoicing<0 ? 1 : settings.bassVoicing+2;
        bassVoice.setSelectedId(id,dontSendNotification);
    }

    void syncSettings() {
        chordScaleMenu.setSelectedId(studio.chordScale.load()+1,dontSendNotification);
        chordPlayMenu.setSelectedId(studio.chordPlay.load()+1,dontSendNotification);
        updateChordControls();
        updatePhraseControls();
        synthRiffMode.setSelectedId(studio.synthRiffBank.load()+1,dontSendNotification);
        if (studio.workspace>=0 && !studio.isDemo()) linkGroup.setSelectedId(studio.linkGroup,dontSendNotification);
        if (studio.workspace==6) syncBassTab();
        hostSync.setToggleState(studio.hostSync.load(),dontSendNotification);
        updateGenreMenu();
        updateHouseMidiVisibility();
        refreshBrowserSelection();
        key.setSelectedId(studio.settings.key + 1,dontSendNotification);
        keyLock.setToggleState(studio.settings.keyLocked,dontSendNotification);
        scaleLock.setToggleState(studio.settings.scaleLocked,dontSendNotification);
        scale.setSelectedId(studio.settings.scale + 1,dontSendNotification);

        const auto& settings = studio.settings;
        if (studio.workspace==8) {
            auto found=std::find(drumGridChoices.begin(),drumGridChoices.end(),settings.drumGridSteps);
            drumGridSize.setSelectedId(int(found-drumGridChoices.begin())+1,dontSendNotification);
            updateDrumGridTiming();
        }
        drumDensity.setValue(settings.density,dontSendNotification);
        drumLinear.setToggleState(settings.drumLinear,dontSendNotification);
        drumTime.setSelectedId(settings.drumTimeMode+1,dontSendNotification);
        kick808Lock.setSelectedId(settings.kick808Lock+1,dontSendNotification);
        hatFill.setSelectedId(settings.hatFillMode+1,dontSendNotification);
        hatFillPitch.setSelectedId(settings.hatFillTune==0 ? 1 : -settings.hatFillTune,dontSendNotification);
        hatFillRamp.setSelectedId(settings.hatFillRamp+1,dontSendNotification);
        hatVoice.setSelectedId(int(settings.hatVoice)+1,dontSendNotification);
        drumGrid.setHatVoice(settings.hatVoice);
        updateHatAudition();
        syncHatSound();
        hatKey.setSelectedId(settings.hatKey+1,dontSendNotification);
        hatScale.setSelectedId(settings.hatScale+1,dontSendNotification);
        primaryStyle.setSelectedId(settings.primaryStyle+1,dontSendNotification);
        secondaryStyle.setSelectedId(settings.secondaryStyle+1,dontSendNotification);
        styleBlend.setValue(settings.styleBlend,dontSendNotification);
        updateFlex();
        updateTheory();
        synthPatch.setSelectedId(settings.synthSound+1,dontSendNotification);
        synthDesigner.sync(settings.synthPatch);
        showPromptPatch();
        syncPadOutput();
        syncSynthRack(settings.synthRack);
        effectEnable.setToggleState(settings.effects,dontSendNotification);
        effectDrive.setValue(settings.drive,dontSendNotification);
        effectTone.setValue(settings.tone,dontSendNotification);
        drumSounds.setSelectedId(settings.drumSound+1,dontSendNotification);
        hatPreset.setSelectedId(0,dontSendNotification);
        syncHatSound();
        updateDrumGridTiming();
        drumBar.setRange(1,settings.bars,1);
        drumBar.setValue(jlimit(1,settings.bars,drumGrid.bar+1),dontSendNotification);
        drumGrid.bar=int(drumBar.getValue())-1;
        drumGrid.repaint();
        drumEffectEnable.setToggleState(settings.drumEffects,dontSendNotification);
        drumEffectDrive.setValue(settings.drumDrive,dontSendNotification);
        drumEffectTone.setValue(settings.drumTone,dontSendNotification);
        sound.setSelectedId(1+(settings.sound>=0 ? settings.sound : bgp::genreSound(settings.genre)),dontSendNotification);
        octaveMenu.setSelectedId(settings.octave,dontSendNotification);
        chordMode.setSelectedId(settings.complexity>=66 || (settings.complexity<0 && settings.density>=66) ? 2 : 1,
                                dontSendNotification);
        strumDirection.setSelectedId(settings.strumDirection+1,dontSendNotification);
        chordPerformance.setSelectedId(settings.chordPerformance+1,dontSendNotification);
        chordBassRoot.setToggleState(settings.chordBassRoot,dontSendNotification);
        bassRhythmDensity.setSelectedId(settings.bassRhythmDensity+1,dontSendNotification);
        bassRuleGlide.setToggleState(settings.bassRuleGlide,dontSendNotification);
        strumTime.setValue(settings.strumMs,dontSendNotification);
        if (studio.workspace==11) {
            constexpr int divisions[]{240,120,160,60,80,480};
            const auto division=std::find(std::begin(divisions),std::end(divisions),studio.arpClock.load());
            arpRate.setSelectedId(int(division-std::begin(divisions))+1,dontSendNotification);
            arpDirection.setSelectedId(studio.arpOrder.load()+1,dontSendNotification);
            arpRhythm.setSelectedId(studio.arpFigure.load()+1,dontSendNotification);
            arpSource.setSelectedId(studio.heldArp.load() ? 3 : 1,dontSendNotification);
            arpOctaves.setSelectedId(settings.arpOctaves,dontSendNotification);
            arpGate.setValue(settings.arpGate,dontSendNotification);
            arpSwingControl.setValue(settings.arpSwingPercent,dontSendNotification);
            arpProfile.setToggleState(settings.arpGenreProfile,dontSendNotification);
        }
        polyRandom.setValue(settings.polyRandom,dontSendNotification);
        portamento.setToggleState(settings.pitchMotion.enabled,dontSendNotification);
        synthVoiceModes[size_t(settings.synthVoiceMode)].setToggleState(true,dontSendNotification);
        if (studio.workspace==17 && settings.synthPatch.enabled && settings.synthPatch.category.active()) {
            synthDesignType.setSelectedId(dspCategoryBase+int(settings.synthPatch.category.kind),dontSendNotification);
            updateCategoryGenerateLabel();
        }
        (settings.rhythmicChords ? midiRhythmChords : midiFullChords).setToggleState(true,dontSendNotification);
        (settings.pluckMelody ? midiPluck : midiLead).setToggleState(true,dontSendNotification);
        for (size_t i=0;i<pitchControls.size();++i)
            pitchControls[i].setValue(settings.pitchMotion.*(pitchSpecs[i].field),dontSendNotification);
        strumTime.setEnabled(studio.workspace==1 || settings.strumDirection!=0);
        chordType.setSelectedId(settings.length<=50 ? 1 : settings.length<=85 ? 2 : 3,dontSendNotification);
        const int values[]={settings.complexity<0 ? settings.density : settings.complexity,
            settings.density,settings.swing,settings.groove,settings.humanize,settings.velocity,
            settings.octave,settings.length,int(parameters[8].getValue()),settings.randomness};
        for (int i=0;i<10;++i) parameters[size_t(i)].setValue(values[i],dontSendNotification);
        updatePresets();
        selectMidiLoopLength(studio.settings.bars);
        const bool followsChordLength=studio.currentLiveHarmony().has_value();
        for (auto* control : std::initializer_list<Component*>{&midiLoopLength,&midiFourBars,&midiEightBars})
            control->setEnabled(!followsChordLength);
        midiLoopLength.setTooltip(followsChordLength ? "Loop length follows the linked Chord Anchor."
                                                    : "Choose the length of the next generated MIDI loop.");
        updateTempoDisplay();
        for (int i=0;i<Studio::mixerTracks;++i) {
            auto& strip=mixer[i];
            const bool pad=i>=bgp::tracks;
            const int channel=pad ? i-bgp::tracks : i;
            const auto bit=1u<<channel;
            strip.gain.setValue(pad ? settings.padGain[channel] : settings.gain[channel],dontSendNotification);
            strip.pan.setValue(pad ? settings.padPan[channel] : settings.pan[channel],dontSendNotification);
            strip.mute.setToggleState((pad ? settings.padMute : settings.muted)&bit,dontSendNotification);
            strip.solo.setToggleState((pad ? settings.padSolo : settings.solo)&bit,dontSendNotification);
            strip.route.setToggleState(settings.channelFx[i].group,dontSendNotification);
            strip.showInserts(settings.channelFx[i]);
        }
        groupStrip.gain.setValue(settings.groupGain,dontSendNotification);
        groupStrip.pan.setValue(settings.groupPan,dontSendNotification);
        groupStrip.mute.setToggleState(settings.groupMute,dontSendNotification);
        groupStrip.showInserts(settings.channelFx[bgp::groupChannel]);
        masterStrip.showInserts(settings.channelFx[bgp::masterChannel]);
        if (rackLayoutActive()) layoutCompactRack();
        else if (workspace==3 || showsStudioArrangement()) layoutMixer();
    }
    bgp::Pattern exportedPattern() const {
        bgp::Pattern selected;
        const auto scope=scopeForTab();
        if (isHiHatMaker()) {
            const auto voice=bgp::HatVoice(hatVoice.getSelectedId()-1);
            std::copy_if(studio.pattern.begin(),studio.pattern.end(),std::back_inserter(selected),
                         [voice](const auto& note) {
                             return bgp::matchesHatVoice(note,voice);
                         });
            return selected;
        }
        std::copy_if(studio.pattern.begin(),studio.pattern.end(),std::back_inserter(selected),
                     [scope](auto n) { return (scope & bgp::roleBit(n.role))!=0; });
        return selected;
    }
    bool writeExport(const File& file,bool audio) {
        if (studio.isDemo()) return false;
        if (!audio && showsStarterPage() && roll.editingRiff) {
            const auto& phrase=studio.userPhrase(studio.synthRiffBank.load());
            auto settings=studio.settings;
            settings.tempo=phrase.bpm;
            settings.bars=phrase.bars;
            return !phrase.notes.empty() && bgp::exportMidi(std::filesystem::u8path(file.getFullPathName().toStdString()),
                                                            settings,phrase.notes);
        }
        if (activeTab==19) {
            if (!audio) return false;
            const auto host=studio.hostTempo.load();
            const auto rendered=chops.renderChops(host>0 ? host : studio.settings.tempo);
            if (rendered.mono.empty()) return false;
            const int frames=int(rendered.mono.size());
            AudioBuffer<float> result(1,frames);
            result.copyFrom(0,0,rendered.mono.data(),frames,studio.masterGain());
            file.deleteFile();
            std::unique_ptr<OutputStream> output=file.createOutputStream();
            if (!output) return false;
            WavAudioFormat format;
            auto writer=format.createWriterFor(output,AudioFormatWriterOptions{}
                .withSampleRate(rendered.rate).withNumChannels(1).withBitsPerSample(24));
            return writer && writer->writeFromAudioSampleBuffer(result,0,frames);
        }
        auto pattern=exportedPattern();
        if (studio.workspace==6) pattern=studio.performed808(pattern);
        if (studio.workspace==8) bgp::applyDrumLinearMode(pattern,studio.settings);
        if (pattern.empty()) return false;
        const auto path=std::filesystem::u8path(file.getFullPathName().toStdString());
        auto settings=studio.settings;
        if (const auto bpm=studio.hostTempo.load();bpm>0)
            settings.tempo=jlimit(40,240,roundToInt(bpm));
        if (studio.workspace==1) pattern=bgp::performChordProgression(pattern,settings);
        if (isHiHatMaker() && audio)
            return bgp::exportWave(path,settings,pattern,studio.selectedKit.get(),studio.masterGain(),studio.hatOneShot.get());
        return audio ? bgp::exportWave(path,settings,pattern,studio.selectedKit.get(),studio.masterGain())
                     : bgp::exportMidi(path,settings,pattern);
    }

    void dragExport(bool audio) {
        const auto folder=File::getSpecialLocation(File::tempDirectory).getChildFile("HITMAKER Drag Exports");
        if (folder.createDirectory().failed()) {
            status.setText("Could not create a MIDI or audio drag file.",dontSendNotification);
            return;
        }
        const auto expiry=Time::getCurrentTime()-RelativeTime::days(7);
        for (const auto& old:folder.findChildFiles(File::findFiles,false,"HITMAKER-*.mid;HITMAKER-*.wav"))
            if (old.getLastModificationTime()<expiry) old.deleteFile();
        const auto file=folder.getNonexistentChildFile(audio ? "HITMAKER-Audio" : "HITMAKER-MIDI",
                                                       audio ? ".wav" : ".mid",false);
        if (!writeExport(file,audio)) {
            file.deleteFile();
            status.setText("Generate a pattern or load a sample before exporting.",dontSendNotification);
            return;
        }
        auto* source=audio ? &dragAudio : &dragMidi;
        if (!DragAndDropContainer::performExternalDragDropOfFiles({file.getFullPathName()},false,source)) {
            file.deleteFile();
            status.setText("Drag unavailable in this host. Click the bar to save a file.",dontSendNotification);
        }
    }

    static bool isSynthPresetAttribute(const String& key) {
        return key=="synthOneShotFile" || key=="synthSound" || key=="synthVariation" || key=="synthLevel" || key=="synthEffects"
            || key=="synthDrive" || key=="synthTone" || key=="polyRandom"
            || key=="strumDirection" || key=="strumMs" || key.startsWith("prompt")
            || key.startsWith("customSynth") || key.startsWith("synthFx") || key.startsWith("forgeLayer")
            || key.startsWith("pitchMotion") || key=="chordScale" || key=="chordPlay" || key=="chordVoicing";
    }

    void chooseSynthPreset(bool reading) {
        const String extension=".hitmakersynth";
        chooser=std::make_unique<FileChooser>(reading ? "Load Synth Preset" : saveSynthPreset.getButtonText(),
            reading ? bgp::userContentFolder("Presets") : bgp::userContentFolder("Presets").getNonexistentChildFile("HITMAKER Preset",extension),
            "*"+extension);
        const Component::SafePointer<Editor> safe(this);
        chooser->launchAsync(FileBrowserComponent::canSelectFiles | (reading ? FileBrowserComponent::openMode
            : FileBrowserComponent::saveMode | FileBrowserComponent::warnAboutOverwriting),
            [safe,reading,extension](const FileChooser& browser) {
                auto file=browser.getResult();
                if (!safe || file==File{}) return;
                MemoryBlock data;
                safe->studio.getStateInformation(data);
                auto project=AudioProcessor::getXmlFromBinary(data.getData(),int(data.getSize()));
                if (!project) return;
                bool success=false;
                if (reading) {
                    const auto preset=file.getSize()<=65536 ? XmlDocument::parse(file) : nullptr;
                    if (preset && preset->hasTagName("HitmakerSynthPreset") && preset->hasAttribute("synthSound")) {
                        project->removeAttribute("synthOneShotFile");
                        for (int layer=0;layer<6;++layer) {
                            project->removeAttribute("forgeLayer"+String(layer));
                            project->removeAttribute("forgeLayerFile"+String(layer));
                        }
                        project->setAttribute("synthLevel",1000);
                        const bgp::SynthRackSettings defaultRack;
                        for (int i=0;i<bgp::SynthRackSettings::size;++i) {
                            project->setAttribute("synthFxWet"+String(i),defaultRack.wet[i]);
                            project->setAttribute("synthFxAmount"+String(i),defaultRack.amount[i]);
                            project->setAttribute("synthFxOrder"+String(i),defaultRack.order[i]);
                        }
                        project->setAttribute("customSynthResonator",false);
                        project->setAttribute("customSynthResonatorLocks",0);
                        for (int i=0;i<bgp::Resonator::size;++i)
                            project->setAttribute("customSynthResonator"+String(i),bgp::Resonator::defaults[size_t(i)]);
                        for (int i=0;i<preset->getNumAttributes();++i) {
                            const auto key=preset->getAttributeName(i);
                            if (isSynthPresetAttribute(key)) project->setAttribute(key,preset->getAttributeValue(i));
                        }
                        AudioProcessor::copyXmlToBinary(*project,data);
                        success=safe->studio.restore(data.getData(),int(data.getSize()));
                        if (success) {
                            safe->studio.matchSynthPresetLevel();
                            safe->studio.publish(false);
                            safe->history.clear();
                            safe->future.clear();
                            safe->syncSettings();
                        }
                    }
                } else {
                    XmlElement preset("HitmakerSynthPreset");
                    for (int i=0;i<project->getNumAttributes();++i) {
                        const auto key=project->getAttributeName(i);
                        if (isSynthPresetAttribute(key)) preset.setAttribute(key,project->getAttributeValue(i));
                    }
                    if (!file.hasFileExtension(extension)) file=file.withFileExtension(extension);
                    success=file.replaceWithText(preset.toString());
                }
                safe->status.setText(success ? (reading ? "Synth preset loaded" : "Synth preset saved")
                                             : "Synth preset operation failed",dontSendNotification);
            });
    }

    void selectFile(TextButton* button) {
        if (button==&load && isSynthWorkspace()) {
            chooseSynthPreset(true);
            return;
        }
        const bool reading = button == &load;
        const String suffix = button == &midi ? ".mid" : button == &wave ? ".wav" : ".bgp";
        chooser = std::make_unique<FileChooser>(button->getButtonText(), button==&midi ? bgp::userContentFolder("MIDIs") : File{}, "*" + suffix);
        chooser->launchAsync((reading ? FileBrowserComponent::openMode :
            FileBrowserComponent::saveMode | FileBrowserComponent::warnAboutOverwriting)
            | FileBrowserComponent::canSelectFiles,
            [safe=Component::SafePointer<Editor>(this),suffix,reading](const FileChooser& selected) {
                auto file=selected.getResult();
                if (!safe || safe->closingEditor || file==File{}) return;
                if (!reading && !file.hasFileExtension(suffix)) file = file.withFileExtension(suffix);
                bool success = false;
                if (suffix==".mid" || suffix==".wav") {
                    success=safe->writeExport(file,suffix==".wav");
                } else if (reading) {
                    MemoryBlock data;
                    if (file.getSize()<=1048576 && file.loadFileAsData(data)
                        && safe->studio.restore(data.getData(),int(data.getSize()))) {
                        safe->history.clear();
                        safe->future.clear();
                        safe->syncSettings();
                        safe->scanLibrary();
                        success=true;
                    }
                } else {
                    MemoryBlock data;
                    safe->studio.getStateInformation(data);
                    success=file.replaceWithData(data.getData(),data.getSize());
                }
                safe->status.setText(success ? "Done" : "File operation failed",dontSendNotification);
            });
    }
    Studio& studio;
    PresetWaveform presetWaveform{studio};
    Roll roll;
    DrumGrid drumGrid;
    bgp::SampleChopsView chops;
    bgp::GranularView granularView{studio.library};
    bgp::SynthDesigner synthDesigner;
    TextButton synthDesignPage{"Designer"},synthPromptPage{"Sound Prompt"};
    TextEditor soundDescription;
    inline static constexpr int dspCategoryBase=100;
    TextButton promptVariationButton{"Regenerate Variation"};
    Label promptResult;
    TextButton aiSound{"Generate with AI"};

    void setGranularPresetSource() {
        const auto name=selectedFactory>=builtInPresets
            ? factoryPatches[size_t(selectedFactory-builtInPresets)].name
            : studio.settings.promptPatch.active() ? String("Sound Prompt")
            : studio.settings.synthPatch.enabled ? String("Current synth patch")
            : String(bgp::synthPresetNames[size_t(studio.settings.synthSound)]);
        granularView.loadPresetSource(studio.renderGranularPreset(),"Preset: "+name);
    }

    bool showsForgeLayers() const {
        return studio.workspace==17 && activeTab==17 && !showsStarterPage() && forgeLayerPage.getToggleState();
    }

    void showForgeLayers() {
        auto bank=studio.forgeLayerSnapshot();
        if (forgeLayersShown && bank==shownForgeLayers) return;
        forgeLayersShown=true;
        shownForgeLayers=std::move(bank);
        if (shownForgeLayers) forgeLayers.sync(*shownForgeLayers);
        else forgeLayers.sync(bgp::ForgeLayers{});
    }

    void publishForgeLayer(int index,const bgp::ForgeLayer& layer) {
        const auto previous=studio.forgeLayerSnapshot();
        auto bank=previous ? std::make_shared<bgp::ForgeLayers>(*previous) : std::make_shared<bgp::ForgeLayers>();
        bank->layers[size_t(index)]=layer;
        shownForgeLayers=bank;
        studio.publishForgeLayers(std::move(bank));
    }

    void chooseForgeLayerFile(int index,bool saveTable) {
        const auto file=saveTable ? File::getSpecialLocation(File::userDocumentsDirectory).getChildFile("Forge Wavetable.wav") : File{};
        chooser=std::make_unique<FileChooser>(saveTable ? "Export wavetable" : "Load layer source",file,
            saveTable ? "*.wav" : "*.wav;*.aif;*.aiff;*.flac;*.ogg;*.mp3");
        const Component::SafePointer<Editor> safe(this);
        chooser->launchAsync(FileBrowserComponent::canSelectFiles | (saveTable ? FileBrowserComponent::saveMode |
            FileBrowserComponent::warnAboutOverwriting : FileBrowserComponent::openMode),
            [safe,index,saveTable](const FileChooser& browser) {
                if (!safe || safe->closingEditor || browser.getResult()==File{}) return;
                const auto target=browser.getResult();
                if (saveTable) safe->exportForgeTable(index,target.withFileExtension(".wav"));
                else safe->loadForgeLayerFile(index,target);
            });
    }

    void loadForgeLayerFile(int index,const File& file) {
        auto layer=forgeLayers.current(index);
        const bool table=layer.source==bgp::ForgeLayer::wavetable;
        String error;
        if (!bgp::loadForgeSource(layer,file,studio.library,error)) {
            status.setText(error.isNotEmpty() ? error : "Could not read layer audio",dontSendNotification);
            return;
        }
        if (table) {
            if (!layer.importFrames(layer.sample->mono)) {
                status.setText("Use a WAV with at least 32 samples per frame.",dontSendNotification);
                return;
            }
            layer.sample.reset();
            layer.file=File{};
        }
        checkpoint();
        layer.enabled=true;
        publishForgeLayer(index,layer);
        forgeLayers.sync(*shownForgeLayers);
        status.setText(table ? "Imported four harmonic frames" : file.getFileName(),dontSendNotification);
    }

    void exportForgeTable(int index,const File& file) {
        const auto& layer=forgeLayers.current(index);
        TemporaryFile temporary(file);
        std::unique_ptr<OutputStream> stream=temporary.getFile().createOutputStream();
        WavAudioFormat wav;
        auto writer=stream ? wav.createWriterFor(stream,AudioFormatWriterOptions{}
            .withSampleRate(44100).withNumChannels(1).withBitsPerSample(24)) : nullptr;
        if (!writer) { status.setText("Could not create wavetable WAV",dontSendNotification); return; }
        constexpr int frameSize=bgp::ForgeLayer::tableSize;
        AudioBuffer<float> audio(1,bgp::ForgeLayer::frameCount*frameSize);
        for (int frame=0;frame<bgp::ForgeLayer::frameCount;++frame)
            for (int sample=0;sample<frameSize;++sample)
                audio.setSample(0,frame*frameSize+sample,float(layer.cycle(double(sample)/frameSize,frame,bgp::ForgeLayer::partials)));
        const bool written=writer->writeFromAudioSampleBuffer(audio,0,audio.getNumSamples());
        writer.reset();
        status.setText(written && temporary.overwriteTargetFileWithTemporary() ? "Wavetable WAV saved"
                                                                              : "Could not save wavetable WAV",dontSendNotification);
    }

    void showSmartPresets() {
        if (studio.workspace!=17) return;
        const bool designer=activeTab==17;
        const bool expanded=designer && smartPresets.getToggleState();
        smartPresets.setVisible(designer);
        smartSource.setVisible(expanded);
        smartCategory.setVisible(expanded);
        for (auto& dial:smartDials) dial.setVisible(expanded);
        for (auto& label:smartLabels) label.setVisible(expanded);
        synthDesigner.showSourceControls(!expanded);
        if (designer) presetWaveform.setVisible(!expanded);
        if (designer) generate.setTooltip(expanded ? "Generate and level-check a sound using these character controls."
                                                   : "Create an editable synth patch for the selected genre and sound type.");
    }

    int chooseSmartRecording(bgp::SmartPreset::Category category,uint32_t seed) const {
        constexpr std::array<int,bgp::SmartPreset::count> groups{5,9,9,1,8,10,2,3};
        std::vector<int> matches;
        for (size_t index=0;index<studio.recordedSources.size();++index) {
            if (!studio.recordedSources[index]) continue;
            const String name(bgp::synthPresetNames[index]);
            const auto group=bgp::synthPresetCategory(int(index));
            const bool match=category==bgp::SmartPreset::bells ? name.containsIgnoreCase("bell")
                : category==bgp::SmartPreset::plucks ? name.containsIgnoreCase("pluck")
                : group==groups[category] || (category==bgp::SmartPreset::keys && group==0);
            if (match) matches.push_back(int(index));
        }
        if (matches.size()>1)
            matches.erase(std::remove(matches.begin(),matches.end(),studio.settings.synthSound),matches.end());
        return matches.empty() ? -1 : matches[seed%matches.size()];
    }

    void generateSmartSound() {
        using Smart=bgp::SmartPreset;
        Smart character;
        for (size_t i=0;i<smartDials.size();++i) character.values[i]=int(smartDials[i].getValue());
        const auto category=Smart::Category(jlimit(0,int(Smart::count)-1,smartCategory.getSelectedId()-1));
        const int source=smartSource.getSelectedId();
        const uint32_t seed=uint32_t(Random::getSystemRandom().nextInt());
        auto candidate=studio.settings;
        candidate.promptPatch={};
        candidate.synthVariation=0;
        candidate.synthLevel=1000;
        candidate.effects=false;
        character.shapeRack(candidate.synthRack);
        preserveForgeEffectSelection(studio.settings.synthRack,candidate.synthRack);
        for (uint32_t attempt=0;attempt<3;++attempt) {
            const auto take=seed+attempt*131u;
            if (source==2) {
                const int preset=chooseSmartRecording(category,take);
                if (preset<0) {
                    status.setText("No installed recordings for this category",dontSendNotification);
                    return;
                }
                candidate.synthSound=preset;
                candidate.synthPatch={};
            } else if (source==3) {
                candidate.synthPatch=character.buildResonator(category,take,studio.settings.synthPatch);
            } else {
                candidate.synthPatch=character.buildSynth(category,synthDesignGenre.getSelectedId()-1,
                                                          take,studio.settings.synthPatch);
            }
            varyForgeRack(candidate.synthRack,take,25+character.values[Smart::texture]/2);
            const int pitch=category==Smart::bass ? 48 : 60;
            const auto checked=studio.checkPresetLevel(candidate,pitch,false);
            if (checked.gain==0) continue;
            checkpoint();
            candidate.synthLevel=checked.gain;
            studio.clearSynthOneShot();
            studio.settings=candidate;
            studio.publishForgeLayers(nullptr);
            selectedFactory=-1;
            synthDesigner.sync(candidate.synthPatch);
            syncSynthRack(candidate.synthRack);
            if (source==2) synthPatch.setSelectedId(candidate.synthSound+1,dontSendNotification);
            refreshBrowserSelection();
            studio.publish(false);
            if (!studio.playing.load() && !studio.hostSync.load()) {
                studio.audition.store(bgp::roleBit(bgp::synth));
                studio.synthPreviewPitch.store(pitch);
                studio.previewSynth.store(true);
            }
            status.setText(smartCategory.getText()+" / "+smartSource.getText()+" • Level checked",dontSendNotification);
            presetWaveform.repaint();
            generate.hit();
            return;
        }
        status.setText("Preview level too low. Try another sound source.",dontSendNotification);
    }

    void updateCategoryGenerateLabel() {
        const int category=synthDesignType.getSelectedId()-dspCategoryBase;
        synthRegen.setButtonText(isPositiveAndBelow(category,int(bgp::CategorySynth::count))
            ? "Generate "+String(bgp::CategorySynth::names[size_t(category)])+" Sound" : "Regenerate Sound");
    }

    void applyCategorySound(bgp::CategorySynth::Kind type,uint32_t seed,unsigned modifiers=0,unsigned variation=0) {
        using C=bgp::CategorySynth;
        using Rack=bgp::SynthRackSettings;
        checkpoint();
        studio.clearSynthOneShot();
        studio.publishForgeLayers(nullptr);
        selectedFactory=-1;
        auto& settings=studio.settings;
        settings.promptPatch={};
        settings.synthVariation=0;
        settings.polyRandom=0;
        settings.synthPatch=bgp::SynthPatch::categorySound(type,seed,modifiers,variation);
        const auto& category=settings.synthPatch.category;
        settings.effects=false;
        settings.synthVoiceMode=category.mono() ? (type==C::bass ? 1 : 2) : 0;
        if (type==C::lead) {
            settings.pitchMotion.enabled=true;
            settings.pitchMotion.glideMs=modifiers ? 35 : 30;
            settings.pitchMotion.holdCents=0;
            settings.pitchMotion.range=0;
        } else settings.pitchMotion.enabled=false;
        auto rack=Rack{};
        const int space=int(category.space*15);
        const auto wet=[&](Rack::Effect effect,int level,int amount) {
            rack.wet[effect]=std::max(rack.wet[effect],level);
            rack.amount[effect]=amount;
        };
        switch (type) {
            case C::ep: wet(Rack::chorus,16+space,35+space); break;
            case C::bell: wet(Rack::reverb,25+space,54+space); break;
            case C::pluck: wet(Rack::reverb,12+space/2,32+space); break;
            case C::strings: wet(Rack::chorus,17+space,40); wet(Rack::reverb,34+space,73); break;
            case C::pad: wet(Rack::reverb,40+space,81); wet(Rack::delay,20+space,62); break;
            case C::lead: wet(Rack::delay,20+space,45); break;
            case C::fx: wet(Rack::reverb,29+space,72); break;
            case C::flute: wet(Rack::reverb,14+space,52); break;
            default: break;
        }
        if (modifiers&C::airy) { wet(Rack::eq,18,66); wet(Rack::reverb,28+space,70); }
        if (modifiers&C::lush) { wet(Rack::chorus,32+space,73); wet(Rack::reverb,42+space,81); wet(Rack::delay,25+space,68); }
        settings.synthRack=rack;
        settings.synthLevel=1000;
        studio.matchSynthPresetLevel();
        studio.publish();
        synthDesigner.sync(settings.synthPatch);
        syncSynthRack(settings.synthRack);
        for (size_t i=0;i<synthVoiceModes.size();++i)
            synthVoiceModes[i].setToggleState(i==size_t(settings.synthVoiceMode),dontSendNotification);
        portamento.setToggleState(settings.pitchMotion.enabled,dontSendNotification);
        if (studio.workspace==17) {
            synthDesignType.setSelectedId(dspCategoryBase+int(type),dontSendNotification);
            updateCategoryGenerateLabel();
        }
        refreshBrowserSelection();
        presetWaveform.repaint();
        if (!studio.playing.load() && !studio.hostSync.load()) {
            studio.audition.store(bgp::roleBit(bgp::synth));
            studio.synthPreviewPitch.store(type==C::bass ? 43 : 60);
            studio.previewSynth.store(true);
        }
        status.setText(String(C::names[size_t(type)])+" · Procedural DSP",dontSendNotification);
        generate.hit();
    }

    void generateSynthSound() {
        const int category=synthDesignType.getSelectedId()-dspCategoryBase;
        if (isPositiveAndBelow(category,int(bgp::CategorySynth::count))) {
            applyCategorySound(bgp::CategorySynth::Kind(category),uint32_t(Random::getSystemRandom().nextInt()));
            return;
        }
        if (smartPresets.getToggleState()) { generateSmartSound(); return; }
        checkpoint();
        studio.publishForgeLayers(nullptr);
        auto& settings=studio.settings;
        settings.synthLevel=1000;
        const auto seed=uint32_t(Random::getSystemRandom().nextInt());
        const auto type=bgp::SynthPatch::SoundType(synthDesignType.getSelectedId()-1);
        const auto previous=settings.synthPatch;
        settings.synthPatch=bgp::SynthPatch::generateSound(
            synthDesignGenre.getSelectedId()-1,type,seed,previous);
        const bool resonance=previous.enabled && previous.resonator.enabled;
        if (resonance) settings.synthPatch.resonator=previous.generateResonator(seed).resonator;
        studio.clearSynthOneShot();
        settings.promptPatch={};
        settings.synthVariation=0;
        varyForgeRack(settings.synthRack,seed);
        syncSynthRack(settings.synthRack);
        studio.matchSynthPresetLevel();
        synthDesigner.sync(settings.synthPatch);
        refreshBrowserSelection();
        studio.publish(false);
        if (!studio.playing.load() && !studio.hostSync.load()) {
            studio.audition.store(bgp::roleBit(bgp::synth));
            studio.synthPreviewPitch.store(60);
            studio.previewSynth.store(true);
        }
        if (resonance)
            status.setText(String(bgp::Resonator::materials[settings.synthPatch.resonator.values[bgp::Resonator::material]])
                           +" resonator generated",dontSendNotification);
        else if (selectedFactory>=builtInPresets)
            status.setText("New variation of "+browserPresetName(selectedFactory),dontSendNotification);
        else
            status.setText(synthDesignGenre.getText()+" / "+synthDesignType.getText()+" generated",dontSendNotification);
        presetWaveform.repaint();
        generate.hit();
    }

    void regenerateSynth() {
        if (studio.workspace==17) { generateSynthSound(); return; }
        checkpoint();
        varySynthSound();
        studio.matchSynthPresetLevel();
        studio.publish(false);
        if (!studio.playing.load() && !studio.hostSync.load()) {
            studio.audition.store(bgp::roleBit(bgp::synth));
            studio.previewSynth.store(true);
        }
        generate.hit();
    }

    void varyRecordedSynth(uint32_t seed) {
        using Rack=bgp::SynthRackSettings;
        auto& rack=studio.settings.synthRack;
        Random random{int64(seed)};
        const bool driven=rack.wet[Rack::distortion]>=27;
        const bool wide=rack.wet[Rack::chorus]>=40;
        // Cycle through distinct treatments without replacing the recorded instrument.
        rack.wet[Rack::distortion]=!driven && !wide ? 30+random.nextInt(12) : 0;
        rack.amount[Rack::distortion]=24+random.nextInt(18);
        rack.wet[Rack::chorus]=driven ? 44+random.nextInt(15) : 0;
        rack.amount[Rack::chorus]=45+random.nextInt(24);
        rack.wet[Rack::eq]=75+random.nextInt(15);
        rack.amount[Rack::eq]=driven ? 39+random.nextInt(10) : wide ? 12+random.nextInt(16)
                                                                  : 71+random.nextInt(16);
        rack.wet[Rack::reverb]=driven ? 40+random.nextInt(14) : wide ? 0 : 9+random.nextInt(11);
        rack.amount[Rack::reverb]=42+random.nextInt(20);
        studio.settings.synthVariation=0;
        syncSynthRack(rack);
    }

    static void varyForgeRack(bgp::SynthRackSettings& rack,uint32_t seed,int grainMix=-1) {
        using Rack=bgp::SynthRackSettings;
        Random random{int64(seed)};
        for (int fx=0;fx<Rack::granular;++fx) {
            if (!rack.wet[fx]) continue;
            int amount=16+random.nextInt(69);
            if (amount==rack.amount[fx]) ++amount;
            rack.amount[fx]=amount;
            const int mix=12+random.nextInt(fx==Rack::distortion ? 21 : 35);
            rack.wet[fx]=mix==rack.wet[fx] ? mix+1 : mix;
        }
        if (rack.wet[Rack::granular]) {
            if (grainMix<0) grainMix=rack.wet[Rack::granular]<35 ? 42+random.nextInt(19) : 22+random.nextInt(11);
            rack.varyGranular(seed,grainMix,true);
        }
        if (rack.atmosphere[3]>0) rack.varyAtmosphere(seed,23+random.nextInt(27));
    }

    void varySynthSound() {
        auto& s=studio.settings;
        if (studio.workspace==17) {
            generateSynthSound();
            return;
        }
        if (s.promptPatch.active()) {
            s.promptPatch.variation=(s.promptPatch.variation+1)%16;
            showPromptPatch();
        } else if (s.synthPatch.enabled) {
            s.synthPatch=s.synthPatch.contrastingVariation(uint32_t(Random::getSystemRandom().nextInt()));
            synthDesigner.sync(s.synthPatch);
        } else if (studio.synthOneShotSnapshot().second || studio.recordedSources[size_t(s.synthSound)]) {
            varyRecordedSynth(uint32_t(Random::getSystemRandom().nextInt()));
        } else {
            s.synthVariation=1+s.synthVariation%15;
            showSynthSound();
        }
    }

    void buildPromptSound() {
        const auto text=soundDescription.getText().trim();
        if (text.isEmpty()) {
            promptResult.setText("Describe a sound, then press Generate Sound.",dontSendNotification);
            return;
        }
        const auto parsed=bgp::CategoryPrompt::parse(text.toStdString());
        applyCategorySound(parsed.kind,parsed.seed,parsed.modifiers);
        showPromptPatch();
    }
    void varyPromptCategory() {
        const auto category=studio.settings.synthPatch.category;
        const auto text=soundDescription.getText().trim();
        if (!studio.settings.synthPatch.enabled || !category.active() ||
            (text.isNotEmpty() && bgp::CategoryPrompt::parse(text.toStdString()).seed!=category.seed)) {
            buildPromptSound();
            return;
        }
        applyCategorySound(category.kind,category.seed,category.modifiers,category.variation+1);
        showPromptPatch();
    }

    void showPromptPatch() {
        presetWaveform.repaint();
        const auto& category=studio.settings.synthPatch.category;
        if (studio.settings.synthPatch.enabled && category.active()) {
            using C=bgp::CategorySynth;
            String label=C::names[size_t(category.kind)];
            constexpr std::array<const char*,8> adjectives{"Airy","Warm","Lo-fi","Dark","Bright","Gritty","Plucky","Lush"};
            for (size_t i=0;i<adjectives.size();++i)
                if (category.modifiers & (1u<<i)) label+=" · "+String(adjectives[i]);
            promptResult.setText(label+" · Variation "+String(int(category.variation)+1),dontSendNotification);
            return;
        }
        const auto& patch=studio.settings.promptPatch;
        if (!patch.active()) {
            promptResult.setText("Describe a sound, then press Generate Sound.",dontSendNotification);
            return;
        }
        String label=bgp::synthPresetNames[size_t(patch.first)];
        if (patch.second>=0) label+=" + "+String(bgp::synthPresetNames[size_t(patch.second)]);
        promptResult.setText(label+"  |  Variation "+String(patch.variation+1)+"  |  Play the keyboard",dontSendNotification);
    }
    ComboBox starterLength,starterTranspose;
    TextButton synthRollToggle{"Piano Roll"},forgeLayerPage{"Sound Layers"};
    bgp::ForgeLayersView forgeLayers;
    std::shared_ptr<const bgp::ForgeLayers> shownForgeLayers;
    bool forgeLayersShown=false;
    ToggleButton synthFxToggle{"FX Rack"};
    class ForgeGrainPanel final : public Component {
    public:
        std::function<void(int,int)> onEdit;

        ForgeGrainPanel() {
            setName("Forge granular effect");
            const auto setup=[this](Slider& control,const String& name) {
                addAndMakeVisible(control);
                control.setName(name);
                control.setTooltip(name);
                control.setSliderStyle(Slider::LinearHorizontal);
                control.setRange(0,100,1);
                control.setTextBoxStyle(Slider::TextBoxRight,false,36,17);
                control.setTextValueSuffix("%");
                control.onValueChange=[this] {
                    repaint();
                    if (onEdit) onEdit(int(character.getValue()),int(mix.getValue()));
                };
            };
            setup(character,"Grain character");
            setup(mix,"Granular mix");
        }

        void sync(const bgp::SynthRackSettings& rack) {
            heading=rack.atmosphere[3]>0 ? "GRANULAR  /  ATM "+String(rack.atmosphere[3])+"%" : String("GRANULAR");
            character.setValue(rack.amount[bgp::SynthRackSettings::granular],dontSendNotification);
            mix.setValue(rack.wet[bgp::SynthRackSettings::granular],dontSendNotification);
            repaint();
        }

        void setAccent(Colour colour) {
            accent=colour;
            for (auto* slider : {&character,&mix})
                slider->setColour(Slider::trackColourId,colour);
        }

        void resized() override {
            const auto width=getWidth(), height=getHeight();
            character.setBounds(width*54/100,height*25/100,width*44/100,height*35/100);
            mix.setBounds(width*54/100,height*61/100,width*44/100,height*35/100);
        }

        void paint(Graphics& g) override {
            const auto area=getLocalBounds().toFloat();
            g.setColour(Colour(0xff121214));
            g.fillRoundedRectangle(area,6.f);
            g.setColour(accent.withAlpha(.65f));
            g.drawRoundedRectangle(area.reduced(.7f),6.f,1.f);
            g.setColour(Colour(0xffeee1cb));
            g.setFont(FontOptions(jlimit(9.f,14.f,area.getHeight()*.20f),Font::bold));
            g.drawText(heading,area.withHeight(area.getHeight()*.28f).reduced(7.f,0),
                       Justification::centredLeft);
            g.setFont(FontOptions(jlimit(8.f,12.f,area.getHeight()*.17f)));
            g.drawText("Character",area.withX(area.getWidth()*.37f)
                       .withWidth(area.getWidth()*.17f).withY(area.getHeight()*.25f)
                       .withHeight(area.getHeight()*.35f),Justification::centredLeft);
            g.drawText("Mix",area.withX(area.getWidth()*.37f)
                       .withWidth(area.getWidth()*.17f).withY(area.getHeight()*.61f)
                       .withHeight(area.getHeight()*.35f),Justification::centredLeft);
            const Rectangle<float> display{7.f,area.getHeight()*.32f,area.getWidth()*.34f-7.f,area.getHeight()*.58f};
            g.setColour(Colours::black);
            g.fillRoundedRectangle(display,3.f);
            const float centre=display.getCentreY();
            g.setColour(accent.withAlpha(mix.getValue()>0 ? .85f : .22f));
            g.drawHorizontalLine(roundToInt(centre),display.getX()+3.f,display.getRight()-3.f);
            if (mix.getValue()<=0) return;
            const double grain=character.getValue()/100.;
            for (int i=0;i<28;++i) {
                const auto x=display.getX()+4.f+(display.getWidth()-8.f)*float(i)/27.f;
                const float height=display.getHeight()*.42f*float(std::abs(std::sin(i*(.27+grain*.42))*std::cos(i*.16)));
                g.drawVerticalLine(roundToInt(x),centre-height,centre+height);
            }
        }

    private:
        Slider character,mix;
        String heading{"GRANULAR"};
        Colour accent{0xfff38742};
    };

    ForgeGrainPanel forgeGrain;
    TextButton forgeAllFx{"All FX"};
    std::array<TextButton,bgp::SynthRackSettings::size+1> forgeFx;
    bgp::SynthRackView synthRackView;
    MidiKeyboardState synthKeys;
    bgp::MidiFeedbackKeyboard synthKeyboard{synthKeys};
    TextButton synthOctaveDown{"Octave -"},synthOctaveUp{"Octave +"};
    Label synthKeyRange;
    int synthKeyboardLow=36;
    std::array<int,128> midiKeyFlash{};
    void sizeSynthKeyboardKeys() {
        const auto range=synthKeyboard.getRangeEnd()-synthKeyboard.getRangeStart()+1;
        int whites=0;
        for (int pitch=synthKeyboard.getRangeStart();pitch<synthKeyboard.getRangeStart()+range;++pitch)
            if (!MidiMessage::isMidiNoteBlack(pitch)) ++whites;
        if (whites>0 && synthKeyboard.getWidth()>0)
            synthKeyboard.setKeyWidth(std::max(1.f,float(synthKeyboard.getWidth()-1)/whites));
    }
    void setSynthKeyboardRange(int low) {
        synthKeyboardLow=jlimit(0,84,low);
        const int high=std::min(127,synthKeyboardLow+47);
        synthKeyboard.setAvailableRange(synthKeyboardLow,high);
        synthKeyboard.setLowestVisibleKey(synthKeyboardLow);
        synthKeyboard.setKeyPressBaseOctave(std::min(8,synthKeyboardLow/12+1));
        synthOctaveDown.setEnabled(synthKeyboardLow>0);
        synthOctaveUp.setEnabled(synthKeyboardLow<84);
        synthKeyRange.setText(MidiMessage::getMidiNoteName(synthKeyboardLow,true,true,4)+" – "+
            MidiMessage::getMidiNoteName(high,true,true,4),dontSendNotification);
        sizeSynthKeyboardKeys();
    }
    void updateMidiKeyDisplay() {
        bgp::MidiVisualKeys shown{};
        int newestAttack=-1;
        for (size_t i=0;i<shown.size();++i) {
            if (studio.midiKeyAttacks[i].exchange(false,std::memory_order_relaxed)) {
                midiKeyFlash[i]=3;
                newestAttack=int(i);
            }
            shown[i]=midiKeyFlash[i]>0 || studio.midiHeldChannels[i].load(std::memory_order_relaxed)!=0;
            if (midiKeyFlash[i]>0) --midiKeyFlash[i];
        }
        if (studio.workspace==17 && synthKeyboard.isVisible() && newestAttack>=0) {
            const auto first=synthKeyboard.getRangeStart(), last=synthKeyboard.getRangeEnd();
            if ((newestAttack<first || newestAttack>last) &&
                std::none_of(shown.begin()+first,shown.begin()+last+1,[](bool pressed) { return pressed; })) {
                const int lowest=newestAttack<first ? newestAttack/12*12 : (newestAttack-36)/12*12;
                setSynthKeyboardRange(lowest);
            }
        }
        synthKeyboard.showIncomingKeys(shown);
        roll.showIncomingKeys(shown,newestAttack);
        drumGrid.showIncomingKeys(shown);
        granularView.showIncomingKeys(shown);
    }

    void handleNoteOn(MidiKeyboardState*,int,int note,float velocity) override {
        studio.audition.store(bgp::roleBit(bgp::synth));
        studio.synthAuditionKeys[size_t(note)].store(jlimit(1,127,roundToInt(velocity*127)));
    }
    void handleNoteOff(MidiKeyboardState*,int,int note,float) override {
        studio.synthAuditionKeys[size_t(note)].store(0);
    }
    bgp::HitmakerGenerateButton generate;
    TextButton play{"Play"}, stop{"Stop"}, save{"Save"},
               load{"Load"}, wave{"EXPORT WAV"}, undo{"Undo"}, redo{"Redo"};
    TextButton midi{"EXPORT MIDI"};
    TextButton saveSynthPreset{"Save New Unique Preset"};
    bgp::ExportDragButton dragMidi{"DRAG MIDI"},dragAudio{"DRAG AUDIO"};
    ToggleButton loop{"Loop"}, hostSync{"Host Sync"};
    TextButton basslineTab{"BASSLINE"},eightOhEightTab{"808"};
    ComboBox key, scale, mode, genre, bassVoice,bassSlideMode,bassReferenceMode;
    bgp::Pattern bassReferenceChords;
    bgp::Sample bassReferenceAudio;
    int bassReferenceBars=0;
    Slider bassSlideTime;
    std::array<Slider,4> bassKnobs;
    static constexpr std::array<const char*,4> bassKnobLabels{"Tune","Decay","Drive","Level"};
    static constexpr std::array<int bgp::Settings::*,4> bassKnobFields{
        &bgp::Settings::bassTune,&bgp::Settings::bassDecay,&bgp::Settings::bassDrive,&bgp::Settings::bassLevel};
    Slider bars, tempo, master;
    std::unique_ptr<SliderParameterAttachment> masterAttachment;
    TextButton controllerProfiles{"Controller Profiles"},loopFlipTab{"LOOP FLIP"},beatHeadTab{"BEAT HEAD"};
    static bool isKompleteKeyboardPort(const String& name) {
        const auto label=name.toLowerCase();
        return (label.contains("komplete kontrol") || label.contains("kontrol s") ||
                label.contains("kontrol a") || label.contains("kontrol m"))
            && !label.contains("daw") && !label.contains("ext") && !label.contains("remote");
    }

    void showControllerProfiles() {
        PopupMenu menu,inputMenu;
        const int active=studio.controllerProfile.load();
        auto* manager=standaloneAudioDevices ? standaloneAudioDevices() : nullptr;
        const auto inputs=manager ? MidiInput::getAvailableDevices() : Array<MidiDeviceInfo>{};
        if (inputs.isEmpty()) inputMenu.addItem(199,"No MIDI inputs detected",false);
        for (int i=0;i<inputs.size();++i)
            inputMenu.addItem(200+i,inputs[i].name,true,manager->isMidiInputDeviceEnabled(inputs[i].identifier));
        menu.addSubMenu("MIDI Inputs",inputMenu);
        menu.addSeparator();
        menu.addSectionHeader("Built-in MIDI profiles");
        for (size_t i=0;i<bgp::controllerProfiles.size();++i)
            menu.addItem(int(i)+1,bgp::controllerProfiles[i].name,true,int(i)==active);
        const bool canLearn=bgp::controllerProfiles[size_t(active)].chromaticPads;
        menu.addSeparator();
        menu.addItem(100,"Learn first pad (press one key or pad)",canLearn);
        menu.addItem(101,"Reset first pad to profile default",canLearn);
        menu.showMenuAsync(PopupMenu::Options().withTargetComponent(&controllerProfiles),
            [safe=Component::SafePointer<Editor>(this),inputs](int choice) {
                if (!safe || choice==0) return;
                auto& processor=safe->studio;
                auto* devices=standaloneAudioDevices ? standaloneAudioDevices() : nullptr;
                const auto useInput=[&](const MidiDeviceInfo& input,bool enabled) {
                    devices->setMidiInputDeviceEnabled(input.identifier,enabled);
                    safe->midiActivity.setText(devices->isMidiInputDeviceEnabled(input.identifier) ?
                        input.name+" • Play a key" : input.name+" • Input off",dontSendNotification);
                };
                if (devices && isPositiveAndBelow(choice-200,inputs.size())) {
                    const auto& input=inputs[choice-200];
                    useInput(input,!devices->isMidiInputDeviceEnabled(input.identifier));
                    return;
                }
                processor.learnControllerFirstPad.store(choice==100);
                if (choice==100) {
                    safe->midiActivity.setText("MIDI IN  /  PRESS FIRST PAD",dontSendNotification);
                    return;
                }
                const int profile=choice==101 ? processor.controllerProfile.load() : choice-1;
                if (!isPositiveAndBelow(profile,int(bgp::controllerProfiles.size()))) return;
                processor.controllerProfile.store(profile);
                processor.controllerFirstPad.store(bgp::defaultFirstControllerPad(profile));
                if (devices && profile==bgp::kompleteKontrolProfile && choice!=101) {
                    Array<MidiDeviceInfo> keyboards;
                    for (const auto& input : MidiInput::getAvailableDevices())
                        if (isKompleteKeyboardPort(input.name)) keyboards.add(input);
                    if (keyboards.size()==1) {
                        useInput(keyboards[0],true);
                        return;
                    }
                }
                safe->midiActivity.setText(inputs.isEmpty() ? "No MIDI input detected." :
                                           "Profile selected. Check MIDI Inputs.",dontSendNotification);
            });
    }
    Label midiActivity;
    unsigned shownMidiRevision=0;
    bool showingDawTempo=false;
    void updateTempoDisplay() {
        const auto dawBpm=studio.hostTempo.load();
        const bool follows=dawBpm>0.0;
        if (showingDawTempo!=follows) {
            showingDawTempo=follows;
            tempo.setRange(follows ? 1.0 : 40.0,follows ? 1000.0 : 240.0,follows ? 0.01 : 1.0);
            tempo.setTextValueSuffix(follows ? " DAW BPM" : " BPM");
            tempo.setEnabled(!follows);
        }
        const double bpm=follows ? dawBpm : studio.settings.tempo;
        tempo.setValue(bpm,dontSendNotification);
        if (chops.isVisible()) chops.setTempo(bpm,follows);
    }
    unsigned shownLiveUpdate=0, shownChopRecall=0;
    void timerCallback() override {
        if (studio.workspace==19) {
            const auto recall=studio.chopRecall.load();
            if (shownChopRecall!=recall) {
                shownChopRecall=recall;
                auto [file,bank]=studio.currentChops();
                chops.restoreBank(bank,file);
            }
        }
        if (showsForgeLayers()) showForgeLayers();
        finishAiDrums();
        finishAiMidi();
        finishFactoryOperation();
        if (shownLiveUpdate!=studio.liveUpdate) {
            shownLiveUpdate=studio.liveUpdate;
            syncSettings();
            roll.repaint();
            status.setText(studio.currentLiveHarmony() ? "Following Chords" : "Chords disconnected",
                           dontSendNotification);
        }
        if (showsStarterPage() && studio.synthRiffBank.load()==0) synthDesignPage.onClick();
        updateMidiKeyDisplay();
        const auto drumHits=studio.drumPadHits.exchange(0,std::memory_order_relaxed);
        const auto chopHits=studio.chopPadHits.exchange(0,std::memory_order_relaxed);
        for (size_t pad=0;pad<pads.size();++pad)
            if ((drumHits & (1u<<pad)) && pads[pad].isVisible()) pads[pad].flash();
        if (chops.isVisible()) chops.flashPads(chopHits);
        updateTempoDisplay();
        if (!JUCEApplicationBase::isStandaloneApp()) return;
        const auto revision=studio.midiInputRevision.load(std::memory_order_acquire);
        if (shownMidiRevision==revision) return;
        shownMidiRevision=revision;
        const int event=studio.lastMidiInput.load(std::memory_order_relaxed);
        const int statusByte=event>>8;
        const int value=event&127;
        const String message=(statusByte&240)==176 ? "CC "+String(value)
            : MidiMessage::getMidiNoteName(value,true,true,4);
        midiActivity.setText("MIDI IN  /  "+message+"  /  CH "+String((statusByte&15)+1),dontSendNotification);
    }
    Label status;
    std::unique_ptr<FileChooser> chooser;
};

AudioProcessorEditor* Studio::createEditor() { return new Editor(*this); }
}
void setHitmakerStandaloneAudioDeviceLookup(juce::AudioDeviceManager* (*lookup)()) {
    standaloneAudioDevices=lookup;
}

juce::AudioProcessor* createHitmakerStudio(int workspace,const char* name) { return new Studio(workspace,name); }

void syncHitmakerMidiDisplayForTest(juce::AudioProcessorEditor& editor) {
    if (auto* hitmaker=dynamic_cast<Editor*>(&editor)) hitmaker->syncMidiDisplayForTest();
}

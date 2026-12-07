#include <jni.h>
#include <algorithm>
#include <array>
#include <fstream>
#include <memory>
#include <string>
#include <vector>
#include "Engine.h"
#include "SongStarterBank.h"

namespace {
enum Mode { drums, hats, midi, melody, chords, arp, bass, synth, starters, modeCount };
struct Take { bgp::Settings settings; bgp::Pattern notes; };

Take generateTake(int mode,int genre,int bpm,int key,int preset,int seed) {
    Take take;
    auto& settings=take.settings;
    settings.genre=std::clamp(genre,0,int(bgp::genreNames.size())-1);
    settings.tempo=std::clamp(bpm,40,240);
    settings.key=std::clamp(key,0,11);
    settings.scale=1;
    settings.seed=static_cast<uint32_t>(seed);
    settings.bars=4;
    const auto selected=Mode(std::clamp(mode,0,int(modeCount)-1));
    switch (selected) {
        case drums: settings.mask=bgp::roleBit(bgp::drums); break;
        case hats: settings.mask=bgp::roleBit(bgp::drums); break;
        case midi: settings.mask=bgp::midiRoles; break;
        case melody: settings.mask=bgp::roleBit(bgp::melody); break;
        case chords: case arp: settings.mask=bgp::roleBit(bgp::chords); break;
        case bass:
            settings.mask=bgp::roleBit(bgp::bass);
            settings.bass808=true;
            break;
        case synth: case starters:
            settings.mask=bgp::roleBit(bgp::synth);
            settings.synthSound=std::clamp(preset,0,int(bgp::synthPresetNames.size())-1);
            settings.synthVariation=int(settings.seed%16u);
            break;
        case modeCount: return take;
    }
    if (selected==hats) {
        take.notes=bgp::generateHatPhrase(settings,bgp::HatVoice::closed,bgp::HatRhythm::trapMix);
        return take;
    }
    if (selected==starters) {
        const auto& clip=bgp::songStarterClips[settings.seed%bgp::songStarterClips.size()];
        take.notes=clip.notes;
        for (auto& note:take.notes) note.role=bgp::synth;
        return take;
    }
    take.notes=bgp::generate(settings);
    if (selected==arp) {
        const auto notes=std::move(take.notes);
        settings.mask=bgp::roleBit(bgp::melody);
        for (int bar=0;bar<settings.bars;++bar) {
            std::vector<int> pitches;
            for (const auto& note:notes)
                if (note.step/bgp::stepsPerBar==bar) pitches.push_back(note.pitch);
            if (pitches.empty()) continue;
            std::sort(pitches.begin(),pitches.end());
            pitches.erase(std::unique(pitches.begin(),pitches.end()),pitches.end());
            for (int i=0;i<8;++i) {
                const auto index=(size_t(i)+settings.seed%pitches.size())%pitches.size();
                take.notes.push_back({bar*bgp::stepsPerBar+i*2,1,pitches[index],
                                      i%4==0 ? 98 : 78,bgp::melody});
            }
        }
    }
    return take;
}

bgp::Sample readWave(const std::filesystem::path& file) {
    const auto u16=[](const unsigned char* p) {
        return unsigned(p[0]) | (unsigned(p[1])<<8);
    };
    const auto u32=[&](const unsigned char* p) {
        return u16(p) | (u16(p+2)<<16);
    };
    std::ifstream stream(file,std::ios::binary|std::ios::ate);
    const auto length=stream.tellg();
    if (length<44 || length>8*1024*1024) return {};
    std::vector<unsigned char> bytes(static_cast<size_t>(length));
    stream.seekg(0);
    if (!stream.read(reinterpret_cast<char*>(bytes.data()),length)) return {};
    if (u32(bytes.data())!=0x46464952 || u32(bytes.data()+8)!=0x45564157) return {};
    unsigned format=0,channels=0,rate=0,bits=0;
    size_t offset=0,count=0;
    for (size_t cursor=12;cursor+8<=bytes.size();) {
        const auto *chunk=bytes.data()+cursor;
        const size_t size=u32(chunk+4), start=cursor+8;
        if (size>bytes.size()-start) return {};
        if (u32(chunk)==0x20746d66 && size>=16) {
            format=u16(chunk+8);
            channels=u16(chunk+10);
            rate=u32(chunk+12);
            bits=u16(chunk+22);
            if (format==65534 && size>=40) format=u16(chunk+32);
        } else if (u32(chunk)==0x61746164) {
            offset=start;
            count=size;
        }
        cursor=start+size+(size&1u);
    }
    if (format!=1 || (bits!=16 && bits!=24 && bits!=32) || channels<1 || channels>2
        || rate<8000 || rate>192000 || count==0) return {};
    const unsigned stride=bits/8;
    bgp::Sample sample;
    sample.rate=rate;
    sample.mono.resize(count/(stride*channels));
    for (size_t frame=0;frame<sample.mono.size();++frame) {
        int sum=0;
        for (unsigned channel=0;channel<channels;++channel) {
            const auto pos=offset+(frame*channels+channel)*stride+stride-2;
            sum+=static_cast<int16_t>(u16(bytes.data()+pos));
        }
        sample.mono[frame]=float(sum)/(32768.f*channels);
    }
    return sample;
}

std::unique_ptr<bgp::Kit> locateKit(JNIEnv* env,jstring directory) {
    if (!directory) return {};
    const auto* text=env->GetStringUTFChars(directory,nullptr);
    if (!text) return {};
    const auto folder=std::filesystem::u8path(text);
    env->ReleaseStringUTFChars(directory,text);
    if (folder.empty()) return {};
    std::error_code error;
    auto kit=std::make_unique<bgp::Kit>();
    auto iter=std::filesystem::directory_iterator(folder,error);
    const auto end=std::filesystem::directory_iterator();
    for (;!error && iter!=end;iter.increment(error)) {
        const auto& path=iter->path();
        const auto file=path.filename().string();
        if (file.size()<7 || file[2]!=' ' || path.extension()!=".wav"
            || file[0]<'0' || file[0]>'9' || file[1]<'0' || file[1]>'9') continue;
        const int pad=(file[0]-'0')*10+file[1]-'0'-1;
        if (pad>=0 && pad<int(kit->pads.size())) kit->pads[size_t(pad)]=readWave(path);
    }
    return kit;
}

template<std::size_t N>
jobjectArray names(JNIEnv* env,const std::array<const char*,N>& list) {
    auto type=env->FindClass("java/lang/String");
    auto result=env->NewObjectArray(jsize(list.size()),type,nullptr);
    for (size_t i=0;i<list.size();++i) {
        auto name=env->NewStringUTF(list[i]);
        env->SetObjectArrayElement(result,jsize(i),name);
        env->DeleteLocalRef(name);
    }
    return result;
}
}

extern "C" JNIEXPORT jobjectArray JNICALL
Java_com_bgp_hitmaker_gcloud_NativeEngine_genres(JNIEnv* env,jclass) {
    return names(env,bgp::genreNames);
}
extern "C" JNIEXPORT jobjectArray JNICALL
Java_com_bgp_hitmaker_gcloud_NativeEngine_presets(JNIEnv* env,jclass) {
    return names(env,bgp::synthPresetNames);
}
extern "C" JNIEXPORT jint JNICALL
Java_com_bgp_hitmaker_gcloud_NativeEngine_defaultTempo(JNIEnv*,jclass,jint genre) {
    return bgp::genreTempo(genre);
}
extern "C" JNIEXPORT jintArray JNICALL
Java_com_bgp_hitmaker_gcloud_NativeEngine_events(JNIEnv* env,jclass,jint mode,jint genre,jint bpm,jint key,jint preset,jint seed) {
    const auto take=generateTake(mode,genre,bpm,key,preset,seed);
    std::vector<jint> events;
    events.reserve(take.notes.size()*5);
    for (const auto& note:take.notes)
        events.insert(events.end(),{note.startTick(),note.durationTicks(),note.pitch,note.velocity,note.role});
    auto array=env->NewIntArray(jsize(events.size()));
    if (array && !events.empty()) env->SetIntArrayRegion(array,0,jsize(events.size()),events.data());
    return array;
}
extern "C" JNIEXPORT jboolean JNICALL
Java_com_bgp_hitmaker_gcloud_NativeEngine_write(JNIEnv* env,jclass,jstring path,jboolean audio,
                                                jint mode,jint genre,jint bpm,jint key,jint preset,jint seed,
                                                jstring kitFolder) {
    if (!path) return JNI_FALSE;
    const auto* characters=env->GetStringUTFChars(path,nullptr);
    if (!characters) return JNI_FALSE;
    const auto target=std::filesystem::u8path(characters);
    env->ReleaseStringUTFChars(path,characters);
    const auto take=generateTake(mode,genre,bpm,key,preset,seed);
    if (take.notes.empty()) return JNI_FALSE;
    if (!audio) return bgp::exportMidi(target,take.settings,take.notes);
    const auto kit=(mode==drums || mode==hats) ? locateKit(env,kitFolder) : nullptr;
    const auto* hat=mode==hats && kit && !kit->pads[3].mono.empty() ? &kit->pads[3] : nullptr;
    return bgp::exportWave(target,take.settings,take.notes,kit.get(),
                           (mode==synth || mode==starters) ? 1.35f : 1.f,hat);
}

#pragma once
#include "Sampler.h"
#include <algorithm>
#include <cmath>
#include <vector>
#include <memory>

namespace bgp {
enum class ChopMode { even, transients, beats, eighths, sixteenths, triplets, bars, halfNotes, thirtySeconds, quarterTriplets, manual, twoBar, fourBar, oneShots, tails, lazy };

struct ChopBank {
    Sample source;
    using StereoSource=std::array<std::vector<float>,2>;
    std::shared_ptr<const StereoSource> stereoSource;
    std::array<size_t, 33> edges{};
    std::array<bool, 32> reverse{};
    struct Pad {
        float pitch=0, cutoff=20000, gain=1, pan=0;
    };
    std::array<Pad,32> pads{};
    bool polyphonic=false;
    float sensitivity=.5f;
    int count = 0;

    size_t snap(size_t frame, size_t low, size_t high) const noexcept {
        frame=std::clamp(frame,low,high);
        const auto radius=size_t(std::max(1.,source.rate*.003));
        const auto crosses=[&](size_t i) {
            if (i==0 || i>=source.mono.size()) return true;
            const auto a=source.mono[i-1], b=source.mono[i];
            return b==0 || (a<0 && b>0) || (a>0 && b<0);
        };
        for (size_t distance=0;distance<=radius;++distance) {
            if (distance<=frame-low && crosses(frame-distance)) return frame-distance;
            if (distance<=high-frame && crosses(frame+distance)) return frame+distance;
        }
        return frame;
    }

    void snapEdges() {
        for (int i=1;i<count;++i)
            edges[i]=snap(edges[i],edges[i-1]+1,edges[i+1]-1);
    }
    ChopMode mode=ChopMode::even;
    int requestedCount=16;
    double gridBpm=120.;
    std::array<size_t,32> takeStart{}, takeEnd{};
    int sourceBpm=0, pitchSemitones=0;
    int windowSeconds=10;
    double sourceOffset=0;
    unsigned stemMask=15, stemsAvailable=0;

    size_t start(int pad) const { return takeEnd[size_t(pad)] ? takeStart[size_t(pad)] : edges[size_t(pad)]; }
    size_t end(int pad) const { return takeEnd[size_t(pad)] ? takeEnd[size_t(pad)] : edges[size_t(pad+1)]; }
    size_t length(int pad) const { return end(pad)-start(pad); }
    double pitchRatio() const { return std::exp2(pitchSemitones/12.); }
    double speed(double bpm) const { return (sourceBpm>0 ? std::clamp(bpm/sourceBpm,.25,4.) : 1.)*pitchRatio(); }
    bool setTake(int pad,size_t first,size_t last) {
        if (pad<0 || pad>=count || first>=last || last>source.mono.size()) return false;
        takeStart[size_t(pad)]=first;
        takeEnd[size_t(pad)]=last;
        return true;
    }
    bool reroll(int pad,double fraction) {
        if (pad<0 || pad>=count || !std::isfinite(fraction)) return false;
        const auto size=length(pad), range=source.mono.size()-size;
        if (!range || !size) return false;
        auto first=size_t(std::clamp(fraction,0.,1.)*range);
        if (first==start(pad)) first=(first+std::max<size_t>(1,range/2))%(range+1);
        return setTake(pad,first,first+size);
    }

    int padAt(size_t frame) const noexcept {
        if (!count || frame<edges[0] || frame>=edges[size_t(count)]) return -1;
        const int pad=int(std::upper_bound(edges.begin(),edges.begin()+count+1,frame)-edges.begin())-1;
        if ((mode==ChopMode::oneShots || mode==ChopMode::tails) && (frame<start(pad) || frame>=end(pad)))
            return -1;
        return pad;
    }

    bool splitAt(size_t frame) {
        const int pad=padAt(frame);
        if (pad<0 || count==32 || frame==edges[size_t(pad)]) return false;
        const auto index=size_t(pad);
        const bool preserveTake=(mode==ChopMode::oneShots || mode==ChopMode::tails) && takeEnd[index]>0;
        const auto first=start(pad), last=end(pad);
        frame=snap(frame,edges[index]+1,edges[index+1]-1);
        if (preserveTake && (frame<=first || frame>=last)) return false;
        for (int i=count;i>pad;--i) {
            edges[size_t(i+1)]=edges[size_t(i)];
            reverse[size_t(i)]=reverse[size_t(i-1)];
            pads[i]=pads[i-1];
            takeStart[size_t(i)]=takeStart[size_t(i-1)];
            takeEnd[size_t(i)]=takeEnd[size_t(i-1)];
        }
        edges[index+1]=frame;
        takeEnd[index]=takeEnd[index+1]=0;
        ++count;
        if (preserveTake) {
            setTake(pad,first,frame);
            setTake(pad+1,frame,last);
        }
        mode=ChopMode::manual;
        return true;
    }

    bool removeMarker(int marker) {
        if (marker<=0 || marker>=count) return false;
        takeEnd[size_t(marker-1)]=0;
        for (int i=marker;i<count;++i) edges[size_t(i)]=edges[size_t(i+1)];
        for (int i=marker;i+1<count;++i) {
            reverse[size_t(i)]=reverse[size_t(i+1)];
            pads[i]=pads[i+1];
            takeStart[size_t(i)]=takeStart[size_t(i+1)];
            takeEnd[size_t(i)]=takeEnd[size_t(i+1)];
        }
        --count;
        mode=ChopMode::manual;
        return true;
    }

    void slice(ChopMode method, int requested, double bpm) {
        const auto frames = source.mono.size();
        mode=method;
        requestedCount=std::clamp(requested,1,32);
        gridBpm=std::isfinite(bpm) ? std::clamp(bpm,1.,1000.) : 120.;
        count=int(std::min<size_t>(frames,method==ChopMode::manual ? 1 : method==ChopMode::lazy ? 16 : requestedCount));
        reverse.fill(false);
        pads.fill({});
        takeStart.fill(0);
        takeEnd.fill(0);
        edges.fill(0);
        if (!count) return;
        edges[size_t(count)]=frames;
        if ((method>=ChopMode::beats && method<ChopMode::manual) ||
            method==ChopMode::twoBar || method==ChopMode::fourBar) {
            constexpr double divisions[]{1,2,4,3,.25,.5,8,1.5};
            const auto division=method==ChopMode::twoBar ? .125 : method==ChopMode::fourBar ? .0625
                : divisions[size_t(int(method)-int(ChopMode::beats))];
            const auto step=std::max(1.,source.rate*60./gridBpm/division*pitchRatio());
            const auto wanted=count;
            count=0;
            for (int i=1;i<=wanted;++i) {
                const auto edge=size_t(std::llround(step*i));
                edges[size_t(++count)]=std::min(frames,edge);
                if (edge>=frames) break;
            }
            snapEdges();
            return;
        }
        for (int i=1;i<count;++i) edges[size_t(i)]=frames*size_t(i)/size_t(count);
        if (method==ChopMode::oneShots || method==ChopMode::tails) {
            isolateRegions(method==ChopMode::tails);
            return;
        }
        if (method==ChopMode::lazy && frames>=32) {
            constexpr double weights[]{.0,.21,-.12,.29,-.22,.16,-.09,.25};
            for (int i=1;i<count;++i)
                edges[i]=size_t((i+weights[i%8])*frames/count);
        }
        if (method!=ChopMode::transients || count<2) { snapEdges(); return; }

        // Pick actual attacks across the whole source, even when they fall far from an even split.
        struct Attack { size_t frame; double rise; };
        std::vector<Attack> attacks;
        const auto hop=size_t(std::max(1.,source.rate*.001));
        double previous=0;
        for (size_t first=0;first<frames;first+=hop) {
            const auto last=std::min(frames,first+hop);
            double envelope=0;
            for (size_t i=first;i<last;++i) envelope+=double(source.mono[i])*source.mono[i];
            envelope=std::sqrt(envelope/double(last-first));
            const auto rise=envelope-previous;
            if (first>0 && rise>(.012-.011*sensitivity) && rise>previous*(.40-.35*sensitivity)) {
                auto attack=first;
                const float onsetThreshold=float(std::max(.002,previous+.002));
                while (attack+1<last && std::abs(source.mono[attack])<onsetThreshold) ++attack;
                attacks.push_back({attack,rise});
            }
            previous=envelope;
        }
        std::stable_sort(attacks.begin(),attacks.end(),[](const auto& a,const auto& b){ return a.rise>b.rise; });
        std::vector<size_t> markers{0,frames};
        const auto spacing=std::max<size_t>(1,std::min(size_t(source.rate*.025),frames/size_t(count*3)));
        const auto fits=[&](size_t frame) {
            return std::all_of(markers.begin(),markers.end(),[&](size_t other) {
                return std::max(frame,other)-std::min(frame,other)>=spacing;
            });
        };
        for (const auto& attack:attacks) {
            if (markers.size()==size_t(count+1)) break;
            if (fits(attack.frame)) markers.push_back(attack.frame);
        }
        std::sort(markers.begin(),markers.end());
        count=int(markers.size())-1;
        std::copy(markers.begin(),markers.end(),edges.begin());
        snapEdges();
    }

    void isolateRegions(bool tails) {
        const auto frames=source.mono.size();
        if (!frames) return;
        const auto hop=size_t(std::max(1.,source.rate*.005));
        std::vector<float> envelope;
        for (size_t first=0;first<frames;first+=hop) {
            const auto end=std::min(frames,first+hop);
            double power=0;
            for (auto i=first;i<end;++i) power+=source.mono[i]*source.mono[i];
            envelope.push_back(float(std::sqrt(power/double(end-first))));
        }
        struct Region { size_t first,last; };
        std::vector<Region> regions;
        const auto gate=std::max(.0015f,*std::max_element(envelope.begin(),envelope.end())*.055f);
        for (size_t i=0;i<envelope.size();) {
            if (envelope[i]<gate) { ++i; continue; }
            const size_t first=i;
            auto peak=i;
            size_t last=i;
            while (i<envelope.size() && i-last<5) {
                if (envelope[i]>=gate) last=i;
                if (envelope[i]>envelope[peak]) peak=i;
                ++i;
            }
            if (last-first<2) continue;
            if (tails) {
                auto tail=peak+1;
                while (tail<=last && envelope[tail]>envelope[peak]*.35f) ++tail;
                if (tail+2>last) continue;
                regions.push_back({tail*hop,std::min(frames,(last+2)*hop)});
            } else {
                regions.push_back({first*hop,std::min(frames,(last+2)*hop)});
            }
        }
        if (regions.empty()) {
            count=0;
            edges.fill(0);
            return;
        }
        count=std::min(count,int(regions.size()));
        edges[0]=regions[0].first;
        for (int i=0;i<count;++i) {
            const auto& region=regions[size_t(i)];
            edges[size_t(i+1)]=i+1<count ? regions[size_t(i+1)].first : region.last;
            setTake(i,region.first,std::min(edges[size_t(i+1)],region.last));
        }
    }

    float at(int pad, double age, double playbackRate=1, bool flip=false,int channel=-1) const noexcept {
        if (pad<0 || pad>=count || !std::isfinite(age) || age<0) return 0;
        const auto index = size_t(pad);
        const auto firstFrame=start(pad), endFrame=end(pad);
        const auto length=endFrame-firstFrame;
        const auto offset = age * source.rate;
        if (offset >= double(length)) return 0;
        const auto position = (reverse[index] != flip) ? double(endFrame - 1) - offset
                                             : double(firstFrame) + offset;
        const auto sliceTime=double(length-1)/source.rate;
        const auto fadeInTime=std::min(.005*playbackRate,std::max(1./source.rate,sliceTime/3));
        const auto fadeOutTime=std::min(.010*playbackRate,std::max(1./source.rate,sliceTime*2/3));
        const auto fadeIn=std::clamp(age/fadeInTime,0.,1.);
        const auto remaining=sliceTime-offset/source.rate;
        const auto fadeOut=std::clamp(remaining/fadeOutTime,0.,1.);
        const auto fade=fadeIn*fadeOut;
        // Keep interpolation inside the selected slice.
        const auto frame = std::clamp(position, double(firstFrame), double(endFrame - 1));
        const auto first = size_t(frame);
        const auto second = std::min(first + 1, endFrame - 1);
        const auto& samples=stereoSource && channel>=0 ? (*stereoSource)[size_t(channel)] : source.mono;
        const auto value=samples[first]+(samples[second]-samples[first])*float(frame-double(first));
        return value * float(fade);
    }
};
}

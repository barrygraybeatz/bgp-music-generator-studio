#pragma once
#include "CategorySynth.h"
#include <cctype>
#include <string>
#include <string_view>

namespace bgp {
struct CategoryPrompt {
    CategorySynth::Kind kind=CategorySynth::pad;
    unsigned modifiers=0;
    uint32_t seed=0;

    static CategoryPrompt parse(std::string_view text) {
        std::string words=" ";
        bool lastSpace=true;
        for (const unsigned char letter:text) {
            if (std::isalnum(letter)) {
                words+=char(std::tolower(letter));
                lastSpace=false;
            } else if (!lastSpace) {
                words+=' ';
                lastSpace=true;
            }
        }
        if (!lastSpace) words+=' ';
        const auto contains=[&](std::initializer_list<std::string_view> lookups) {
            for (const auto word:lookups)
                if (words.find(" "+std::string(word)+" ")!=std::string::npos) return true;
            return false;
        };
        using C=CategorySynth;
        CategoryPrompt result;
        if (contains({"piano","keys","ep","rhodes","wurli"})) result.kind=C::ep;
        else if (contains({"flute","woodwind","whistle"})) result.kind=C::flute;
        else if (contains({"guitar","harp","pluck","koto"})) result.kind=C::pluck;
        else if (contains({"bell","bells","mallet","mallets","marimba","kalimba"})) result.kind=C::bell;
        else if (contains({"brass","horn","trumpet"})) result.kind=C::brass;
        else if (contains({"strings","violin","cello","orchestra"})) result.kind=C::strings;
        else if (contains({"808","bass","sub"})) result.kind=C::bass;
        else if (contains({"riser","impact","sweep","fx"})) result.kind=C::fx;
        else if (contains({"pad","pads","atmosphere","drone"})) result.kind=C::pad;
        else if (contains({"lead","synth"})) result.kind=C::lead;

        const auto modify=[&](unsigned flag,std::initializer_list<std::string_view> synonyms) {
            if (contains(synonyms)) result.modifiers|=flag;
        };
        modify(C::airy,{"airy","breathy","windy"});
        modify(C::warm,{"warm","analog","analogue","vintage","soft"});
        modify(C::loFi,{"lo fi","lofi","dusty","old"});
        modify(C::dark,{"dark","muted","underwater"});
        modify(C::bright,{"bright","glassy","crystalline","sharp"});
        modify(C::gritty,{"gritty","distorted","aggressive","dirty"});
        modify(C::plucky,{"plucky","short","staccato"});
        modify(C::lush,{"lush","wide","dreamy","spacey","ambient"});
        result.seed=0x245761u+uint32_t(result.kind)*0x1f123bb5u+result.modifiers*0x21f0aaadu;
        // An explicit 808 selects the sine and pitch-drop recipe.
        if (result.kind==C::bass && contains({"808","sub"}))
            while (!C::make(result.kind,result.seed).alternate) ++result.seed;
        return result;
    }
};
}

#pragma once
#include <juce_audio_processors/juce_audio_processors.h>

/* Daftar parameter plugin. ID di sini HARUS sama dengan yang dikirim UI (ui/index.html):
   modul aktif  = m_<id>            contoh m_comp
   knob modul   = <id>_<kunci>      contoh comp_thr
   EQ per band  = eq_f<i> eq_g<i> eq_q<i> eq_o<i> (on) eq_t<i> (tipe), i = 0..7 */
namespace rey {

struct PDef { const char* id; const char* name; float lo, hi, def; };

static const PDef kKnobs[] = {
    {"comp_thr",   "Comp Threshold", -60.f,   0.f, -18.f},
    {"comp_ratio", "Comp Ratio",       1.f,  20.f,   3.f},
    {"comp_atk",   "Comp Attack",      0.f, 100.f,  10.f},
    {"comp_rel",   "Comp Release",    20.f, 1000.f, 200.f},
    {"comp_knee",  "Comp Knee",        0.f,  40.f,   6.f},
    {"comp_mk",    "Comp Makeup",      0.f,  18.f,   0.f},
    {"lim_ceil",   "Limiter Ceiling", -12.f,  0.f,  -1.f},
    {"lim_drive",  "Limiter Gain",     0.f,  12.f,   0.f},
    {"lim_rel",    "Limiter Release", 10.f, 500.f, 100.f},
};
static const char* kModules[] = {"eq", "comp", "lim"};
static const float kEqFreq[8] = {50, 120, 300, 800, 2000, 5000, 10000, 16000};
static const int kEqType[8] = {1, 0, 0, 0, 0, 0, 0, 2}; /* 0 bell, 1 low shelf, 2 high shelf */

inline juce::AudioProcessorValueTreeState::ParameterLayout makeLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout L;
    for (auto* m : kModules)
        L.add (std::make_unique<AudioParameterBool> (ParameterID {String ("m_") + m, 1}, String (m) + " On", String (m) == "eq"));
    for (auto& d : kKnobs)
    {
        NormalisableRange<float> r (d.lo, d.hi);
        if (d.lo > 0 && d.hi / d.lo > 20) r.setSkewForCentre (std::sqrt (d.lo * d.hi));
        L.add (std::make_unique<AudioParameterFloat> (ParameterID {d.id, 1}, d.name, r, d.def));
    }
    for (int i = 0; i < 8; ++i)
    {
        const String n = String (i + 1);
        NormalisableRange<float> fr (20.f, 20000.f); fr.setSkewForCentre (1000.f);
        L.add (std::make_unique<AudioParameterFloat> (ParameterID {"eq_f" + String (i), 1}, "EQ " + n + " Freq", fr, kEqFreq[i]));
        L.add (std::make_unique<AudioParameterFloat> (ParameterID {"eq_g" + String (i), 1}, "EQ " + n + " Gain", NormalisableRange<float> (-18.f, 18.f), 0.f));
        L.add (std::make_unique<AudioParameterFloat> (ParameterID {"eq_q" + String (i), 1}, "EQ " + n + " Q", NormalisableRange<float> (0.1f, 10.f), 1.f));
        L.add (std::make_unique<AudioParameterBool>  (ParameterID {"eq_o" + String (i), 1}, "EQ " + n + " On", true));
        L.add (std::make_unique<AudioParameterChoice>(ParameterID {"eq_t" + String (i), 1}, "EQ " + n + " Type",
                   StringArray {"Bell", "Low Shelf", "High Shelf", "Low Cut", "High Cut", "Notch"}, kEqType[i]));
    }
    return L;
}

} // namespace rey

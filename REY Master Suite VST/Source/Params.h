#pragma once
#include <juce_audio_processors/juce_audio_processors.h>

/* Daftar parameter plugin. ID di sini HARUS sama dengan yang dikirim UI (ui/index.html):
   modul aktif  = m_<id>            contoh m_comp
   knob modul   = <id>_<kunci>      contoh comp_thr
   EQ per band  = eq_f<i> eq_g<i> eq_q<i> eq_o<i> (on) eq_t<i> (tipe), i = 0..7 */
namespace rey {

struct PDef { const char* id; const char* name; float lo, hi, def; float step = 0.f; };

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
    {"gate_thr",   "Gate Threshold", -80.f,   0.f, -50.f},
    {"gate_range", "Gate Range",     -80.f,   0.f, -40.f},
    {"gate_atk",   "Gate Attack",      0.2f, 50.f,   2.f},
    {"gate_rel",   "Gate Release",    20.f, 250.f, 120.f},
    {"gate_reduce","Gate Reduction",   0.f,  30.f,  12.f},
    {"gate_sens",  "Gate Sensitivity", 0.f,  24.f,   6.f},
    {"gate_mode",  "Gate Mode",        0.f,   1.f,   0.f, 1.f},
    {"gate_nth0", "NR Band 1", -100.f, 0.f, -70.f}, {"gate_nth1", "NR Band 2", -100.f, 0.f, -70.f},
    {"gate_nth2", "NR Band 3", -100.f, 0.f, -70.f}, {"gate_nth3", "NR Band 4", -100.f, 0.f, -70.f},
    {"gate_nth4", "NR Band 5", -100.f, 0.f, -70.f}, {"gate_nth5", "NR Band 6", -100.f, 0.f, -70.f},
    {"gate_nth6", "NR Band 7", -100.f, 0.f, -70.f}, {"gate_nth7", "NR Band 8", -100.f, 0.f, -70.f},
    {"sat_drive",  "Sat Drive",        0.f,  24.f,   8.f},
    {"sat_locut",  "Sat Low Cut",     20.f, 500.f,  20.f},
    {"sat_hicut",  "Sat High Cut",  2000.f, 20000.f, 20000.f},
    {"sat_tone",   "Sat Tone",       -12.f,  12.f,   0.f},
    {"sat_out",    "Sat Output",     -12.f,  12.f,   0.f},
    {"sat_mix",    "Sat Mix",          0.f, 100.f, 100.f},
    {"sat_style",  "Sat Style",        0.f,   4.f,   0.f, 1.f},
    {"sat_punish", "Sat Punish",       0.f,   1.f,   0.f, 1.f},
    {"sat_sens",   "Sat Sensitivity",  0.f,   2.f,   1.f, 1.f},
    {"air_pres",   "Air Mid High",     0.f,  10.f,   3.f},
    {"air_air",    "Air High",         0.f,  10.f,   4.f},
    {"air_trim",   "Air Trim",       -12.f,  12.f,   0.f},
    {"deess_amount","DeEsser Amount",  0.f, 100.f,  50.f},
    {"deess_freq", "DeEsser Freq",  3000.f, 12000.f, 6500.f},
    {"deess_rel",  "DeEsser Release",  20.f, 300.f,  80.f},
    {"deess_listen","DeEsser Listen",   0.f,   1.f,   0.f, 1.f},
    {"mb_x1", "MB Xover 1", 40.f, 16000.f, 120.f}, {"mb_x2", "MB Xover 2", 40.f, 16000.f, 800.f}, {"mb_x3", "MB Xover 3", 40.f, 16000.f, 5000.f},
    {"mb_t0", "MB Thresh 1", -60.f, 0.f, -24.f}, {"mb_t1", "MB Thresh 2", -60.f, 0.f, -24.f}, {"mb_t2", "MB Thresh 3", -60.f, 0.f, -24.f}, {"mb_t3", "MB Thresh 4", -60.f, 0.f, -24.f},
    {"mb_r0", "MB Ratio 1", 1.f, 10.f, 2.f}, {"mb_r1", "MB Ratio 2", 1.f, 10.f, 2.f}, {"mb_r2", "MB Ratio 3", 1.f, 10.f, 2.f}, {"mb_r3", "MB Ratio 4", 1.f, 10.f, 2.f},
    {"mb_g0", "MB Gain 1", -12.f, 12.f, 0.f}, {"mb_g1", "MB Gain 2", -12.f, 12.f, 0.f}, {"mb_g2", "MB Gain 3", -12.f, 12.f, 0.f}, {"mb_g3", "MB Gain 4", -12.f, 12.f, 0.f},
    {"chorus_rate","Chorus Rate",      0.1f,  5.f,   0.8f},
    {"chorus_depth","Chorus Depth",    0.f,   8.f,   3.f},
    {"chorus_fb",  "Chorus Feedback",  0.f,  80.f,   0.f},
    {"chorus_mix", "Chorus Mix",       0.f, 100.f,  40.f},
    {"chorus_mode","Chorus Mode",      0.f,   3.f,   0.f, 1.f},
    {"delay_time", "Delay Time",      10.f, 1500.f, 350.f},
    {"delay_fb",   "Delay Feedback",   0.f,  95.f,  35.f},
    {"delay_tone", "Delay Tone",     500.f, 16000.f, 6000.f},
    {"delay_wob",  "Delay Wobble",     0.f, 100.f,   0.f},
    {"delay_mix",  "Delay Mix",        0.f, 100.f,  25.f},
    {"delay_mode", "Delay Mode",       0.f,   2.f,   0.f, 1.f},
    {"reverb_pre",   "Reverb PreDelay",  0.f, 200.f,  20.f},
    {"reverb_decay", "Reverb Decay",     0.3f,  8.f,   2.5f},
    {"reverb_damp",  "Reverb Damping", 1500.f, 20000.f, 12000.f},
    {"reverb_lowcut","Reverb Low Cut",   20.f, 600.f,  60.f},
    {"reverb_mix",   "Reverb Mix",        0.f, 100.f,  25.f},
    {"reverb_mode",  "Reverb Mode",       0.f,   3.f,   0.f, 1.f},
    {"imager_width","Imager Width",    0.f, 200.f, 100.f},
    {"imager_bass", "Imager Mono Bass",20.f, 400.f,  20.f},
};
static const char* kModules[] = {"gate", "eq", "deess", "comp", "mb", "sat", "air", "chorus", "imager", "delay", "reverb", "lim"};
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
        NormalisableRange<float> r (d.lo, d.hi, d.step);
        if (d.step == 0.f && d.lo > 0 && d.hi / d.lo > 20) r.setSkewForCentre (std::sqrt (d.lo * d.hi));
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

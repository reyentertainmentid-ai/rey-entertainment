#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <atomic>
#include <array>
#include "Params.h"
#include "Dsp.h"
#include "Reverb.h"

class ReyProcessor : public juce::AudioProcessor, private juce::Timer
{
public:
    ReyProcessor();
    ~ReyProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    /* pesan MIDI CC dari host/controller, diteruskan ke UI (audio thread menulis, editor membaca) */
    struct MidiMsg { juce::uint8 st = 0, d1 = 0, d2 = 0; };
    static constexpr int midiQSize = 512;
    std::array<MidiMsg, midiQSize> midiQ {};
    juce::AbstractFifo midiFifo { midiQSize };
    std::atomic<bool> editorOpen { false };   /* MIDI & loudness hanya diproses saat jendela plugin terbuka (banyak instance tidak bentrok) */
    /* blok energi loudness 100 ms untuk UI */
    std::array<float, 64> lkQ {};
    juce::AbstractFifo lkFifo { 64 };

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "REY Master Suite"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 10.0; } /* ekor delay & reverb */
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    juce::AudioProcessorValueTreeState apvts;

    /* data meter untuk UI (diisi audio thread, dibaca editor) */
    struct Meters
    {
        std::atomic<float> inPk {0}, outPk {0}, outRmsSq {0};
        std::atomic<float> compIn {0}, compOut {0}, compGr {0}, limIn {0}, limOut {0}, limGr {0}, gateGr {0}, deessGr {0}, tp {0};
        std::atomic<float> nrPk[8] {{0}, {0}, {0}, {0}, {0}, {0}, {0}, {0}};
        std::atomic<float> mbGr[4] {{0}, {0}, {0}, {0}};
    } meters;
    static constexpr int ringSize = 16384;
    std::array<float, ringSize> ring {};
    std::atomic<int> ringPos {0};
    std::atomic<double> sampleRateAtomic {48000.0};

private:
    float raw (const char* id) const { return apvts.getRawParameterValue (id)->load(); }
    static void maxTo (std::atomic<float>& a, float v) { float o = a.load(); while (v > o && ! a.compare_exchange_weak (o, v)) {} }
    static void minTo (std::atomic<float>& a, float v) { float o = a.load(); while (v < o && ! a.compare_exchange_weak (o, v)) {} }

    rey::Biquad eq[8];
    float eqCache[8][4] {};
    rey::Gate gate;
    rey::DeEsser deess;
    rey::Compressor comp;
    rey::Multiband mb;
    rey::Chorus chorus;
    rey::Delay delay;
    rey::ReyReverb reverb;
    rey::NoiseRed nr;
    rey::LoudMeter loud;
    float lastDecay = -1, lastRvMode = -1;
    std::atomic<bool> prepared { false };
    void timerCallback() override;
    rey::Saturation sat;
    rey::Air air;
    rey::Imager imager;
    rey::Limiter lim;
    std::vector<float> scratchR;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ReyProcessor)
};

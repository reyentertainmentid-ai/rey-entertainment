#pragma once
#include <juce_gui_extra/juce_gui_extra.h>
#include <juce_dsp/juce_dsp.h>
#include <map>
#include <optional>
#include "PluginProcessor.h"

/* Jendela plugin = halaman web (ui/index.html) di dalam WebView2.
   UI -> plugin: event "setParam" {k, v};  plugin -> UI: event "state" {id: nilai} dan "meter" {...} */
class ReyEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit ReyEditor (ReyProcessor&);
    ~ReyEditor() override;
    void resized() override;

private:
    void timerCallback() override;
    void sendState (bool all);
    void sendMeter();
    void sendMidi();
    std::optional<juce::WebBrowserComponent::Resource> getResource (const juce::String& url) const;

    ReyProcessor& proc;
    std::unique_ptr<juce::WebBrowserComponent> browser;
    std::map<juce::String, float> lastSent;
    bool uiReady = false;

    juce::dsp::FFT fft {11};
    std::array<float, 4096> fftBuf {};
    std::array<float, 1024> spec {};
    float pkHold = 0, grComp = 0, grLim = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ReyEditor)
};

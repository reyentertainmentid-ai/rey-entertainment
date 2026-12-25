#include "PluginEditor.h"
#include <BinaryData.h>

ReyEditor::ReyEditor (ReyProcessor& p) : AudioProcessorEditor (&p), proc (p)
{
    using Opt = juce::WebBrowserComponent::Options;
    browser = std::make_unique<juce::WebBrowserComponent> (
        Opt {}
            .withBackend (Opt::Backend::webview2)
            .withWinWebView2Options (Opt::WinWebView2 {}.withUserDataFolder (
                juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("REYMasterSuiteWebView2")))
            .withNativeIntegrationEnabled()
            .withResourceProvider ([this] (const juce::String& url) { return getResource (url); })
            .withEventListener ("ready", [this] (juce::var) { uiReady = true; sendState (true); })
            .withEventListener ("setParam", [this] (juce::var v)
            {
                const auto key = v.getProperty ("k", {}).toString();
                const float val = (float) (double) v.getProperty ("v", 0.0);
                if (auto* prm = proc.apvts.getParameter (key))
                {
                    prm->beginChangeGesture();
                    prm->setValueNotifyingHost (prm->convertTo0to1 (val));
                    prm->endChangeGesture();
                    lastSent[key] = prm->convertFrom0to1 (prm->getValue()); /* jangan dikirim balik ke UI */
                }
            }));
    addAndMakeVisible (*browser);
    browser->goToURL (juce::WebBrowserComponent::getResourceProviderRoot());
    setResizable (true, true);
    setResizeLimits (900, 620, 2200, 1500);
    setSize (1120, 760);
    proc.midiFifo.reset(); proc.lkFifo.reset(); proc.editorOpen = true;
    startTimerHz (30);
}

ReyEditor::~ReyEditor() { proc.editorOpen = false; stopTimer(); }

void ReyEditor::resized() { if (browser) browser->setBounds (getLocalBounds()); }

std::optional<juce::WebBrowserComponent::Resource> ReyEditor::getResource (const juce::String& url) const
{
    if (url == "/" || url == "/index.html")
    {
        const auto* d = reinterpret_cast<const std::byte*> (BinaryData::index_html);
        return juce::WebBrowserComponent::Resource { std::vector<std::byte> (d, d + BinaryData::index_htmlSize), juce::String ("text/html") };
    }
    return std::nullopt;
}

void ReyEditor::sendState (bool all)
{
    if (! uiReady) return;
    auto* obj = new juce::DynamicObject();
    bool any = false;
    for (auto* prm : proc.getParameters())
    {
        auto* rp = dynamic_cast<juce::RangedAudioParameter*> (prm);
        if (rp == nullptr) continue;
        const auto id = rp->paramID;
        const float val = rp->convertFrom0to1 (rp->getValue());
        auto it = lastSent.find (id);
        if (all || it == lastSent.end() || std::abs (it->second - val) > 1.0e-6f)
        {
            obj->setProperty (id, (double) val); lastSent[id] = val; any = true;
        }
    }
    if (any || all) browser->emitEventIfBrowserIsVisible ("state", juce::var (obj));
    else delete obj;
}

void ReyEditor::sendMeter()
{
    if (! uiReady) return;
    auto& m = proc.meters;
    auto* o = new juce::DynamicObject();
    const float pk = m.outPk.exchange (0.f);
    o->setProperty ("pk", (double) pk);
    o->setProperty ("rms", (double) std::sqrt (m.outRmsSq.load()));
    o->setProperty ("ci", (double) m.compIn.exchange (0.f)); o->setProperty ("co", (double) m.compOut.exchange (0.f));
    o->setProperty ("li", (double) m.limIn.exchange (0.f));  o->setProperty ("lo", (double) m.limOut.exchange (0.f));
    o->setProperty ("cg", (double) m.compGr.exchange (0.f)); o->setProperty ("lg", (double) m.limGr.exchange (0.f));
    o->setProperty ("gg", (double) m.gateGr.exchange (0.f));
    o->setProperty ("dg", (double) m.deessGr.exchange (0.f));
    { juce::Array<juce::var> bg; for (int k = 0; k < 4; ++k) bg.add ((double) m.mbGr[k].exchange (0.f)); o->setProperty ("bg", bg); }
    { juce::Array<juce::var> nl; for (int k = 0; k < 8; ++k) nl.add ((double) m.nrPk[k].exchange (0.f)); o->setProperty ("nl", nl); }
    {
        juce::Array<juce::var> lb; int s1, n1, s2, n2; const int nr = proc.lkFifo.getNumReady();
        if (nr > 0) { proc.lkFifo.prepareToRead (nr, s1, n1, s2, n2); for (int i = 0; i < n1; ++i) lb.add ((double) proc.lkQ[(size_t) (s1 + i)]); for (int i = 0; i < n2; ++i) lb.add ((double) proc.lkQ[(size_t) (s2 + i)]); proc.lkFifo.finishedRead (n1 + n2); }
        o->setProperty ("lb", lb); o->setProperty ("tp", (double) m.tp.exchange (0.f));
    }
    o->setProperty ("sr", proc.sampleRateAtomic.load());
    m.inPk.store (0.f);

    /* spektrum: 2048 sampel terakhir -> FFT -> 1024 nilai dB (0 dB = sinus skala penuh) */
    const int N = 2048, rs = ReyProcessor::ringSize;
    const int end = proc.ringPos.load();
    for (int i = 0; i < N; ++i)
    {
        const float w = 0.5f - 0.5f * std::cos (2.0f * juce::MathConstants<float>::pi * (float) i / (float) (N - 1));
        fftBuf[(size_t) i] = proc.ring[(size_t) (((end - N + i) % rs + rs) % rs)] * w;
    }
    std::fill (fftBuf.begin() + N, fftBuf.end(), 0.f);
    fft.performFrequencyOnlyForwardTransform (fftBuf.data());
    juce::Array<juce::var> arr;
    for (int k = 0; k < 1024; ++k)
    {
        const float db = 20.0f * std::log10 (std::max (fftBuf[(size_t) k] / (N / 4.0f), 1.0e-6f));
        spec[(size_t) k] += 0.35f * (db - spec[(size_t) k]);
        arr.add ((double) (std::round (spec[(size_t) k] * 10.0f) / 10.0f));
    }
    o->setProperty ("spec", arr);
    browser->emitEventIfBrowserIsVisible ("meter", juce::var (o));
}

void ReyEditor::sendMidi()
{
    if (! uiReady) return;
    juce::Array<juce::var> arr;
    int s1, n1, s2, n2; const int n = proc.midiFifo.getNumReady();
    if (n <= 0) return;
    proc.midiFifo.prepareToRead (n, s1, n1, s2, n2);
    auto add = [&] (int s, int cnt) { for (int i = 0; i < cnt; ++i) { const auto& m = proc.midiQ[(size_t) (s + i)];
        juce::Array<juce::var> one; one.add ((int) m.st); one.add ((int) m.d1); one.add ((int) m.d2); arr.add (juce::var (one)); } };
    add (s1, n1); add (s2, n2);
    proc.midiFifo.finishedRead (n1 + n2);
    browser->emitEventIfBrowserIsVisible ("midi", juce::var (arr));
}

void ReyEditor::timerCallback()
{
    sendMidi();
    sendState (false);
    sendMeter();
}

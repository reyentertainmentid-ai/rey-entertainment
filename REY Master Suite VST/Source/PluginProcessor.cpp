#include "PluginProcessor.h"
#include "PluginEditor.h"

ReyProcessor::ReyProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "STATE", rey::makeLayout())
{
    startTimerHz (8);
}

void ReyProcessor::timerCallback()
{
    if (! prepared.load()) return;
    const float d = raw ("reverb_decay"), m = raw ("reverb_mode");
    if (d != lastDecay || m != lastRvMode) { lastDecay = d; lastRvMode = m; reverb.loadIR (d, (int) std::lround (m)); }
}

bool ReyProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto o = l.getMainOutputChannelSet();
    return (o == juce::AudioChannelSet::stereo() || o == juce::AudioChannelSet::mono()) && o == l.getMainInputChannelSet();
}

void ReyProcessor::prepareToPlay (double sr, int blk)
{
    sampleRateAtomic = sr;
    gate.prepare (sr);
    deess.prepare (sr, blk);
    comp.prepare (sr);
    mb.prepare (sr, blk);
    chorus.prepare (sr);
    delay.prepare (sr);
    reverb.prepare (sr, blk);
    lastDecay = -1;
    nr.prepare (sr);
    loud.prepare (sr);
    sat.prepare (sr);
    air.prepare (sr);
    imager.prepare (sr);
    lim.prepare (sr);
    for (auto& b : eq) b.reset();
    for (auto& c : eqCache) for (auto& v : c) v = -1e9f;
    scratchR.assign ((size_t) std::max (blk, 1), 0.f);
    setLatencySamples (lim.latency() + 2 * rey::Over4::kLatency); /* sat + air selalu menunda sebesar itu */
    prepared = true;
}

void ReyProcessor::processBlock (juce::AudioBuffer<float>& buf, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals nd;
    for (const auto meta : midi) /* hanya Control Change (CC) yang diteruskan ke UI */
    {
        const auto m = meta.getMessage();
        if (m.isController() && editorOpen.load() && midiFifo.getFreeSpace() > 0)
        {
            int s1, n1, s2, n2; midiFifo.prepareToWrite (1, s1, n1, s2, n2);
            if (n1 > 0) { midiQ[(size_t) s1] = { (juce::uint8) (0xB0 | ((m.getChannel() - 1) & 15)), (juce::uint8) m.getControllerNumber(), (juce::uint8) m.getControllerValue() }; midiFifo.finishedWrite (1); }
        }
    }
    midi.clear();
    const int n = buf.getNumSamples(), nch = buf.getNumChannels();
    if (nch < 1 || n < 1) return;
    if ((int) scratchR.size() < n) scratchR.resize ((size_t) n); /* hanya jika host melebihi ukuran blok yang dijanjikan */

    float* L = buf.getWritePointer (0);
    float* R = nch > 1 ? buf.getWritePointer (1) : scratchR.data();
    if (nch == 1) std::copy (L, L + n, R);

    const double sr = getSampleRate();
    float inPk = 0;
    for (int i = 0; i < n; ++i) inPk = std::max (inPk, std::max (std::fabs (L[i]), std::fabs (R[i])));
    maxTo (meters.inPk, inPk);

    /* 0. Noise Gate (mode Gate; mode Noise Reduction menyusul) */
    if (raw ("m_gate") > 0.5f && raw ("gate_mode") < 0.5f)
    {
        float gr = 0;
        gate.process (L, R, n, raw ("gate_thr"), raw ("gate_range"), raw ("gate_atk"), raw ("gate_rel"), gr);
        minTo (meters.gateGr, gr);
    }
    else gate.env = 1.0f;
    if (raw ("m_gate") > 0.5f && raw ("gate_mode") > 0.5f)  /* Noise Reduction 8 band */
    {
        float th[8], pk[8] = {0, 0, 0, 0, 0, 0, 0, 0};
        for (int k = 0; k < 8; ++k) th[k] = raw (("gate_nth" + juce::String (k)).toRawUTF8());
        nr.process (L, R, n, th, raw ("gate_sens"), raw ("gate_reduce"), raw ("gate_atk"), raw ("gate_rel"), pk);
        for (int k = 0; k < 8; ++k) maxTo (meters.nrPk[k], pk[k]);
    }

    /* 1. EQ */
    if (raw ("m_eq") > 0.5f)
        for (int b = 0; b < 8; ++b)
        {
            if (raw (("eq_o" + juce::String (b)).toRawUTF8()) < 0.5f) continue;
            const float f = raw (("eq_f" + juce::String (b)).toRawUTF8()), g = raw (("eq_g" + juce::String (b)).toRawUTF8()),
                        q = raw (("eq_q" + juce::String (b)).toRawUTF8()), t = raw (("eq_t" + juce::String (b)).toRawUTF8());
            if (f != eqCache[b][0] || g != eqCache[b][1] || q != eqCache[b][2] || t != eqCache[b][3])
            { eqCache[b][0] = f; eqCache[b][1] = g; eqCache[b][2] = q; eqCache[b][3] = t; eq[b].set ((int) t, f, g, q, sr); }
            for (int i = 0; i < n; ++i) { L[i] = eq[b].process (0, L[i]); R[i] = eq[b].process (1, R[i]); }
        }

    /* 1b. De-Esser */
    if (raw ("m_deess") > 0.5f)
    {
        float gr = 0;
        deess.process (L, R, n, raw ("deess_amount"), raw ("deess_freq"), raw ("deess_rel"), raw ("deess_listen") > 0.5f, gr);
        minTo (meters.deessGr, gr);
    }

    /* 2. Compressor */
    if (raw ("m_comp") > 0.5f)
    {
        float ip = 0, op = 0, gr = 0;
        comp.process (L, R, n, raw ("comp_thr"), raw ("comp_ratio"), raw ("comp_atk"), raw ("comp_rel"), raw ("comp_knee"), raw ("comp_mk"), ip, op, gr);
        maxTo (meters.compIn, ip); maxTo (meters.compOut, op); minTo (meters.compGr, gr);
    }
    else comp.gr = 0;

    /* 2b. Multiband (4 pita) */
    if (raw ("m_mb") > 0.5f)
    {
        float t[4], r4[4], g[4], gr[4] = {0, 0, 0, 0};
        for (int k = 0; k < 4; ++k)
        { const auto s = juce::String (k); t[k] = raw (("mb_t" + s).toRawUTF8()); r4[k] = raw (("mb_r" + s).toRawUTF8()); g[k] = raw (("mb_g" + s).toRawUTF8()); }
        float f1 = raw ("mb_x1"), f2 = std::max (raw ("mb_x2"), f1 * 1.2f), f3 = std::max (raw ("mb_x3"), f2 * 1.2f);
        mb.process (L, R, n, t, r4, g, f1, f2, f3, gr);
        for (int k = 0; k < 4; ++k) minTo (meters.mbGr[k], gr[k]);
    }

    /* 3. Saturation -> Air -> Stereo Imager (sat & air selalu menunda sama besar, supaya waktu tidak bergeser saat ON/OFF) */
    if (raw ("m_sat") > 0.5f)
    {
        sat.update (raw ("sat_drive"), raw ("sat_locut"), raw ("sat_hicut"), raw ("sat_tone"), raw ("sat_out"), raw ("sat_mix"),
                    (int) std::lround (raw ("sat_style")), raw ("sat_punish") > 0.5f, (int) std::lround (raw ("sat_sens")));
        sat.process (L, R, n);
    }
    else sat.bypass (L, R, n);
    if (raw ("m_air") > 0.5f)
    {
        air.update (raw ("air_pres"), raw ("air_air"), raw ("air_trim"));
        air.process (L, R, n);
    }
    else air.bypass (L, R, n);
    if (raw ("m_chorus") > 0.5f)
        chorus.process (L, R, n, raw ("chorus_rate"), raw ("chorus_depth"), raw ("chorus_fb"), raw ("chorus_mix"), (int) std::lround (raw ("chorus_mode")));
    if (raw ("m_imager") > 0.5f) imager.process (L, R, n, raw ("imager_width"), raw ("imager_bass"));

    if (raw ("m_delay") > 0.5f)
        delay.process (L, R, n, raw ("delay_time"), raw ("delay_fb"), raw ("delay_tone"), raw ("delay_wob"), raw ("delay_mix"), (int) std::lround (raw ("delay_mode")));
    if (raw ("m_reverb") > 0.5f)
        reverb.process (L, R, n, raw ("reverb_pre"), raw ("reverb_lowcut"), raw ("reverb_damp"), raw ("reverb_mix"));

    /* 4. Limiter (selalu menunda audio sebesar latency, supaya posisi waktu tidak berubah saat ON/OFF) */
    {
        float ip = 0, op = 0, gr = 0;
        lim.process (L, R, n, raw ("m_lim") > 0.5f, raw ("lim_ceil"), raw ("lim_drive"), raw ("lim_rel"), ip, op, gr);
        if (raw ("m_lim") > 0.5f) { maxTo (meters.limIn, ip); maxTo (meters.limOut, op); minTo (meters.limGr, gr); }
    }

    /* meter master + data spektrum */
    float outPk = 0, ss = 0; int p = ringPos.load();
    for (int i = 0; i < n; ++i)
    {
        outPk = std::max (outPk, std::max (std::fabs (L[i]), std::fabs (R[i])));
        ss += 0.5f * (L[i] * L[i] + R[i] * R[i]);
        ring[(size_t) ((p + i) % ringSize)] = 0.5f * (L[i] + R[i]);
    }
    ringPos.store ((p + n) % ringSize);
    maxTo (meters.outPk, outPk);
    meters.outRmsSq.store (ss / (float) n);

    if (editorOpen.load())  /* Loudness (K-weighting, blok 100 ms) pada keluaran akhir */
    {
        loud.process (L, R, n, [this] (float e) { if (lkFifo.getFreeSpace() > 0) { int s1, n1, s2, n2; lkFifo.prepareToWrite (1, s1, n1, s2, n2); if (n1 > 0) { lkQ[(size_t) s1] = e; lkFifo.finishedWrite (1); } } });
        maxTo (meters.tp, loud.tp); loud.tp = 0;
    }

    if (nch == 1) { /* L sudah berisi hasil kiri; untuk mono pakai rata-rata kiri-kanan */
        for (int i = 0; i < n; ++i) L[i] = 0.5f * (L[i] + R[i]); }
}

juce::AudioProcessorEditor* ReyProcessor::createEditor() { return new ReyEditor (*this); }

void ReyProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    if (auto xml = apvts.copyState().createXml()) copyXmlToBinary (*xml, dest);
}

void ReyProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType())) apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new ReyProcessor(); }

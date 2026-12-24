#include "PluginProcessor.h"
#include "PluginEditor.h"

ReyProcessor::ReyProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "STATE", rey::makeLayout())
{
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
    comp.prepare (sr);
    sat.prepare (sr);
    air.prepare (sr);
    imager.prepare (sr);
    lim.prepare (sr);
    for (auto& b : eq) b.reset();
    for (auto& c : eqCache) for (auto& v : c) v = -1e9f;
    scratchR.assign ((size_t) std::max (blk, 1), 0.f);
    setLatencySamples (lim.latency() + 2 * rey::Over4::kLatency); /* sat + air selalu menunda sebesar itu */
}

void ReyProcessor::processBlock (juce::AudioBuffer<float>& buf, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals nd;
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

    /* 2. Compressor */
    if (raw ("m_comp") > 0.5f)
    {
        float ip = 0, op = 0, gr = 0;
        comp.process (L, R, n, raw ("comp_thr"), raw ("comp_ratio"), raw ("comp_atk"), raw ("comp_rel"), raw ("comp_knee"), raw ("comp_mk"), ip, op, gr);
        maxTo (meters.compIn, ip); maxTo (meters.compOut, op); minTo (meters.compGr, gr);
    }
    else comp.gr = 0;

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
    if (raw ("m_imager") > 0.5f) imager.process (L, R, n, raw ("imager_width"), raw ("imager_bass"));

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

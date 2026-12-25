#pragma once
#include <juce_dsp/juce_dsp.h>
#include "Dsp.h"

namespace rey
{
/* Reverb: pre-delay -> low cut -> konvolusi (IR sintetis, sama dengan versi web) -> damping -> mix */
struct ReyReverb
{
    double sr = 48000; int maxBlk = 512;
    juce::dsp::Convolution conv { juce::dsp::Convolution::NonUniform { 512 } };
    DLine pre[2]; Biquad hp, lp; juce::AudioBuffer<float> wet; float cHp = -1, cLp = -1; juce::Random rnd;

    void prepare (double s, int blk)
    {
        sr = s; maxBlk = std::max (blk, 64);
        conv.prepare ({ s, (juce::uint32) maxBlk, 2 }); conv.reset();
        pre[0].prepare ((int) (0.52 * s)); pre[1].prepare ((int) (0.52 * s)); hp.reset(); lp.reset(); cHp = cLp = -1;
        wet.setSize (2, maxBlk, false, true, true);
    }
    /* dipanggil dari thread pesan (bukan audio thread) */
    void loadIR (float decay, int mode)
    {
        static const float P[4] = { 3.f, 2.5f, 3.5f, 3.f }, A[4] = { .08f, .005f, .01f, .03f };
        mode = std::max (0, std::min (3, mode));
        const float sec = mode == 2 ? std::min (decay, 1.2f) : decay;
        const int n = std::max (64, (int) (sr * sec));
        juce::AudioBuffer<float> b (2, n);
        for (int h = 0; h < 2; ++h)
        {
            auto* d = b.getWritePointer (h);
            for (int i = 0; i < n; ++i) d[i] = (rnd.nextFloat() * 2.f - 1.f) * std::pow (1.f - (float) i / (float) n, P[mode]) * std::min (1.f, (float) i / (float) n / A[mode]);
            if (mode == 2) for (int k = 0; k < 14; ++k) { const int p = (int) (sr * (0.004 + k * 0.0045 + rnd.nextDouble() * 0.003)); if (p < n) d[p] += (rnd.nextFloat() - 0.5f) * 1.2f * (1.f - (float) k / 14.f); }
        }
        conv.loadImpulseResponse (std::move (b), sr, juce::dsp::Convolution::Stereo::yes, juce::dsp::Convolution::Trim::no, juce::dsp::Convolution::Normalise::yes);
    }
    void process (float* l, float* r, int n, float preMs, float lowcut, float damp, float mixPct)
    {
        if (lowcut != cHp) { cHp = lowcut; hp.set (3, lowcut, 0, 1, sr); }
        if (damp != cLp) { cLp = damp; lp.set (4, damp, 0, 1, sr); }
        const float d = std::max (1.f, preMs / 1000.f * (float) sr), mix = mixPct / 100.f;
        float* c[2] = { l, r };
        for (int off = 0; off < n; off += maxBlk)
        {
            const int m = std::min (maxBlk, n - off);
            for (int ch = 0; ch < 2; ++ch)
            {
                auto* w = wet.getWritePointer (ch);
                for (int i = 0; i < m; ++i) { pre[ch].push (c[ch][off + i]); w[i] = hp.process (ch, pre[ch].read (d)); }
            }
            juce::dsp::AudioBlock<float> blk (wet); auto sub = blk.getSubBlock (0, (size_t) m);
            juce::dsp::ProcessContextReplacing<float> ctx (sub); conv.process (ctx);
            for (int ch = 0; ch < 2; ++ch)
            {
                auto* w = wet.getReadPointer (ch);
                for (int i = 0; i < m; ++i) c[ch][off + i] = c[ch][off + i] * (1.f - mix) + lp.process (ch, w[i]) * mix;
            }
        }
    }
};
}

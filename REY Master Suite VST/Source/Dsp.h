#pragma once
#include <cmath>
#include <algorithm>
#include <vector>

namespace rey {

inline float dbToLin (float d) { return std::pow (10.0f, d / 20.0f); }
inline float linToDb (float x) { return 20.0f * std::log10 (std::max (x, 1.0e-9f)); }

/* Biquad: rumus sama dengan spesifikasi Web Audio, supaya suara EQ plugin = EQ versi web.
   type: 0 bell, 1 low shelf, 2 high shelf, 3 low cut, 4 high cut, 5 notch */
struct Biquad
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
    double z1[2] = {0, 0}, z2[2] = {0, 0};

    void set (int type, double f, double g, double q, double sr)
    {
        f = std::min (std::max (f, 10.0), sr * 0.49);
        q = std::max (q, 0.05);
        const double w = 2.0 * 3.14159265358979323846 * f / sr, c = std::cos (w), s = std::sin (w), A = std::pow (10.0, g / 40.0);
        double nb0, nb1, nb2, a0, na1, na2;
        if (type == 0) { const double al = s / (2 * q); nb0 = 1 + al * A; nb1 = -2 * c; nb2 = 1 - al * A; a0 = 1 + al / A; na1 = -2 * c; na2 = 1 - al / A; }
        else if (type == 1 || type == 2)
        {
            const double al = s / 2 * std::sqrt (2.0), k = 2 * std::sqrt (A) * al;
            if (type == 1) { nb0 = A * ((A + 1) - (A - 1) * c + k); nb1 = 2 * A * ((A - 1) - (A + 1) * c); nb2 = A * ((A + 1) - (A - 1) * c - k); a0 = (A + 1) + (A - 1) * c + k; na1 = -2 * ((A - 1) + (A + 1) * c); na2 = (A + 1) + (A - 1) * c - k; }
            else           { nb0 = A * ((A + 1) + (A - 1) * c + k); nb1 = -2 * A * ((A - 1) + (A + 1) * c); nb2 = A * ((A + 1) + (A - 1) * c - k); a0 = (A + 1) - (A - 1) * c + k; na1 = 2 * ((A - 1) - (A + 1) * c); na2 = (A + 1) - (A - 1) * c - k; }
        }
        else if (type == 5) { const double al = s / (2 * q); nb0 = 1; nb1 = -2 * c; nb2 = 1; a0 = 1 + al; na1 = -2 * c; na2 = 1 - al; }
        else
        {
            const double al = s / (2 * std::pow (10.0, q / 20.0)); a0 = 1 + al; na1 = -2 * c; na2 = 1 - al;
            if (type == 3) { nb0 = (1 + c) / 2; nb1 = -(1 + c); nb2 = nb0; } else { nb0 = (1 - c) / 2; nb1 = 1 - c; nb2 = nb0; }
        }
        b0 = nb0 / a0; b1 = nb1 / a0; b2 = nb2 / a0; a1 = na1 / a0; a2 = na2 / a0;
    }

    inline float process (int ch, float x)
    {
        const double y = b0 * x + z1[ch];
        z1[ch] = b1 * x - a1 * y + z2[ch];
        z2[ch] = b2 * x - a2 * y;
        return (float) y;
    }
    void reset() { z1[0] = z1[1] = z2[0] = z2[1] = 0; }
};

/* Compressor feed-forward, deteksi peak (stereo linked), soft knee. Makeup = nilai Makeup saja. */
struct Compressor
{
    double sr = 48000; float gr = 0, env = 0; /* gr: gain reduction saat ini (dB, <= 0); env: detektor peak */
    void prepare (double s) { sr = s; gr = 0; env = 0; }

    void process (float* l, float* r, int n, float thr, float ratio, float atkMs, float relMs, float knee, float makeupDb,
                  float& inPk, float& outPk, float& grMin)
    {
        const float ac = atkMs <= 0.01f ? 0.0f : (float) std::exp (-1.0 / (atkMs * 0.001 * sr));
        const float rc = (float) std::exp (-1.0 / (std::max (relMs, 1.0f) * 0.001 * sr));
        const float mk = dbToLin (makeupDb);
        for (int i = 0; i < n; ++i)
        {
            const float a = std::max (std::fabs (l[i]), std::fabs (r[i]));
            inPk = std::max (inPk, a);
            env = a > env ? a : a + rc * (env - a); /* peak naik seketika, turun mengikuti Release */
            const float x = linToDb (env), over = x - thr;
            float y;
            if (2 * over < -knee) y = x;
            else if (knee > 0 && 2 * std::fabs (over) <= knee) { const float t = over + knee / 2; y = x + (1.0f / ratio - 1.0f) * t * t / (2 * knee); }
            else y = thr + over / ratio;
            const float target = y - x; /* <= 0 */
            gr = target < gr ? ac * gr + (1 - ac) * target : target; /* Attack di sini; Release sudah di detektor */
            const float g = dbToLin (gr) * mk;
            l[i] *= g; r[i] *= g;
            outPk = std::max (outPk, std::max (std::fabs (l[i]), std::fabs (r[i])));
            grMin = std::min (grMin, gr);
        }
    }
};

/* Limiter lookahead 2 ms. Selalu menunda audio sebesar latency supaya waktu tetap stabil. */
struct Limiter
{
    double sr = 48000; int L = 96, pos = 0; float s = 1.0f; double avgAcc = 0;
    std::vector<float> dl, dr, tg, sm;
    void prepare (double rate)
    {
        sr = rate; L = std::max (8, (int) std::lround (0.002 * sr));
        dl.assign (L, 0.f); dr.assign (L, 0.f); tg.assign (L, 1.f); sm.assign (L, 1.f); pos = 0; s = 1.0f; avgAcc = (double) L;
    }
    int latency() const { return L; }

    void process (float* l, float* r, int n, bool on, float ceilDb, float driveDb, float relMs, float& inPk, float& outPk, float& grMin)
    {
        const float ceil = dbToLin (ceilDb), drive = dbToLin (driveDb);
        const float rc = (float) std::exp (-1.0 / (std::max (relMs, 1.0f) * 0.001 * sr));
        for (int i = 0; i < n; ++i)
        {
            const float xl = on ? l[i] * drive : l[i], xr = on ? r[i] * drive : r[i];
            const float a = std::max (std::fabs (xl), std::fabs (xr));
            inPk = std::max (inPk, a);
            const float req = (on && a > ceil) ? ceil / a : 1.0f;
            const float oldL = dl[pos], oldR = dr[pos], oldReq = tg[pos];
            dl[pos] = xl; dr[pos] = xr; tg[pos] = req;
            /* minimum target dalam jendela lookahead */
            float mn = oldReq; for (int k = 0; k < L; ++k) mn = std::min (mn, tg[k]);
            /* attack langsung ke minimum, release mengikuti waktu Release */
            s = mn < s ? mn : mn + (s - mn) * rc;
            /* rata-rata bergerak sepanjang L supaya transisi halus */
            avgAcc += s - sm[pos]; sm[pos] = s;
            const float g = std::min (s, (float) (avgAcc / (double) L));
            float ol = oldL * g, orr = oldR * g;
            if (on) { ol = std::max (-ceil, std::min (ceil, ol)); orr = std::max (-ceil, std::min (ceil, orr)); }
            l[i] = ol; r[i] = orr;
            outPk = std::max (outPk, std::max (std::fabs (ol), std::fabs (orr)));
            grMin = std::min (grMin, linToDb (g));
            if (++pos >= L) { pos = 0; avgAcc = 0; for (int k = 0; k < L; ++k) avgAcc += sm[k]; }
        }
    }
};

} // namespace rey

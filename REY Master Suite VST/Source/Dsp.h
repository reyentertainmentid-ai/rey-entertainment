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
        if (type != 3 && type != 4) q = std::max (q, 0.05);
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


/* ===================== TAHAP 2: Gate, Saturation, Air, Imager ===================== */

inline float clampf (float v, float a, float b) { return v < a ? a : (v > b ? b : v); }

/* Penunda tetap (supaya modul yang punya latency tidak menggeser waktu saat ON/OFF) */
struct FixedDelay
{
    std::vector<float> b; int pos = 0;
    void prepare (int n) { b.assign ((size_t) std::max (n, 1), 0.f); pos = 0; n_ = n; }
    inline float process (float x) { if (n_ <= 0) return x; const float y = b[(size_t) pos]; b[(size_t) pos] = x; if (++pos >= n_) pos = 0; return y; }
    int n_ = 0;
};

/* Filter FIR half-band (windowed sinc) untuk oversampling */
struct Fir
{
    std::vector<float> h, x; int pos = 0;
    void design (int taps, double cutoff /* 0..0.5 dari laju sampel filter */, double gain)
    {
        h.assign ((size_t) taps, 0.f); x.assign ((size_t) taps, 0.f); pos = 0;
        const int K = taps / 2; double sum = 0;
        for (int i = 0; i < taps; ++i)
        {
            const double n = i - K, t = 2 * 3.14159265358979323846 * cutoff * n;
            const double sinc = n == 0 ? 2 * cutoff : std::sin (t) / (3.14159265358979323846 * n);
            const double w = 0.35875 - 0.48829 * std::cos (2 * 3.14159265358979323846 * i / (taps - 1)) + 0.14128 * std::cos (4 * 3.14159265358979323846 * i / (taps - 1)) - 0.01168 * std::cos (6 * 3.14159265358979323846 * i / (taps - 1));
            h[(size_t) i] = (float) (sinc * w); sum += sinc * w;
        }
        for (auto& v : h) v = (float) (v / sum * gain);
    }
    inline float push (float in)
    {
        const int N = (int) h.size();
        x[(size_t) pos] = in; float acc = 0; int p = pos;
        for (int k = 0; k < N; ++k) { acc += h[(size_t) k] * x[(size_t) p]; if (--p < 0) p = N - 1; }
        if (++pos >= N) pos = 0;
        return acc;
    }
};

/* Oversampler 4x (satu kanal). Latency total = kLatency sampel (pada laju asli), bulat. */
struct Over4
{
    static constexpr int K1 = 15, K2 = 8, kLatency = K1 + K2 / 2;
    Fir up1, up2, dn2, dn1;
    Over4() { up1.design (2 * K1 + 1, 0.25, 2.0); up2.design (2 * K2 + 1, 0.25, 2.0); dn2.design (2 * K2 + 1, 0.25, 1.0); dn1.design (2 * K1 + 1, 0.25, 1.0); }
    void reset() { Over4 f; *this = f; }
    template <class F> inline float process (float in, F&& nl)
    {
        float e[2] = {0, 0};
        for (int i = 0; i < 2; ++i)
        {
            const float a = up1.push (i == 0 ? in : 0.f);          /* 1x -> 2x */
            for (int j = 0; j < 2; ++j)
            {
                const float b = up2.push (j == 0 ? a : 0.f);       /* 2x -> 4x */
                const float y = dn2.push (nl (b));                 /* filter turun, ambil sampel ke-1 */
                if (j == 0) e[i] = y;
            }
        }
        const float q0 = dn1.push (e[0]);                          /* 2x -> 1x (fase dipilih agar latency bulat) */
        dn1.push (e[1]);
        return q0;
    }
};

/* Noise Gate (mode Gate). Deteksi peak stereo-linked dengan histeresis lembut. */
struct Gate
{
    double sr = 48000; float env = 0, gr = 0;
    void prepare (double s) { sr = s; env = 0; gr = 0; }
    void process (float* l, float* r, int n, float thrDb, float rangeDb, float atkMs, float relMs, float& grMin)
    {
        const float thr = dbToLin (thrDb), f0 = dbToLin (rangeDb);
        const float ac = (float) (1.0 - std::exp (-1.0 / (std::max (atkMs * 0.0005, 1.0e-5) * sr)));
        const float rc = (float) (1.0 - std::exp (-1.0 / (std::max (relMs / 3500.0, 1.0e-5) * sr)));
        for (int i = 0; i < n; ++i)
        {
            const float lv = std::max (std::fabs (l[i]), std::fabs (r[i]));
            const float t = clampf ((lv / thr - 0.9f) / 0.2f, 0.f, 1.f);
            env += (t - env) * (t > env ? ac : rc);
            const float g = f0 + (1.0f - f0) * env;
            l[i] *= g; r[i] *= g;
            gr = linToDb (g); grMin = std::min (grMin, gr);
        }
    }
};

/* Kurva saturasi (sama dengan versi web). style: 0 tanh, 1 tube, 2 kubik, 3 atan, 4 soft-clip */
inline float satCurve (int st, float x)
{
    switch (st)
    {
        case 0: return std::tanh (2 * x) / std::tanh (2.0f);
        case 1: { const float K = 1.4f, B = 0.16f, tb = std::tanh (K * B); return (std::tanh (K * (x + B)) - tb) / (K * (1 - tb * tb)); }
        case 2: return 1.5f * x - 0.5f * x * x * x;
        case 3: return std::atan (3 * x) / std::atan (3.0f);
        default: { const float a = std::fabs (x) * 1.4f; const float y = a < 0.7f ? a : 0.7f + (1 - std::exp (-(a - 0.7f) * 8)) * 0.3f; return x < 0 ? -y : y; }
    }
}

struct Saturation
{
    double sr = 48000;
    Biquad hp, lp, ts, lb, hs, dc;
    Over4 os[2]; FixedDelay dly[2];
    float cache[8] {};
    float gainIn = 1, gainOut = 1, mix = 1; int style = 0; float R = 1;
    void prepare (double s)
    {
        sr = s; hp.reset(); lp.reset(); ts.reset(); lb.reset(); hs.reset(); dc.reset();
        os[0].reset(); os[1].reset(); dly[0].prepare (Over4::kLatency); dly[1].prepare (Over4::kLatency);
        for (auto& c : cache) c = -1e9f; dc.set (3, 15, 0, 1, sr);
    }
    void update (float drive, float locut, float hicut, float tone, float out, float mixPct, int st, bool punish, int sens)
    {
        static const float SENS[3] = { -6.f, 0.f, 6.f }, RNG[5] = { 1, 3, 1, 1, 1 };
        st = std::max (0, std::min (4, st)); sens = std::max (0, std::min (2, sens));
        const float dr = drive + (punish ? 20.f : 0.f) + SENS[sens]; const bool tb = st == 1; R = RNG[st]; style = st;
        const float v[8] = { locut, hicut, tone, (float) st, dr, out, 0, 0 };
        bool ch = false; for (int i = 0; i < 6; ++i) if (v[i] != cache[i]) ch = true;
        if (ch)
        {
            for (int i = 0; i < 6; ++i) cache[i] = v[i];
            hp.set (3, locut, 0, 1, sr); lp.set (4, hicut, 0, 1, sr); ts.set (2, 1000, tone, 1, sr);
            lb.set (1, 150, tb ? std::min (std::max (dr, 0.f) * 0.12f, 3.f) : 0.f, 1, sr);
            hs.set (2, 9000, tb ? -std::min (std::max (dr, 0.f) * 0.1f, 2.5f) : 0.f, 1, sr);
            gainIn = dbToLin (dr) / R;
            const float comp = tb ? 20.f * std::log10 (0.3f / satCurve (1, clampf (dbToLin (dr) * 0.3f, -3.f, 3.f))) : -dr / 2.5f;
            gainOut = dbToLin (out + comp);
        }
        mix = mixPct / 100.f;
    }
    void process (float* l, float* r, int n)
    {
        float* c[2] = { l, r };
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < n; ++i)
            {
                const float dry = dly[ch].process (c[ch][i]), x = c[ch][i];
                float y = hp.process (ch, x); y = lp.process (ch, y) * gainIn;
                const int st = style; const float Rr = R;
                y = os[ch].process (y, [st, Rr] (float u) { return satCurve (st, clampf (u, -1.f, 1.f) * Rr); });
                y = ts.process (ch, y); y = lb.process (ch, y); y = hs.process (ch, y); y = dc.process (ch, y);
                c[ch][i] = dry * (1 - mix) + y * gainOut * mix;
            }
    }
    void bypass (float* l, float* r, int n) { for (int i = 0; i < n; ++i) { l[i] = dly[0].process (l[i]); r[i] = dly[1].process (r[i]); } }
};

struct Air
{
    double sr = 48000;
    Biquad pk, sh;
    Biquad mLo[2], mHi[2], mPost[2][2], hLo[2], hHi[2], hPost[2][2];
    Over4 osM[2], osH[2]; FixedDelay dly[2];
    float gm = 0, gh = 0, trim = 1; float cache[3] {};
    void prepare (double s)
    {
        sr = s; pk.reset(); sh.reset();
        for (int c = 0; c < 2; ++c)
        {
            mLo[c].reset(); mHi[c].reset(); hLo[c].reset(); hHi[c].reset(); osM[c].reset(); osH[c].reset(); dly[c].prepare (Over4::kLatency);
            for (int k = 0; k < 2; ++k) { mPost[c][k].reset(); hPost[c][k].reset(); }
        }
        for (auto& v : cache) v = -1e9f;
    }
    void update (float pres, float air, float trimDb)
    {
        if (pres != cache[0] || air != cache[1])
        {
            cache[0] = pres; cache[1] = air;
            pk.set (0, 4500, pres * 0.4, 0.7, sr); sh.set (2, 10000, air * 0.5, 1, sr);
            gm = pres / 10 * 0.8f; gh = air / 10;
        }
        trim = dbToLin (trimDb);
        if (! init)
        {
            init = true;
            for (int c = 0; c < 2; ++c)
            {
                mHi[c].set (3, 2500, 0, -3.0103, sr); mLo[c].set (4, 4500, 0, -3.0103, sr);
                hHi[c].set (3, 5000, 0, -3.0103, sr); hLo[c].set (4, 7000, 0, -3.0103, sr);
                mPost[c][0].set (3, 7000, 0, -5.3345, sr); mPost[c][1].set (3, 7000, 0, 2.3238, sr);
                hPost[c][0].set (3, 12000, 0, -5.3345, sr); hPost[c][1].set (3, 12000, 0, 2.3238, sr);
            }
        }
    }
    bool init = false;
    static inline float shape (float u) /* tabel web: masukan [-1,1] -> x = u*4 (XR), kurva tanh bergeser */
    {
        const float x = clampf (u, -1.f, 1.f) * 4.f, k = 3.f, b = 0.12f, tb = std::tanh (k * b);
        return (std::tanh (k * (x + b)) - tb) / (k * (1 - tb * tb));
    }
    void process (float* l, float* r, int n)
    {
        float* c[2] = { l, r };
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < n; ++i)
            {
                const float x = c[ch][i];
                float base = sh.process (ch, pk.process (ch, x));
                float m = mLo[ch].process (ch, mHi[ch].process (ch, x));
                m = osM[ch].process (m * 2.f, [] (float u) { return shape (u); }) / 8.f;
                m = mPost[ch][1].process (ch, mPost[ch][0].process (ch, m)) * gm;
                float h = hLo[ch].process (ch, hHi[ch].process (ch, x));
                h = osH[ch].process (h * 2.f, [] (float u) { return shape (u); }) / 8.f;
                h = hPost[ch][1].process (ch, hPost[ch][0].process (ch, h)) * gh;
                c[ch][i] = (dly[ch].process (base) + m + h) * trim;
            }
    }
    void bypass (float* l, float* r, int n) { for (int i = 0; i < n; ++i) { l[i] = dly[0].process (l[i]); r[i] = dly[1].process (r[i]); } }
};

struct Imager
{
    double sr = 48000; Biquad hp; float width = 1, cache[2] {-1, -1};
    void prepare (double s) { sr = s; hp.reset(); cache[0] = cache[1] = -1; }
    void process (float* l, float* r, int n, float widthPct, float bassHz)
    {
        if (bassHz != cache[1]) { cache[1] = bassHz; hp.set (3, bassHz, 0, -3.0103, sr); }
        width = widthPct / 100.f;
        for (int i = 0; i < n; ++i)
        {
            const float m = 0.5f * (l[i] + r[i]); float s = 0.5f * (l[i] - r[i]);
            s = hp.process (0, s) * width;
            l[i] = m + s; r[i] = m - s;
        }
    }
};

} // namespace rey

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
        else if (type == 6) { const double al = s / (2 * q); nb0 = al; nb1 = 0; nb2 = -al; a0 = 1 + al; na1 = -2 * c; na2 = 1 - al; }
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


/* ===================== TAHAP 3: De-Esser, Multiband, Chorus, Delay ===================== */

/* Crossover Linkwitz-Riley orde 4 (dua Butterworth berurutan), sama dengan versi web */
struct Xover
{
    Biquad l1, l2, h1, h2; float f = -1;
    void reset() { l1.reset(); l2.reset(); h1.reset(); h2.reset(); f = -1; }
    void set (float freq, double sr)
    {
        if (freq == f) return; f = freq;
        l1.set (4, freq, 0, -3.0103, sr); l2.set (4, freq, 0, -3.0103, sr); h1.set (3, freq, 0, -3.0103, sr); h2.set (3, freq, 0, -3.0103, sr);
    }
    inline void split (int ch, float x, float& lo, float& hi) { lo = l2.process (ch, l1.process (ch, x)); hi = h2.process (ch, h1.process (ch, x)); }
};

inline float mkupCancel (float t, float r, float k) { (void) t; (void) r; (void) k; return 0.f; } /* kompresor C++ tidak punya makeup otomatis seperti Web Audio */

struct DeEsser
{
    double sr = 48000; Xover xo; Compressor comp; std::vector<float> hl, hr;
    void prepare (double s, int maxBlock) { sr = s; xo.reset(); comp.prepare (s); hl.assign ((size_t) std::max (maxBlock, 1), 0.f); hr = hl; }
    void process (float* l, float* r, int n, float amountPct, float freq, float relMs, bool listen, float& grMin)
    {
        if ((int) hl.size() < n) { hl.resize ((size_t) n); hr.resize ((size_t) n); }
        xo.set (freq, sr);
        for (int i = 0; i < n; ++i)
        {
            float lo, hi; xo.split (0, l[i], lo, hi); l[i] = lo; hl[(size_t) i] = hi;
            xo.split (1, r[i], lo, hi); r[i] = lo; hr[(size_t) i] = hi;
        }
        const float a = amountPct / 100.f, t = -14.f - a * 34.f, ratio = 4.f + a * 12.f;
        float ip = 0, op = 0, gr = 0;
        comp.process (hl.data(), hr.data(), n, t, ratio, 2.f, relMs, 3.f, 0.f, ip, op, gr);
        grMin = std::min (grMin, gr);
        for (int i = 0; i < n; ++i)
        {
            l[i] = (listen ? 0.f : l[i]) + hl[(size_t) i];
            r[i] = (listen ? 0.f : r[i]) + hr[(size_t) i];
        }
    }
};

struct Multiband
{
    double sr = 48000; Xover x1, x2, x3, a1, a3; Compressor cmp[4]; std::vector<float> bl[4], br[4];
    void prepare (double s, int maxBlock)
    {
        sr = s; x1.reset(); x2.reset(); x3.reset(); a1.reset(); a3.reset();
        for (int k = 0; k < 4; ++k) { cmp[k].prepare (s); bl[k].assign ((size_t) std::max (maxBlock, 1), 0.f); br[k] = bl[k]; }
    }
    /* t,r,g: array 4 nilai; f1<f2<f3 */
    void process (float* l, float* r, int n, const float* t, const float* rt, const float* g, float f1, float f2, float f3, float* grOut)
    {
        if ((int) bl[0].size() < n) for (int k = 0; k < 4; ++k) { bl[k].resize ((size_t) n); br[k].resize ((size_t) n); }
        x1.set (f1, sr); a1.set (f1, sr); x2.set (f2, sr); x3.set (f3, sr); a3.set (f3, sr);
        for (int i = 0; i < n; ++i)
            for (int ch = 0; ch < 2; ++ch)
            {
                const float x = ch ? r[i] : l[i];
                float lo2, hi2, a, b, c, d, u, v;
                x2.split (ch, x, lo2, hi2);
                a3.split (ch, lo2, u, v); const float lo2c = u + v;      /* penyelaras fasa untuk jalur bawah */
                x1.split (ch, lo2c, a, b);
                a1.split (ch, hi2, u, v); const float hi2c = u + v;      /* penyelaras fasa untuk jalur atas */
                x3.split (ch, hi2c, c, d);
                float* B0 = ch ? br[0].data() : bl[0].data(); B0[i] = a;
                (ch ? br[1] : bl[1])[(size_t) i] = b; (ch ? br[2] : bl[2])[(size_t) i] = c; (ch ? br[3] : bl[3])[(size_t) i] = d;
            }
        for (int i = 0; i < n; ++i) { l[i] = 0.f; r[i] = 0.f; }
        for (int k = 0; k < 4; ++k)
        {
            float ip = 0, op = 0, gr = 0;
            cmp[k].process (bl[k].data(), br[k].data(), n, t[k], rt[k], 10.f, 120.f, 6.f, g[k], ip, op, gr);
            grOut[k] = std::min (grOut[k], gr);
            for (int i = 0; i < n; ++i) { l[i] += bl[k][(size_t) i]; r[i] += br[k][(size_t) i]; }
        }
    }
};

struct DLine
{
    std::vector<float> b; int w = 0, N = 1;
    void prepare (int n) { N = std::max (n, 4); b.assign ((size_t) N, 0.f); w = 0; }
    inline void push (float x) { b[(size_t) w] = x; if (++w >= N) w = 0; }
    inline float read (float d) const /* d sampel (pecahan) di belakang posisi tulis */
    {
        d = std::max (1.f, std::min (d, (float) (N - 2)));
        float p = (float) w - d; if (p < 0) p += (float) N;
        const int i0 = (int) p; const float fr = p - (float) i0; const int i1 = i0 + 1 >= N ? 0 : i0 + 1;
        return b[(size_t) i0] * (1 - fr) + b[(size_t) i1] * fr;
    }
};

struct Chorus
{
    double sr = 48000; DLine dl[2][3]; float wetPrev[2] {0, 0}; double ph[3] {0, 0, 0};
    void prepare (double s) { sr = s; for (auto& c : dl) for (auto& d : c) d.prepare ((int) (0.06 * sr)); wetPrev[0] = wetPrev[1] = 0; ph[0] = ph[1] = ph[2] = 0; }
    void process (float* l, float* r, int n, float rate, float depthMs, float fbPct, float mixPct, int mode)
    {
        static const float B[4] = { .018f, .0025f, .015f, .008f };
        static const float V[4][3] = { {1, 0, 0}, {1, 0, 0}, {.6f, .6f, .6f}, {1, 0, 0} };
        static const double MUL[3] = { 1.0, 1.13, 0.87 };
        mode = std::max (0, std::min (3, mode));
        const float b = B[mode], amp = std::min (depthMs / 1000.f, b * 0.9f), fb = std::min (fbPct / 100.f, 0.85f), mix = mode == 3 ? 1.f : mixPct / 100.f;
        float* c[2] = { l, r };
        for (int i = 0; i < n; ++i)
        {
            float d[3];
            for (int k = 0; k < 3; ++k) { d[k] = (float) ((b + std::sin (2 * 3.14159265358979323846 * ph[k]) * amp) * sr); ph[k] += rate * MUL[k] / sr; if (ph[k] >= 1) ph[k] -= 1; }
            for (int ch = 0; ch < 2; ++ch)
            {
                const float x = c[ch][i];
                for (int k = 0; k < 3; ++k) dl[ch][k].push (x + fb * wetPrev[ch]);
                float wet = 0; for (int k = 0; k < 3; ++k) wet += V[mode][k] * dl[ch][k].read (d[k]);
                wetPrev[ch] = wet;
                c[ch][i] = x * (1 - mix) + wet * mix;
            }
        }
    }
};

struct Delay
{
    double sr = 48000; DLine dl[2]; Biquad lp, hp; float cur = -1; double ph = 0; float cLp = -1, cMode = -1; bool first = true;
    void prepare (double s) { sr = s; dl[0].prepare ((int) (3.2 * sr)); dl[1].prepare ((int) (3.2 * sr)); lp.reset(); hp.reset(); cur = -1; ph = 0; cLp = -1; first = true; hp.set (3, 100, 0, 1, sr); }
    void process (float* l, float* r, int n, float timeMs, float fbPct, float tone, float wobPct, float mixPct, int mode)
    {
        static const float TM[3] = { .8f, .5f, 1.f }, WR[3] = { .5f, 1.4f, .5f }, WD[3] = { 3.f, 1.5f, 2.f }; static const bool SAT[3] = { true, true, false };
        mode = std::max (0, std::min (2, mode));
        const float lpf = tone * TM[mode]; if (lpf != cLp) { cLp = lpf; lp.set (4, lpf, 0, 1, sr); }
        const float target = timeMs / 1000.f * (float) sr, fb = std::min (fbPct / 100.f, 0.95f), mix = mixPct / 100.f, wob = wobPct / 100.f * WD[mode] / 1000.f * (float) sr;
        if (first) { cur = target; first = false; }
        const float sm = (float) (1.0 - std::exp (-1.0 / (0.06 * sr))), inc = (float) (WR[mode] / sr), tn = std::tanh (1.4f);
        float* c[2] = { l, r };
        for (int i = 0; i < n; ++i)
        {
            cur += (target - cur) * sm; const float d = cur + std::sin (2 * 3.14159265358979323846f * (float) ph) * wob; ph += inc; if (ph >= 1) ph -= 1;
            for (int ch = 0; ch < 2; ++ch)
            {
                const float x = c[ch][i];
                float w = dl[ch].read (d); w = lp.process (ch, w); w = hp.process (ch, w);
                if (SAT[mode]) w = std::tanh (1.4f * w) / tn;
                dl[ch].push (x + fb * w);
                c[ch][i] = x * (1 - mix) + w * mix;
            }
        }
    }
};


/* ===================== TAHAP 4: Noise Reduction, Loudness ===================== */

/* Noise Reduction = 8 band (80 Hz..10.2 kHz). Tiap band dipantau; di bawah ambang noise-nya, band diredam sebesar "Reduction". */
struct NoiseRed
{
    double sr = 48000; Biquad bp[8], pk[8]; float env[8] {}, ctl[8] {}, level[8] {}; int blockCount = 0;
    static constexpr float FR[8] = { 80, 160, 320, 640, 1280, 2560, 5120, 10240 };
    void prepare (double s)
    {
        sr = s; for (int k = 0; k < 8; ++k) { bp[k].reset(); pk[k].reset(); bp[k].set (6, FR[k], 0, 1.4, sr); env[k] = 0; ctl[k] = 1; level[k] = 0; pk[k].set (0, FR[k], 0, 1.4, sr); }
    }
    void process (float* l, float* r, int n, const float* nth, float sens, float reduceDb, float atkMs, float relMs, float* peaks)
    {
        const float ac = (float) (1.0 - std::exp (-1.0 / (std::max (atkMs * 0.0005, 1.0e-5) * sr)));
        const float rc = (float) (1.0 - std::exp (-1.0 / (std::max (relMs / 3500.0, 1.0e-5) * sr)));
        for (int k = 0; k < 8; ++k)
        {
            const float thr = dbToLin (nth[k] + sens);
            for (int i = 0; i < n; ++i)
            {
                const float a = std::fabs (bp[k].process (0, l[i])), b = std::fabs (bp[k].process (1, r[i])), lv = std::max (a, b);
                peaks[k] = std::max (peaks[k], lv);
                const float t = clampf ((lv / thr - 0.9f) / 0.2f, 0.f, 1.f);
                env[k] += (t - env[k]) * (t > env[k] ? 1.0f : rc);   /* naik langsung, turun mengikuti release */
                ctl[k] += ((env[k] > 0.02f ? 1.f : 0.f) - ctl[k]) * ac;
            }
            pk[k].set (0, FR[k], -reduceDb * (1.f - ctl[k]), 1.4, sr);
        }
        for (int k = 0; k < 8; ++k)
            for (int i = 0; i < n; ++i) { l[i] = pk[k].process (0, l[i]); r[i] = pk[k].process (1, r[i]); }
    }
};
constexpr float NoiseRed::FR[8];

/* Pengukur loudness (ITU-R BS.1770 / EBU R128): K-weighting, blok 100 ms; penggabungan/gating dikerjakan di UI (kode web yang sama) */
struct LoudMeter
{
    double sr = 48000; Biquad sh, hp; double acc = 0; long cnt = 0; float tp = 0; float h[2][4] {};
    void prepare (double s) { sr = s; sh.reset(); hp.reset(); sh.set (2, 1681.97, 3.9998, 1, sr); hp.set (3, 38.135, 0, -6, sr); acc = 0; cnt = 0; tp = 0; for (auto& c : h) for (auto& v : c) v = 0; }
    static inline float cr (const float* a, float t) /* Catmull-Rom antara a[1] dan a[2] */
    { return 0.5f * (2 * a[1] + (-a[0] + a[2]) * t + (2 * a[0] - 5 * a[1] + 4 * a[2] - a[3]) * t * t + (-a[0] + 3 * a[1] - 3 * a[2] + a[3]) * t * t * t); }
    template <class F> void process (const float* l, const float* r, int n, F&& onBlock)
    {
        const float* c[2] = { l, r };
        for (int i = 0; i < n; ++i)
        {
            const float a = hp.process (0, sh.process (0, l[i])), b = hp.process (1, sh.process (1, r[i]));
            acc += (double) a * a + (double) b * b; ++cnt;
            if (cnt >= (long) (sr * 0.1)) { onBlock ((float) (acc / (double) cnt)); acc = 0; cnt = 0; }
            for (int ch = 0; ch < 2; ++ch)
            {
                float* q = h[ch]; q[0] = q[1]; q[1] = q[2]; q[2] = q[3]; q[3] = c[ch][i];
                tp = std::max (tp, std::fabs (q[3]));
                for (int f = 1; f < 4; ++f) tp = std::max (tp, std::fabs (cr (q, 0.25f * (float) f)));
            }
        }
    }
};

} // namespace rey

// Throatz, the machines that borrow the voice. All of them listen to the voice after Pitch, Formant and TIME, so those
// knobs reach them too.
//
//   Carrier   up to five notes from band-limited waves, two detuned sets (left and right), sub and noise
//   Vocoder   8 to 24 bands: how loud the voice is in each band opens the same band of the carrier
//   Tract     linear prediction at about 12 kHz: twelve reflection coefficients describe the shape of the mouth every 5 ms.
//             Three mouths use it: the TALK BOX (carrier through the mouth, smooth), the COMPUTER (a buzz or noise, the
//             shape held and rounded to a few bits, like a speech chip) and the WHISPER (only air)
//   Ride      keeps each machine as loud as the voice that drives it
// SPDX-License-Identifier: MIT
#pragma once
#include "th_dsp.h"

namespace th {

typedef float v4 __attribute__((vector_size(16)));
constexpr int NV = NB / 4;
inline v4 all4(float x) { return v4{x, x, x, x}; }
inline float sum4(v4 x) { return x[0] + x[1] + x[2] + x[3]; }

struct BankBP {                      // two band-pass filters in a row for each band, four bands at a time
    v4 a1[NV], b1[NV], a2[NV], b2[NV], g[NV], k[NV], d[NV];
    BankBP() { clear(); for (int i = 0; i < NV; i++) { g[i] = all4(0.1f); k[i] = all4(0.3f); d[i] = all4(0.9f); } }
    void clear() { for (int i = 0; i < NV; i++) a1[i] = b1[i] = a2[i] = b2[i] = all4(0); }
    void tune(int b, float hz, float q, float sr) {
        const float w = std::tan(kPi * clampf(hz, 30.0f, 0.44f * sr) / sr), kk = 1.0f / q;
        g[b >> 2][b & 3] = w; k[b >> 2][b & 3] = kk; d[b >> 2][b & 3] = 1.0f / (1.0f + w * (w + kk));
    }
    inline v4 run(int i, v4 x) {
        v4 hp = (x - (g[i] + k[i]) * a1[i] - b1[i]) * d[i], v = g[i] * hp, bp = v + a1[i];
        a1[i] = v + bp; v = g[i] * bp; v4 lp = v + b1[i]; b1[i] = v + lp;
        x = bp * k[i];
        hp = (x - (g[i] + k[i]) * a2[i] - b2[i]) * d[i]; v = g[i] * hp; bp = v + a2[i];
        a2[i] = v + bp; v = g[i] * bp; lp = v + b2[i]; b2[i] = v + lp;
        return bp * k[i];
    }
};

struct Ride {                        // slow loudness match: how much to turn a machine up so that it is as loud as its voice
    float a = 0, b = 0, g = 1;
    void clear() { a = b = 0; g = 1; }
    float step(float voice, float machine, float c, float most) {
        a += c * (voice - a); b += c * (machine - b);
        if (a > 1e-7f && b > 1e-10f) { const float to = clampf(std::sqrt(a / b), 0.02f, most); g += 0.25f * (to - g); }
        return g;
    }
};

struct RobotCtl {
    float vocode = 0, talk = 0, comp = 0, whisp = 0;
    float hz = 130;                 // the note followed
    int notes = 1; float st[5] = {0, 0, 0, 0, 0};       // the chord, in semitones over hz
    int wave = 0; float det = 0.1f, sub = 0.04f, noise = 0.006f;
    int bands = 24; float shift = 1, ring = 0.4f, hiss = 0.5f, rise = 3, fall = 25, tilt = 0, wide = 0.5f;
    float tbite = 0.5f, tdrive = 0.3f, tmouth = 1;
    float crate = 30, cflat = 0.6f, cbuzz = 0.6f; int cbits = 4;
    float wmouth = 1, wtone = 0, wair = 0.4f;
    float rot = 0;                  // BENT
};

struct Carrier {
    float ph[2][5] = {{0}}, subPh = 0, hz = 0; uint32_t rng = 99;
    void clear() { for (auto& a : ph) for (int i = 0; i < 5; i++) a[i] = 0.13f * i + (&a == ph ? 0 : 0.37f); subPh = 0; hz = 0; }
    void run(const RobotCtl& c, float sr, float* L, float* R, int n) {
        if (hz <= 0) hz = c.hz;
        const float h0 = hz; hz += (c.hz - hz) * std::min(1.0f, n / (0.012f * sr));
        std::fill(L, L + n, 0.0f); std::fill(R, R + n, 0.0f);
        const Tables& tb = tables();
        const int w = c.wave == 1 ? W_SAW : c.wave == 2 ? W_BUZZ : c.wave == 3 ? W_ORGAN : W_SAW;
        const float amp = 1.0f / std::sqrt(float(c.notes));
        for (int s = 0; s < 2; s++) {
            float* o = s ? R : L;
            for (int v = 0; v < c.notes; v++) {
                const float ratio = std::exp2((c.st[v] + (s ? 1 : -1) * c.det * (0.5f + 0.12f * v)) / 12);
                float inc = clampf(h0 * ratio / sr, 1e-5f, 0.45f); const float inc1 = clampf(hz * ratio / sr, 1e-5f, 0.45f), di = (inc1 - inc) / n;
                const float* t = tb.at(w, Tables::level(std::max(inc, inc1)));
                float p = ph[s][v];
                for (int i = 0; i < n; i++) {
                    p += inc; inc += di; if (p >= 1) p -= 1;
                    const float x = p * TN; const int k = int(x); float y = t[k] + (x - k) * (t[k + 1] - t[k]);
                    if (c.wave == 1) { float q = p + 0.32f; if (q >= 1) q -= 1; const float x2 = q * TN; const int k2 = int(x2); y -= t[k2] + (x2 - k2) * (t[k2 + 1] - t[k2]); }   // two saws make a pulse
                    o[i] += amp * y;
                }
                ph[s][v] = p;
            }
        }
        const float si = 0.5f * hz / sr;
        for (int i = 0; i < n; i++) {
            subPh += si; if (subPh >= 1) subPh -= 1;
            const float b = c.sub * 1.4f * fastSin(subPh), z = c.noise * 0.6f * polar(rng);
            L[i] += b + z; R[i] += b + z;
        }
    }
};

struct Vocoder {
    BankBP in, l, r; v4 env[NV]; float w[NB] = {0}; int bands = 0; float shift = 0, ring = -1, tilt = -9, sr = 0; Ride ride; float fade = 0;
    void clear() { in.clear(); l.clear(); r.clear(); for (auto& e : env) e = all4(0); ride.clear(); fade = 0; }
    void tune(const RobotCtl& c, float fs) {
        const float want = c.shift;
        if (bands == c.bands && std::fabs(shift - want) < 1e-4f && ring == c.ring && tilt == c.tilt && sr == fs) return;
        if (bands != c.bands || sr != fs) { clear(); }
        bands = c.bands; shift = want; ring = c.ring; tilt = c.tilt; sr = fs;
        const float lo = 95, hi = std::min(9200.0f, 0.4f * fs), step = std::log2(hi / lo) / (bands - 1);
        const float q = 1.0f / (2 * std::sinh(0.3466f * step)), qs = q * (0.55f + 1.9f * ring * ring);
        for (int b = 0; b < NB; b++) {
            const bool on = b < bands;
            const float hz = on ? lo * std::exp2(step * b) : 100.0f, out = hz * shift;
            in.tune(b, hz, q * 0.8f, fs); l.tune(b, out, qs, fs); r.tune(b, out, qs, fs);
            w[b] = on && out < 0.42f * fs ? std::exp2(tilt * (b / (bands - 1.0f) - 0.5f) * 5.0f) : 0.0f;
        }
    }
    void run(const RobotCtl& c, const float* x, const float* cl, const float* cr, float* L, float* R, int n, float fs, float peak) {
        tune(c, fs);
        const v4 up = all4(1 - std::exp(-1.0f / (0.001f * c.rise * fs))), dn = all4(1 - std::exp(-1.0f / (0.001f * c.fall * fs)));
        const int nv = bands / 4;
        v4 ww[NV];
        for (int i = 0; i < nv; i++) for (int j = 0; j < 4; j++) {
            float g = w[i * 4 + j];
            if (c.rot > 0) { const uint32_t h = hash32(uint32_t(i * 4 + j) * 977u); if (float(h >> 24) / 256.0f < c.rot * 0.7f) g *= (h & 1) ? 2.2f : 0.05f; }   // Bit Rot: bands that are stuck or gone
            ww[i][j] = g;
        }
        float a = 0, b = 0;
        for (int s = 0; s < n; s++) {
            const v4 m = all4(x[s]), xl = all4(cl[s]), xr = all4(cr[s]);
            v4 ol = all4(0), orr = all4(0);
            for (int i = 0; i < nv; i++) {
                v4 y = in.run(i, m); y = y < 0 ? -y : y;
                const v4 d = y - env[i];
                env[i] += (d > 0 ? up : dn) * d;
                const v4 g = env[i] * ww[i];
                ol += l.run(i, xl) * g; orr += r.run(i, xr) * g;
            }
            const float ql = sum4(ol), qr = sum4(orr), mid = 0.5f * (ql + qr), sd = 0.5f * (ql - qr) * 2 * c.wide;
            L[s] = mid + sd; R[s] = mid - sd; a += x[s] * x[s]; b += 0.5f * (L[s] * L[s] + R[s] * R[s]);
        }
        (void)peak;
        const float g0 = ride.g * fade, g1 = ride.step(a / n, b / n, std::min(1.0f, n / (0.12f * fs)), 400.0f);
        fade += std::min(1.0f, n / (0.02f * fs)) * (1 - fade);
        for (int s = 0; s < n; s++) { const float g = lerp(g0, g1 * fade, float(s + 1) / n); L[s] *= g; R[s] *= g; }
    }
};

struct Tract {
    static constexpr int P = 12, N = 256, HOP = 64;
    float ring[N] = {0}, win[N]; int w = 0, hop = 0, phase = 0, div = 4; float sr = 48000;
    Coef cAA; Svf dn[3], up[3], cdn[3], shine;
    float pre = 0, k[P] = {0}, gain = 0;                               // the mouth just measured
    struct Mouth { float k[P + 1] = {0}, b[P + 1] = {0}, g = 0, de = 0;
        void clear() { std::memset(this, 0, sizeof *this); }
        inline float run(float e) {
            float f = e * g;
            for (int i = P; i >= 1; i--) { f -= k[i] * b[i - 1]; b[i] = b[i - 1] + k[i] * f; }
            b[0] = f = clampf(f, -4.0f, 4.0f);
            de = f + 0.80f * de;                                       // undo the pre-emphasis
            return de;
        }
    } talk, comp, whisp;
    Ride rt, rc, rw;
    float buzz = 0, hold = 0, ck[P + 1] = {0}, cg = 0; uint32_t rng = 4711; bool voiced = false; float compHz = 100, held = 0, air1 = 0;
    void prepare(float fs) {
        sr = fs; div = std::max(1, int(fs / 11025.0f + 0.3f)); cAA = coef(0.40f * fs / div, 0.62f, fs);
        for (int i = 0; i < N; i++) win[i] = float(0.5 - 0.5 * std::cos(2 * 3.14159265358979 * (i + 0.5) / N));
        clear();
    }
    void clear() {
        std::memset(ring, 0, sizeof ring); w = hop = phase = 0; pre = gain = buzz = hold = cg = held = air1 = 0;
        for (int i = 0; i < 3; i++) dn[i] = up[i] = cdn[i] = Svf{};
        shine = Svf{};
        for (float& x : k) x = 0;
        for (float& x : ck) x = 0;
        talk.clear(); comp.clear(); whisp.clear(); rt.clear(); rc.clear(); rw.clear();
    }
    void measure() {
        float x[N], r[P + 1];
        for (int i = 0; i < N; i++) x[i] = ring[(w + i) & (N - 1)] * win[i];
        for (int l = 0; l <= P; l++) { float s = 0; for (int i = l; i < N; i++) s += x[i] * x[i - l]; r[l] = s; }
        if (r[0] < 1e-6f) { gain = 0; return; }
        r[0] = r[0] * 1.0005f + 1e-7f;
        float a[P + 1] = {1}, e = r[0];
        for (int i = 1; i <= P; i++) {
            float s = r[i]; for (int j = 1; j < i; j++) s += a[j] * r[i - j];
            const float q = clampf(-s / e, -0.995f, 0.995f);
            float t[P + 1]; for (int j = 1; j < i; j++) t[j] = a[j] + q * a[i - j];
            for (int j = 1; j < i; j++) a[j] = t[j];
            a[i] = q; k[i - 1] = q; e *= 1 - q * q;
        }
        gain = std::sqrt(std::max(e, 0.0f) / (0.375f * N));
    }
    static float exaggerate(float q, float s) { if (s == 1) return q; const float z = 0.5f * std::log((1 + q) / (1 - q)) * s; return clampf(std::tanh(z), -0.995f, 0.995f); }
    // x: the voice; cL, cR: the carrier. Adds the three machines to L and R.
    void run(const RobotCtl& c, const float* x, const float* cL, const float* cR, float hz, bool isVoiced, float* L, float* R, int n) {
        float y[TICK] = {0}; const float drv = 1 + 9 * c.tdrive * c.tdrive;
        float va = 0, ta = 0, ca = 0, wa = 0; int m = 0;
        const float fs = sr / div;
        for (int i = 0; i < n; i++) {
            const float v = dn[2].low(cAA, dn[1].low(cAA, dn[0].low(cAA, x[i])));
            const float cc = cdn[1].low(cAA, cdn[0].low(cAA, 0.5f * (cL[i] + cR[i])));
            if (++phase < div) continue;
            phase = 0; m++;
            ring[w & (N - 1)] = v - 0.80f * pre; pre = v; w = (w + 1) & (N - 1);
            if (++hop >= HOP) {
                hop = 0; measure();
                hold += HOP / fs * c.crate;
                if (hold >= 1) {                                       // the chip takes a new picture of the mouth
                    hold -= std::floor(hold); held = gain; voiced = isVoiced;
                    if (isVoiced) compHz = hz;
                    const float steps = float(1 << c.cbits) * 0.5f;
                    for (int j = 0; j < P; j++) {                      // rounded in the arcsine, as the real ones did
                        float q = std::asin(clampf(k[j], -1.0f, 1.0f)) * (2 / kPi);
                        q = j < 8 || c.cbits > 3 ? (std::floor(q * steps) + 0.5f) / steps : 0.0f;
                        if (c.rot > 0) { rng = rng * 1664525u + 1013904223u; if (float(rng >> 24) / 256.0f < 0.45f * c.rot) q = -q; }
                        ck[j + 1] = clampf(std::sin(q * kPi * 0.5f), -0.97f, 0.97f);
                    }
                }
            }
            const float sm = 0.012f;
            va += v * v;
            float o = 0;
            if (c.talk > 0) {
                for (int j = 1; j <= P; j++) talk.k[j] += sm * (exaggerateCache[0][j] - talk.k[j]);
                talk.g += sm * (gain - talk.g);
                float e = cc * drv; e = e / (1 + std::fabs(e)) * 1.4f;
                const float hp = e - tl; tl = e;                       // bite: more of the edge of the wave
                const float t = talk.run(lerp(e * 0.6f, hp * 2.2f, c.tbite)); ta += t * t; o += c.talk * rt.g * t;
            }
            if (c.comp > 0) {
                for (int j = 1; j <= P; j++) comp.k[j] += 0.2f * (ck[j] - comp.k[j]);
                comp.g += 0.05f * (held - comp.g);
                const float f = clampf(lerp(compHz, 110.0f, c.cflat), 30.0f, 900.0f);
                buzz += f / fs; float e;
                if (buzz >= 1) { buzz -= 1; e = 1; } else e = 0;
                const float pulse = e * std::sqrt(fs / f), noise = 1.2f * polar(rng);
                e = voiced ? lerp(noise * 0.55f + 0.5f * pulse, pulse, c.cbuzz) : noise;
                const float t = comp.run(e); ca += t * t; o += c.comp * rc.g * t;
            }
            if (c.whisp > 0) {
                for (int j = 1; j <= P; j++) whisp.k[j] += 0.05f * (exaggerateCache[1][j] * 0.985f - whisp.k[j]);
                whisp.g += 0.05f * (gain - whisp.g);
                float e = polar(rng) * 1.7f; const float hi = e - air1; air1 = e; e = lerp(e, 0.7f * hi, clampf(0.5f + 0.5f * c.wtone, 0.0f, 1.0f));
                const float t = whisp.run(e); wa += t * t; o += c.whisp * rw.g * t;
            }
            y[i] = o * div;
            if (hop == 0) for (int j = 0; j < P; j++) { exaggerateCache[0][j + 1] = exaggerate(k[j], c.tmouth); exaggerateCache[1][j + 1] = exaggerate(k[j], c.wmouth); }
        }
        if (m) {
            const float q = std::min(1.0f, m / (0.12f * fs)); const float d = 1.0f / m;
            if (c.talk > 0) rt.step(va * d, ta * d, q, 30.0f);
            if (c.comp > 0) rc.step(va * d, ca * d, q, 12.0f);
            if (c.whisp > 0) rw.step(va * d * 0.35f, wa * d, q, 12.0f);
        }
        for (int i = 0; i < n; i++) {
            const float o = up[2].low(cAA, up[1].low(cAA, up[0].low(cAA, y[i])));
            L[i] += o; R[i] += o;
        }
    }
    float exaggerateCache[2][P + 1] = {{0}}, tl = 0;
};

}  // namespace th

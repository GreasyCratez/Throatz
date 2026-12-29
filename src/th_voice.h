// Throatz, the throat: hears the pitch of a voice, marks every beat of its vocal cords and sings those beats again at any
// pitch, with any size of throat.
//
//   Ear      a 12 kHz copy of the voice, normalised autocorrelation every 5 ms -> period, how voiced it is, how much S
//   Marks    one per vocal cord beat, found in the full-rate sound next to where the ear says it should be (best match
//            with the beat before, leaning towards the loudest point so the marks stay on the beats)
//   Singer   plays one two-beat grain per beat (Hann, so grains one beat apart add up to the original). How far apart the
//            grains are is the pitch; how fast each is read is the size of the throat (formants). Breath and S sounds have no
//            beat: they are played in short grains with a random start, so they never turn into a tone.
//
// All times are ring times (samples written since the last clear). Nothing allocates after prepare().
// SPDX-License-Identifier: MIT
#pragma once
#include "th_dsp.h"

namespace th {

constexpr int kRing = 1 << 18, kMask = kRing - 1, kMarks = 4096;
constexpr float kLatency = 0.015f;                     // the voice comes out this much later, the dry sound with it

struct Mark { double at = 0; float T = 300, voiced = 0, hiss = 0; };

struct Ear {
    static constexpr int N = 1024, HOP = 64;
    float ring[N] = {0}, z[4] = {0};
    int w = 0, hop = 0, bad = 0, div = 4;
    float sr = 48000, period = 300, clarity = 0; bool voiced = false;
    float hiEnv = 0, allEnv = 0, hpLast = 0, hiss = 0;
    Svf lp1, lp2, lp3; Coef cLp; int phase = 0;
    float d4[64]; int d4n = 0;                         // the 12 kHz samples made in the last tick (unused by the ear itself)
    void clear() { std::memset(ring, 0, sizeof ring); w = hop = bad = 0; period = 0.006f * sr; clarity = 0; voiced = false; hiEnv = allEnv = hpLast = hiss = 0; lp1 = lp2 = lp3 = Svf{}; phase = 0; }
    void prepare(float fs) { sr = fs; div = std::max(1, int(fs / 11025.0f + 0.3f)); cLp = coef(850.0f, 0.6f, fs); clear(); }

    void feed(const float* x, int n) {
        const float c = 1 - std::exp(-n / (0.006f * sr));
        float hi = 0, all = 0;
        for (int i = 0; i < n; i++) {
            const float d = x[i] - hpLast; hpLast = x[i];                      // a first difference: +6 dB per octave
            hi += d * d; all += x[i] * x[i];
            const float y = lp2.low(cLp, lp1.low(cLp, x[i]));
            if (++phase >= div) { phase = 0; ring[w & (N - 1)] = y; w++; if (++hop >= HOP) { hop = 0; detect(); } }
        }
        hiEnv += c * (hi / n - hiEnv); allEnv += c * (all / n - allEnv);
        // the slope of the spectrum: vowels have little left after a difference, S keeps nearly everything
        const float q = hiEnv / (allEnv + 1e-9f) * (sr / 48000.0f) * (sr / 48000.0f);
        hiss = allEnv > 1e-8f ? sat((q - 0.12f) * 4.0f) : 0.0f;
    }
    void detect() {
        const float fs = sr / div;
        const int W = 224, lo = std::max(6, int(fs / 900)), hi = std::min(248, int(fs / 62));
        float buf[640] __attribute__((aligned(16)));
        const int len = W + hi + 2;
        for (int i = 0; i < len; i++) buf[i] = ring[(w - len + i) & (N - 1)];
        // x[0..W) against x[lag..lag+W)
        float e0 = 1e-9f, e1 = 1e-9f;
        for (int i = 0; i < W; i++) e0 += buf[i] * buf[i];
        if (e0 < 224 * 1e-7f) { lose(); return; }
        float r[256];
        for (int i = 0; i < W; i++) { const float v = buf[i + lo - 1]; e1 += v * v; }
        for (int lag = lo - 1; lag <= hi + 1; lag++) {
            typedef float v4u __attribute__((vector_size(16), aligned(4)));
            v4u s = {0, 0, 0, 0};
            const float* b = buf + lag;
            for (int i = 0; i < W; i += 4) s += *reinterpret_cast<const v4u*>(buf + i) * *reinterpret_cast<const v4u*>(b + i);
            r[lag - lo + 1] = 2 * (s[0] + s[1] + s[2] + s[3]) / (e0 + e1);
            e1 += buf[lag + W] * buf[lag + W] - buf[lag] * buf[lag];
            if (e1 < 1e-9f) e1 = 1e-9f;
        }
        const int n = hi - lo + 1;
        // the hill round lag 0 belongs to every sound: skip it, then the first hill nearly as high as the highest
        int from = 1; while (from < n && r[from] > 0.0f && r[from] <= r[from - 1]) from++;
        auto top = [&](int i) { const float a = r[i - 1], b = r[i], c = r[i + 1], den = a - 2 * b + c; return den < -1e-6f ? b - 0.125f * (a - c) * (a - c) / den : b; };   // the height between the samples
        float best = 0; for (int i = from; i <= n; i++) if (r[i] > r[i - 1] && r[i] >= r[i + 1]) best = std::max(best, top(i));
        const float now = period / div;
        int at = -1;
        for (int i = from; i <= n; i++) {
            if (!(r[i] > r[i - 1] && r[i] >= r[i + 1])) continue;
            const float lag = float(i + lo - 1), bonus = voiced && std::fabs(lag / now - 1) < 0.15f ? 0.015f : 0.0f;
            if (top(i) + bonus >= 0.978f * best) { at = i; break; }
        }
        clarity = at < 0 ? 0 : r[at];
        if (at < 0 || clarity < (voiced ? 0.52f : 0.68f)) { lose(); return; }
        const float a = r[at - 1], b = r[at], c = r[at + 1], den = a - 2 * b + c;
        const float p = (at + lo - 1 + (std::fabs(den) > 1e-6f ? clampf(0.5f * (a - c) / den, -0.5f, 0.5f) : 0.0f)) * div;
        // a sudden leap has to be seen twice before it is believed
        if (voiced && std::fabs(p / period - 1) > 0.3f && bad < 2) { bad++; return; }
        bad = 0; period = p; voiced = true;
    }
    void lose() { if (voiced && bad < 1) { bad++; return; } bad = 0; voiced = false; }
};

struct Throat {                       // the ring, the marks and the ear
    gc::Twin<float> ring, soft, side;        // two copies: a preset pick swaps them, it wipes nothing
    std::vector<Mark> marks;
    int64_t head = 0; int count = 0;                       // samples written; marks made
    float sr = 48000, polarity = 1; Ear ear; Coef cSoft; Svf sSoft;
    double lastVoiced = 0;

    void prepare(float fs) {
        sr = fs;
        if (ring.empty()) { ring.assign(kRing, 0.0f); soft.assign(kRing, 0.0f); side.assign(kRing, 0.0f); marks.assign(kMarks, Mark{}); }
        cSoft = coef(1100.0f, 0.6f, fs);
        ear.prepare(fs);
        clear();
    }
    void clear() {
        for (auto* b : { &ring, &soft, &side }) b->clear(kRing / 2);      // head starts there, below
        // a little history of silence, so nothing ever asks for a time before the beginning
        head = kRing / 2; count = 0; ear.clear(); sSoft = Svf{}; lastVoiced = double(head);
        for (int i = 0; i < 8; i++) { Mark m; m.at = double(head) - (8 - i) * 0.006 * sr; m.T = 0.006f * sr; marks[size_t(count++)] = m; }
    }
    void write(const float* mid, const float* sd, int n) {
        for (auto* b : { &ring, &soft, &side }) b->tend(n);
        for (int i = 0; i < n; i++) {
            const size_t q = size_t((head + i) & kMask);
            ring[q] = mid[i]; side[q] = sd[i]; soft[q] = sSoft.low(cSoft, mid[i]);
        }
        head += n;
        ear.feed(mid, n);
        extend();
    }
    const Mark& mark(int i) const { return marks[size_t(i & (kMarks - 1))]; }
    float at(int64_t i) const { return ring[size_t(i & kMask)]; }

    void extend() {
        for (int guard = 0; guard < 64; guard++) {
            const Mark& m = mark(count - 1);
            Mark next;
            next.hiss = ear.hiss;
            if (!ear.voiced) {
                const float U = 0.006f * sr;
                if (m.at + U * 1.4 > double(head)) return;
                next.at = m.at + U; next.T = U; next.voiced = 0;
            } else {
                const float T = clampf(ear.period, 24.0f, 0.02f * sr);
                if (m.at + 1.35 * T + 4 > double(head)) return;
                const int64_t base = int64_t(m.at);
                const float frac = float(m.at - double(base));
                double d;
                if (m.voiced < 0.5f) {                                   // the first beat: the highest or the deepest point ahead
                    float hi = 0, lo = 0; int hiAt = int(T), loAt = int(T);
                    for (int i = int(0.3f * T); i < int(1.3f * T); i++) { const float v = soft[size_t((base + i) & kMask)]; if (v > hi) { hi = v; hiAt = i; } if (v < lo) { lo = v; loAt = i; } }
                    polarity = hi >= -lo ? 1.0f : -1.0f;
                    d = polarity > 0 ? hiAt : loAt;
                } else d = match(base, T) ;
                next.at = double(base) + frac + d;
                next.T = m.voiced < 0.5f ? T : float(clampf(float(d), 0.7f * T, 1.3f * T)); next.voiced = 1;
                lastVoiced = next.at;
            }
            marks[size_t(count & (kMarks - 1))] = next; count++;
        }
    }
    // The distance to the next beat: where the sound looks most like it did at this beat.
    double match(int64_t base, float T) {
        const int d0 = int(0.80f * T), d1 = int(1.20f * T) + 1, half = int(0.36f * T), ahead = int(0.12f * T);
        const int hop = std::max(1, (half + ahead) / 40), step = T > 160 ? 2 : 1;
        float top = 1e-6f;
        for (int d = d0; d <= d1; d += step) top = std::max(top, polarity * soft[size_t((base + d) & kMask)]);
        auto score = [&](int d) {
            float ab = 0, aa = 1e-9f, bb = 1e-9f;
            for (int j = -half; j <= ahead; j += hop) { const float a = at(base + j), b = at(base + d + j); ab += a * b; aa += a * a; bb += b * b; }
            const float lean = polarity * soft[size_t((base + d) & kMask)] / top, off = d / T - 1;
            return ab / std::sqrt(aa * bb) + 0.22f * lean - 1.2f * off * off;
        };
        int best = int(T); float bs = -9;
        for (int d = d0; d <= d1; d += step) { const float s = score(d); if (s > bs) { bs = s; best = d; } }
        if (step > 1) for (int d : {best - 1, best + 1}) { const float s = score(d); if (s > bs) { bs = s; best = d; } }
        const float a = score(best - 1), c = score(best + 1), den = a - 2 * bs + c;
        return best + (den < -1e-6f ? clampf(0.5f * (a - c) / den, -0.5f, 0.5f) : 0.0f);
    }
    // the last mark not after t, and not one whose space has been written over
    int find(double t) const {
        int hi = count - 1, lo = std::max(0, count - kMarks + 2);
        while (lo < hi) { const int mid = (lo + hi + 1) >> 1; if (mark(mid).at <= t) lo = mid; else hi = mid - 1; }
        return lo;
    }
    int nearest(double t) const { const int i = find(t); return i + 1 < count && mark(i + 1).at - t < t - mark(i).at ? i + 1 : i; }
};

// One throat singing. Everything that can change is read when a grain starts, so nothing ever steps inside one.
struct Sing {
    float note = 0;            // semitones to add to the voice's own pitch
    float hz = 0;              // > 0: this pitch instead
    float size = 1;            // how fast grains are read: > 1 a smaller throat
    float hiss = 1;            // S sounds
    float growl = 0, rasp = 0;
    double late = 0;           // samples behind
    int rom = 0;               // BENT
    float jumble = 0;
};
struct Warp { bool frozen = false; double freezeAt = 0; double base = 0, start = 0, slice = 0; float rate = 1; bool on = false; };   // where in the ring "now" is

struct Singer {
    struct Grain { double pos = 0; float inc = 1, t = 0, hl = 1, hr = 1, g = 0; bool on = false; };
    static constexpr int G = 14;
    Grain g[G];
    double next = 0;           // ring-independent clock time of the next grain's middle
    float lastT = 288; int flip = 0; uint32_t rng = 1; float voicedNow = 0;
    void clear(double now, uint32_t seed) { for (auto& x : g) x.on = false; next = now + 64; lastT = 288; flip = 0; rng = seed * 2654435761u + 12345u; voicedNow = 0; }

    template <bool FINE>
    void render(const Throat& th, const Warp& w, const Sing& s, double now, float* out, int n) {
        const double late = kLatency * th.sr + s.late;
        for (int guard = 0; guard < 24; guard++) {
            // where in the ring the next grain comes from
            double src;
            const double headNow = double(th.head);                       // everything before this is there already
            if (w.frozen) src = w.freezeAt + 0.004 * th.sr * hashBi(uint32_t(int64_t(next) >> 11) * 31u + (rng & 7u)) - s.late * 0.3;
            else if (w.on) { double run = next - w.start; if (w.slice > 1) run -= w.slice * std::floor(run / w.slice); src = w.base + run * w.rate - late; }
            else src = headNow + (next - (now + n)) - late;
            if (s.jumble > 0 && 0.5f * (1 + polar(rng)) < s.jumble * 0.6f) src -= (0.02f + 0.4f * 0.5f * (1 + polar(rng))) * th.sr;
            src = std::max(src, headNow - kRing + 3.0 * 0.02 * th.sr + 8192);
            int mi = th.nearest(src);
            const Mark* m = &th.mark(mi);
            const bool voiced = m->voiced > 0.5f;
            float T = m->T, hop, inc, gain = 1;
            if (voiced) {                                                  // smooth the period over a few beats
                float sum = 0; int k = 0;
                for (int j = mi; j > mi - 4 && j >= 0; j--) { if (th.mark(j).voiced < 0.5f) break; sum += th.mark(j).T; k++; }
                const float mean = sum / k;
                const float ratio = s.hz > 0 ? s.hz * mean / th.sr : std::exp2(s.note / 12);
                hop = clampf(mean / clampf(ratio, 0.05f, 16.0f), 12.0f, 0.06f * th.sr);
                inc = s.size;
                gain = std::sqrt(clampf(hop / mean * inc, 0.05f, 8.0f));
                if (s.growl > 0) gain *= flip & 1 ? 1 - 0.92f * s.growl : 1 + 0.35f * s.growl;
                if (s.rasp > 0) { hop *= 1 + 0.32f * s.rasp * polar(rng); gain *= 1 + 0.7f * s.rasp * polar(rng); }
            } else {
                // no beat: noise passes at its own height, but a drum or a chord without one clear pitch moves by plain grains
                const float move = s.hz > 0 ? 0.0f : s.note * (1 - m->hiss);
                inc = s.size * std::exp2(move / 12);
                T = 0.011f * th.sr;
                hop = T / std::max(0.5f, inc) * (1 + 0.10f * polar(rng));
                gain = lerp(1.0f, s.hiss, m->hiss) * std::sqrt(clampf(hop * inc / T, 0.3f, 2.0f));
            }
            if (s.rom == 1) hop *= (flip & 3) < 2 ? 1.5f : 0.75f;                       // Twins: two throats take turns
            double centre = voiced ? m->at : src + (s.size == 1 && s.note == 0 ? 0.0 : T * 0.25 * polar(rng));
            float span = std::min(T, 7.0f * hop * inc * 0.5f);
            float hl = span / inc, hr = hl;
            double mid = next;
            if (voiced && s.note == 0 && s.hz <= 0 && !w.on && !w.frozen) {      // nothing to change: fall in step with the original, so Mix does not comb
                double e = (now + n) - headNow + m->at + late - next; e -= T * std::floor(e / T + 0.5);      // the newest beat may not be marked yet
                mid += clampf(float(e), -0.12f * T, 0.12f * T);
            }
            double start = mid - hl;
            if (start >= now + n) return;                                  // not yet
            if (start < now) { hl = float(mid - now); start = now; if (hl < 6) { mid = now + 6; hl = 6; } }
            // the whole grain has to have been heard by the time it is read: else the beat before
            const double have = headNow - (now + n - start) * (w.frozen ? 0 : 1);
            for (int q = 0; q < 6; q++) {
                const double lastRead = centre + hr * inc;                 // read at start + hl + hr
                const double then = w.frozen ? headNow : have + hl + hr;
                const double startRead = centre;                           // and the middle at start + hl
                if (lastRead <= then - 2 && startRead <= (w.frozen ? headNow : have + hl) - 2 && centre - hl * inc <= have - 2) break;
                if (voiced && mi > 1) { mi--; centre = th.mark(mi).at; } else centre -= T * 0.5;
            }
            Grain* f = nullptr;
            for (auto& x : g) if (!x.on) { f = &x; break; }
            if (f) {
                f->on = true; f->inc = inc; f->hl = hl; f->hr = hr; f->g = gain; f->t = -float(start - now);
                f->pos = centre - hl * inc;
                if (s.rom == 2) { f->pos = centre + hl * inc; f->inc = -inc; if (f->pos > have - 2) f->pos = have - 2; }     // Inside Out: every beat backwards
            }
            voicedNow = voiced ? 1.0f : 0.0f; lastT = hop; flip++;         // only a grain that is really sung counts
            next = mid + hop;
        }
        (void)out;
    }
    template <bool FINE>
    void play(const Throat& th, float* out, int n) {
        const float* r = &th.ring[0];
        for (auto& x : g) {
            if (!x.on) continue;
            int i = 0;
            float t = x.t;
            if (t < 0) { i = std::min(n, int(std::ceil(-t))); t += i; }
            const float end = x.hl + x.hr, ihl = 1 / x.hl, ihr = 1 / x.hr;
            const double p0 = x.pos + double(t) * x.inc;
            const int64_t base = int64_t(std::floor(p0));
            float ph = float(p0 - double(base));
            const int stop = std::min(n, i + std::max(0, int(end - t) + 1));
            for (; i < stop; i++, t += 1, ph += x.inc) {
                const float u = clampf(t < x.hl ? t * ihl : (end - t) * ihr, 0.0f, 1.0f), win = u * u * (3 - 2 * u);
                const int k = int(std::floor(ph)); const float q = ph - k;
                const int64_t b = base + k;
                float y;
                if (FINE) {
                    const float a = r[(b - 1) & kMask], c = r[b & kMask], d = r[(b + 1) & kMask], e = r[(b + 2) & kMask];
                    const float c1 = 0.5f * (d - a), c2 = a - 2.5f * c + 2 * d - 0.5f * e, c3 = 0.5f * (e - a) + 1.5f * (c - d);
                    y = ((c3 * q + c2) * q + c1) * q + c;
                } else { const float a = r[b & kMask]; y = a + q * (r[(b + 1) & kMask] - a); }
                out[i] += x.g * win * y;
            }
            if (t >= end) x.on = false;
            x.t = t;
        }
    }
    void run(const Throat& th, const Warp& w, const Sing& s, double now, float* out, int n, bool fine) {
        std::fill(out, out + n, 0.0f);
        render<true>(th, w, s, now, out, n);
        if (fine) play<true>(th, out, n); else play<false>(th, out, n);
    }
};

// ---- keys and scales -----------------------------------------------------------------------------------------------------
inline int scaleMask(int s) {          // bit 0 = the root
    static const int m[] = {0xFFF, 0xAB5, 0x5AD, 0x9AD, 0x6AD, 0x6B5, 0x295, 0x4A9, 0x4E9};
    return m[s < 0 || s > 8 ? 0 : s];
}
inline float snapTo(float note, int root, int scale) {      // the nearest note of the scale; a tie goes up
    const int mask = scaleMask(scale), n = int(std::floor(note + 0.5f));
    float best = 99, out = float(n);
    for (int k = n - 4; k <= n + 4; k++) {
        if (!(mask >> (((k - root) % 12 + 12) % 12) & 1)) continue;
        const float d = std::fabs(k - note);
        if (d < best - 1e-4f || (std::fabs(d - best) <= 1e-4f && k > out)) { best = d; out = float(k); }
    }
    return out;
}

}  // namespace th

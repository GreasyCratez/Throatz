// Throatz probe: measures the engine on the PC. Prints PASS / FAIL lines and writes WAVs for the programs.
//   probe pitch | programs [first count] | bent | fuzz | null | one <program> <in.wav> <out.wav>
#define GC_PLUGIN_ENTRY(X)
#include "../src/Throatz.cpp"
#include <chrono>
#include <cstdio>
#include <memory>
#include <string>
typedef std::vector<float> Buf;
static int fails = 0;
#define CHECK(ok, ...) do { bool o_ = (ok); if (!o_) fails++; std::printf("%s ", o_ ? "PASS" : "FAIL"); std::printf(__VA_ARGS__); std::printf("\n"); } while (0)

static Buf readWav(const char* path) {
    Buf out; FILE* f = std::fopen(path, "rb"); if (!f) return out;
    std::fseek(f, 0, SEEK_END); long n = std::ftell(f); std::fseek(f, 0, SEEK_SET); std::vector<uint8_t> d((size_t)n); if (std::fread(d.data(), 1, d.size(), f)) {} std::fclose(f);
    size_t at = 12; while (at + 8 < d.size()) { uint32_t len; std::memcpy(&len, &d[at + 4], 4); if (!std::memcmp(&d[at], "data", 4)) { for (size_t i = at + 8; i + 1 < std::min(d.size(), at + 8 + len); i += 2) out.push_back(int16_t(d[i] | d[i + 1] << 8) / 32768.0f); break; } at += 8 + len + (len & 1); }
    return out;
}
static void writeWav(const std::string& path, const Buf& l, const Buf& r, int sr) {
    FILE* f = std::fopen(path.c_str(), "wb"); if (!f) return;
    uint32_t n = uint32_t(l.size() * 4), v; uint16_t w; auto u = [&](uint32_t x) { v = x; std::fwrite(&v, 4, 1, f); }; auto h = [&](int x) { w = uint16_t(x); std::fwrite(&w, 2, 1, f); };
    std::fwrite("RIFF", 1, 4, f); u(36 + n); std::fwrite("WAVEfmt ", 1, 8, f); u(16); h(1); h(2); u(uint32_t(sr)); u(uint32_t(sr * 4)); h(4); h(16); std::fwrite("data", 1, 4, f); u(n);
    for (size_t i = 0; i < l.size(); i++) { h(int16_t(clampf(l[i], -1, 1) * 32767)); h(int16_t(clampf(r[i], -1, 1) * 32767)); }
    std::fclose(f);
}
// a sung vowel: a glottal pulse train through three resonances, a little vibrato if asked
static Buf vowel(float f0, float secs, int sr, float vib = 0, const float* F = nullptr) {
    static const float ah[3] = {700, 1200, 2600}; if (!F) F = ah;
    Buf o(size_t(secs * sr)); double ph = 0; Svf s[3]; Coef c[3]; const float bw[3] = {80, 110, 160}; for (int i = 0; i < 3; i++) c[i] = coef(F[i], F[i] / bw[i], float(sr));
    float lp = 0;
    for (size_t i = 0; i < o.size(); i++) {
        const double f = f0 * std::exp2(vib / 1200 * std::sin(2 * 3.14159265 * 5.5 * i / sr)); ph += f / sr; float e = 0; if (ph >= 1) { ph -= 1; e = 1; }
        lp += 0.25f * (e * std::sqrt(sr / f0) - lp); const float x = lp;
        o[i] = 0.9f * (s[0].band(c[0], x) + 0.6f * s[1].band(c[1], x) + 0.35f * s[2].band(c[2], x));
    }
    double e = 0; for (float x : o) e += x * x; const float g = float(0.12 / std::sqrt(e / o.size())); for (float& x : o) x *= g; return o;
}
struct Host {
    std::unique_ptr<Throatz> p{new Throatz}; int sr; double pos = 0; uint32_t r = 5; bool play = true; double worst = 0, total = 0, heard = 0;
    explicit Host(int rate) : sr(rate) { p->prepare(rate, 512); }
    void set(const char* id, float v) { for (int i = 0; i < Count; i++) if (p->param(i).id == id) { p->set(i, v); return; } std::printf("FAIL no parameter %s\n", id); fails++; }
    void program(int k) { const auto& pr = factoryBank[k]; for (int i = 0; i < kSound; i++) p->set(i, p->param(i).def); for (int i = 0; i < pr.count; i++) p->set(pr.values[i].id, pr.values[i].value); p->reset(); }
    void bare() { set("doub", 0); set("rmix", 0); set("squeeze", 0); set("gate", 0); set("locut", 20); p->reset(); }
    void run(const Buf& inL, const Buf& inR, Buf& L, Buf& R, int block = 128) {
        L.assign(inL.size(), 0); R = L;
        for (size_t at = 0; at < inL.size();) {
            const int n = int(std::min(size_t(block > 0 ? block : 1 + (r = r * 1664525u + 1013904223u) % 700), inL.size() - at));
            const float* in[2] = {&inL[at], &inR[at]}; float* out[2] = {&L[at], &R[at]};
            mpc::ProcessContext c; c.inputs = in; c.outputs = out; c.numInputs = 2; c.numOutputs = 2; c.numFrames = n; c.sampleRate = sr;
            c.transport.valid = c.transport.tempoValid = c.transport.ppqValid = true; c.transport.playing = play; c.transport.bpm = 100; c.transport.ppqPos = pos;
            mpc::ScopedDenormalsOff off; const auto a = std::chrono::steady_clock::now(); p->process(c); const double t = std::chrono::duration<double>(std::chrono::steady_clock::now() - a).count();
            total += t; heard += double(n) / sr; worst = std::max(worst, t * sr / n); pos += n * 100.0 / (60.0 * sr); at += size_t(n);
        }
    }
};
static double rmsDb(const Buf& a, size_t from) { double e = 0; for (size_t i = from; i < a.size(); i++) e += a[i] * a[i]; return 10 * std::log10(e / double(a.size() - from) + 1e-12); }
static double kdb(const Buf& a, const Buf& b, int sr, size_t from) {   // K-weighting, near enough
    double e = 0; for (const Buf* x : {&a, &b}) { float lo = 0; Svf h; Coef c = coef(38, 0.5f, float(sr)); const float k = 1 - std::exp(-6.2832f * 1500 / sr); for (size_t i = 0; i < x->size(); i++) { const float y = h.high(c, (*x)[i]); lo += k * (y - lo); const float z = y + 0.58f * (y - lo); if (i >= from) e += z * z; } } return 10 * std::log10(e / double(a.size() - from) + 1e-12);
}
// the pitch of a steady sound: the best autocorrelation near what is expected, over one second
static float pitchNear(const Buf& a, int sr, float want, size_t from) {
    const int n = std::min<int>(int(a.size() - from) - 4000, sr / 2); float best = -9, at = 0; const int lo = int(sr / want / 1.12f), hi = int(sr / want * 1.12f) + 2;
    std::vector<float> r(size_t(hi + 2)); for (int l = lo - 1; l <= hi + 1; l++) { double s = 0, e = 1e-9; for (int i = 0; i < n; i++) { s += a[from + i] * a[from + i + l]; e += a[from + i + l] * a[from + i + l]; } r[size_t(l)] = float(s / std::sqrt(e)); }
    for (int l = lo; l <= hi; l++) if (r[l] > best) { best = r[l]; at = float(l); }
    const float x = r[int(at) - 1], y = r[int(at)], z = r[int(at) + 1], d = x - 2 * y + z; return sr / (at + (std::fabs(d) > 1e-9f ? 0.5f * (x - z) / d : 0));
}
static float level(const Buf& a, int sr, float hz, size_t from) { double c = 0, s = 0; const size_t n = std::min(a.size() - from, size_t(sr)); for (size_t i = 0; i < n; i++) { const double w = 0.5 - 0.5 * std::cos(6.283185307 * i / n), t = 6.283185307 * hz * i / sr; c += w * a[from + i] * std::cos(t); s += w * a[from + i] * std::sin(t); } return float(std::sqrt(c * c + s * s) / n * 4); }

static void pitchTests() {
    for (int sr : {44100, 48000}) for (float f : {82.4f, 110.0f, 147.0f, 220.0f, 330.0f, 523.0f}) {
        if (sr == 48000 && f != 147.0f) continue;
        std::string line; double worst = 0;
        for (int st : {-12, -7, -3, 0, 4, 7, 12, 19}) {
            const float want = f * std::exp2(st / 12.0f); Host h(sr); h.set("pitch", float(st)); if (!st) h.set("growl", 0.01f); h.bare(); Buf in = vowel(f, 2.0f, sr), L, R; h.run(in, in, L, R);
            const double ct = 1200 * std::log2(pitchNear(L, sr, want, size_t(sr) * 9 / 10) / want); worst = std::max(worst, std::fabs(ct)); char b[24]; std::snprintf(b, 24, " %+d:%+.1f", st, ct); line += b;
        }
        CHECK(worst < 6, "pitch %5.1f Hz @%d, cents off by shift:%s", f, sr, line.c_str());
    }
    for (float fo : {-7.0f, -4.0f, 4.0f, 7.0f}) {                       // the first resonance moves, the note does not
        const int sr = 44100; const float f = 110; Host h(sr); h.set("formant", fo); h.bare(); Buf in = vowel(f, 2.0f, sr), L, R; h.run(in, in, L, R);
        const float got = pitchNear(L, sr, f, 40000); int best = 0; float top = 0; for (int k = 2; k < 14; k++) { const float v = level(L, sr, f * k, 40000); if (v > top) { top = v; best = k; } }
        const float want = 700 * std::exp2(fo / 12); CHECK(std::fabs(1200 * std::log2(got / f)) < 6 && std::fabs(best * f - want) < 0.75f * f, "formant %+.0f st: note %.1f Hz, loudest near %.0f Hz (wanted %.0f)", fo, got, best * f, want);
    }
    { const int sr = 44100; Host h(sr); h.set("mode", 1); h.set("tspeed", 100); h.set("scale", 2); h.bare(); Buf in = vowel(155, 2.0f, sr, 60), L, R; h.run(in, in, L, R); const float g = pitchNear(L, sr, 155.56f, 40000); CHECK(std::fabs(1200 * std::log2(g / 155.56f)) < 5, "hard tune, C minor: 155 Hz with vibrato sings %.2f Hz (Eb3 = 155.56)", g); }
    { const int sr = 44100; Host h(sr); h.set("mode", 2); h.bare(); Buf in = vowel(200, 2.0f, sr, 40), L, R; h.run(in, in, L, R); const float g = pitchNear(L, sr, 130.81f, 40000); CHECK(std::fabs(1200 * std::log2(g / 130.81f)) < 5, "robot: 200 Hz sings %.2f Hz (C3 = 130.81)", g); }
    { const int sr = 44100; Host h(sr); h.set("harm", 100); h.set("lead", 0); h.set("scale", 1); h.set("h2note", 0); h.set("hhuman", 0); h.bare(); Buf in = vowel(146.83f, 2.0f, sr), L, R; h.run(in, in, L, R); const float g = pitchNear(L, sr, 174.61f, 40000); CHECK(std::fabs(1200 * std::log2(g / 174.61f)) < 6, "harmony: a third over D in C major is %.2f Hz (F3 = 174.61)", g); }
    { const int sr = 44100; Host h(sr); h.set("harm", 100); h.set("lead", 0); h.set("scale", 1); h.set("h2note", 0); h.set("hhuman", 0); h.bare(); Buf in = vowel(130.81f, 2.0f, sr), L, R; h.run(in, in, L, R); const float g = pitchNear(L, sr, 164.81f, 40000); CHECK(std::fabs(1200 * std::log2(g / 164.81f)) < 6, "harmony: a third over C in C major is %.2f Hz (E3 = 164.81)", g); }
    { const int sr = 44100; Host h(sr); h.set("vocode", 100); h.set("lead", 0); h.set("cdet", 0); h.set("cnoise", 0); h.set("csub", 0); h.bare(); Buf in = vowel(147, 2.0f, sr), L, R; h.run(in, in, L, R); const float g = pitchNear(L, sr, 146.83f, 40000); CHECK(std::fabs(1200 * std::log2(g / 146.83f)) < 6, "vocoder follows: %.2f Hz (D3 = 146.83)", g); }
    { const int sr = 44100; Host h(sr); h.set("growl", 100); h.bare(); Buf in = vowel(220, 2.0f, sr), L, R; h.run(in, in, L, R); const float a = level(L, sr, 330, 40000) + level(L, sr, 550, 40000) + level(L, sr, 770, 40000), b = level(L, sr, 440, 40000) + level(L, sr, 660, 40000); CHECK(a > 0.15f * b, "growl: between the harmonics %.4f, on them %.4f", a, b); }
    { const int sr = 44100; Host h(sr); h.bare(); Buf in = vowel(160, 1.0f, sr), quiet(size_t(sr) * 9, 0.0f), L, R; h.run(in, in, L, R); h.set("freeze", 1); h.run(quiet, quiet, L, R); const double a = rmsDb(Buf(L.begin() + sr, L.begin() + 2 * sr), 0), b = rmsDb(L, size_t(sr) * 8); CHECK(a > -30 && std::fabs(a - b) < 1.5, "freeze: after 1 s %.1f dB, after 8 s %.1f dB", a, b); h.set("freeze", 0); h.run(quiet, quiet, L, R); CHECK(rmsDb(L, size_t(sr)) < -90, "freeze off: %.0f dB", rmsDb(L, size_t(sr))); }
    // Freeze already on when the program is picked: the voice passes until there is something to hold, then it holds
    for (int kind = 0; kind < 2; kind++) {
        const int sr = 44100; Host h(sr); h.bare(); h.set("freeze", 1); Buf quiet(size_t(sr) * 6, 0.0f), wait(size_t(sr), 0.0f), in = vowel(160, 1.0f, sr), L, R;
        if (kind) { uint32_t s = 7; for (float& x : in) { s = s * 1664525u + 1013904223u; x = 0.1f * float(int32_t(s)) / 2147483648.0f; } }
        h.run(wait, wait, L, R); h.run(in, in, L, R); const double a = rmsDb(L, size_t(sr) / 10); h.run(quiet, quiet, L, R); const double b = rmsDb(L, size_t(sr) * 5);
        CHECK(a > -30 && b > a - 9 && b < a + 6, "freeze on from the start (%s): %.1f dB while it comes in, %.1f dB held", kind ? "noise" : "vowel", a, b);
    }
}
static void nullTest() {
    const int sr = 44100; Host h(sr); h.bare(); Buf in = readWav("build/sig/say0.wav"), L, R; for (float& x : in) x *= 0.5f; Buf inR = in; for (size_t i = 0; i < in.size(); i++) inR[i] = 0.6f * in[i];
    h.set("mix", 0); h.p->reset(); h.run(in, inR, L, R, 0); const int d = int(kLatency * sr + 0.25f); double e = 0; for (size_t i = size_t(d); i < in.size(); i++) e = std::max(e, double(std::fabs(L[i] - in[i - d]) + std::fabs(R[i] - inR[i - d]))); CHECK(e < 1e-6, "Mix 0 is the dry sound, %d samples later (worst error %.2g)", d, e);
    // the same voice through the singer, nothing changed: how much of it is something else (best level, waveform)
    h.set("mix", 100); h.set("growl", 0.01f); h.p->reset(); h.run(in, in, L, R); double xy = 0, xx = 0, yy = 0; for (size_t i = size_t(sr); i < in.size(); i++) { xy += L[i] * in[i - d]; xx += in[i - d] * in[i - d]; yy += L[i] * L[i]; } std::printf("INFO singing at the same pitch: likeness with the original %.3f\n", xy / std::sqrt(xx * yy));
    // block sizes do not matter for level
    Host a(sr), b(sr); a.program(3); b.program(3); Buf l2, r2; a.run(in, in, L, R, 128); b.run(in, in, l2, r2, 0); CHECK(std::fabs(rmsDb(L, 0) - rmsDb(l2, 0)) < 0.7, "random block sizes: %.2f / %.2f dB", rmsDb(L, 0), rmsDb(l2, 0));
}
static void programs(int first, int count) {
    const int sr = 44100; Buf say = readWav("build/sig/say0.wav"), say2 = readWav("build/sig/say1.wav"); say.insert(say.end(), say2.begin(), say2.begin() + std::min<size_t>(say2.size(), 3 * sr)); double p = 0; for (float x : say) p = std::max(p, double(std::fabs(x))); for (float& x : say) x *= float(0.5 / p);
    Buf sung; for (float f : {146.8f, 196.0f, 220.0f, 130.8f}) { Buf v = vowel(f, 1.0f, sr, 35); for (size_t i = 0; i < v.size(); i++) v[i] *= std::min(1.0f, std::min(i, v.size() - i) / 900.0f); sung.insert(sung.end(), v.begin(), v.end()); }
    const int total = int(sizeof factoryBank / sizeof factoryBank[0]);
    for (int k = first; k < std::min(total, first + count); k++) {
        double d[2], pk = 0, cpu = 0, worst = 0; bool ok = true;
        for (int q = 0; q < 2; q++) {
            const Buf& in = q ? sung : say; Host h(sr); h.program(k); const bool fr = h.p->get(kfreeze) > 0.5f; if (fr) h.set("freeze", 0); Buf L, R;
            if (fr) { Buf a(in.begin(), in.begin() + sr / 2 + 9000), b(in.begin() + sr / 2 + 9000, in.end()), l2, r2; h.run(a, a, L, R); h.set("freeze", 1); h.run(b, b, l2, r2); L.insert(L.end(), l2.begin(), l2.end()); R.insert(R.end(), r2.begin(), r2.end()); } else h.run(in, in, L, R);
            d[q] = kdb(L, R, sr, size_t(sr) / 2) - kdb(in, in, sr, size_t(sr) / 2); for (size_t i = 0; i < L.size(); i++) { ok = ok && std::isfinite(L[i]) && std::isfinite(R[i]); pk = std::max(pk, double(std::max(std::fabs(L[i]), std::fabs(R[i])))); }
            cpu = std::max(cpu, 100 * h.total / h.heard); worst = std::max(worst, 100 * h.worst);
            char name[96]; std::snprintf(name, 96, "build/demo/%02d%s.wav", k, q ? "s" : ""); writeWav(name, L, R, sr);
        }
        const bool bent = std::string(factoryBank[k].name).rfind("Bent", 0) == 0 || std::string(factoryBank[k].name) == "Trance Vowel" || std::string(factoryBank[k].name) == "Hold That Vowel";
        CHECK(ok && pk < 1.21 && (bent || (d[0] > -5 && d[0] < 3 && d[1] > -5 && d[1] < 3)), "%2d %-24s speech %+5.1f dB  sung %+5.1f dB  peak %.2f  cpu %.2f %% (worst block %.1f %%)", k, factoryBank[k].name, d[0], d[1], pk, cpu, worst);
    }
}
static void fuzz() {
    uint32_t r = 77; auto u = [&] { r = r * 1664525u + 1013904223u; return float(r >> 8) / 16777216.0f; };
    Buf say = readWav("build/sig/say1.wav"); bool ok = true; double pk = 0, cpu = 0;
    for (int t = 0; t < 60; t++) {
        const int rates[] = {44100, 48000, 96000, 22050}; const int sr = rates[t % 4]; Host h(sr); h.play = t % 3 != 0; const size_t n = size_t(sr) / 2, from = size_t(u() * float(say.size() - n)); Buf in(say.begin() + from, say.begin() + from + n), L, R;
        if (t % 5 == 1) for (size_t i = 0; i < n; i++) in[i] = 2.0f * (u() - 0.5f); 
        if (t % 5 == 2) for (size_t i = 0; i < n; i++) in[i] = i % 1000 < 10 ? NAN : i % 777 < 3 ? INFINITY : 30 * in[i];
        if (t % 5 == 3) for (size_t i = 0; i < n; i++) in[i] = 0.3f * (i * 60 / sr % 2 ? 1 : -1);
        for (int k = 0; k < 6; k++) { for (int i = 0; i < kSound; i++) if (u() < 0.4f) { const auto& d = h.p->param(i); const float e = u(); h.p->set(i, d.toPlain(e < 0.15f ? 0.0f : e > 0.85f ? 1.0f : u())); } h.set("volume", 0); if (t % 7 == 0) h.p->reset(); h.run(in, in, L, R, 0); for (size_t i = 0; i < L.size(); i++) { ok = ok && std::isfinite(L[i]) && std::isfinite(R[i]); pk = std::max(pk, double(std::fabs(L[i]))); } }
        cpu = std::max(cpu, h.total / h.heard * 44100 / sr);
    }
    CHECK(ok && pk < 1.21, "fuzz: 360 random settings with noise, NaN, clipping and squares: all finite, peak %.2f, dearest %.1f %%", pk, 100 * cpu);
}
int main(int n, char** a) {
    const std::string w = n > 1 ? a[1] : "pitch";
    if (w == "pitch") pitchTests(); if (w == "null") nullTest(); if (w == "fuzz") fuzz();
    if (w == "programs") programs(n > 2 ? std::atoi(a[2]) : 0, n > 3 ? std::atoi(a[3]) : 999);
    std::printf("%s: %d failed\n", w.c_str(), fails); return fails ? 1 : 0;
}

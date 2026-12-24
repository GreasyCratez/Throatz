// GreasyCratez Throatz: a voice changer. Pitch and formant apart, tuned and robot modes, three harmony singers, up to
// eight doubles, vocoder, talk box, speech chip, whisper, growl, freeze, stutter, chopper, echo and reverb.
//
// SPDX-License-Identifier: MIT
//
// Files: src/th_engine.h (the audio; signal flow at its top), src/th_voice.h (pitch tracking and singing), src/th_robot.h
// (vocoder and speech machines), src/th_dsp.h (waves, filters, ensemble, echo, reverb), src/th_bank.h (programs, written by
// tools/bank.py), src/th_params.h (the list, written by tools/panel.py; never reorder it).
//
// This file turns parameters into engine settings once a block, mixes dry and wet, and reports three display values: how
// far the mouth is open, the note heard and the note sung. They are sent at most 15 times a second, only when they change,
// never in the two seconds after a load. No threads, no allocation, no locks or I/O in process().
#include "th_engine.h"
#include "th_bank.h"
#include "gc_preset_report.h"

using namespace th;

class Throatz : public mpc::Plugin {
    Engine eng;
    std::atomic<bool> clear{true};
    std::atomic<float> wanted{44100};
    float sr = 0, volume = -1, mixNow = -1;
    double freeBeat = 0;
    int quiet = 0, tick = 0, shown[3] = {-1, -1, -1};

    static mpc::PluginInfo info() {
        mpc::PluginInfo i;
        i.name = "Throatz"; i.vendor = "GreasyCratez"; i.uniqueId = MPC_FOURCC('T', 'h', 'r', 'z');
        i.version = 1000;                               // 0.1.0
        i.isInstrument = false; i.numInputs = 2; i.numOutputs = 2; i.wantsMidi = false; i.sendsMidi = false;
        i.tailSamples = 0;
        return i;
    }
    static int pick(float x, int n) { return std::min(n - 1, std::max(0, int(x + 0.5f))); }
    static int whole(float x) { return int(std::floor(x + 0.5f)); }
    static float level(float x) { x = sat(x * 0.01f); return x * std::sqrt(x); }
    static float db(float x) { return std::pow(10.0f, x / 20.0f); }

    void derive(const float* p) {
        Ctl& c = eng.c; RobotCtl& b = c.bot;
        c.sr = sr;
        c.pitch = float(whole(p[kpitch])); c.formant = std::fabs(p[kformant]) < 0.05f ? 0.0f : p[kformant]; c.mode = pick(p[kmode], 3); c.growl = p[kgrowl] * 0.01f;
        c.harm = level(p[kharm]); c.doub = level(p[kdoub]); b.vocode = level(p[kvocode]); b.talk = level(p[ktalk]);
        c.key = pick(p[kkey], 12); c.scale = pick(p[kscale], 9); c.tspeed = p[ktspeed] * 0.01f; c.rnote = 24.0f + pick(p[krnote], 60);
        c.fine = std::fabs(p[kfine]) < 0.5f ? 0.0f : p[kfine] * 0.01f; c.link = p[klink] * 0.01f; c.vib = p[kvib] * 0.01f; c.vrate = p[kvrate];
        c.rasp = p[krasp] * 0.01f; c.breath = p[kbreath] * 0.01f; c.nose = p[knose] * 0.01f; c.shake = p[kshake] * 0.01f;
        c.freeze = pick(p[kfreeze], 2) == 1; c.stutter = pick(p[kstutter], 8); c.back = pick(p[kback], 4); c.drag = p[kdrag] * 0.01f;
        for (int k = 0; k < 3; k++) {
            const int o = kh1note + 4 * k;
            c.hnote[k] = pick(p[o], 15); c.hlev[k] = level(p[o + 1]); c.hform[k] = p[o + 2]; c.hpan[k] = p[o + 3] * 0.01f;
        }
        c.hhuman = p[khhuman] * 0.01f; c.hglide = p[khglide] * 0.01f; c.hhiss = p[khhiss] * 0.01f; c.hsize = p[khsize] * 0.01f;
        c.dvoices = 2 * (1 + pick(p[kdvoices], 4)); c.ddet = p[kddet] * 0.01f; c.dtime = p[kdtime]; c.dwidth = p[kdwidth] * 0.01f;
        c.ddrift = p[kddrift] * 0.01f; c.dsize = p[kdsize] * 0.01f; c.doct = pick(p[kdoct], 4); c.dhiss = p[kdhiss] * 0.01f;
        c.ens.sr = sr; c.ens.ens = pick(p[kens], 5); c.ens.eDepth = p[kensdepth] * 0.01f; c.ens.eRate = p[kensrate] * 0.01f; c.ens.eTone = std::min(0.42f * sr, 3000.0f * std::exp2(p[kenstone] * 0.026f));
        c.xdepth = p[kxdepth] * 0.01f; c.xrate = pick(p[kxrate], 7); c.xduty = p[kxduty] * 0.01f; c.xsoft = p[kxsoft] * 0.01f;
        c.csrc = pick(p[kcsrc], 2); c.cnote = 24.0f + pick(p[kcnote], 60); c.chord = pick(p[kchord], 12); c.coct = whole(p[kcoct]);
        b.wave = pick(p[kcwave], 4); b.det = p[kcdet] * 0.01f; b.sub = level(p[kcsub]); b.noise = level(p[kcnoise]);
        b.bands = std::array<int, 4>{8, 12, 16, 24}[size_t(pick(p[kbands], 4))]; b.shift = std::exp2(p[kbshift] / 12); b.ring = p[kbwidth] * 0.01f; b.hiss = p[khiss] * 0.01f;
        b.rise = p[krise]; b.fall = p[kfall]; b.tilt = p[kbtilt] * 0.01f; b.wide = p[kbwide] * 0.01f;
        c.lead = level(p[klead]); b.comp = level(p[kcomp]); b.whisp = level(p[kwhisp]);
        b.tbite = p[ktbite] * 0.01f; b.tdrive = p[ktdrive] * 0.01f; b.tmouth = 0.3f + 0.7f * p[ktmouth] * 0.01f;
        b.crate = p[kcrate]; b.cbits = std::max(1, std::min(8, whole(p[kcbits]))); b.cflat = p[kcflat] * 0.01f; b.cbuzz = p[kcbuzz] * 0.01f;
        b.wmouth = 0.3f + 0.7f * p[kwmouth] * 0.01f; b.wtone = p[kwtone] * 0.01f; b.wair = p[kwair] * 0.01f;
        c.locut = p[klocut]; c.gate = p[kgate] * 0.01f; c.squeeze = p[ksqueeze] * 0.01f; c.dess = p[kdess] * 0.01f; c.drive = p[kdrive] * 0.01f;
        c.bent = pick(p[kbent], 2) == 1; c.rom = pick(p[kb_rom], 3);
        c.crack = p[kb_crack] * 0.01f; c.jumble = p[kb_jumble] * 0.01f; c.leak = p[kb_leak] * 0.01f; c.starve = p[kb_starve] * 0.01f; c.xtal = p[kb_xtal] * 0.01f; c.rot = p[kb_rot] * 0.01f;
        Fx::Set& s = eng.fxs; s = Fx::Set{};
        static const float beats[] = {0.25f, 1.0f / 3, 0.5f, 0.75f, 1.0f, 1.5f, 2.0f};
        s.width = p[kwide] * 0.01f; s.dMix = p[kdmix] * 0.01f; s.dSamples = clampf(beats[pick(p[kdtime2], 7)] * 60.0f / c.bpm * sr, 64.0f, Fx::kDl - 4.0f);
        s.dFb = p[kdfb] * 0.01f; s.dTone = p[kdtone] * 0.01f; s.rMix = p[krmix] * 0.009f; s.rSize = p[krsize] * 0.01f; s.rDamp = p[krdamp] * 0.01f; s.rMod = p[krmod] * 0.01f;
        s.low = db(p[klow]) - 1; s.high = db(p[khigh]) - 1;
    }
    static std::string noteName(int midi) {
        static const char* const names[] = {"C", "Db", "D", "Eb", "E", "F", "Gb", "G", "Ab", "A", "Bb", "B"};
        return std::string(names[midi % 12]) + std::to_string(midi / 12 - 1);
    }
    void show(int frames) {
        if (quiet > 0) { quiet -= frames; return; }
        if ((tick -= frames) > 0) return;
        tick = int(sr / 15);
        auto midi = [](float n) { const int k = int(std::floor(n + 0.5f)); return n > 0 && k >= 12 && k < 128 ? k : 0; };
        const bool on = eng.leadVoiced > 0.35f;
        const int want[3] = {int(eng.mouth * (MOUTHS - 1) + 0.5f), on ? midi(eng.hearNote) : 0, on ? midi(eng.singNote) : 0};
        for (int j = 0; j < 3; j++) {
            if (want[j] == shown[j]) continue;
            shown[j] = want[j];
            set(kSound + j, j ? float(want[j]) : want[j] / float(MOUTHS - 1));
            notifyHostParameterChanged(kSound + j);
        }
    }

  public:
    Throatz() : mpc::Plugin(info()) {
        tables();
        eng.prepare(48000);
        std::array<float, Count> seed{};
        for (int j = 0; j < Count; j++) { auto d = descriptor(j); if (j >= kSound) d.automatable = false; addParam(d); seed[size_t(j)] = d.def; }
        for (const auto& pr : factoryBank) {
            auto p = seed;
            for (int j = 0; j < pr.count; j++) p[size_t(pr.values[j].id)] = pr.values[j].value;
            addProgram(pr.name, std::vector<float>(p.begin(), p.end()));
        }
    }
    // the host may call these while the audio runs: they only raise flags (every buffer was made in the constructor)
    void prepare(double rate, int) override { wanted.store(rate >= 16000 && rate <= 192000 ? float(rate) : 44100.0f, std::memory_order_release); reset(); }
    void reset() override { clear.store(true, std::memory_order_release); }

    bool formatValue(int index, float value, std::string& out) override {
        char b[32];
        if (index == kmouth) { out.clear(); return true; }
        if (index == kheard || index == ksung) { const int n = whole(value); out = n > 0 ? noteName(n) : "-"; return true; }
        const int v = whole(value);
        switch (index) {
        case kpitch: std::snprintf(b, sizeof b, v ? "%+d st" : "0 st", v); out = b; return true;
        case kformant: case kh1form: case kh2form: case kh3form: case kbshift:
            if (std::fabs(value) < 0.05f) out = "0 st"; else { std::snprintf(b, sizeof b, "%+.1f st", value); out = b; } return true;
        case kcoct: std::snprintf(b, sizeof b, v ? "%+d oct" : "0", v); out = b; return true;
        case kh1pan: case kh2pan: case kh3pan: if (!v) out = "Centre"; else { std::snprintf(b, sizeof b, "%s %d", v < 0 ? "Left" : "Right", std::abs(v)); out = b; } return true;
        case khsize: if (!v) out = "Adults"; else { std::snprintf(b, sizeof b, "%s %d", v < 0 ? "Giants" : "Kids", std::abs(v)); out = b; } return true;
        case kbtilt: case kwtone: if (!v) out = "Flat"; else { std::snprintf(b, sizeof b, "%s %d", v < 0 ? "Dark" : "Bright", std::abs(v)); out = b; } return true;
        case ktspeed: if (v >= 99) { out = "Hard"; return true; } break;
        default: break;
        }
        const std::string u = unitOf[index];
        if (u.empty()) return false;
        if (u == "ms" && value >= 999.5f) { std::snprintf(b, sizeof b, "%.2f s", value * 0.001); out = b; return true; }
        out = param(index).display(value) + " " + u;
        return true;
    }

    void process(mpc::ProcessContext& ctx) override {
        if (ctx.numOutputs < 1 || ctx.numInputs < 1 || ctx.numFrames < 1) return;
        const float rate = wanted.load(std::memory_order_acquire);
        if (rate != sr) { sr = rate; eng.prepare(sr); clear.store(true, std::memory_order_release); }
        float p[Count];
        for (int j = 0; j < Count; j++) { const float x = get(j); p[j] = std::isfinite(x) ? x : param(j).def; }
        float bpm = float(ctx.transport.bpm);
        if (!ctx.transport.tempoValid || !(bpm >= 20 && bpm <= 400)) bpm = 120;
        eng.c.bpm = bpm;
        derive(p);
        const bool wipe = clear.exchange(false, std::memory_order_acq_rel);
        if (wipe) { eng.clear(); volume = mixNow = -1; quiet = int(2 * sr); tick = 0; for (int& s : shown) s = -1; }
        const float vol = db(p[kvolume]), mix = p[kmix] * 0.01f;
        if (volume < 0) { volume = vol; mixNow = mix; }
        const bool song = ctx.transport.playing && ctx.transport.ppqValid && std::isfinite(ctx.transport.ppqPos);
        if (song) freeBeat = std::max(0.0, ctx.transport.ppqPos);
        const float* inL = ctx.inputs[0]; const float* inR = ctx.numInputs > 1 ? ctx.inputs[1] : inL;
        float* outL = ctx.outputs[0]; float* outR = ctx.numOutputs > 1 ? ctx.outputs[1] : nullptr;
        const double per = bpm / (60.0 * sr);
        for (int done = 0; done < ctx.numFrames;) {
            const int n = std::min(STEP, ctx.numFrames - done);
            float l[STEP], r[STEP];
            eng.beat = freeBeat;
            eng.process(inL + done, inR + done, l, r, n);
            const float q = std::min(1.0f, n / (0.01f * sr)), v0 = volume, m0 = mixNow; volume += q * (vol - volume); mixNow += q * (mix - mixNow);
            if (std::fabs(mix - mixNow) < 1e-5f) mixNow = mix;
            for (int i = 0; i < n; i++) {
                const float t = float(i + 1) / n, g = lerp(v0, volume, t), m = lerp(m0, mixNow, t);
                outL[done + i] = guard(g * (eng.wetDryL[i] * (1 - m) + l[i] * m));
                const float y = guard(g * (eng.wetDryR[i] * (1 - m) + r[i] * m));
                if (outR) outR[done + i] = y;
            }
            freeBeat += per * n; done += n;
        }
        show(ctx.numFrames);
    }
    static float guard(float x) {                                       // straight up to 0.88, then bends towards 0.99: never clips
        const float a = std::fabs(x);
        if (!(a > 0.88f)) return x == x ? x : 0.0f;
        const float o = a - 0.88f, y = 0.88f + 0.11f * o / (o + 0.11f);
        return x > 0 ? y : -y;
    }
};
GC_PLUGIN_ENTRY(Throatz)

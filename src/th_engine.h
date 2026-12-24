// Throatz, the engine. Signal flow:
//
//   in -> LOW CUT, GATE, SQUEEZE, DE-ESS -> the throat's ring (th_voice.h: ear, marks) -> TIME: freeze, stutter, backwards, drag
//        |-> VOICE     one singer: Pitch, Formant, Mode, Vibrato, Growl, Rasp, Shake -> Breath, Nose --+--> VOCODER --+
//        |-> HARMONY   three singers in key                                                           |--> TALK BOX --|
//        |-> DOUBLER   two to eight singers, each a little late, a little off, with its own throat    |--> COMPUTER --|
//        |                                                                                            +--> WHISPER ---|
//        +------------------------------- all layers added, power held level ------------------------------------------+
//   -> drive -> loudness ride (as loud as what came in) -> ensemble -> chopper -> low / high, width, echo, reverb
//   -> Mix with the dry sound (15 ms late, like the voice) -> Volume -> peak guard
//
// The pitch-shifted voice needs to hear a whole beat of the vocal cords before it can sing it: that is the 15 ms.
// Everything runs in steps of 32 samples. No allocation after prepare(), no locks, no I/O.
// SPDX-License-Identifier: MIT
#pragma once
#include "th_voice.h"
#include "th_robot.h"

namespace th {

constexpr int STEP = 32, MAXD = 8;

struct Ctl {
    float sr = 48000, bpm = 120;
    // voice
    float pitch = 0, formant = 0, fine = 0, link = 0, vib = 0, vrate = 5; int mode = 0, key = 0, scale = 0; float tspeed = 0.7f, rnote = 48;
    float growl = 0, rasp = 0, breath = 0, nose = 0, shake = 0;
    float lead = 1, harm = 0, doub = 0;
    // time
    bool freeze = false; int stutter = 0, back = 0; float drag = 0;
    // harmony
    int hnote[3] = {8, 10, 0}; float hlev[3] = {0}, hform[3] = {0}, hpan[3] = {0}, hhuman = 0, hglide = 0, hhiss = 0, hsize = 0;
    // doubler
    int dvoices = 2, doct = 0; float ddet = 0.09f, dtime = 18, dwidth = 1, ddrift = 0, dsize = 0, dhiss = 0.5f;
    EnsCtl ens; float xdepth = 0, xduty = 0.5f, xsoft = 0.25f; int xrate = 4;
    RobotCtl bot; int csrc = 0; float cnote = 48; int chord = 0, coct = 0;
    float locut = 70, gate = 0, squeeze = 0, dess = 0, drive = 0;
    bool bent = false; float crack = 0, jumble = 0, leak = 0, starve = 0, xtal = 0, rot = 0; int rom = 0;
};

inline float noteHz(float n) { return 440.0f * std::exp2((n - 69.0f) / 12.0f); }
inline float hzNote(float f) { return 69.0f + 12.0f * std::log2(f / 440.0f); }

struct Engine {
    Ctl c; Fx::Set fxs{}; Fx fx; Ensemble ens; Throat th; Singer lead, sing[3], dbl[MAXD]; Carrier car; Vocoder voc; Tract tract;
    float sr = 48000; double now = 0, beat = 0;                        // beat: quarter notes into the song
    std::vector<float> dryL, dryR; int dw = 0, dlat = 720;
    // slow things
    Svf hpM, hpS, noseA, noseB, brHp, sHp, airHp; Coef cHp, cS, cN1, cN2, cB;
    float gateG = 1, compEnv = 0, compG = 1, dsEnv = 0, dsG = 1, inEnv = 0; Svf dsM, dsS;
    float corr = 0, target = 60, hearNote = 0, singNote = 0, vibPh = 0, shPh = 0, shA = 0, shB = 0, leadVoiced = 0;
    float hcorr[3] = {0}, hset[3] = {0}, drift[MAXD + 3] = {0}, dgoal[MAXD + 3] = {0}, lag[MAXD + 3] = {0}, lgoal[MAXD + 3] = {0}; int dclock[MAXD + 3] = {0};
    float gl = 0, gLead = 0, gHarm = 0, gDoub = 0, gVoc = 0, gTract = 0, gS = 0, plain = 1, sdAmt = 1;
    float kwD[2] = {0}, kwW[2] = {0}, eD = 0, eW = 0, topD = 0, topW = 0, gov = 1, chopG = 1, openEnv = 0; int warm = 0;
    Warp warp; bool wasFrozen = false; int sureFor = 0, loudFor = 0; bool heardOne = false; int64_t segKey[3] = {-1, -1, -1};
    float leakBuf[STEP] = {0}, sag = 0, xh[2] = {0}, xph = 0; int crackLeft = 0, rotLeft = 0, rotMask = 0; float crackSt = 0;
    uint32_t rng = 2024;
    float mouth = 0;                                                    // for the picture

    void prepare(float fs) {
        sr = fs;
        if (dryL.empty()) { dryL.assign(8192, 0.0f); dryR.assign(8192, 0.0f); }
        th.prepare(fs); tract.prepare(fs); fx.sr = fs; dlat = std::min(8000, int(kLatency * fs + 0.25f));
        cS = coef(5200, 0.7f, fs); cN1 = coef(980, 2.2f, fs); cN2 = coef(330, 0.8f, fs); cB = coef(3200, 0.6f, fs);
        clear();
    }
    void clear() {
        th.clear(); tract.clear(); voc.clear(); car.clear(); fx.clear(); ens.c = c.ens; ens.clear();
        now = 0; dw = 0; std::fill(dryL.begin(), dryL.end(), 0.0f); std::fill(dryR.begin(), dryR.end(), 0.0f);
        lead.clear(0, 1); for (int i = 0; i < 3; i++) sing[i].clear(0, 11u + i); for (int i = 0; i < MAXD; i++) dbl[i].clear(0, 31u + i);
        hpM = hpS = noseA = noseB = brHp = sHp = airHp = dsM = dsS = Svf{};
        gateG = compG = dsG = 1; compEnv = dsEnv = inEnv = 0; corr = 0; leadVoiced = 0; hearNote = singNote = 0;
        for (int i = 0; i < 3; i++) hcorr[i] = hset[i] = 0;
        for (int i = 0; i < MAXD + 3; i++) { drift[i] = dgoal[i] = lag[i] = lgoal[i] = 0; dclock[i] = 0; }
        kwD[0] = kwD[1] = kwW[0] = kwW[1] = eD = eW = topD = topW = 0; gov = 1; chopG = 1; openEnv = 0; mouth = 0; warm = 0;
        gLead = gHarm = gDoub = gVoc = gTract = gS = 0; plain = isPlain() ? 1.0f : 0.0f; snap = true;
        warp = Warp{}; wasFrozen = heardOne = false; sureFor = loudFor = 0; for (auto& s : segKey) s = -1;
        std::memset(leakBuf, 0, sizeof leakBuf); sag = 0; xh[0] = xh[1] = 0; xph = 0; crackLeft = rotLeft = 0; crackSt = 0; rng = 2024;
    }
    bool snap = true;
    float rnd() { return 0.5f * (1 + polar(rng)); }
    bool isPlain() const {
        return c.mode == 0 && c.pitch == 0 && c.formant == 0 && c.fine == 0 && c.vib <= 0 && c.growl <= 0 && c.rasp <= 0 && c.shake <= 0 && !c.freeze && !c.stutter && !c.back &&
               c.drag <= 0 && !(c.bent && (c.crack > 0 || c.jumble > 0 || c.starve > 0 || c.rom > 0));
    }

    // ---- input: low cut, gate, squeeze, de-ess ---------------------------------------------------------------------------
    void input(float* m, float* s, int n) {
        cHp = coef(c.locut, 0.7f, sr);
        float e = 0, h = 0;
        for (int i = 0; i < n; i++) {
            m[i] = hpM.high(cHp, m[i]); s[i] = hpS.high(cHp, s[i]);
            e += m[i] * m[i] + s[i] * s[i];
        }
        e = std::sqrt(e / n);
        const float a = 1 - std::exp(-n / (0.004f * sr)), r = 1 - std::exp(-n / (0.09f * sr));
        inEnv += (e > inEnv ? a : r) * (e - inEnv);
        // gate: a soft floor, 0 = none
        const float th0 = c.gate > 0 ? 0.0004f * std::exp2(c.gate * 8.5f) : 0.0f;
        const float open = th0 <= 0 ? 1.0f : inEnv > th0 ? 1.0f : std::max(0.0f, inEnv / th0) * std::max(0.0f, inEnv / th0);
        const float g0 = gateG * compG; gateG += (open > gateG ? 0.5f : 0.04f) * (open - gateG);
        // squeeze: towards a steady level; quiet words come up, loud ones down
        compEnv += (e > compEnv ? 1 - std::exp(-n / (0.006f * sr)) : 1 - std::exp(-n / (0.14f * sr))) * (e - compEnv);
        const float over = clampf(std::log2(std::max(compEnv, 0.012f) / 0.125f), -3.4f, 4.0f);
        compG = std::exp2(-over * c.squeeze * (over > 0 ? 0.75f : 0.45f));
        const float g1 = gateG * compG;
        for (int i = 0; i < n; i++) { const float g = lerp(g0, g1, float(i + 1) / n); m[i] *= g; s[i] *= g; }
        if (c.dess > 0) {
            float hm[STEP], hs[STEP];
            for (int i = 0; i < n; i++) { hm[i] = dsM.high(cS, m[i]); hs[i] = dsS.high(cS, s[i]); h += hm[i] * hm[i]; }
            h = std::sqrt(h / n); dsEnv += (h > dsEnv ? 0.5f : 0.03f) * (h - dsEnv);
            const float lim = 0.10f * std::exp2(-5.0f * c.dess), to = dsEnv > lim ? lim / dsEnv : 1.0f, d0 = dsG; dsG += 0.5f * (to - dsG);
            for (int i = 0; i < n; i++) { const float g = lerp(d0, dsG, float(i + 1) / n) - 1; m[i] += g * hm[i]; s[i] += g * hs[i]; }
        } else dsG = 1;
    }

    // ---- TIME: which moment of the ring is being sung -------------------------------------------------------------------
    void time(int n) {
        // freeze: the last vowel, if there was one a moment ago; otherwise the voice goes on until there is something to hold
        // (a vowel that has settled, or any sound that lasts), so Freeze is never a mute button
        sureFor = th.ear.voiced && inEnv > 0.0006f ? std::min(sureFor + n, int(9 * sr)) : 0;
        loudFor = inEnv > 0.0025f ? std::min(loudFor + n, int(9 * sr)) : 0;
        if (sureFor > 0.12f * sr) heardOne = true;
        if (c.freeze && !wasFrozen) {
            const double at = th.lastVoiced - 1.5 * th.ear.period;
            if (heardOne && double(th.head) - at < 1.5 * sr) { warp.freezeAt = at; wasFrozen = true; }
            else if (loudFor > 0.40f * sr && sureFor == 0) { warp.freezeAt = double(th.head) - 0.06 * sr; wasFrozen = true; }
        }
        if (!c.freeze) wasFrozen = false;
        warp.frozen = wasFrozen;
        const double perBeat = 60.0 * sr / c.bpm;
        static const double stut[] = {0, 2, 1, 0.5, 1.0 / 3, 0.25, 1.0 / 6, 0.125}, backs[] = {0, 1, 2, 4};
        double win = 0;
        if (c.stutter) win = c.stutter <= 2 ? 4 : 2;
        else if (c.back) win = backs[c.back];
        else if (c.drag > 0) win = 2;
        win = std::min(win, 1.7e5 / perBeat);                          // never further back than the ring remembers
        if (win <= 0) { warp.on = false; segKey[0] = -1; return; }
        const double at = beat / win; const int64_t k = int64_t(std::floor(at)) * 8 + (c.stutter ? 1 : c.back ? 2 : 3);
        if (k != segKey[0] || !warp.on) {
            const double into = segKey[0] == -1 ? 0.0 : (at - std::floor(at)) * win * perBeat;
            segKey[0] = k; warp.on = true;
            warp.start = now + n - into; warp.base = double(th.head) - into;
        }
        warp.slice = c.stutter ? stut[c.stutter] * perBeat : 0;
        warp.rate = c.stutter ? 1.0f : c.back ? -1.0f : 1 - 0.65f * c.drag;
        if (c.stutter && warp.slice > win * perBeat) warp.slice = 0;
    }

    // Slow wandering for one of the extra singers: a new goal now and then, reached lazily.
    void wander(int j, int n) {
        if ((dclock[j] -= n) <= 0) { dclock[j] = int(sr * (0.12f + 0.35f * rnd())); dgoal[j] = polar(rng); lgoal[j] = rnd(); }
        const float q = std::min(1.0f, n / (0.10f * sr)); drift[j] += q * (dgoal[j] - drift[j]); lag[j] += 0.4f * q * (lgoal[j] - lag[j]);
    }

    void process(const float* inL, const float* inR, float* outL, float* outR, int n) {
        float m[STEP], s[STEP], dl[STEP], dr[STEP];
        for (int i = 0; i < n; i++) {
            const float a = std::isfinite(inL[i]) ? clampf(inL[i], -8.0f, 8.0f) : 0.0f, b = std::isfinite(inR[i]) ? clampf(inR[i], -8.0f, 8.0f) : 0.0f;
            dryL[size_t(dw & 8191)] = a; dryR[size_t(dw & 8191)] = b;
            dl[i] = dryL[size_t((dw - dlat) & 8191)]; dr[i] = dryR[size_t((dw - dlat) & 8191)]; dw = (dw + 1) & 8191;
            m[i] = 0.5f * (a + b); s[i] = 0.5f * (a - b);
            if (c.bent && c.leak > 0) m[i] += softClip(1.3f * c.leak * leakBuf[i]);
        }
        input(m, s, n);
        if (!(c.freeze && wasFrozen)) th.write(m, s, n);
        time(n);

        // ---- the note: what is heard, what is wanted ----
        const double lat = kLatency * sr;
        double src = double(th.head) - lat;
        if (warp.frozen) src = warp.freezeAt;
        else if (warp.on) { double run = now + n - warp.start; if (warp.slice > 1) run -= warp.slice * std::floor(run / warp.slice); src = warp.base + run * warp.rate - lat; }
        const Mark& mk = th.mark(th.nearest(std::max(src, double(th.head) - kRing + 16384)));
        const bool voiced = mk.voiced > 0.5f && (warp.frozen || inEnv > 0.0006f || warp.on);
        if (voiced) {
            const float h = hzNote(sr / mk.T);
            hearNote = leadVoiced > 0.01f ? hearNote + 0.35f * (h - hearNote) : h;
        }
        leadVoiced += (voiced ? 0.2f : 0.06f) * ((voiced ? 1.0f : 0.0f) - leadVoiced);
        if (c.bent && c.crack > 0) {
            if ((crackLeft -= n) <= 0) {
                crackSt = 0;
                if (rnd() < 0.05f * c.crack * c.crack + 0.004f * c.crack) { static const float j[] = {12, -12, 7, -5, 12, 19}; crackSt = j[int(rnd() * 5.99f)]; crackLeft = int(sr * (0.03f + 0.14f * rnd())); }
                else crackLeft = 0;
            }
        } else crackSt = 0;
        vibPh += c.vrate * n / sr; vibPh -= std::floor(vibPh);
        shPh += 6.3f * n / sr; if (shPh >= 1) { shPh -= 1; shA = shB; shB = polar(rng); }
        const float shake = c.shake * lerp(shA, shB, shPh * shPh * (3 - 2 * shPh)) + 0.5f * c.shake * fastSin(shPh);
        const float bend = c.vib * c.vib * 1.6f * fastSin(vibPh) + 0.8f * shake + crackSt - (c.bent ? c.starve * sag * 9.0f : 0.0f);
        const float want = snapTo(hearNote, c.key, c.scale);
        if (std::fabs(hearNote - target) > std::fabs(hearNote - want) + 0.20f || leadVoiced < 0.05f) target = want;   // a wobble does not flip between two notes
        {
            const float tau = 0.30f * (1 - c.tspeed) * (1 - c.tspeed), q = tau < 1e-4f ? 1.0f : 1 - std::exp(-n / (tau * sr));
            corr += q * ((c.mode == 1 ? target - hearNote : 0.0f) - corr);
        }
        const float base = c.mode == 2 ? c.rnote : hearNote + corr;    // the line everybody sings along with
        const bool hard = c.mode == 2 || (c.mode == 1 && c.tspeed > 0.985f);
        const float shift = c.pitch + c.fine + bend;
        Sing v;
        v.note = corr + shift; v.hz = hard ? noteHz((c.mode == 2 ? c.rnote : target) + shift) : 0.0f;
        const float size = std::exp2(clampf(c.formant + c.link * c.pitch, -24.0f, 24.0f) / 12);
        v.size = size; v.growl = c.growl; v.rasp = c.rasp; v.hiss = 1;
        if (c.bent) { v.rom = c.rom; v.jumble = c.jumble; }
        singNote = voiced ? (hard ? (c.mode == 2 ? c.rnote : target) : base) + c.pitch : 0.0f;

        // ---- the voice itself ----
        const float a10 = snap ? 1.0f : std::min(1.0f, n / (0.012f * sr));
        float x[STEP]; float side[STEP] = {0};
        const bool pl = isPlain(); const float p0 = plain; plain += clampf((pl ? 1.0f : 0.0f) - plain, -n / (0.02f * sr), n / (0.02f * sr));
        if (plain < 1 || p0 < 1) lead.run(th, warp, v, now, x, n, true); else { std::fill(x, x + n, 0.0f); lead.next = std::max(lead.next, now + n + 16); for (auto& g : lead.g) g.on = false; }
        if (plain > 0 || p0 > 0) {
            const int64_t at = th.head - n - int64_t(dlat);
            for (int i = 0; i < n; i++) { const float t = lerp(p0, plain, float(i + 1) / n); x[i] = lerp(x[i], th.at(at + i), t); side[i] = t * th.side[size_t((at + i) & kMask)]; }
        }
        float e2 = 0; const float tremble = 1 + 0.35f * shake;
        for (int i = 0; i < n; i++) { x[i] *= tremble; e2 += x[i] * x[i]; }
        const float rms = std::sqrt(e2 / n);
        openEnv += (rms > openEnv ? 0.35f : 0.06f) * (rms - openEnv);
        if (c.nose > 0) for (int i = 0; i < n; i++) x[i] += c.nose * (1.5f * noseA.band(cN1, x[i]) - 0.75f * noseB.low(cN2, x[i]) - 0.35f * x[i]);
        if (c.breath > 0) for (int i = 0; i < n; i++) x[i] = x[i] * (1 - 0.35f * c.breath) + c.breath * c.breath * 1.8f * openEnv * brHp.high(cB, polar(rng));

        // ---- layers ----
        float L[STEP] = {0}, R[STEP] = {0}, y[STEP];
        const float l0 = gLead, h0 = gHarm, d0 = gDoub;
        gLead += a10 * (c.lead - gLead); gHarm += a10 * (c.harm - gHarm); gDoub += a10 * (c.doub - gDoub);
        for (int i = 0; i < n; i++) { const float g = lerp(l0, gLead, float(i + 1) / n); L[i] += g * (x[i] + side[i]); R[i] += g * (x[i] - side[i]); }
        float power = c.lead * c.lead;
        const float st0 = c.bent ? crackSt : 0.0f;
        static const float iv[] = {0, -24, -12, -8.5f, -7, -5, -3.5f, 0, 3.5f, 5, 7, 8.5f, 10.5f, 12, 24};
        if (h0 > 1e-4f || gHarm > 1e-4f) {
            for (int k = 0; k < 3; k++) {
                const int id = c.hnote[k];
                if (id <= 0) { sing[k].next = std::max(sing[k].next, now + n + 16); for (auto& g : sing[k].g) g.on = false; continue; }
                wander(k, n); power += c.harm * c.harm * c.hlev[k] * c.hlev[k];
                const float line = c.mode == 2 ? c.rnote : target;
                const float goal = iv[id] == 0 || std::fabs(iv[id]) >= 12 ? iv[id] : snapTo(line + iv[id], c.key, c.scale) - line;
                const float gq = 1 - std::exp(-n / ((0.004f + 0.25f * c.hglide * c.hglide) * sr));
                hset[k] = snap || leadVoiced < 0.05f ? goal : hset[k] + gq * (goal - hset[k]);
                Sing h; h.note = corr + c.fine + hset[k] + 0.35f * c.hhuman * drift[k] + 0.6f * (bend - st0) + st0;
                if (c.mode == 2) h.hz = noteHz(c.rnote + hset[k] + 0.35f * c.hhuman * drift[k] + bend);
                h.size = std::exp2(clampf(c.hform[k] + 7.0f * c.hsize, -24.0f, 24.0f) / 12); h.hiss = c.hhiss; h.late = c.hhuman * (0.006f + 0.022f * lag[k] + 0.006f * k) * sr;
                if (c.bent) { h.rom = c.rom == 2 ? 2 : 0; h.jumble = c.jumble; }
                sing[k].run(th, warp, h, now, y, n, false);
                const float pn = 0.25f * (1 + c.hpan[k]), gL = c.hlev[k] * std::sqrt(1 - 2 * pn) * 1.41f, gR = c.hlev[k] * std::sqrt(2 * pn) * 1.41f;
                for (int i = 0; i < n; i++) { const float g = lerp(h0, gHarm, float(i + 1) / n); L[i] += g * gL * y[i]; R[i] += g * gR * y[i]; }
            }
        }
        if (d0 > 1e-4f || gDoub > 1e-4f) {
            static const float det[MAXD] = {-1, 1, 0.55f, -0.6f, 0.85f, -0.35f, -0.8f, 0.3f}, del[MAXD] = {0.35f, 0.6f, 0.9f, 0.2f, 1.0f, 0.75f, 0.5f, 0.05f},
                               pan[MAXD] = {-1, 1, 0.55f, -0.55f, -0.8f, 0.8f, 0.25f, -0.25f}, big[MAXD] = {-0.7f, 0.6f, -1, 0.9f, 0.4f, -0.4f, 1, -0.85f};
            const float each = 1.0f / std::sqrt(float(c.dvoices)); power += c.doub * c.doub;
            for (int k = 0; k < c.dvoices; k++) {
                wander(3 + k, n);
                Sing h = v; h.growl = 0; h.rasp = 0.5f * c.rasp; h.hiss = c.dhiss;
                const int o = c.doct == 0 ? 0 : (k & 2) || c.dvoices == 2 ? (c.doct == 1 ? -12 : c.doct == 2 ? 12 : (k & 1) ? 12 : -12) : 0;
                const float off = c.ddet * det[k] + 0.30f * c.ddrift * drift[3 + k] + o;
                h.note += off; if (h.hz > 0) h.hz *= std::exp2(off / 12);
                h.size = size * std::exp2(c.dsize * 3.2f * big[k] / 12); h.late = (0.001f * c.dtime * del[k] + 0.012f * c.ddrift * lag[3 + k]) * sr;
                dbl[k].run(th, warp, h, now, y, n, false);
                const float pn = 0.25f * (1 + pan[k] * c.dwidth), gL = each * std::sqrt(1 - 2 * pn) * 1.41f, gR = each * std::sqrt(2 * pn) * 1.41f;
                for (int i = 0; i < n; i++) { const float g = lerp(d0, gDoub, float(i + 1) / n); L[i] += g * gL * y[i]; R[i] += g * gR * y[i]; }
            }
            for (int k = c.dvoices; k < MAXD; k++) { dbl[k].next = std::max(dbl[k].next, now + n + 16); for (auto& g : dbl[k].g) g.on = false; }
        }

        // ---- machines ----
        RobotCtl& b = c.bot; b.rot = c.bent ? c.rot : 0.0f;
        const float v0 = gVoc; gVoc += a10 * (b.vocode - gVoc);
        const bool needV = gVoc > 1e-4f, needT = b.talk > 0 || b.comp > 0 || b.whisp > 0 || gTract > 1e-4f;
        gTract += a10 * ((b.talk > 0 || b.comp > 0 || b.whisp > 0 ? 1.0f : 0.0f) - gTract);
        if (needV || needT) {
            const float follow = (hard ? (c.mode == 2 ? c.rnote : target) : target) + c.pitch + c.fine;
            const float root = c.csrc ? c.cnote : hearNote > 0 ? follow : 48.0f;
            chord(root);
            b.hz = noteHz(root + 12 * c.coct + 0.7f * bend);
            float cl[STEP], cr[STEP], vl[STEP], vr[STEP];
            car.run(b, sr, cl, cr, n);
            power += b.vocode * b.vocode + b.talk * b.talk + b.comp * b.comp + 0.35f * b.whisp * b.whisp;
            if (needV) {
                voc.run(b, x, cl, cr, vl, vr, n, sr, 0);
                for (int i = 0; i < n; i++) { const float g = lerp(v0, gVoc, float(i + 1) / n); L[i] += g * vl[i]; R[i] += g * vr[i]; }
            } else voc.fade = 0;
            if (b.whisp > 0 && b.wair > 0) for (int i = 0; i < n; i++) { const float a = b.whisp * b.wair * 0.30f * openEnv * airHp.high(cS, polar(rng)); L[i] += a; R[i] += a; }
            if (needT) tract.run(b, x, cl, cr, noteHz(clampf(hearNote > 0 ? follow : 48.0f, 24.0f, 96.0f)), voiced, L, R, n);
            // S sounds go past the machines as they are
            const float s0 = gS; gS += a10 * (b.hiss * b.hiss * 1.6f * std::max(b.vocode, std::max(b.talk, 0.7f * b.comp)) - gS);
            for (int i = 0; i < n; i++) { const float h = lerp(s0, gS, float(i + 1) / n) * sHp.high(cS, x[i]); L[i] += h; R[i] += h; }
        } else voc.fade = 0;

        // ---- BENT: old memory and a flat battery ----
        if (c.bent) bend8(L, R, n);

        // ---- drive, then as loud as what came in ----
        const float norm = 1.0f / std::sqrt(std::max(power, 0.05f)); const float n0 = gl; gl += a10 * (norm - gl);
        const float drv = 1 + 14 * c.drive * c.drive;
        const float kl = 1 - std::exp(-kTwoPi * 1500.0f / sr);
        float d2 = 0, w2 = 0;
        for (int i = 0; i < n; i++) {
            const float g = lerp(snap ? gl : n0, gl, float(i + 1) / n);
            float l = L[i] * g, r = R[i] * g;
            if (c.drive > 0) { l *= drv; r *= drv; l = l / (1 + 0.8f * c.drive * std::fabs(l)); r = r / (1 + 0.8f * c.drive * std::fabs(r)); }
            L[i] = l; R[i] = r;
            // loudness ears, dry and wet: highs count more
            const float dm = 0.5f * (dl[i] + dr[i]), ds = 0.5f * (dl[i] - dr[i]); kwD[0] += kl * (dm - kwD[0]); const float a = dm + 0.58f * (dm - kwD[0]); d2 += a * a + ds * ds * 1.6f;
            const float wm = 0.5f * (l + r), ws = 0.5f * (l - r); kwW[0] += kl * (wm - kwW[0]); const float q = wm + 0.58f * (wm - kwW[0]); w2 += q * q + ws * ws * 1.6f;
        }
        const float v1 = gov;
        if (d2 / n > 3e-7f && !warp.frozen) {
            // stutter, backwards and drag bring a sound later than it came in: then the loudest of the last seconds count, not "now"
            const bool moved = warp.on;
            const float q = std::min(1.0f, n / ((moved || warm < int(0.5f * sr) ? 0.08f : 0.45f) * sr)), fall = 1 - n / (3.0f * sr); warm = moved ? 0 : warm + n;
            eD += q * (d2 / n - eD); eW += q * (w2 / n - eW); topD = std::max(eD, topD * fall); topW = std::max(eW, topW * fall);
            float to = clampf(std::sqrt((eD + 1e-9f) / (eW + 1e-9f)) * 0.93f, 0.05f, 5.0f);
            if (moved) to = topW < 0.1f * topD ? std::min(gov, 1.0f) : clampf(std::sqrt((topD + 1e-9f) / (topW + 1e-9f)) * 0.93f, 0.05f, 2.0f);
            gov += std::min(1.0f, n / (0.06f * sr)) * (to - gov);
        }
        for (int i = 0; i < n; i++) { const float g = lerp(v1, gov, float(i + 1) / n); L[i] = clampf(L[i] * g, -4.0f, 4.0f); R[i] = clampf(R[i] * g, -4.0f, 4.0f); }

        // ---- ensemble, chopper, room ----
        ens.c = c.ens;
        if (c.ens.ens > 0 || ens.wNow[0] < 0.9999f) {
            float in3[3][TICK], el[TICK], er[TICK];
            for (int i = 0; i < n; i++) { in3[0][i] = L[i]; in3[1][i] = 0.5f * (L[i] + R[i]); in3[2][i] = R[i]; }
            ens.ensemble(in3, el, er, n);
            const float t = c.ens.ens == 4 ? 0.86f : c.ens.ens == 1 ? 0.92f : 0.90f;
            const float g = lerp(t, 1.0f, ens.wNow[0]);
            for (int i = 0; i < n; i++) { L[i] = g * el[i]; R[i] = g * er[i]; }
        }
        chop(L, R, n);
        for (int i = 0; i < n; i++) leakBuf[i] = 0.5f * (L[i] + R[i]);
        fx.process(L, R, n, fxs);
        for (int i = 0; i < n; i++) { outL[i] = L[i]; outR[i] = R[i]; wetDryL[i] = dl[i]; wetDryR[i] = dr[i]; }
        const float open = sat(0.30f * std::log2(std::max(openEnv, 1e-5f) / 0.012f) * 0.75f);
        mouth += (open > mouth ? 0.35f : 0.10f) * (open - mouth);
        now += n; snap = false;
    }
    float wetDryL[STEP], wetDryR[STEP];                                 // the dry sound that belongs to the last step

    void chord(float root) {
        static const int8_t t[10][5] = {{0}, {0, 12, -12}, {0, 7, 12}, {0, 4, 7, 12}, {0, 3, 7, 12}, {0, 4, 7, 11}, {0, 3, 7, 10}, {0, 5, 7, 12}, {0, 3, 7, 10, 14}, {0, 3, 6, 12}};
        static const int8_t cnt[] = {1, 3, 3, 4, 4, 4, 4, 4, 5, 4, 4, 4};
        RobotCtl& b = c.bot; b.notes = cnt[c.chord];
        if (c.chord < 10) { for (int i = 0; i < b.notes; i++) b.st[i] = t[c.chord][i]; return; }
        const float r = std::floor(root + 0.5f);                        // Key Triad, Key 7th: the third, fifth and seventh the scale has
        b.st[0] = 0; b.st[1] = snapTo(r + 3.5f, c.key, c.scale) - r; b.st[2] = snapTo(r + 7, c.key, c.scale) - r; b.st[3] = c.chord == 10 ? 12 : snapTo(r + 10.5f, c.key, c.scale) - r;
    }
    void chop(float* L, float* R, int n) {
        if (c.xdepth <= 0 && chopG > 0.9999f) { chopG = 1; return; }
        static const double len[] = {2, 1, 0.5, 1.0 / 3, 0.25, 1.0 / 6, 0.125};
        const double per = c.bpm / (60.0 * sr);
        const float q = 1 - std::exp(-1.0f / ((0.0012f + 0.035f * c.xsoft * c.xsoft) * sr));
        for (int i = 0; i < n; i++) {
            double p = (beat + per * i) / len[c.xrate]; p -= std::floor(p);
            const float to = 1 - c.xdepth * (p < c.xduty ? 0.0f : 1.0f);
            chopG += q * (to - chopG); L[i] *= chopG; R[i] *= chopG;
        }
    }
    void bend8(float* L, float* R, int n) {
        sag += std::min(1.0f, n / (0.05f * sr)) * (openEnv - sag);
        if (c.rot > 0 && (rotLeft -= n) <= 0) { rotLeft = int(sr * (0.02f + 0.18f * rnd())); rotMask = rnd() < 0.25f + 0.6f * c.rot ? int(rnd() * std::exp2(1 + 5.5f * c.rot)) & 63 : 0; }
        const float inc = c.xtal > 0 ? std::exp2(-4.6f * c.xtal * (1 + 0.12f * fastSin(shPh))) : 1.0f, dead = c.starve * c.starve * 0.05f, roof = 1 - 0.85f * c.starve * sat(0.4f + 4 * sag);
        for (int i = 0; i < n; i++) {
            float l = L[i], r = R[i];
            if (c.starve > 0) {
                l = l > dead ? l - dead : l < -dead ? l + dead : 0; r = r > dead ? r - dead : r < -dead ? r + dead : 0;
                l = clampf(l, -0.5f * roof, 0.6f * roof); r = clampf(r, -0.5f * roof, 0.6f * roof);
            }
            if (c.xtal > 0) { xph += inc; if (xph >= 1) { xph -= std::floor(xph); xh[0] = l; xh[1] = r; } l = xh[0]; r = xh[1]; }
            if (c.rot > 0) {
                l = float(int(clampf(l, -1.0f, 1.0f) * 127) ^ rotMask) / 127.0f; r = float(int(clampf(r, -1.0f, 1.0f) * 127) ^ rotMask) / 127.0f;
                if (rotMask && openEnv < 0.002f) { l = r = 0; }                         // stuck bits are only heard while somebody speaks
            }
            L[i] = l; R[i] = r;
        }
    }
};

}  // namespace th

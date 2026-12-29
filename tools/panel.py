"""One ordered contract for Throatz: the parameter list (order and ids are permanent once released), which page and
Q-Link column each parameter is on, and src/th_params.h for the engine. tools/make_skin.py imports it to draw the skin.

    python tools/panel.py        writes src/th_params.h and refreshes plugin.json
"""
import json, pathlib

VERSION = "0.1.1"
UID = "Thrz"
DESCRIPTION = ("A voice changer for vocals and anything else that sings. Pitch and formant move apart from each other, with natural, tuned "
               "and robot modes; three harmony singers that stay in key; two to eight doubles with their own timing and throats; a 24-band "
               "vocoder, a talk box, a speech chip and a whisper, all in parallel; growl, rasp, breath, nose and a shaky old voice; "
               "freeze, stutter, drag and backwards in time with the song; ensemble, chopper, drive, echo, reverb and a BENT page.")
root = pathlib.Path(__file__).resolve().parents[1]

MODE = ["Natural", "Tuned", "Robot"]
ROOTS = ["C", "Db", "D", "Eb", "E", "F", "Gb", "G", "Ab", "A", "Bb", "B"]
SCALES = ["Chromatic", "Major", "Minor", "Harm Minor", "Dorian", "Mixolydian", "Maj Penta", "Min Penta", "Blues"]
NOTES = [r + str(o) for o in range(1, 6) for r in ROOTS]                 # C1 .. B5, midi 24 .. 83
OFFON = ["Off", "On"]
STUT = ["Off", "1/2", "1/4", "1/8", "1/8 T", "1/16", "1/16 T", "1/32"]
BACK = ["Off", "1/4", "1/2", "1 Bar"]
IVS = ["Off", "-2 Oct", "-1 Oct", "-6th", "-5th", "-4th", "-3rd", "Unison", "+3rd", "+4th", "+5th", "+6th", "+7th", "+1 Oct", "+2 Oct"]
VOICES = ["2", "4", "6", "8"]
DOCT = ["Off", "Low", "High", "Both"]
ENS = ["Off", "Triple", "Duo", "Chorus", "Trio + Ch"]
CHOPS = ["1/2", "1/4", "1/8", "1/8 T", "1/16", "1/16 T", "1/32"]
CSRC = ["Follow", "Fixed"]
CHORDS = ["Single", "Octaves", "Fifth", "Major", "Minor", "Maj 7", "Min 7", "Sus 4", "Min 9", "Dim", "Key Triad", "Key 7th"]
WAVES = ["Saw", "Pulse", "Buzz", "Organ"]
BANDS = ["8", "12", "16", "24"]
DIVS = ["1/16", "1/8 T", "1/8", "1/8 D", "1/4", "1/4 D", "1/2"]
ROM = ["Stock", "Twins", "Inside Out"]
BEND = ["Stock", "Bent"]

pages = {}      # page -> list of columns, each (caption, [parameter indices])
params = []     # (id, name, default, lo, hi, unit, kind, choices, decimals)


def page(label):
    global cols
    cols = pages.setdefault(label, [])


def col(caption):
    global slots
    slots = []
    cols.append((caption, slots))


def add(id, name, val, lo=0, hi=100, unit="%", kind="float", choices=None, dec=0):
    slots.append(len(params))
    params.append((id, name, val, lo, hi, unit, kind, choices, dec))


def choice(id, name, opts, index=0):
    add(id, name, index, 0, len(opts) - 1, "", "choice", opts)


def whole(id, name, val, lo, hi, unit=""):
    add(id, name, val, lo, hi, unit, "int")


# Parameter 0 is the master volume: the MPC nudges parameter 0 on every load. It is drawn on THROAT (OUT, bottom).
page("THROAT")
col("OUT")
add("volume", "Volume", 0, -40, 6, "dB", dec=1)
add("mix", "Mix", 100)
out = slots
col("VOICE")
whole("pitch", "Pitch", 0, -24, 24, "st")
add("formant", "Formant", 0, -12, 12, "st", dec=1)   # the size of the throat, apart from the note
choice("mode", "Mode", MODE, 0)                      # as sung / pulled to the scale / one note
add("growl", "Growl", 0)                             # every other beat of the vocal cords is weaker: an octave below appears
col("LAYERS")
add("harm", "Harmony", 0)
add("doub", "Doubler", 45)
add("vocode", "Vocoder", 0)
add("talk", "Talk Box", 0)

page("TUNE")
col("TUNE")
choice("key", "Key", ROOTS, 0)
choice("scale", "Scale", SCALES, 0)
add("tspeed", "Tune Speed", 70)                      # 100 = at once, the hard-tuned sound
choice("rnote", "Robot Note", NOTES, NOTES.index("C3"))
col("PITCH")
add("fine", "Fine", 0, -100, 100, "ct")
add("link", "Throat Link", 0, -100, 100)             # the formant follows the Pitch knob: +100 = like tape
add("vib", "Vibrato", 0)
add("vrate", "Vibrato Rate", 5.2, 0.5, 12, "Hz", "log", dec=1)
col("CHARACTER")
add("rasp", "Rasp", 0)
add("breath", "Breath", 0)
add("nose", "Nose", 0)
add("shake", "Shake", 0)                             # an old, unsteady voice
col("TIME")
choice("freeze", "Freeze", OFFON, 0)                 # holds the vowel that was sounding for as long as you like
choice("stutter", "Stutter", STUT, 0)
choice("back", "Backwards", BACK, 0)
add("drag", "Drag", 0)                               # slower than time, catching up every two beats

page("HARMONY")
for n, (iv, lev, pan) in enumerate((("+3rd", 90, -45), ("+5th", 80, 45), ("Off", 80, 0)), 1):
    col("SINGER %d" % n)
    choice("h%dnote" % n, "S%d Interval" % n, IVS, IVS.index(iv))
    add("h%dlev" % n, "S%d Level" % n, lev)
    add("h%dform" % n, "S%d Formant" % n, 0, -12, 12, "st", dec=1)
    add("h%dpan" % n, "S%d Pan" % n, pan, -100, 100, "")
col("ALL SINGERS")
add("hhuman", "Sing Human", 30)                      # late, a little off pitch, never the same twice
add("hglide", "Sing Glide", 20)
add("hhiss", "Sing S", 40)                           # how much of the S sounds the singers join in with
add("hsize", "Sing Size", 0, -100, 100, "")          # all of them giants .. children

page("DOUBLER")
col("CROWD")
choice("dvoices", "Dbl Voices", VOICES, 0)
add("ddet", "Dbl Detune", 9, 0, 60, "ct")
add("dtime", "Dbl Time", 18, 0, 80, "ms")
add("dwidth", "Dbl Width", 90)
col("LOOSE")
add("ddrift", "Dbl Drift", 35)
add("dsize", "Dbl Throats", 25)                      # how different their throats are
choice("doct", "Dbl Octaves", DOCT, 0)
add("dhiss", "Dbl S", 50)
col("ENSEMBLE")
choice("ens", "Ens Mode", ENS, 0)
add("ensdepth", "Ens Depth", 45)
add("ensrate", "Ens Speed", 100, 25, 400, "%", "log")
add("enstone", "Ens Tone", 85)
col("CHOPPER")
add("xdepth", "Chop Depth", 0)
choice("xrate", "Chop Rate", CHOPS, 4)
add("xduty", "Chop Length", 50, 5, 95)
add("xsoft", "Chop Soft", 25)

page("CARRIER")
col("NOTE")
choice("csrc", "Carr Source", CSRC, 0)               # the note you sing (tuned), or one that stays
choice("cnote", "Carr Note", NOTES, NOTES.index("C3"))
choice("chord", "Carr Chord", CHORDS, 0)
whole("coct", "Carr Octave", 0, -2, 2)
col("WAVE")
choice("cwave", "Carr Wave", WAVES, 0)
add("cdet", "Carr Detune", 12, 0, 50, "ct")
add("csub", "Carr Sub", 20)
add("cnoise", "Carr Noise", 8)
col("BANDS")
choice("bands", "Voc Bands", BANDS, 3)
add("bshift", "Voc Shift", 0, -12, 12, "st", dec=1)
add("bwidth", "Voc Ring", 40)                        # broad and soft .. narrow and ringing
add("hiss", "Voc S", 50)
col("MOVE")
add("rise", "Voc Rise", 3, 0.5, 200, "ms", "log", dec=1)
add("fall", "Voc Fall", 25, 3, 3000, "ms", "log")
add("btilt", "Voc Tilt", 0, -100, 100, "")
add("bwide", "Voc Wide", 50)

page("ROBOTS")
col("LEVELS")
add("lead", "Voice", 100)                            # the voice itself, after VOICE and CHARACTER
add("comp", "Computer", 0)
add("whisp", "Whisper", 0)
col("TALK BOX")
add("tbite", "Talk Bite", 50)
add("tdrive", "Talk Drive", 30)
add("tmouth", "Talk Mouth", 100, 0, 200)
col("COMPUTER")
add("crate", "Comp Rate", 30, 3, 100, "Hz", "log")   # how often the chip changes its mind
whole("cbits", "Comp Bits", 4, 1, 8)
add("cflat", "Comp Flat", 60)                        # none of the tune left
add("cbuzz", "Comp Buzz", 60)
col("WHISPER")
add("wmouth", "Whis Mouth", 100, 0, 200)
add("wtone", "Whis Tone", 0, -100, 100, "")
add("wair", "Whis Air", 40)

page("FX")
col("INPUT")
add("locut", "In Low Cut", 70, 20, 600, "Hz", "log")
add("gate", "In Gate", 10)
add("squeeze", "In Squeeze", 25)
add("dess", "In De-Ess", 0)
col("COLOUR")
add("drive", "Drive", 0)
add("low", "Low", 0, -12, 12, "dB", dec=1)
add("high", "High", 0, -12, 12, "dB", dec=1)
add("wide", "Width", 100, 0, 200)
col("ECHO")
add("dmix", "Echo", 0)
choice("dtime2", "Echo Time", DIVS, 3)
add("dfb", "Echo Repeat", 35, 0, 95)
add("dtone", "Echo Tone", 55)
col("REVERB")
add("rmix", "Reverb", 8)
add("rsize", "Reverb Size", 45)
add("rdamp", "Reverb Damp", 45)
add("rmod", "Reverb Mod", 30)

# BENT: the eight house bends. Bend at Stock = every knob here ignored, output bit for bit the same.
page("BENT")
col("THE VOICE BOX")
add("b_crack", "Crack", 0)                           # the voice breaks
add("b_jumble", "Jumble", 0)                         # words out of order
add("b_leak", "Leak", 0)                             # the mouth talks into its own ear
add("b_starve", "Starve", 0)                         # a flat battery
col("THE MEMORY")
add("b_xtal", "Xtal", 0)                             # a finger on the crystal
add("b_rot", "Bit Rot", 0)                           # data lines that short
choice("b_rom", "ROM", ROM, 0)
choice("bent", "Bend", BEND, 0)

# Display parameters, appended after the sound. Not on a Q-Link, not automatable; the engine sets them.
MOUTHS = 12                                          # pictures of the mouth, shut .. wide open
page("LIVE")
col("LIVE")
add("mouth", "Mouth", 0, 0, 1, "")
whole("heard", "Hears", 0, 0, 127)
whole("sung", "Sings", 0, 0, 127)

ID = {p[0]: i for i, p in enumerate(params)}
assert len(ID) == len(params) and len({p[1] for p in params}) == len(params)
SOUND = ID["mouth"]      # number of sound parameters (programs set these)
pages["THROAT"] = pages["THROAT"][1:] + [("OUT", [ID["dmix"], ID["rmix"], ID["mix"], ID["volume"]])]
del pages["LIVE"]
TABS = [("THROAT", 0, 0), ("TUNE", 1, 0), ("HARMONY", 2, 0), ("DOUBLER", 2, 1), ("CARRIER", 3, 0), ("ROBOTS", 3, 1), ("FX", 4, 0), ("BENT", 5, 0)]
KNOBS = [("pitch", "Pitch"), ("formant", "Formant"), ("mix", "Mix")]
SHIFT = [("doub", "Doubler"), ("vocode", "Vocoder"), ("harm", "Harmony")]


def generate():
    path = root / "plugin.json"
    p = json.loads(path.read_text()) if path.exists() else {}
    kn = lambda l: [{"parameter": ID[i], "label": t} for i, t in l]
    p.update({"name": "Throatz", "manufacturer": "GreasyCratez", "author": "GreasyCratez", "version": VERSION, "sdk-version": "1.2", "format": "vst2",
              "kind": "effect", "uid": UID, "numInputs": 2, "numOutputs": 2, "category": "Effect", "shortName": "Throatz",
              "knobs": kn(KNOBS), "shiftKnobs": kn(SHIFT),
              "file32": "VST/throatz-arm32.so", "file64": "VST/throatz-arm64.so", "description": DESCRIPTION,
              "url": "https://greasy.wtf/cratez", "license": "MIT"})
    path.write_text(json.dumps(p, indent=2) + "\n")
    enum = ", ".join("k" + a[0] for a in params)
    src = ["// Written by tools/panel.py: do not edit. The order and the ids are permanent.", "#pragma once",
           '#include "mpc_plugin.h"', "namespace th {", "enum Param { " + enum + ", Count };",
           "constexpr int kSound = k%s, MOUTHS = %d;" % (params[SOUND][0], MOUTHS),
           "inline mpc::Param descriptor(int i) {", "    switch (i) {"]
    for i, (id, name, v, lo, hi, u, k, c, dec) in enumerate(params):
        a = '%s,%s,%s,""' % (lo, hi, v)                       # the unit is part of the value's text (unitOf), so no host shows it twice
        if k in ("float", "log"):
            a += ",%d" % dec
        if k == "choice":
            a = "{" + ",".join(json.dumps(t) for t in c) + "}," + str(v)
        src.append('    case %d: return mpc::%sParam("%s","%s",%s);' % (i, k, id, name, a))
    (root / "src/th_params.h").write_text("\n".join(src + ["    default: return {};", "    }", "}",
        "constexpr const char* unitOf[] = {" + ",".join('"%s"' % p[5] for p in params) + "};", "}"]) + "\n")
    print("panel: %d parameters (%d sound + %d display), %d pages" % (len(params), SOUND, len(params) - SOUND, len(TABS)))


if __name__ == "__main__":
    generate()

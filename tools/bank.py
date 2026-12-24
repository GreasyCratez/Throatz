"""Throatz factory programs: the source of truth. Writes src/th_bank.h.

    python tools/bank.py

A program is a name plus the parameters that differ from the defaults (ids from tools/panel.py; a choice may be given by its
name). The engine rides every program to the loudness of what comes in, so there are no level trims here. Names are plain
words, never brands or artists. Program 0 is the default sound: all six Knob FX knobs do something at once from there.
"""
import pathlib
import panel

root = pathlib.Path(__file__).resolve().parents[1]


def P(name, *packs, **kw):
    v = {}
    for d in (*packs, kw):
        v.update(d)
    out = {}
    for k, x in v.items():
        assert k in panel.ID, (name, k)
        p = panel.params[panel.ID[k]]
        if isinstance(x, str):
            assert p[6] == "choice" and x in p[7], (name, k, x)
            x = p[7].index(x)
        assert p[3] <= x <= p[4], (name, k, x)
        out[k] = x
    assert len(name) <= 24 and len(out) <= 48, name
    return name, out


ONE = dict(doub=0)                                   # the voice alone
DRY = dict(rmix=0)
HALL = dict(rmix=32, rsize=78, rdamp=35)
ROOM = dict(rmix=16, rsize=40)
NOVOX = dict(lead=0, doub=0)                         # machines only
HARD = dict(mode="Tuned", tspeed=100)
BENT = dict(bent="Bent")

PROGRAMS = [
    P("Two Of You"),
    # ---- everyday vocals ----
    P("Lead Polish", squeeze=45, dess=35, locut=90, high=1.5, doub=22, dtime=12, rmix=12),
    P("Wide Double", doub=70, ddet=12, dtime=24, dwidth=100, ddrift=45),
    P("Quad Stack", doub=80, dvoices="4", ddet=14, dtime=30, dsize=35, squeeze=35),
    P("Backing Crowd", doub=100, lead=45, dvoices="8", ddet=26, dtime=60, ddrift=80, dsize=70, dhiss=30, rmix=20, rsize=55),
    P("String Ensemble Voice", ONE, ens="Triple", ensdepth=60, rmix=18),
    P("Dream Chorus", doub=40, ens="Trio + Ch", ensdepth=70, dmix=14, dtime2="1/4 D", rmix=30, rsize=75),
    P("Octave Shadow", doub=60, doct="Low", dvoices="2", ddet=4, dtime=8),
    # ---- pitch and throat ----
    P("Deep Narrator", ONE, pitch=-4, formant=-3.5, squeeze=45, low=2),
    P("Giant", ONE, pitch=-12, formant=-6, rmix=14, rsize=60),
    P("Chipmunk", ONE, pitch=12, formant=7),
    P("Little Sister", ONE, pitch=5, formant=3.5),
    P("Big Brother", ONE, pitch=-5, formant=-3),
    P("Same Note Small Head", ONE, formant=7),
    P("Same Note Huge Head", ONE, formant=-7),
    P("Slowed Tape Vocal", ONE, pitch=-3, link=100, high=-2, rmix=16, squeeze=35),
    P("Tenor To Alien", pitch=7, formant=-6, doub=30, dmix=12),
    # ---- tuned ----
    P("Gentle Tune C Major", mode="Tuned", tspeed=45, scale="Major", doub=30, rmix=12),
    P("Hard Tune C Minor", HARD, scale="Minor", doub=35, dmix=12, dtime2="1/8 D", rmix=14, squeeze=45),
    P("Hard Tune High Drama", HARD, scale="Minor", pitch=12, formant=2, harm=45, h1note="-1 Oct", h2note="+5th", rmix=24, rsize=70, dmix=16),
    P("One Note Robot", ONE, DRY, mode="Robot", rnote="C3"),
    P("Two Robots Low And High", DRY, mode="Robot", rnote="C2", doub=70, doct="High", ddet=3, dtime=4, ddrift=0),
    # ---- harmony ----
    P("Third And Fifth", harm=75, scale="Major", doub=25, rmix=14),
    P("Gospel Block", harm=95, scale="Major", h1note="+3rd", h2note="+5th", h3note="-1 Oct", h3lev=85, hhuman=50, doub=30, rmix=22, rsize=60),
    P("Minor Trio", harm=85, scale="Minor", h1note="+3rd", h2note="-4th", h3note="+1 Oct", h3lev=45, h3form=3, hhuman=40, rmix=20),
    P("Barbershop Below", harm=90, scale="Mixolydian", h1note="-3rd", h2note="-5th", h3note="-1 Oct", h3lev=80, hhuman=35),
    P("Octave Tower", harm=90, h1note="-2 Oct", h2note="-1 Oct", h3note="+1 Oct", h1form=-4, h2form=-2, h3form=3, h1pan=0, h2pan=-40, h3pan=40),
    P("Children Behind Me", harm=85, scale="Major", h1note="+1 Oct", h2note="+3rd", h3note="+6th", hsize=60, hhuman=75, h3lev=60, h3pan=-20, rmix=26, rsize=65),
    # ---- machines ----
    P("Classic Vocoder", NOVOX, vocode=100, chord="Minor", csrc="Fixed", cnote="C3", rmix=10),
    P("Vocoder Follows Me", lead=25, doub=0, vocode=100, chord="Key Triad", scale="Minor", cdet=18, rmix=16),
    P("Eight Bands Of Steel", NOVOX, DRY, vocode=100, bands="8", cwave="Pulse", bwidth=65, chord="Fifth", coct=-1, csub=50, hiss=60),
    P("Frozen Organ Choir", NOVOX, vocode=100, cwave="Organ", chord="Maj 7", csrc="Fixed", cnote="F3", fall=900, rise=30, ens="Triple", rmix=30, rsize=75),
    P("Talk Box Funk", NOVOX, DRY, talk=100, mode="Tuned", tspeed=90, scale="Min Penta", tbite=60, tdrive=55, cwave="Saw", cdet=0, csub=0, cnoise=0, vib=20),
    P("Talk Box Chords", NOVOX, talk=100, chord="Key 7th", scale="Dorian", tbite=65, tdrive=20, ens="Chorus", rmix=14),
    P("Speech Chip 1980", NOVOX, DRY, comp=100, crate=28, cbits=4, cflat=85, cbuzz=85),
    P("Broken Announcer", NOVOX, comp=100, crate=9, cbits=2, cflat=100, cbuzz=100, hiss=10, dmix=14, dtime2="1/8", rmix=8),
    P("Only A Whisper", NOVOX, whisp=100, wair=60, rmix=18, rsize=55),
    P("Whisper Under Voice", whisp=80, doub=20, wair=70, wtone=30, rmix=14),
    P("Human And Machine", vocode=60, doub=20, chord="Fifth", coct=-1, rmix=12),
    P("All Of Us At Once", harm=50, doub=50, vocode=45, talk=35, whisp=30, scale="Minor", chord="Key Triad", rmix=20, rsize=60),
    # ---- character ----
    P("Monster Under The Bed", ONE, pitch=-9, formant=-7, growl=75, rasp=25, drive=30, rmix=20, rsize=55),
    P("Growl Metal", growl=90, rasp=35, drive=45, doub=40, dvoices="4", dsize=50, squeeze=55),
    P("Witch", ONE, pitch=3, formant=5, rasp=45, nose=55, shake=45, rmix=20),
    P("Very Old Man", ONE, pitch=-1, formant=-1, shake=75, rasp=30, breath=35, nose=25),
    P("Phone In The Nose", ONE, DRY, nose=100, locut=350, high=-5, drive=35),
    P("Breathy Secret", breath=75, squeeze=55, doub=30, dtime=10, high=2, rmix=14),
    # ---- time ----
    P("Hold That Vowel", freeze="On", harm=60, scale="Major", doub=50, dvoices="4", ens="Triple", rmix=34, rsize=80),
    P("Stutter Sixteen", ONE, stutter="1/16", dmix=14, dtime2="1/8 D", volume=-1.5),
    P("Backwards Words", doub=25, back="1/2", dmix=16, rmix=26, rsize=65),
    P("Dragging Feet", ONE, drag=70, pitch=-3, formant=-2, rmix=18),
    P("Chopped Choir", harm=80, scale="Minor", xdepth=100, xrate="1/16", xduty=55, xsoft=15, doub=40, dmix=16, dtime2="1/8 D", rmix=22),
    P("Trance Vowel", NOVOX, freeze="On", vocode=100, chord="Min 7", csrc="Fixed", cnote="A2", xdepth=100, xrate="1/16", xduty=60, rmix=24, dmix=22, volume=4),
    # ---- bent ----
    P("Bent: Voice Breaks", ONE, BENT, b_crack=70),
    P("Bent: Word Salad", ONE, BENT, b_jumble=65, dmix=10),
    P("Bent: Flat Batteries", ONE, BENT, b_starve=70, b_xtal=30),
    P("Bent: Wrong Address", BENT, DRY, b_rot=65, vocode=60, comp=50, lead=40, doub=0),
    P("Bent: Twins Inside Out", ONE, BENT, b_rom="Twins", b_xtal=25, b_leak=30),
    P("Bent: Everything Leaks", BENT, b_leak=60, b_crack=30, b_jumble=25, b_starve=25, b_rom="Inside Out", rmix=18),
]


def main():
    names = [n for n, _ in PROGRAMS]
    assert len(set(names)) == len(names)
    out = ["// Written by tools/bank.py: do not edit.", "#pragma once", '#include "th_params.h"', "namespace th {",
           "struct BankValue { int id; float value; };", "struct BankProgram { const char* name; int count; BankValue values[48]; };",
           "static const BankProgram factoryBank[] = {"]
    for name, v in PROGRAMS:
        v = v or {"volume": panel.params[0][2]}
        out.append('    {"%s", %d, {%s}},' % (name, len(v), ", ".join(("{k%s, %gf}" if x != int(x) else "{k%s, %d}") % (k, x) for k, x in v.items())))
    (root / "src/th_bank.h").write_text("\n".join(out + ["};", "}"]) + "\n")
    print("bank: %d programs" % len(PROGRAMS))


if __name__ == "__main__":
    main()

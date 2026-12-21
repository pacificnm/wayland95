#!/usr/bin/env python3
"""Makes the tab files the App.tabs and tabengine tests read: one little song
(written for them: no one else's music) in every format the Studio reads.

    python3 tests/studio/fixtures/make-fixtures.py

Four bars for a guitar in drop D, a bass and drums; the second and the third
play twice; the third is in 3/4 and the tempo goes from 96 to 120 at the fourth.
"""
import io
import os
import struct
import zipfile
from xml.sax.saxutils import escape

HERE = os.path.dirname(os.path.abspath(__file__))
TITLE, SUBTITLE, ARTIST, ALBUM = "Fixture Riff", "For the tests", "The Test Tones", "Small Files"
WORDS, MUSIC, COPYRIGHT, TABBER = "A. Writer", "B. Composer", "Public domain", "C. Tabber"
LYRICS = "One two three four"

# Tunings from the lowest string; a guitar with a lowered sixth.
TRACKS = [
    dict(name="Lead Guitar", short="Gtr", program=29, tuning=[38, 45, 50, 55, 59, 64], channel=0),
    dict(name="Bass", short="Bs", program=33, tuning=[28, 33, 38, 43], channel=1),
    dict(name="Drum Kit", short="Dr", program=0, tuning=[], channel=9),
]
BARS = [
    dict(time=(4, 4), section="Intro"),
    dict(time=(4, 4), start=True, section="Verse"),
    dict(time=(3, 4), end=True),
    dict(time=(4, 4), section="Outro", tempo=120),
]
# Per track and bar: (note value, dotted, [(string from the lowest, fret, effects)]).
# Effects: h hammer-on, o reached by it, t tied, x dead, p palm mute, b bend, r let ring; drums give (line, MIDI note).
MUSIC_BARS = [
    [
        [(4, 0, [(0, 0, ""), (1, 0, ""), (2, 0, "")]), (4, 0, [(2, 2, "h")]), (4, 0, [(2, 4, "o")]), (4, 0, [])],
        [(8, 0, [(0, 3, "p")]), (8, 0, [(0, 3, "p")]), (4, 0, [(0, 5, "x")]), (2, 0, [(4, 3, "b")])],
        [(4, 1, [(5, 0, "r")]), (8, 0, [(5, 3, "")]), (4, 0, [(5, 5, "")])],
        [(2, 0, [(0, 0, "")]), (2, 0, [(0, 0, "t")])],
    ],
    [
        [(1, 0, [(0, 0, "")])],
        [(2, 0, [(1, 0, "")]), (2, 0, [(1, 2, "")])],
        [(2, 1, [(2, 0, "")])],
        [(1, 0, [(0, 0, "")])],
    ],
    [
        [(4, 0, [(0, 36, "")]), (4, 0, [(1, 38, "")]), (4, 0, [(0, 36, "")]), (4, 0, [(1, 38, "")])],
        [(4, 0, [(0, 36, ""), (3, 42, "")])] * 4,
        [(4, 0, [(0, 36, "")])] * 3,
        [(1, 0, [(0, 36, ""), (4, 49, "")])],
    ],
]


# --- Guitar Pro 3, 4 and 5 ---

class Binary:
    def __init__(self, version):
        self.v, self.o = version, bytearray()

    def u8(self, *vs):
        self.o += bytes(v & 255 for v in vs)

    def i32(self, *vs):
        for v in vs:
            self.o += struct.pack("<i", v)

    def zeros(self, n):
        self.o += bytes(n)

    def field(self, s, n):  # a length, then a fixed room
        b = s.encode("cp1252")
        self.u8(len(b))
        self.o += b.ljust(n, b"\0")

    def string(self, s):  # both lengths, then the text
        b = s.encode("cp1252")
        self.i32(len(b) + 1)
        self.u8(len(b))
        self.o += b


def guitar_pro(v):
    b = Binary(v)
    five = v >= 500
    b.field("FICHIER GUITAR PRO v%d.%02d" % (v // 100, v % 100), 30)
    for s in [TITLE, SUBTITLE, ARTIST, ALBUM, WORDS] + ([MUSIC] if five else []) + [COPYRIGHT, TABBER, ""]:
        b.string(s)
    b.i32(1)
    b.string("Made by a script")
    if not five:
        b.u8(0)
    if v >= 400:
        b.i32(1)
        for i in range(5):
            text = LYRICS.encode() if i == 0 else b""
            b.i32(1, len(text))
            b.o += text
    if five:
        b.i32(100, 0)
        b.zeros(11)
        b.i32(210, 297, 10, 10, 15, 10, 100)
        b.zeros(2)
        for i in range(10):
            b.string("")
        b.string("Moderate")
    b.i32(96)
    if five:
        b.u8(0, 1)
        b.i32(0)
    else:
        b.i32(1)
        if v >= 400:
            b.u8(0)
    programs = [0] * 64
    for t in TRACKS:
        programs[t["channel"]] = t["program"]
    for p in programs:
        b.i32(p)
        b.u8(13, 8, 0, 0, 0, 0, 0, 0)
    if five:
        b.o += b"\xff\xff" * 19
        b.i32(0)
    b.i32(len(BARS), len(TRACKS))
    before = (4, 4)
    for i, bar in enumerate(BARS):
        if five and i:
            b.u8(0)
        flags = (3 if bar["time"] != before or i == 0 else 0) | (4 if bar.get("start") else 0) | (8 if bar.get("end") else 0)
        flags |= 0x20 if "section" in bar else 0
        before = bar["time"]
        b.u8(flags)
        if flags & 3:
            b.u8(*bar["time"])
        if flags & 8:
            b.u8(2 if five else 1)
        if flags & 0x20:
            b.string(bar["section"])
            b.u8(255, 0, 0, 0)
        if five:
            if flags & 3:
                b.u8(2, 2, 2, 2)
            b.u8(0, 0)
    for i, t in enumerate(TRACKS):
        if five and i == 0:
            b.u8(0)
        drums = not t["tuning"]
        b.u8(1 if drums else 0)
        b.field(t["name"], 40)
        strings = [0] * 6 if drums else t["tuning"][::-1]
        b.i32(len(strings), *(strings + [0] * 7)[:7])
        b.i32(1, t["channel"] + 1, t["channel"] + 1, 24, 0)
        b.u8(255, 0, 0, 0)
        if five:
            b.zeros(2 + 3 + 12 + 12 + 12 + 4 + 4)
            b.string("")
            b.string("")
    if five:
        b.u8(0)
    for m in range(len(BARS)):
        for i, t in enumerate(TRACKS):
            beats = MUSIC_BARS[i][m]
            b.i32(len(beats))
            for n, beat in enumerate(beats):
                gp_beat(b, t, beat, chord=(i, m, n) == (0, 0, 0), tempo=BARS[m].get("tempo") if n == 0 and i == 0 else None)
            if five:
                b.i32(0)  # the second voice
                b.u8(0)
    return bytes(b.o)


def gp_beat(b, track, beat, chord, tempo):
    five = b.v >= 500
    value, dotted, notes = beat
    b.u8((1 if dotted else 0) | (2 if chord else 0) | (0x10 if tempo else 0) | (0 if notes else 0x40))
    if not notes:
        b.u8(2)  # a rest
    b.u8({1: -2, 2: -1, 4: 0, 8: 1, 16: 2}[value])
    if chord:  # the short kind: a name and six frets, the highest string's first
        b.u8(0)
        b.string("D5")
        b.i32(1, -1, -1, -1, 0, 0, 0)
    if tempo:
        b.u8(-1)
        if five:
            b.zeros(12 + 4)
        b.u8(*[-1] * 6)
        if five:
            b.string("")
        b.i32(tempo)
        b.u8(0)
        if five:
            b.u8(0)
        if b.v >= 400:
            b.u8(1)
        if five:
            b.u8(-1)
            b.string("")
            b.string("")
    strings = len(track["tuning"]) or 6
    played = 0
    for s, f, e in notes:
        played |= 1 << (6 - (strings - 1 - s))
    b.u8(played)
    for s, fret, effects in sorted(notes, reverse=True):
        special = [e for e in effects if e in ("hbr" if b.v < 400 else "hbrp")]
        b.u8(0x30 | (8 if special else 0))
        b.u8(2 if "t" in effects else 3 if "x" in effects else 1, 6, fret)
        if five:
            b.u8(0)
        if special:
            b.u8((1 if "b" in effects else 0) | (2 if "h" in effects else 0) | (8 if "r" in effects else 0))
            if b.v >= 400:
                b.u8(2 if "p" in effects else 0)
            if "b" in effects:
                b.u8(1)
                b.i32(100, 2, 0, 0)
                b.u8(0)
                b.i32(60, 100)
                b.u8(0)
    if five:
        b.u8(0, 0)


# --- Guitar Pro 6 to 8: a score.gpif, in its own container or in a zip archive ---

def gpif(version):
    o = []
    bars, voices, beats, notes = [], [], [], []
    rhythms = {}
    for m in range(len(BARS)):
        for i, t in enumerate(TRACKS):
            ids = []
            for n, (value, dotted, played) in enumerate(MUSIC_BARS[i][m]):
                r = rhythms.setdefault((value, dotted), len(rhythms))
                note_ids = []
                for s, fret, effects in played:
                    note_ids.append(len(notes))
                    notes.append(gpif_note(len(notes), t, s, fret, effects, version))
                beat = '<Beat id="%d"><Dynamic>F</Dynamic><Rhythm ref="%d"/>' % (len(beats), r)
                if (i, m, n) == (0, 0, 0):
                    beat += "<Chord>0</Chord>"
                if note_ids:
                    beat += "<Notes>%s</Notes>" % " ".join(map(str, note_ids))
                ids.append(len(beats))
                beats.append(beat + "</Beat>")
            bars.append('<Bar id="%d"><Voices>%d -1 -1 -1</Voices></Bar>' % (len(bars), len(voices)))
            voices.append('<Voice id="%d"><Beats>%s</Beats></Voice>' % (len(voices), " ".join(map(str, ids))))
    o.append('<?xml version="1.0" encoding="utf-8"?>\n<GPIF><GPVersion>%s</GPVersion><Score>' % version)
    for tag, s in [("Title", TITLE), ("SubTitle", SUBTITLE), ("Artist", ARTIST), ("Album", ALBUM), ("Words", WORDS),
                   ("Music", MUSIC), ("Copyright", COPYRIGHT), ("Tabber", TABBER), ("Notices", "Made by a script")]:
        o.append("<%s><![CDATA[%s]]></%s>" % (tag, s, tag))
    o.append("</Score><MasterTrack><Tracks>0 1 2</Tracks><Automations>")
    for bar, bpm in [(0, 96), (3, 120)]:
        o.append("<Automation><Type>Tempo</Type><Linear>false</Linear><Bar>%d</Bar><Position>0</Position>"
                 "<Visible>true</Visible><Value>%d 2</Value></Automation>" % (bar, bpm))
    o.append("</Automations></MasterTrack><Tracks>")
    for i, t in enumerate(TRACKS):
        drums = not t["tuning"]
        o.append('<Track id="%d"><Name><![CDATA[%s]]></Name><ShortName><![CDATA[%s]]></ShortName>' % (i, t["name"], t["short"]))
        props = ""
        if not drums:
            props = "<Property name=\"Tuning\"><Pitches>%s</Pitches></Property>" % " ".join(map(str, t["tuning"]))
            if i == 0:
                props += ('<Property name="DiagramCollection"><Items><Item id="0" name="D5"><Diagram stringCount="6" fretCount="5" baseFret="0">'
                          '<Fret string="0" fret="0"/><Fret string="1" fret="0"/><Fret string="2" fret="0"/></Diagram></Item></Items></Property>')
        if version[0] == "6":
            o.append('<Instrument ref="%s"/>' % ("drmkt" if drums else "e-gtr6" if i == 0 else "e-bass4"))
            o.append('<GeneralMidi table="%s"><Program>%d</Program><Port>0</Port><PrimaryChannel>%d</PrimaryChannel></GeneralMidi>'
                     % ("Percussion" if drums else "Instrument", t["program"], t["channel"]))
            o.append("<Properties>%s</Properties>" % props)
        else:
            o.append("<InstrumentSet><Name>%s</Name><Type>%s</Type>" % (t["name"], "drumKit" if drums else "electricGuitar" if i == 0 else "electricBass"))
            if drums:
                o.append("<Elements><Element><Articulations>")
                for midi in DRUMS:
                    o.append("<Articulation><InputMidiNumbers>%d</InputMidiNumbers><OutputMidiNumber>%d</OutputMidiNumber></Articulation>" % (midi, midi))
                o.append("</Articulations></Element></Elements>")
            o.append("</InstrumentSet><Sounds><Sound><MIDI><LSB>0</LSB><MSB>0</MSB><Program>%d</Program></MIDI></Sound></Sounds>" % t["program"])
            o.append("<MidiConnection><Port>0</Port><PrimaryChannel>%d</PrimaryChannel></MidiConnection>" % t["channel"])
            o.append("<Staves><Staff><Properties>%s</Properties></Staff></Staves>" % props)
        if i == 0:
            o.append('<Lyrics dispatched="true">' + "<Line><Text><![CDATA[%s]]></Text><Offset>0</Offset></Line>" % LYRICS + "</Lyrics>")
        o.append("</Track>")
    o.append("</Tracks><MasterBars>")
    for m, bar in enumerate(BARS):
        o.append("<MasterBar><Key><AccidentalCount>1</AccidentalCount><Mode>Major</Mode></Key><Time>%d/%d</Time>" % bar["time"])
        o.append("<Bars>%s</Bars>" % " ".join(str(m * len(TRACKS) + i) for i in range(len(TRACKS))))
        if "section" in bar:
            o.append("<Section><Letter></Letter><Text><![CDATA[%s]]></Text></Section>" % bar["section"])
        if bar.get("start") or bar.get("end"):
            o.append('<Repeat start="%s" end="%s" count="%d"/>' % (str(bool(bar.get("start"))).lower(), str(bool(bar.get("end"))).lower(), 2 if bar.get("end") else 0))
        o.append("</MasterBar>")
    o.append("</MasterBars><Bars>%s</Bars><Voices>%s</Voices><Beats>%s</Beats><Notes>%s</Notes><Rhythms>" % tuple(map("".join, (bars, voices, beats, notes))))
    names = {1: "Whole", 2: "Half", 4: "Quarter", 8: "Eighth", 16: "16th"}
    for (value, dotted), r in rhythms.items():
        o.append('<Rhythm id="%d"><NoteValue>%s</NoteValue>%s</Rhythm>' % (r, names[value], '<AugmentationDot count="1"/>' if dotted else ""))
    o.append("</Rhythms></GPIF>\n")
    return "".join(o).encode()


DRUMS = [36, 38, 42, 49]
GP6_DRUMS = {36: (0, 0), 38: (1, 0), 42: (10, 0), 49: (12, 0)}  # element and variation


def gpif_note(id, track, string, fret, effects, version):
    props = ""
    if track["tuning"]:
        props = '<Property name="Fret"><Fret>%d</Fret></Property><Property name="String"><String>%d</String></Property>' % (fret, string)
    elif version[0] == "6":
        props = '<Property name="Element"><Element>%d</Element></Property><Property name="Variation"><Variation>%d</Variation></Property>' % GP6_DRUMS[fret]
    if "h" in effects:
        props += '<Property name="HopoOrigin"><Enable/></Property>'
    if "o" in effects:
        props += '<Property name="HopoDestination"><Enable/></Property>'
    if "x" in effects:
        props += '<Property name="Muted"><Enable/></Property>'
    if "p" in effects:
        props += '<Property name="PalmMuted"><Enable/></Property>'
    if "b" in effects:
        props += ('<Property name="Bended"><Enable/></Property><Property name="BendOriginValue"><Float>0</Float></Property>'
                  '<Property name="BendMiddleValue"><Float>50</Float></Property><Property name="BendDestinationValue"><Float>100</Float></Property>')
    o = '<Note id="%d">' % id
    if "t" in effects:
        o += '<Tie origin="false" destination="true"/>'
    if "r" in effects:
        o += "<LetRing/>"
    if not track["tuning"] and version[0] != "6":
        o += "<InstrumentArticulation>%d</InstrumentArticulation>" % DRUMS.index(fret)
    return o + "<Properties>%s</Properties></Note>" % props


def bcfs(files):
    """Guitar Pro 6's little file system: 4 KB sectors, the files' entries among them."""
    size = 0x1000
    sectors = [bytearray(size)]
    struct.pack_into("<I", sectors[0], 0, 1)
    for name, data in files:
        entry = bytearray(size)
        struct.pack_into("<I", entry, 0, 2)
        entry[4:4 + len(name)] = name.encode()
        struct.pack_into("<I", entry, 0x8C, len(data))
        sectors.append(entry)
        for n, at in enumerate(range(0, len(data), size)):
            struct.pack_into("<I", entry, 0x94 + 4 * n, len(sectors))
            sectors.append(bytearray(data[at:at + size].ljust(size, b"\0")))
    return b"BCFS" + b"".join(sectors)


def bcfz(data):
    """Packs one: runs of up to three bytes as they are, and copies of earlier ones."""
    bits = []

    def high(v, n):
        bits.extend((v >> i) & 1 for i in range(n - 1, -1, -1))

    def low(v, n):
        bits.extend((v >> i) & 1 for i in range(n))

    at, seen, plain = 0, {}, bytearray()

    def flush():
        if plain:
            bits.append(0)
            low(len(plain), 2)
            for c in plain:
                high(c, 8)
            plain.clear()

    while at < len(data):
        found = seen.get(data[at:at + 5])
        step = 1
        if found is not None and at - found < 32768 and at + 5 <= len(data):
            back = at - found
            count = 0
            while count < min(back, 32767) and at + count < len(data) and data[found + count] == data[at + count]:
                count += 1
            if count >= 5:
                flush()
                n = max(back.bit_length(), count.bit_length())
                bits.append(1)
                high(n, 4)
                low(back, n)
                low(count, n)
                step = count
        if step == 1:
            plain.append(data[at])
            if len(plain) == 3:
                flush()
        for i in range(at, at + step):
            seen[data[i:i + 5]] = i
        at += step
    flush()
    bits += [0] * (-len(bits) % 8)
    packed = bytes(int("".join(map(str, bits[i:i + 8])), 2) for i in range(0, len(bits), 8))
    return b"BCFZ" + struct.pack("<I", len(data)) + packed


def zipped(files):
    out = io.BytesIO()
    with zipfile.ZipFile(out, "w", zipfile.ZIP_DEFLATED) as z:
        for name, data in files:
            z.writestr(zipfile.ZipInfo(name, (2026, 1, 1, 0, 0, 0)), data, zipfile.ZIP_DEFLATED)
    return out.getvalue()


# --- MusicXML ---

STEPS = [("C", 0), ("C", 1), ("D", 0), ("D", 1), ("E", 0), ("F", 0), ("F", 1), ("G", 0), ("G", 1), ("A", 0), ("A", 1), ("B", 0)]


def pitch_xml(midi, prefix=""):
    step, alter = STEPS[midi % 12]
    a = "<%salter>%d</%salter>" % (prefix, alter, prefix) if alter else ""
    return "<%sstep>%s</%sstep>%s<%soctave>%d</%soctave>" % (prefix, step, prefix, a, prefix, midi // 12 - 1, prefix)


def musicxml():
    o = ['<?xml version="1.0" encoding="UTF-8"?>\n<!DOCTYPE score-partwise PUBLIC "-//Recordare//DTD MusicXML 4.0 Partwise//EN" '
         '"http://www.musicxml.org/dtds/partwise.dtd">\n<score-partwise version="4.0">\n']
    o.append("<work><work-title>%s</work-title></work><movement-title>%s</movement-title>" % (TITLE, SUBTITLE))
    o.append('<identification><creator type="composer">%s</creator><creator type="lyricist">%s</creator><creator type="artist">%s</creator>'
             '<creator type="transcriber">%s</creator><rights>%s</rights></identification>\n<part-list>' % (MUSIC, WORDS, ARTIST, TABBER, COPYRIGHT))
    for i, t in enumerate(TRACKS):
        o.append('<score-part id="P%d"><part-name>%s</part-name><part-abbreviation>%s</part-abbreviation>' % (i, t["name"], t["short"]))
        drums = DRUMS if not t["tuning"] else [0]
        for d in drums:
            o.append('<score-instrument id="P%d-%d"><instrument-name>%s</instrument-name></score-instrument>' % (i, d, t["name"]))
        for d in drums:
            o.append('<midi-instrument id="P%d-%d"><midi-channel>%d</midi-channel><midi-program>%d</midi-program>%s</midi-instrument>'
                     % (i, d, t["channel"] + 1, t["program"] + 1, "<midi-unpitched>%d</midi-unpitched>" % (d + 1) if d else ""))
        o.append("</score-part>")
    o.append("</part-list>\n")
    for i, t in enumerate(TRACKS):
        o.append('<part id="P%d">\n' % i)
        words = LYRICS.split()
        for m, bar in enumerate(BARS):
            o.append('<measure number="%d">' % (m + 1))
            if bar.get("start"):
                o.append('<barline location="left"><repeat direction="forward"/></barline>')
            o.append("<attributes>")
            if m == 0:
                o.append("<divisions>2</divisions><key><fifths>1</fifths><mode>major</mode></key>")
            o.append("<time><beats>%d</beats><beat-type>%d</beat-type></time>" % bar["time"])
            if m == 0:
                o.append("<clef><sign>%s</sign></clef>" % ("TAB" if t["tuning"] else "percussion"))
                if t["tuning"]:
                    o.append("<staff-details><staff-lines>%d</staff-lines>" % len(t["tuning"]))
                    for line, p in enumerate(t["tuning"], 1):
                        o.append('<staff-tuning line="%d">%s</staff-tuning>' % (line, pitch_xml(p, "tuning-")))
                    o.append("</staff-details>")
            o.append("</attributes>")
            if i == 0:
                if "section" in bar:
                    o.append("<direction><direction-type><rehearsal>%s</rehearsal></direction-type></direction>" % bar["section"])
                if m == 0 or "tempo" in bar:
                    bpm = bar.get("tempo", 96)
                    o.append('<direction><direction-type><metronome><beat-unit>quarter</beat-unit><per-minute>%d</per-minute></metronome></direction-type>'
                             '<sound tempo="%d"/></direction>' % (bpm, bpm))
                if m == 0:
                    o.append('<harmony><root><root-step>D</root-step></root><kind text="5">power</kind></harmony>')
            for value, dotted, played in MUSIC_BARS[i][m]:
                duration = 8 * 3 // (2 * value) if dotted else 8 // value
                kind = {1: "whole", 2: "half", 4: "quarter", 8: "eighth"}[value]
                for n, (s, fret, effects) in enumerate(played or [(None, 0, "")]):
                    o.append("<note>" + ("<chord/>" if n else ""))
                    if s is None:
                        o.append("<rest/>")
                    elif t["tuning"]:
                        o.append("<pitch>%s</pitch>" % pitch_xml(t["tuning"][s] + fret))
                    else:
                        o.append("<unpitched>%s</unpitched>" % pitch_xml({36: 65, 38: 72, 42: 79, 49: 81}[fret], "display-"))
                    o.append("<duration>%d</duration>" % duration)
                    if "t" in effects:
                        o.append('<tie type="stop"/>')
                    if s is not None and not t["tuning"]:
                        o.append('<instrument id="P%d-%d"/>' % (i, fret))
                    if "p" in effects:
                        o.append("<play><mute>palm</mute></play>")
                    o.append("<voice>1</voice><type>%s</type>%s" % (kind, "<dot/>" if dotted else ""))
                    if "x" in effects:
                        o.append("<notehead>x</notehead>")
                    if s is not None and t["tuning"]:
                        o.append("<notations>%s<technical>" % ('<tied type="let-ring"/>' if "r" in effects else ""))
                        if "o" in effects:
                            o.append('<hammer-on type="stop"/>')
                        if "h" in effects:
                            o.append('<hammer-on type="start">H</hammer-on>')
                        o.append("<string>%d</string><fret>%d</fret>" % (len(t["tuning"]) - s, fret))
                        if "b" in effects:
                            o.append("<bend><bend-alter>2</bend-alter></bend>")
                        o.append("</technical></notations>")
                    if i == 0 and n == 0 and s is not None and words:
                        o.append('<lyric number="1"><syllabic>single</syllabic><text>%s</text></lyric>' % escape(words.pop(0)))
                    o.append("</note>")
            if bar.get("end"):
                o.append('<barline location="right"><repeat direction="backward"/></barline>')
            o.append("</measure>\n")
        o.append("</part>\n")
    o.append("</score-partwise>\n")
    return "".join(o).encode()


PIANO = b"""<?xml version="1.0" encoding="UTF-8"?>
<score-partwise version="4.0"><movement-title>Fixture Waltz</movement-title>
<part-list><score-part id="P1"><part-name>Piano</part-name><midi-instrument id="I1"><midi-channel>1</midi-channel><midi-program>1</midi-program></midi-instrument></score-part></part-list>
<part id="P1"><measure number="1"><attributes><divisions>1</divisions><time><beats>3</beats><beat-type>4</beat-type></time><staves>2</staves>
<clef number="1"><sign>G</sign><line>2</line></clef><clef number="2"><sign>F</sign><line>4</line></clef></attributes>
<note><pitch><step>C</step><octave>5</octave></pitch><duration>3</duration><voice>1</voice><type>half</type><dot/><staff>1</staff></note>
<backup><duration>3</duration></backup>
<note><pitch><step>C</step><octave>3</octave></pitch><duration>1</duration><voice>5</voice><type>quarter</type><staff>2</staff></note>
<note><pitch><step>E</step><octave>3</octave></pitch><duration>1</duration><voice>5</voice><type>quarter</type><staff>2</staff></note>
<note><chord/><pitch><step>G</step><octave>3</octave></pitch><duration>1</duration><voice>5</voice><type>quarter</type><staff>2</staff></note>
<note><rest/><duration>1</duration><voice>5</voice><type>quarter</type><staff>2</staff></note>
</measure></part></score-partwise>
"""

CONTAINER = (b'<?xml version="1.0" encoding="UTF-8"?>\n<container><rootfiles><rootfile full-path="score.xml" '
             b'media-type="application/vnd.recordare.musicxml+xml"/></rootfiles></container>\n')

FILES = {
    "riff.gp3": guitar_pro(300),
    "riff.gp4": guitar_pro(406),
    "riff.gp5": guitar_pro(510),
    "riff.gpx": bcfz(bcfs([("score.gpif", gpif("6.1.6")), ("misc.xml", b"<misc/>")])),
    "riff.gp": zipped([("VERSION", b"7.0"), ("Content/score.gpif", gpif("8.1.3"))]),
    "riff.musicxml": musicxml(),
    "riff.mxl": zipped([("META-INF/container.xml", CONTAINER), ("score.xml", musicxml())]),
    "piano.xml": PIANO,
}

if __name__ == "__main__":
    for name, data in FILES.items():
        with open(os.path.join(HERE, name), "wb") as f:
            f.write(data)
        print("%-14s %6d bytes" % (name, len(data)))

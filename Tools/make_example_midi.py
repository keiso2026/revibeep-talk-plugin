#!/usr/bin/env python3
"""Example MIDIs for ReviBeep Talk: four public-domain songs.

Songs (lyrics/music copyright expired or author unknown):
- Furusato: lyrics Takano Tatsuyuki (1876-1947),
  music Okano Teiichi (1878-1941). Verse 1, C major, 3/4, 80 BPM.
  Melody taken from the verified karaoke-base asset
  (~/workspace/furusato/, LilyPond score on Wikimedia Commons,
  transposed G -> C).
- Nanatsunoko: lyrics Noguchi Ujo (1882-1945),
  music Motoori Nagayo (1885-1945). Full song, C major, 4/4,
  100 BPM. Melody from the verified karaoke-base asset
  (~/workspace/nanatsunoko/, beginner piano score read bar by bar,
  transposed G -> C). The final long note of "goran" is split
  ra + moraic n on the same pitch so the n is sung.
- Sakura Sakura: Japanese folk song, author unknown, in print by
  1888 (Collection of Japanese Koto Music). Original lyrics
  ("Yayoi no sora wa..."), A minor (miyako-bushi scale
  E F A B C), 4/4, 90 BPM, 14 bars.
- Katatsumuri: Ministry of Education school song, author unknown
  (published 1911 in Jinjo Shogaku Shoka; the lyricist is
  sometimes attributed to Yoshimaru Kazumasa, 1873-1916).
  Verse 1 plus the "tsuno dase" refrain, C major, 4/4, 100 BPM.

Common rules (standing user rules):
- C major or A minor, pitch notes 48 and above.
- Song starts at file bar 5; the first 4 bars are empty except
  the first selector pickup at the very end of bar 4.
- Melody track and selector track are separate, same MIDI
  channel. Selector notes sit in the gap just before each melody
  note (melody gate is 88% of the note length), so the latched
  consonant/vowel is set before the pitch note-on arrives.
- All MIDI text is ASCII only (Studio One mojibake rule);
  section markers are English.

Syllable notation in the song data:
  "ka"  consonant + vowel (shi/chi/tsu/fu/ji use the plugin's
        automatic allophones: shi = s+i, tsu = t+u, fu = h+u)
  "a"   vowel only (consonant none)
  "=a"  melisma: vowel only, continuing the previous syllable
  "N"   moraic nasal (n), "Q" small tsu (stop note)
  "+kya" palatal modifier + consonant + vowel
"""
import os
import struct

PPQ = 480

CONS_NOTE = {
    'none': 24, 'g': 25, 'k': 26, 'z': 27, 's': 28, 't': 29,
    'd': 30, 'n': 31, 'b': 32, 'h': 33, 'p': 34, 'm': 35,
    'y': 36, 'r': 37, 'w': 38, 'palatal': 39, 'moraic': 40,
    'tsu': 41, 'breath': 42,
}
VOWEL_NOTE = {'a': 12, 'i': 14, 'u': 16, 'e': 17, 'o': 19}

REST = (None, None, 1)  # (syllable, pitch, beats): one-beat rest


def parse_syllable(s):
    """Return (consonant, vowel, palatal) for a syllable string."""
    palatal = s.startswith('+')
    if palatal:
        s = s[1:]
    if s == 'N':
        return 'moraic', None, palatal
    if s == 'Q':
        return 'tsu', None, palatal
    if s.startswith('='):
        return 'none', s[1], palatal
    special = {'shi': ('s', 'i'), 'chi': ('t', 'i'), 'tsu': ('t', 'u'),
               'fu': ('h', 'u'), 'ji': ('z', 'i')}
    if s in special:
        cons, vowel = special[s]
        return cons, vowel, palatal
    if s[0] in VOWEL_NOTE:
        assert len(s) == 1, s
        return 'none', s, palatal
    assert len(s) == 2 and s[1] in VOWEL_NOTE, s
    return s[0], s[1], palatal


# Each song: bars = list of bars, each bar a list of
# (syllable, pitch, beats); pitch None = rest.
# Markers: (bar index within the song, text).

FURUSATO = {
    'file': 'revibeep-talk_example_furusato_80bpm_start-at-bar5.mid',
    'bpm': 80, 'beats_per_bar': 3,
    'markers': [(0, 'Verse')],
    'bars': [
        [('u', 60, 1), ('sa', 60, 1), ('gi', 60, 1)],
        [('o', 62, 1.5), ('i', 64, 0.5), ('shi', 62, 1)],
        [('ka', 64, 1), ('no', 64, 1), ('ya', 65, 1)],
        [('ma', 67, 2), REST],
        [('ko', 65, 1), ('bu', 67, 1), ('na', 69, 1)],
        [('tsu', 64, 1.5), ('ri', 65, 0.5), ('shi', 64, 1)],
        [('ka', 62, 1), ('no', 62, 1), ('ka', 59, 1)],
        [('wa', 60, 2), REST],
        [('yu', 62, 0.5), ('me', 60, 0.5), ('wa', 62, 1), ('i', 55, 1)],
        [('ma', 60, 0.5), ('mo', 62, 0.5), ('me', 64, 1), ('gu', 64, 1)],
        [('ri', 65, 0.5), ('te', 64, 0.5), ('=e', 65, 1.5), ('=e', 69, 0.5)],
        [('=e', 67, 0.5), ('=e', 65, 0.5), ('=e', 64, 1), REST],
        [('wa', 67, 1), ('su', 67, 1), ('re', 67, 1)],
        [('ga', 60, 1.5), ('ta', 62, 0.5), ('ki', 64, 1)],
        [('fu', 65, 1), ('ru', 65, 1), ('sa', 62, 1)],
        [('to', 60, 2), REST],
    ],
}

NANATSUNOKO = {
    'file': 'revibeep-talk_example_nanatsunoko_100bpm_start-at-bar5.mid',
    'bpm': 100, 'beats_per_bar': 4,
    'markers': [(0, 'Verse')],
    'bars': [
        [('ka', 64, 1), ('ra', 62, 0.5), ('su', 60, 0.5), ('na', 62, 2)],
        [('ze', 64, 0.5), ('na', 60, 0.5), ('ku', 69, 0.5),
         ('no', 60, 0.5), ('=o', 67, 2)],
        [('ka', 69, 0.5), ('ra', 67, 0.5), ('su', 64, 0.5),
         ('wa', 67, 0.5), ('ya', 69, 1), ('ma', 60, 1)],
        [('ni', 62, 3), (None, None, 1)],
        [('ka', 64, 1.5), ('wa', 65, 0.5), ('i', 67, 1), ('i', 64, 1)],
        [('na', 67, 1), ('na', 69, 0.5), ('tsu', 67, 0.5),
         ('no', 64, 1), ('ko', 60, 1)],
        [('ga', 62, 0.5), ('a', 62, 0.5), ('ru', 64, 0.5),
         ('ka', 60, 0.5), ('ra', 69, 1), ('yo', 67, 1)],
        [('=o', 60, 3), (None, None, 1)],
        [('ka', 62, 1.5), ('wa', 62, 0.5), ('i', 62, 2)],
        [('ka', 62, 1.5), ('wa', 62, 0.5), ('i', 62, 1), ('to', 64, 1)],
        [('ka', 65, 1), ('ra', 64, 1), ('su', 62, 1), ('wa', 62, 1)],
        [('na', 62, 1.5), ('ku', 64, 0.5), ('no', 69, 2)],
        [('ka', 67, 1.5), ('wa', 67, 0.5), ('i', 67, 2)],
        [('ka', 60, 1.5), ('wa', 60, 0.5), ('i', 60, 1), ('to', 62, 1)],
        [('na', 64, 1.5), ('ku', 65, 0.5), ('N', 69, 1), ('da', 60, 1)],
        [('yo', 62, 3), (None, None, 1)],
        [('ya', 64, 1), ('ma', 62, 0.5), ('no', 60, 0.5), ('fu', 62, 2)],
        [('ru', 64, 0.5), ('su', 60, 0.5), ('e', 69, 0.5),
         ('=e', 60, 0.5), ('=e', 67, 2)],
        [('i', 69, 0.5), ('Q', 67, 0.5), ('te', 64, 0.5),
         ('mi', 67, 0.5), ('te', 69, 1), ('go', 60, 1)],
        # "goran": the long final note is split ra + moraic n
        [('ra', 62, 2), ('N', 62, 1), (None, None, 1)],
        [('ma', 64, 1.5), ('ru', 65, 0.5), ('i', 67, 1), ('me', 64, 1)],
        [('o', 67, 1), ('shi', 69, 0.5), ('ta', 67, 0.5),
         ('=a', 64, 1), ('=a', 60, 1)],
        [('i', 62, 0.5), ('i', 62, 0.5), ('ko', 64, 0.5),
         ('da', 60, 0.5), ('yo', 69, 1), ('=o', 67, 1)],
        [('=o', 60, 3), (None, None, 1)],
    ],
}

# A minor: A=69 B=71 C=72 E=64 F=65, low B=59.
SAKURA = {
    'file': 'revibeep-talk_example_sakura-sakura_90bpm_start-at-bar5.mid',
    'bpm': 90, 'beats_per_bar': 4,
    'markers': [(0, 'Verse')],
    'bars': [
        [('sa', 69, 1), ('ku', 69, 1), ('ra', 71, 2)],
        [('sa', 69, 1), ('ku', 69, 1), ('ra', 71, 2)],
        [('ya', 69, 1), ('yo', 71, 1), ('i', 72, 1), ('no', 71, 1)],
        [('so', 69, 1), ('ra', 71, 1), ('wa', 69, 1), ('=a', 65, 1)],
        [('mi', 64, 1), ('wa', 60, 1), ('ta', 64, 1), ('su', 65, 1)],
        [('ka', 64, 1), ('gi', 64, 1), ('ri', 60, 1), ('=i', 59, 1)],
        [('ka', 69, 1), ('su', 71, 1), ('mi', 72, 1), ('ka', 71, 1)],
        [('ku', 69, 1), ('mo', 71, 1), ('ka', 69, 1), ('=a', 65, 1)],
        [('ni', 64, 1), ('o', 60, 1), ('i', 64, 1), ('zo', 65, 1)],
        [('i', 64, 1), ('zu', 64, 1), ('ru', 60, 1), ('=u', 59, 1)],
        [('i', 69, 1), ('za', 69, 1), ('ya', 71, 2)],
        [('i', 69, 1), ('za', 69, 1), ('ya', 71, 2)],
        [('mi', 64, 1), ('ni', 65, 1), ('yu', 71, 1), ('ka', 69, 1)],
        [('N', 65, 1), ('N', 64, 3)],
    ],
}

KATATSUMURI = {
    'file': 'revibeep-talk_example_katatsumuri_100bpm_start-at-bar5.mid',
    'bpm': 100, 'beats_per_bar': 4,
    'markers': [(0, 'Verse'), (8, 'Refrain')],
    'bars': [
        [('de', 67, 1), ('N', 67, 1), ('de', 67, 1), ('N', 64, 1)],
        [('mu', 60, 1), ('shi', 60, 1), ('mu', 60, 1), ('shi', 62, 1)],
        [('ka', 64, 1), ('ta', 64, 1), ('tsu', 62, 1), ('mu', 60, 1)],
        [('ri', 62, 2), (None, None, 2)],
        [('o', 64, 1), ('ma', 65, 1), ('e', 67, 1), ('no', 69, 1)],
        [('a', 67, 1), ('ta', 67, 1), ('ma', 67, 1), ('wa', 64, 1)],
        [('do', 62, 1), ('ko', 62, 1), ('ni', 60, 1), ('a', 62, 1)],
        [('ru', 64, 2), (None, None, 2)],
        [('tsu', 67, 1), ('no', 60, 1), ('da', 60, 1), ('se', 67, 1)],
        [('ya', 64, 1), ('ri', 67, 1), ('da', 67, 1), ('se', 64, 1)],
        [('a', 60, 1), ('ta', 64, 1), ('ma', 64, 1), ('da', 62, 1)],
        [('se', 60, 2), (None, None, 2)],
    ],
}

SONGS = [FURUSATO, NANATSUNOKO, SAKURA, KATATSUMURI]


def vlq(n):
    out = [n & 0x7F]
    n >>= 7
    while n:
        out.append(0x80 | (n & 0x7F))
        n >>= 7
    return bytes(reversed(out))


def track(events):
    """events: list of (tick, bytes) -> MTrk chunk."""
    events = sorted(events, key=lambda e: e[0])
    data = b''
    last = 0
    for tick, payload in events:
        data += vlq(tick - last) + payload
        last = tick
    data += vlq(0) + b'\xff\x2f\x00'
    return b'MTrk' + struct.pack('>I', len(data)) + data


def meta(kind, text):
    b = text.encode('ascii')
    return b'\xff' + bytes([kind]) + vlq(len(b)) + b


def note_on(note, vel=100):
    return bytes([0x90, note, vel])


def note_off(note):
    return bytes([0x80, note, 0])


def build(song, out_dir):
    bar_ticks = PPQ * song['beats_per_bar']
    start = 4 * bar_ticks  # bar 5
    tempo_us = round(60_000_000 / song['bpm'])
    conductor = [
        (0, meta(0x03, 'Conductor')),
        (0, bytes([0xFF, 0x58, 0x04, song['beats_per_bar'], 0x02,
                   0x18, 0x08])),
        (0, b'\xff\x51\x03' + struct.pack('>I', tempo_us)[1:]),
        (0, meta(0x06, 'Intro (empty)')),
    ]
    for bar_index, text in song['markers']:
        conductor.append((start + bar_index * bar_ticks, meta(0x06, text)))
    melody = [(0, meta(0x03, 'Melody'))]
    selector = [(0, meta(0x03, 'Selector'))]

    notes = 0
    for bar_index, bar in enumerate(song['bars']):
        total = sum(beats for _, _, beats in bar)
        assert abs(total - song['beats_per_bar']) < 1e-9, \
            (song['file'], bar_index + 1, total)
        tick = start + bar_index * bar_ticks
        for syllable, pitch, beats in bar:
            dur = int(beats * PPQ)
            if pitch is not None:
                assert pitch >= 48, (song['file'], syllable, pitch)
                cons, vowel, palatal = parse_syllable(syllable)
                gate = int(dur * 0.88)
                melody.append((tick, note_on(pitch, 100)))
                melody.append((tick + gate, note_off(pitch)))
                # Selector pickup in the gap before the note.
                sel_tick = tick - int(0.10 * PPQ)
                sel_dur = int(0.08 * PPQ)
                sel_notes = [CONS_NOTE[cons]]
                if vowel is not None:
                    sel_notes.append(VOWEL_NOTE[vowel])
                if palatal:
                    sel_notes.append(CONS_NOTE['palatal'])
                for note in sel_notes:
                    selector.append((sel_tick, note_on(note, 80)))
                    selector.append((sel_tick + sel_dur, note_off(note)))
                notes += 1
            tick += dur

    header = b'MThd' + struct.pack('>IHHH', 6, 1, 3, PPQ)
    data = header + track(conductor) + track(melody) + track(selector)
    path = os.path.join(out_dir, song['file'])
    with open(path, 'wb') as f:
        f.write(data)
    print(f"wrote {path}: {len(data)} bytes, {notes} melody notes, "
          f"{len(song['bars'])} song bars "
          f"(file bars 5-{4 + len(song['bars'])})")
    return path


def main():
    out_dir = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    for song in SONGS:
        build(song, out_dir)


if __name__ == '__main__':
    main()

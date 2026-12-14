# ReviBeep Talk - Specification v0.1 (draft)

Status: APPROVED 2026-12-13 - the user listened to the prototype
samples (prototype/samples/) and said to implement in this
direction, approving the decision points in section 7 as
recommended. v1.0.0 source implementation complete and verified
locally on Linux (see PROGRESS.md for test count / CPU / UI
capture). Mac build succeeded on GitHub Actions 2026-12-13
(Run #1; artifact ReviBeepTalk-macOS with VST3 + AU, vtool
minos Intel 10.13 / Apple Silicon 11.0). DAW launch confirmed by
the user 2026-12-14. v1.1.0 source: factory presets set all ten
voice parameters, Clean Formant first and power-on default,
numbered preset names (section 5); Mac build succeeded on
GitHub Actions 2026-12-14 (Run #5, artifact with VST3 + AU,
vtool minos Intel 10.13 / Apple Silicon 11.0).
Date: 2026-12-13 (v1.1.0 notes 2026-12-14)

## 1. Basic Information
- Name: ReviBeep Talk (proposed)
- Series: Revi instrument series (ReviChip / ReviDrum family)
- Type: Monophonic singing/talking voice instrument (VSTi) modelled
  on the idea of old PC beeper speech: a formant-synthesised voice
  pushed through a 1-bit PWM beeper stage and a small-speaker
  band-limit. The historical references (old home-computer
  beeper speech software, LPC toy speech) are sonic models only;
  the product name and GUI do NOT use any hardware trademark.
- Vendor: keiso (internal metadata only. GUI shows the plugin name only)
- Manufacturer code: Keis (unchanged) / Plugin code: RVBT (proposed)
- Formats: VST3 / AU / Standalone, JUCE 8.0.10, GitHub Actions
  (macos-15-intel; if that runner fails to start, do not re-queue the
  same runner indefinitely)
- Minimum macOS: Intel 10.13 or later / Apple Silicon 11 or later,
  fixed in both CMakeLists.txt (before project()) and the workflow;
  verified with vtool after the build. An empty/unparseable vtool
  result counts as unverified, not passed.
- Universal binary (do not switch to Intel-only)
- Bundle ID (proposed): com.keiso.revibeeptalk
- Repository (proposed): keiso2026/revibeep-talk-plugin (Public,
  needed for free GitHub Actions builds)
- Version display: small version label in the bottom-right corner of
  the GUI, taken from the project version definition (no hard-coded copy)
- Licence: AGPLv3 from the start (LICENSE file and README licence
  section, same as all other keiso plugins)
- Instrument rules (standing user rules): NO ON checkbox / bypass
  (2026-12-12); Master is excluded from factory presets, user
  presets and A/B comparison (ReviChip 77 / ReviDrum V lesson,
  2026-12-12), so changing a preset never resets the output level.

## 2. Concept / what is modelled
The user asked (2026-12-13) for a plugin in the spirit of old
home-computer beeper speech software, where the 1-bit beeper was
driven with PWM-like control so it seemed to talk, at roughly
LPC toy-speech quality. The musical idea: choose a consonant and a vowel with MIDI
notes below the singing range, then play pitch notes from around C3
up, so the beeper voice sings syllable by syllable.

Design consequence: intelligibility comes from a formant voice
(glottal pulse source + parallel formant resonators + noise for
consonants, the classic formant-synth approach), and the
"beeper" character comes from a separate output stage (1-bit PWM
quantisation at a variable carrier rate + small-speaker band-limit)
that can be blended from clean formant voice to full beeper. The two
stages are independent, so the voice can be tuned for intelligibility
first and dirtied afterwards.

Honest expectation for v1.0: vowels and consonant manner (stop /
fricative / nasal / glide) should be recognisable as Japanese
syllables, and a known lyric should be followable, but this is a
toy-speech voice, not natural speech synthesis. Place-of-articulation
pairs (k/t/p, s/h) are the most likely confusions; the formant and
consonant tables are expected to need one tuning round after the
user's DAW listen.

Phoneme set v1.0 (Japanese):
- Vowels: a i u e o
- Consonants: none, k g, s z, t d, n, h b p, m, y, r, w
  (15 including "none")
- Special syllables: n (moraic nasal, sustains as a nasal hum),
  small tsu (stop/silence note), breath (noise only)
- Palatal modifier: a selector that inserts a y-glide between the
  consonant and the vowel of the next articulated note
  (kya, mya, rya, ...), consumed by that note.
- Allophonic rules applied automatically, as in Japanese:
  s+i -> shi, t+i -> chi, t+u -> tsu, h+u -> fu, z+i -> ji.
- Not in v1.0: English phonemes (th, l vs r, vowel pairs),
  text-to-speech input, sampled voice, polyphony.

## 3. Signal flow / DSP
```
pitch note (MIDI >= 48) + latched consonant/vowel selection
        |
consonant segment sequencer (closure / burst / frication /
nasal murmur / glide, duration per consonant class)
        |
glottal pulse source (spectral tilt) + aspiration noise
        |
parallel formant resonators F1/F2/F3 (+ nasal pole for n/m)
  - vowel targets, formant transitions from consonant locus
  - Formant Shift scales all formant frequencies
        |
amplitude envelope (attack from consonant, sustain, release)
+ vibrato / glide on pitch
        |
Beep stage: blend of clean voice and
  1-bit PWM quantiser (carrier = PWM Rate) -> speaker band-limit
  (high-pass + low-pass + small resonance, Speaker knob)
        |
Master (dB slider, excluded from presets / A/B) -> stereo out (mono voice, centred)
```
- Voice: monophonic, last-note priority. A singing beeper is one
  voice; chords are out of scope for v1.0.
- Stereo: mono voice centred on both channels.
- Sample rates: 44.1 kHz to 192 kHz (coefficients recomputed per rate).
- Oversampling: none. The PWM stage is intentionally aliasing/gritty;
  its carrier is generated at the host rate with sub-sample duty
  resolution by phase accumulation, no reported latency.
- Latency: none added; reported as 0.
- Denormal protection included.
- No ON/OFF bypass (instrument rule). PANIC button (small) stops the
  voice immediately.
- Parameter smoothing: a few ms on every parameter that affects the
  sound; formant targets are slewed (vowel morph about 60 ms) so
  selector changes while sounding do not click.

### 3.1 MIDI mapping (the core interface)
Note numbers are given as MIDI numbers to avoid octave-name
differences between DAWs. Pitch zone starts at note 48; everything
below is selection only and never sounds by itself.

| Notes | Function |
|---|---|
| 48 and above | Pitch. Note-on articulates the currently selected syllable at that pitch; note-off releases. Velocity = accent/loudness. |
| 36-47 | Consonant select, second group: C=y, C#=r, D=w, D#=palatal modifier (next note only), E=moraic n, F=small tsu, F#=breath, G-B unused in v1.0 (reserved) |
| 24-35 | Consonant select, main group, white keys = gojuon rows, black keys = voiced/related: C=none, C#=g, D=k, D#=z, E=s, F=t, F#=d, G=n, G#=b, A=h, A#=p, B=m |
| 12-23 | Vowel select: C=a, D=i, E=u, F=e, G=o (white keys); other notes in this octave unused in v1.0 (reserved) |

Rules:
- Selector notes latch: press consonant and/or vowel (in any order,
  any time before the pitch note) and the selection stays until
  changed. In a piano roll they are short notes placed just before
  the melody note, on their own track on the same MIDI channel
  (the user's standing Chords/Trigger track split applies: melody
  track + selector track, same channel, both routed to the plugin).
- Vowel selector while a pitch is sounding: the vowel morphs in
  place (formant slew, no re-attack). This gives vowel-change
  melisma and talk-box-like movement.
- Consonant selector while sounding: queued for the next pitch
  note-on; it does not interrupt the current syllable.
- New pitch note-on with a consonant selected: re-articulate
  (consonant segment, then vowel). This is the normal singing case:
  one syllable per note.
- New pitch note-on with consonant = none while the previous note is
  still held (overlap): legato - pitch glides (Glide knob) with no
  re-attack, vowel continues. With no previous note held, it is a
  plain vowel attack.
- Special syllables: moraic n sustains a nasal hum at pitch;
  small tsu makes the pitch note a short stop/silence (the note acts
  as a rest and releases); breath sustains filtered noise with the
  vowel's formants (whispered vowel), pitch has no effect except
  formant tracking is off.
- Pitch bend: +/- 2 semitones. CC1: vibrato depth (adds to the
  Vibrato Depth knob). CC11: expression (level). CC74: formant
  shift. Program change: factory presets 0-11 (PC 0 = 001 Clean
  Formant ... PC 11 = 012 Broken Speaker), then user presets in
  menu order from PC 12 (displayed 013, 014, ...).
- The GUI shows the currently selected syllable in romaji (for
  example "ka", "shi", "n") and offers clickable consonant/vowel
  buttons that set the same latched selection, for auditioning
  without a keyboard. GUI selection and MIDI selection are the same
  state; the last one touched wins.

### 3.2 Consonant behaviour (per class)
- Stops k t p (voiceless): short closure silence, noise burst with
  a place-dependent filter, then vowel onset with formant transition
  from the consonant locus. Voiced g d b: low voicing bar during a
  shorter closure, weaker burst.
- Fricatives s z h (and shi/ji/fu allophones): shaped noise segment
  (s/sh high and strong, h/f following the next vowel's formants,
  z/ji noise plus voicing), then vowel.
- Nasals n m: nasal murmur (low nasal pole, anti-formant dip) then
  vowel; m and n differ in murmur spectrum and transition.
- Liquid r: very short voiced dip (flap), almost no silence.
- Glides y w and the palatal modifier: formant glide into the vowel
  (y from a high-F2 locus, w from a low-F1/F2 locus).
- Segment durations are per class (roughly: stop closure 40-70 ms,
  fricative 80-120 ms, nasal 60-80 ms, glide 50-70 ms, flap 25 ms)
  scaled by the Consonant Time knob (50-200 %).

## 4. Parameters
| Parameter | Range | Default | Notes |
|---|---|---|---|
| Formant | -50 to +50 % | 0 % | Scales all formant frequencies; voice size/age |
| Breath | 0-100 % | 20 % | Aspiration noise mixed into the voiced source |
| Consonant Level | -24 to +12 dB | 0 dB | Burst/frication/murmur level vs vowel |
| Consonant Time | 50-200 % | 100 % | Scales consonant segment durations |
| Vibrato Rate | 3-8 Hz | 5.5 Hz | |
| Vibrato Depth | 0-100 cents | 25 cents | CC1 adds to this |
| Glide | 0-300 ms | 60 ms | Legato pitch glide time |
| Beep Amount | 0-100 % | 0 % | Blend clean voice <-> 1-bit PWM beeper |
| PWM Rate | 4-32 kHz | 16 kHz | Beeper carrier rate; lower = coarser/grittier |
| Speaker | 0-100 % | 0 % | Small-speaker band-limit strength |
| Master | -24 to +12 dB | 0 dB | dB slider; excluded from presets and A/B |

Not in v1.0: polyphony, English phonemes, text input, chorus/reverb
(use the user's own effect plugins), per-phoneme editing.

## 5. Presets (10 or more from v1.0 - standing user rule)
Factory presets are voice characters. Since v1.1.0 (user feedback
2026-12-14: the v1.0.0 "only listed parameters" behaviour left
e.g. Consonant Level unchanged and was confusing) every factory
preset sets ALL ten voice parameters below; only Master and the
selected syllable are never touched. Values not listed in the
original v1.0.0 spec are filled with the former parameter
defaults (Formant 0, Breath 15, Consonant Level 0, Consonant
Time 100, Vibrato 5.5 Hz / 25 cents, Glide 60, Beep 70,
PWM 16 kHz, Speaker 60). Display names are numbered to match
program change + 1, Clean Formant is first in the menu and is
the power-on default of a fresh instance (the parameter defaults
themselves are the Clean Formant values, so double-click reset
agrees with the displayed preset).

| # | Preset | Form | Breath | ConsLv | ConsTm | VibRate | VibDep | Glide | Beep | PWM | Speaker |
|---|---|---|---|---|---|---|---|---|---|---|---|
| 001 | Clean Formant (default) | 0 | 20 | 0 | 100 | 5.5 | 25 | 60 | 0 | 16k | 0 |
| 002 | Beep Talk | 0 | 15 | 0 | 100 | 5.5 | 25 | 60 | 70 | 16k | 60 |
| 003 | PC Beeper | 0 | 5 | 0 | 100 | 5.5 | 25 | 60 | 100 | 12k | 85 |
| 004 | Toy Speech | -10 | 15 | 0 | 130 | 5.5 | 25 | 60 | 85 | 8k | 75 |
| 005 | Chip Singer | 0 | 15 | 0 | 100 | 6.0 | 45 | 40 | 55 | 20k | 60 |
| 006 | Child Beep | +35 | 25 | 0 | 100 | 5.5 | 25 | 60 | 60 | 16k | 60 |
| 007 | Deep Narrator | -30 | 8 | 0 | 100 | 5.5 | 10 | 90 | 70 | 16k | 60 |
| 008 | Robot Announcer | -15 | 15 | 0 | 80 | 5.5 | 0 | 0 | 80 | 16k | 60 |
| 009 | Whisper Beep | 0 | 85 | 0 | 100 | 5.5 | 25 | 60 | 50 | 16k | 50 |
| 010 | Telephone Voice | +5 | 15 | 0 | 100 | 5.5 | 25 | 60 | 25 | 16k | 100 |
| 011 | Bright Voice | +18 | 30 | 0 | 100 | 5.8 | 35 | 60 | 70 | 16k | 60 |
| 012 | Broken Speaker | 0 | 15 | +4 | 100 | 5.5 | 25 | 60 | 100 | 5k | 90 |

(Units: Formant/Breath/ConsTm/Beep/Speaker %, ConsLv dB,
VibRate Hz, VibDep cents, Glide ms.)
Program change: PC 0-11 select 001-012 above; PC 12 and up
select user presets in menu order, displayed with continuing
numbers ("013: User: <name>", ...). Note: because the factory
order changed in v1.1.0, a project saved with v1.0.0 keeps its
parameter values on restore but the displayed preset name may
differ from the one originally chosen; no migration code is
written for this (standing compatibility rule).

Plus the series-standard features (standing user rule, 2026-12-03),
already in the template code - do not re-implement:
- User presets: save current settings under a user-given name, shown
  in the same preset menu below a separator as
  "013: User: <name>" (numbering continues from the factory
  presets, matching program change + 1), with
  save / delete. Stored as one JSON file per preset in the user's
  application data folder under keiso/ReviBeep Talk/User Presets.
  No file IO on the audio thread. Master is not stored.
- A/B comparison: two snapshots A and B, edits auto-kept in the
  selected side, one-button toggle, A->B copy button (label ">",
  ASCII, 28 px), contents stored in the plugin state so they survive
  DAW project save/load. Master is not part of the snapshots.

Deliverable alongside the plugin: example MIDI files (C major or
A minor, song starting at file bar 5, ASCII-only text, melody
track + selector track on the same channel) singing well-known
public-domain children's songs, so the mapping can be tried in
the DAW immediately. Four songs: Furusato (verse 1, 80 BPM, 3/4),
Nanatsunoko (full song, 100 BPM), Sakura Sakura (original
lyrics, A minor, 90 BPM) and Katatsumuri (verse 1 + refrain,
100 BPM). (Replaced 2026-12-13: the original example was
"Kaeru no Uta", whose lyrics/music are still in copyright, so it
was withdrawn at the user's request.)

## 6. GUI (draft)
```
+--------------------------------------------------------------+
| ReviBeep Talk            [preset menu]        [A] [>] [B]    |
|                                                              |
|   selected syllable:  [ ka ]     consonant buttons           |
|                        none k g s z t d n h b p m y r w      |
|   vowel buttons:  a  i  u  e  o     [palatal] [n] [tsu] [breath] |
|                                                              |
|   Formant  Breath  ConsLvl ConsTime  VibRate VibDepth Glide  |
|   Beep     PWMRate Speaker                                   |
|                                                              |
|   Master [----------- slider -----------] 0.0 dB   [PANIC]   |
|                                                    v1.0.0    |
+--------------------------------------------------------------+
```
- Title: "ReviBeep Talk" only (no developer name, no trademark).
- No ON checkbox (instrument rule).
- Window size: about 760 x 520 - verify the layout budget
  arithmetically before the build so nothing overflows.

## 7. Decision points （決定ポイント）
The user approves the spec by answering these. Recommended options
are marked ★.
1. Name / plugin code: ReviBeep Talk / RVBT ★ as proposed
2. Phoneme set: Japanese vowels + 15 consonants + n / small tsu /
   breath + palatal modifier, with shi/chi/tsu/fu/ji allophones ★;
   English phonemes left for a possible v1.1
3. MIDI mapping: pitch from note 48 up, consonant/vowel selectors
   latched below it (section 3.1) ★. (Note numbers, not octave
   names; if the user wants the pitch zone to start exactly at
   their keyboard's C3, the split can be moved, but 48 keeps low
   singing notes available.)
4. Legato rule: consonant selected = re-articulate each note;
   consonant none + overlapping notes = legato glide ★
5. Monophonic, last-note priority ★ (one beeper voice)
6. Beep stage: Beep Amount default 70 % with clean blend available,
   PWM Rate and Speaker as separate knobs ★
7. Master excluded from presets/A/B, program change selects
   presets, CC1/CC11/CC74 as in section 3.1 ★

## 8. Standard features checklist （標準搭載チェックリスト）
All of these come from ~/workspace/vst-template/ - tick when verified
in this plugin's source, do not rewrite them:
- [x] Started from the template copy (placeholders all replaced)
- [x] User presets (save / delete, "User: <name>") - template code
- [x] A/B comparison + A->B copy (">" 28 px) - template code
- [x] No ON checkbox / bypass (instrument rule 2026-12-12) -
      remove from the template copy
- [x] GUI title is the plugin name only; version label bottom-right
      from the project version - template code
- [x] 10 or more factory presets; Master excluded from presets/A/B
- [x] AGPLv3 LICENSE + README licence section
- [x] README 手順 1-5 with copy-paste xattr commands (real paths)
- [x] Deployment target 10.13 in CMakeLists (before project()) and
      in the workflow; vtool check fails on empty values

## 9. Verification before delivery
- Linux local build first (VST3 / Standalone) as a code check only.
- DSP tests (Test/TestMain.cpp): the generic skeleton checks plus
  measurable checks for this plugin - each vowel's formant peaks in
  the expected bands, consonant segment timing (closure/burst/
  frication durations), selector latching and legato rules through
  the MIDI path, allophone selection (s+i gives shi noise spectrum),
  Beep Amount 0 vs 100 % distortion/bandwidth difference, no
  NaN/runaway at parameter extremes, CPU measurement.
- Render a few test syllables (ka, shi, tsu, n, a legato phrase) to
  WAV on Linux so the user can hear the voice before any Mac build.
- UI capture at the Linux check: render the editor without a window
  frame to ui-capture.png in the project folder, present it in this
  chat, and check the capture itself for overflow / overlap /
  clipped labels (standing rule, 2026-12-07).
- GUI layout budget verified arithmetically before the Mac build.
- Mac build on GitHub Actions (only on the user's separate
  instruction); vtool minos reported separately for Intel and
  Apple Silicon.
- Artifact confirmed to contain VST3 and AU before delivery.
- DAW check by the user is still required after delivery; do not call
  the plugin finished before that confirmation.

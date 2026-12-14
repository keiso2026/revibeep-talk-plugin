# ReviBeep Talk - Progress

## Status
- v1.1.0 Mac build succeeded on GitHub Actions (2026-12-14,
  Run #5, 7m03s, all steps success). Artifact
  ReviBeepTalk-macOS (12.5 MB) contains VST3 + AU (downloaded
  and contents verified); vtool minos Intel 10.13 / Apple
  Silicon 11.0 for all formats. DAW check of v1.1.0 pending.
- v1.0.0 Mac build succeeded on GitHub Actions (2026-12-13,
  Run #1, 5m18s, all steps success). Artifact
  ReviBeepTalk-macOS (12.5 MB) contains VST3 + AU (downloaded
  and contents verified). DAW launch confirmed by the user
  2026-12-14.
- Plugin code RVBT, manufacturer Keis, vendor keiso,
  bundle ID com.keiso.revibeeptalk, repository
  keiso2026/revibeep-talk-plugin (Public).
- Deployment target macOS 10.13 (CMake before project() and in
  the workflow); vtool minos verified: VST3 / AU / Standalone
  all Intel 10.13 / Apple Silicon 11.0.

## History
- 2026-12-13: User proposed a beeper-speech singing plugin
  (old home-computer beeper speech / LPC toy-speech quality,
  MIDI selector keys for consonant+vowel, pitch from around
  C3 up).
- 2026-12-13: SPEC.md v0.1 draft written (decision points 7).
- 2026-12-13: Prototype samples rendered offline
  (prototype/make_samples.py -> prototype/samples/*.wav:
  speech, phoneme test, Kaeru no Uta, clean comparison).
  User listened and approved: "implement in this direction",
  all 7 decision points as recommended.
- 2026-12-13: v1.0.0 source implemented from vst-template:
  - Instrument adaptation: ON checkbox / bypass removed,
    IS_SYNTH + MIDI input, Instrument category / MusicDevice.
  - DSP ported from the prototype (formant voice + consonant
    segment sequencer + 1-bit PWM beeper with envelope gate +
    speaker band-limit). Silence gate and stop-closure silence
    preserved.
  - MIDI mapping per SPEC 3.1 (pitch 48+, consonant 24-47,
    vowel 12-23, latched; vowel morph; consonant queue;
    legato vs re-articulation; moraic n / small tsu / breath;
    palatal modifier; shi/chi/tsu/fu/ji allophones).
  - Master excluded from factory/user presets and A/B.
  - Program change (factory 0-11, then user presets),
    pitch bend +-2, CC1 vibrato add, CC11 expression,
    CC74 formant (writes the parameter).
  - GUI: syllable romaji display, consonant/vowel/special
    buttons sharing the MIDI selection state, 10 knobs,
    Master slider, small PANIC button, no ON toggle.
  - Example MIDIs: four public-domain songs (bar 5 start,
    melody/selector tracks, same channel, ASCII text; generator
    in Tools/make_example_midi.py, read-back verified):
    furusato 80 BPM (verse 1, C major 3/4), nanatsunoko 100 BPM
    (full song, C major), sakura-sakura 90 BPM (original lyrics,
    A minor), katatsumuri 100 BPM (verse 1 + refrain, C major).
    The original "Kaeru no Uta" example was withdrawn and deleted
    on 2026-12-13 at the user's request (lyrics/music still in
    copyright); prototype/samples/03_kaeru_no_uta_beep.wav is a
    local prototype render and was left in place.
  - Local verification: see below.

## Local verification (v1.1.0, 2026-12-14)
- Linux build: success (VST3 / Standalone / Test / Capture, Release)
- Tests: 88 checks, 0 failures (includes: every factory preset
  sets all 10 parameters from maxed values with Master kept,
  fresh instance = 001 Clean Formant values and display, user
  preset numbering in menu and on the button, editor menu
  sequences select / re-select same / dismiss / open repeatedly,
  PC 0 / PC 11 / PC 12+ user / out of range)
- CPU: 1.17% of one core (48 kHz, 10 s singing, Beep 100%)
- UI capture: ui-capture.png (760x516 at 2x), visually checked -
  "001: Clean Formant" displayed, Beep/Speaker 0 %, Breath 20 %,
  v1.1.0 label, no overflow, overlap or clipped labels

## Local verification (2026-12-13)
- Linux build: success (VST3 / Standalone / Test / Capture, Release)
- DSP tests: 74 checks, 0 failures (Test/TestMain.cpp; includes editor menu sequences: open repeatedly, dismiss, re-select)
- CPU: 1.17% of one core (48 kHz, 10 s singing, Beep 100%, measured in the test harness)
- UI capture: ui-capture.png (760x516 at 2x), visually checked - no overflow, overlap or clipped labels
- Plugin-rendered sample WAVs: samples-from-plugin/ (ka / shi / tsu / n / legato-phrase, factory defaults)

- 2026-12-13: GitHub repository created (Public, browser route)
  and Mac build Run #1 succeeded; artifact contents and vtool
  minos verified (see Status). Documentation status updated and
  model-name references in public text genericised in the same
  update round (user rule 2026-12-13).

- 2026-12-14: DAW launch confirmed by the user. Feedback: factory
  presets only setting their listed parameters (e.g. Consonant
  Level never changing) was confusing. v1.1.0 source changes:
  - Factory presets set ALL ten voice parameters (Master still
    excluded); unlisted values filled with the former parameter
    defaults. NaN "leave as-is" table abolished.
  - Order: 001 Clean Formant first (power-on default; parameter
    defaults are its values), then the previous relative order.
    Display names numbered ("001: Clean Formant" ...); user
    presets continue the numbering ("013: User: <name>") in both
    the menu and the preset button, matching program change + 1.
  - Program change verified: PC 0 = 001, PC 11 = 012, PC 12+ =
    user presets in menu order, out of range ignored.
  - Old projects: parameter values restore as saved, but the
    displayed factory preset name may shift (order changed); no
    migration code (standing compatibility rule).

## Pending
- DAW listening check (v1.1.0): consonant/vowel intelligibility
  (k/t/p, s/h), legato vs re-articulation, beep blend balance,
  no carrier leak in silence. Formant/consonant tables may need
  one tuning round after the DAW listen (SPEC section 2).


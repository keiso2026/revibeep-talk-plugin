# ReviBeep Talk - Progress

## Status
- v1.0.0 source implementation complete, verified locally on Linux
  (build + DSP tests + UI capture). Mac build / GitHub upload NOT
  started - waiting for the user's separate instruction.
- Plugin code RVBT, manufacturer Keis, vendor keiso,
  bundle ID com.keiso.revibeeptalk, repository (planned)
  keiso2026/revibeep-talk-plugin.
- Deployment target macOS 10.13 (CMake before project() and in the
  workflow); vtool minos to be verified after the Mac build.

## History
- 2026-12-13: User proposed a beeper-speech singing plugin
  (PC-9801 beeper speech / Speak & Spell quality, MIDI selector
  keys for consonant+vowel, pitch from around C3 up).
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
  - Example MIDI: revibeep-talk_example_kaeru_120bpm_start-at-bar5.mid
    (C major, bar 5 start, melody/selector tracks, same channel,
    ASCII text; generator in Tools/make_example_midi.py,
    read-back verified).
  - Local verification: see below.

## Local verification (2026-12-13)
- Linux build: success (VST3 / Standalone / Test / Capture, Release)
- DSP tests: 74 checks, 0 failures (Test/TestMain.cpp; includes editor menu sequences: open repeatedly, dismiss, re-select)
- CPU: 1.17% of one core (48 kHz, 10 s singing, Beep 100%, measured in the test harness)
- UI capture: ui-capture.png (760x516 at 2x), visually checked - no overflow, overlap or clipped labels
- Plugin-rendered sample WAVs: samples-from-plugin/ (ka / shi / tsu / n / legato-phrase, factory defaults)

## Pending
- GitHub upload + Mac build: only on the user's separate
  instruction (browser route is the standard for this user).
- DAW check after delivery: consonant/vowel intelligibility
  (k/t/p, s/h), legato vs re-articulation, beep blend balance,
  no carrier leak in silence. Formant/consonant tables may need
  one tuning round after the DAW listen (SPEC section 2).

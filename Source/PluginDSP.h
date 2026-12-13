#pragma once
#include <JuceHeader.h>
#include <array>
#include <atomic>
#include <cmath>

// =====================================================================
// ReviBeep Talk DSP core (SPEC.md sections 2-3).
//
// Port of the approved offline prototype
// (prototype/make_samples.py, listened to and approved 2026-12-13):
// glottal pulse source -> parallel F1/F2/F3 formant resonators +
// consonant noise colour channels + nasal pole, then a blend of the
// clean voice with a 1-bit PWM beeper stage through a small-speaker
// band-limit. Two prototype details are load-bearing and kept here:
//  - the beeper is gated by the voice envelope, so the 50 % duty
//    carrier never leaks as an idle tone in silence, and
//  - stop closures / small tsu stay truly silent (all segment
//    targets zero), which is what makes the stops read as stops.
//
// Monophonic, last-note priority. Selection state (consonant /
// vowel / palatal / special) is latched and shared between MIDI
// selector notes and the GUI buttons; atomics make the GUI (message
// thread) and MIDI (audio thread) writes safe against each other.
// =====================================================================
namespace keisoplug
{

// Base consonants selectable from MIDI / GUI (SPEC 3.1).
enum class Cons : int
{
    None = 0, K, G, S, Z, T, D, N, H, B, P, M, Y, R, W, Count
};
// Special syllables (override the consonant while selected).
enum class Special : int { None = 0, MoraicN, SmallTsu, Breath };

// Resolved articulation after allophone / palatal rules.
enum class Art : int
{
    None, K, G, S, Sh, Z, J, T, Ch, Ts, D, N, H, F, B, P, M, Y, R, W,
    Ky, Gy, Ny, Hy, My, Ry, By, Py, MoraicN, SmallTsu, Breath
};

inline Art resolveArticulation (Cons cons, bool palatal, int vowel)
{
    // vowel: 0=a 1=i 2=u 3=e 4=o. Allophones first (SPEC 2):
    // s+i=shi, t+i=chi, t+u=tsu, h+u=fu, z+i=ji.
    if (! palatal)
    {
        if (cons == Cons::S && vowel == 1) return Art::Sh;
        if (cons == Cons::T && vowel == 1) return Art::Ch;
        if (cons == Cons::T && vowel == 2) return Art::Ts;
        if (cons == Cons::H && vowel == 2) return Art::F;
        if (cons == Cons::Z && vowel == 1) return Art::J;
    }
    switch (cons)
    {
        case Cons::None: return Art::None;
        case Cons::K: return palatal ? Art::Ky : Art::K;
        case Cons::G: return palatal ? Art::Gy : Art::G;
        case Cons::S: return palatal ? Art::Sh : Art::S;
        case Cons::Z: return palatal ? Art::J  : Art::Z;
        case Cons::T: return palatal ? Art::Ch : Art::T;
        case Cons::D: return palatal ? Art::J  : Art::D;
        case Cons::N: return palatal ? Art::Ny : Art::N;
        case Cons::H: return palatal ? Art::Hy : Art::H;
        case Cons::B: return palatal ? Art::By : Art::B;
        case Cons::P: return palatal ? Art::Py : Art::P;
        case Cons::M: return palatal ? Art::My : Art::M;
        case Cons::Y: return Art::Y;
        case Cons::R: return palatal ? Art::Ry : Art::R;
        case Cons::W: return Art::W;
        case Cons::Count: return Art::None;
        default: return Art::None;
    }
}

inline const char* vowelName (int vowel)
{
    static const char* names[5] = { "a", "i", "u", "e", "o" };
    return names[juce::jlimit (0, 4, vowel)];
}

// Romaji for the GUI syllable display.
inline juce::String syllableRomaji (Cons cons, bool palatal, Special special, int vowel)
{
    if (special == Special::MoraicN)  return "n";
    if (special == Special::SmallTsu) return "(tsu)";
    if (special == Special::Breath)   return juce::String ("(") + vowelName (vowel) + ")";
    const Art art = resolveArticulation (cons, palatal, vowel);
    const char* head = "";
    switch (art)
    {
        case Art::None: head = "";   break;
        case Art::K:  head = "k";  break;  case Art::G:  head = "g";  break;
        case Art::S:  head = "s";  break;  case Art::Sh: head = "sh"; break;
        case Art::Z:  head = "z";  break;  case Art::J:  head = "j";  break;
        case Art::T:  head = "t";  break;  case Art::Ch: head = "ch"; break;
        case Art::Ts: head = "ts"; break;  case Art::D:  head = "d";  break;
        case Art::N:  head = "n";  break;  case Art::H:  head = "h";  break;
        case Art::F:  head = "f";  break;  case Art::B:  head = "b";  break;
        case Art::P:  head = "p";  break;  case Art::M:  head = "m";  break;
        case Art::Y:  head = "y";  break;  case Art::R:  head = "r";  break;
        case Art::W:  head = "w";  break;
        case Art::Ky: head = "ky"; break;  case Art::Gy: head = "gy"; break;
        case Art::Ny: head = "ny"; break;  case Art::Hy: head = "hy"; break;
        case Art::My: head = "my"; break;  case Art::Ry: head = "ry"; break;
        case Art::By: head = "by"; break;  case Art::Py: head = "py"; break;
        case Art::MoraicN: case Art::SmallTsu: case Art::Breath: break;
        default: break;
    }
    // head+vowel already spells shi, chi, tsu, fu, ji correctly.
    return juce::String (head) + vowelName (vowel);
}

struct VoiceParams
{
    float formantPct = 0.0f;
    float breathPct = 15.0f;
    float consonantLevelDb = 0.0f;
    float consonantTimePct = 100.0f;
    float vibratoRateHz = 5.5f;
    float vibratoDepthCents = 25.0f;
    float glideMs = 60.0f;
    float beepAmountPct = 70.0f;
    float pwmRateHz = 16000.0f;
    float speakerPct = 60.0f;
    float masterDb = 0.0f;
};

class PluginDSP
{
public:
    void prepare (double newSampleRate, int /*maxBlockSize*/)
    {
        sampleRate = newSampleRate > 0 ? newSampleRate : 44100.0;
        setupFixedFilters();
        reset();
    }

    void reset()
    {
        heldCount = 0;
        currentNote = -1;
        stage = Stage::Idle;
        stageSamplesLeft = 0;
        envGain = 0.0f;
        envTarget = 0.0f;
        gains = {};
        gainTargets = {};
        glottalPhase = 0.0;
        glottalState = 0.0f;
        vibratoPhase = 0.0;
        vibratoRamp = 0.0f;
        pwmPhase = 0.0;
        gateEnv = 0.0f;
        gateGain = 0.0f;
        for (auto& f : formantResonators) f.reset();
        bodyFilter.reset();
        nasalPole1.reset(); nasalPole2.reset();
        noiseHp.reset(); noiseSh.reset(); noiseMid.reset(); noiseLow.reset();
        speakerHp.reset(); speakerLp1.reset(); speakerLp2.reset();
        speakerLpCorner = -1.0f;
        const auto vf = vowelFormants (selectedVowel.load());
        for (int i = 0; i < 3; ++i)
        {
            formantFreq[i] = formantTarget[i] = vf.f[i];
            formantGain[i] = formantGainTarget[i] = vf.g[i];
        }
    }

    void setParams (const VoiceParams& p) { params = p; }
    int getLatencySamples() const { return 0; }

    // --- Selection (MIDI selectors and GUI buttons share this) ---
    void selectConsonant (Cons c)
    {
        selectedCons.store ((int) c);
        selectedSpecial.store ((int) Special::None);
        if (c == Cons::None)
            palatalPending.store (false);
    }
    void selectVowel (int v)
    {
        selectedVowel.store (juce::jlimit (0, 4, v));
        vowelMorphPending.store (true);
    }
    void togglePalatal()
    {
        palatalPending.store (! palatalPending.load());
        if (palatalPending.load())
            selectedSpecial.store ((int) Special::None);
    }
    void selectSpecial (Special s)
    {
        selectedSpecial.store ((int) s);
        palatalPending.store (false);
    }
    Cons getSelectedCons() const { return (Cons) selectedCons.load(); }
    int getSelectedVowel() const { return selectedVowel.load(); }
    bool getPalatalPending() const { return palatalPending.load(); }
    Special getSelectedSpecial() const { return (Special) selectedSpecial.load(); }
    juce::String getSyllableRomaji() const
    {
        return syllableRomaji (getSelectedCons(), getPalatalPending(),
                               getSelectedSpecial(), getSelectedVowel());
    }
    bool isSounding() const { return stage != Stage::Idle && stage != Stage::Release; }

    void panic()
    {
        heldCount = 0;
        currentNote = -1;
        envTarget = 0.0f;
        gainTargets = {};
        stage = Stage::Release;
        stageSamplesLeft = (int) (0.05 * sampleRate);
    }

    void setPitchBendSemitones (float semis) { pitchBendTarget = juce::jlimit (-2.0f, 2.0f, semis); }
    void setModWheel (float v01) { modWheel = juce::jlimit (0.0f, 1.0f, v01); }
    void setExpression (float v01) { expressionTarget = juce::jlimit (0.0f, 1.0f, v01); }

    // --- Notes (pitch zone only; selectors handled by caller) ---
    void noteOn (int note, float velocity)
    {
        const bool wasHeld = heldCount > 0;
        pushHeld (note);
        currentNote = note;
        velocityGainTarget = 0.35f + 0.65f * std::pow (juce::jlimit (0.0f, 1.0f, velocity), 1.2f);
        targetNote = (float) note;

        const auto special = getSelectedSpecial();
        const auto cons = getSelectedCons();
        const bool legato = wasHeld && isSounding()
                            && stage != Stage::TsuSilence
                            && special == Special::None && cons == Cons::None;
        if (legato)
        {
            // Pitch glides, vowel continues, no re-attack (SPEC 3.1).
            applyVowelMorphIfPending();
            return;
        }
        articulate();
    }

    void noteOff (int note)
    {
        removeHeld (note);
        if (note != currentNote)
            return;
        if (heldCount > 0)
        {
            // Fall back to the most recent still-held note, legato.
            currentNote = heldNotes[(size_t) heldCount - 1];
            targetNote = (float) currentNote;
            return;
        }
        currentNote = -1;
        if (stage != Stage::Idle)
        {
            stage = Stage::Release;
            stageSamplesLeft = (int) (0.14 * sampleRate);
            envTarget = 0.0f;
            gainTargets = {};
        }
    }

    // Called at the start of each block so GUI vowel-button changes
    // morph a sounding vowel even without MIDI traffic.
    void applyPendingSelectionChanges() { applyVowelMorphIfPending(); }

    float processSample()
    {
        // --- pitch: glide in log domain, vibrato, bend ---
        const float glideTau = juce::jmax (0.001f, params.glideMs * 0.001f / 3.0f);
        const float glideCoeff = 1.0f - std::exp (-1.0f / (glideTau * (float) sampleRate));
        currentNoteFloat += (targetNote - currentNoteFloat) * glideCoeff;
        pitchBend += (pitchBendTarget - pitchBend) * 0.002f;
        if (isSounding() && stage == Stage::Vowel)
            vibratoRamp = juce::jmin (1.0f, vibratoRamp + 1.0f / (0.25f * (float) sampleRate));
        else if (! isSounding())
            vibratoRamp = 0.0f;
        vibratoPhase += params.vibratoRateHz / sampleRate;
        if (vibratoPhase >= 1.0) vibratoPhase -= 1.0;
        const float depthCents = (params.vibratoDepthCents + modWheel * 100.0f) * vibratoRamp;
        const float vibSemis = depthCents * 0.01f
                             * std::sin (2.0f * juce::MathConstants<float>::pi * (float) vibratoPhase);
        const double f0 = 440.0 * std::pow (2.0, ((double) currentNoteFloat + pitchBend + vibSemis - 69.0) / 12.0);

        // --- stage machine ---
        if (stageSamplesLeft > 0 && --stageSamplesLeft == 0)
            advanceStage();

        // --- control smoothing (~3 ms one-pole, prototype used a
        // 3 ms moving average on every control array) ---
        const float gc = 1.0f - std::exp (-1.0f / (0.003f * (float) sampleRate));
        auto smooth = [gc] (float& cur, float target) { cur += (target - cur) * gc; };
        smooth (gains.voice, gainTargets.voice);
        smooth (gains.nasal, gainTargets.nasal);
        smooth (gains.body, gainTargets.body);
        smooth (gains.noiseForm, gainTargets.noiseForm);
        smooth (gains.hp, gainTargets.hp);
        smooth (gains.sh, gainTargets.sh);
        smooth (gains.mid, gainTargets.mid);
        smooth (gains.low, gainTargets.low);
        // Burst decay toward ~0.35 of its start (prototype shape).
        if (stage == Stage::Burst || stage == Stage::FricationBurst)
        {
            gainTargets.hp *= burstDecayCoeff;
            gainTargets.sh *= burstDecayCoeff;
            gainTargets.mid *= burstDecayCoeff;
            gainTargets.low *= burstDecayCoeff;
        }
        // Aspiration after a stop release decays to the breath level.
        if (aspirationSamplesLeft > 0)
        {
            --aspirationSamplesLeft;
            const float t = (float) aspirationSamplesLeft / (float) juce::jmax (1, aspirationTotal);
            gainTargets.noiseForm = breathNoiseLevel() + (aspirationStart - breathNoiseLevel()) * t;
        }
        // r flap: amplitude dip across the segment.
        float flapDip = 1.0f;
        if (stage == Stage::GlideSeg && (currentArt == Art::R || currentArt == Art::Ry))
        {
            const float p = 1.0f - (float) stageSamplesLeft / (float) juce::jmax (1, stageTotalSamples);
            const float s = std::sin (juce::MathConstants<float>::pi * juce::jlimit (0.0f, 1.0f, p));
            flapDip = 1.0f - 0.75f * s * s;
        }

        // Envelope: attack ~5 ms, release tau ~35 ms, always from
        // the current level (retrigger never resets it).
        const float envTau = envTarget > envGain ? 0.005f : 0.035f;
        envGain += (envTarget - envGain) * (1.0f - std::exp (-1.0f / (envTau * (float) sampleRate)));
        if (stage == Stage::Idle && envGain < 0.0005f)
            envGain = 0.0f;
        velocityGain += (velocityGainTarget - velocityGain) * gc;
        expression += (expressionTarget - expression) * gc;

        // --- glottal source: impulse train + tilt (prototype) ---
        glottalPhase += f0 / sampleRate;
        float impulse = 0.0f;
        if (glottalPhase >= 1.0)
        {
            glottalPhase -= std::floor (glottalPhase);
            impulse = (float) std::sqrt (120.0 / juce::jmax (50.0, f0));
        }
        const float tiltCoeff = 1.0f - std::exp (-2.0f * juce::MathConstants<float>::pi * 2800.0f / (float) sampleRate);
        glottalState += tiltCoeff * (impulse - glottalState);
        const float src = glottalState * 6.0f;

        const float noise = nextNoise() * 0.5f;

        // --- formants: slew toward targets (transition / morph) ---
        const float formantScale = 1.0f + params.formantPct * 0.01f;
        const float fc = 1.0f - std::exp (-1.0f / (formantTau * (float) sampleRate));
        const float formantIn = src * gains.voice * flapDip + noise * gains.noiseForm * 0.9f;
        float voice = 0.0f;
        for (int i = 0; i < 3; ++i)
        {
            formantFreq[i] += (formantTarget[i] - formantFreq[i]) * fc;
            formantGain[i] += (formantGainTarget[i] - formantGain[i]) * fc;
            const float freq = juce::jlimit (60.0f, (float) sampleRate * 0.45f,
                                             formantFreq[i] * formantScale);
            formantResonators[(size_t) i].setResonator (freq, formantBandwidth[i], sampleRate);
            voice += formantResonators[(size_t) i].process (formantIn)
                   * formantGain[i] * (i == 0 ? 2.6f : 2.0f);
        }
        voice += bodyFilter.process (src * gains.body) * 0.9f;
        voice += nasalPole1.process (src * gains.nasal) * 2.2f;
        voice += nasalPole2.process (src * gains.nasal) * 0.5f;
        voice += noiseHp.process (noise * gains.hp) * 0.85f;
        voice += noiseSh.process (noise * gains.sh) * 0.85f;
        voice += noiseMid.process (noise * gains.mid) * 0.85f;
        voice += noiseLow.process (noise * gains.low) * 0.85f;

        voice *= envGain * velocityGain * expression * voiceLevel;

        // --- beeper stage ---
        const float amount = juce::jlimit (0.0f, 1.0f, params.beepAmountPct * 0.01f);
        float out = voice;
        if (amount > 0.0005f)
        {
            pwmPhase += (double) params.pwmRateHz / sampleRate;
            if (pwmPhase >= 1.0) pwmPhase -= std::floor (pwmPhase);
            const float duty = 0.5f + 0.46f * juce::jlimit (-1.0f, 1.0f, voice / pwmReference);
            float pwm = (pwmPhase < (double) duty) ? 1.0f : -1.0f;
            updateSpeakerFilters();
            pwm = speakerHp.process (pwm);
            pwm = speakerLp1.process (pwm);
            pwm = speakerLp2.process (pwm);
            // Envelope gate (prototype): silence stays silent and
            // stop closures keep their gap at any Beep Amount.
            gateEnv += (std::abs (voice) - gateEnv)
                     * (1.0f - std::exp (-1.0f / (0.004f * (float) sampleRate)));
            const float gateTarget = juce::jlimit (0.0f, 1.0f, gateEnv * gateScale);
            gateGain += (gateTarget - gateGain)
                      * (1.0f - std::exp (-1.0f / (0.003f * (float) sampleRate)));
            const float beep = pwm * beepGain * gateGain;
            out = voice * (1.0f - amount) + beep * amount;
        }
        else
        {
            gateEnv = 0.0f;
            gateGain = 0.0f;
        }

        // Gentle soft clip (prototype master shape), then Master.
        out = 0.95f * std::tanh (out / 0.95f);
        out *= juce::Decibels::decibelsToGain (params.masterDb);
        if (! std::isfinite (out))
        {
            reset();
            return 0.0f;
        }
        return out;
    }

private:
    struct Biquad
    {
        float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
        float x1 = 0, x2 = 0, y1 = 0, y2 = 0;
        float lastFreq = -1, lastQ = -1;
        void reset() { x1 = x2 = y1 = y2 = 0; }
        void setCoeffs (float nb0, float nb1, float nb2, float na1, float na2)
        { b0 = nb0; b1 = nb1; b2 = nb2; a1 = na1; a2 = na2; }
        // RBJ bandpass, constant 0 dB peak gain (prototype resonator).
        void setResonator (float freq, float bandwidth, double sr)
        {
            const float q = juce::jmax (0.5f, freq / bandwidth);
            if (std::abs (freq - lastFreq) < 0.5f && std::abs (q - lastQ) < 0.01f)
                return;
            lastFreq = freq; lastQ = q;
            const float w = 2.0f * juce::MathConstants<float>::pi * freq / (float) sr;
            const float alpha = std::sin (w) / (2.0f * q);
            const float a0 = 1.0f + alpha;
            setCoeffs (alpha / a0, 0.0f, -alpha / a0, -2.0f * std::cos (w) / a0,
                       (1.0f - alpha) / a0);
        }
        float process (float x)
        {
            const float y = b0 * x + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2;
            x2 = x1; x1 = x; y2 = y1; y1 = y;
            if (std::abs (y1) < 1.0e-15f) y1 = 0.0f;
            if (std::abs (y2) < 1.0e-15f) y2 = 0.0f;
            return y;
        }
    };

    static void setButterworth (Biquad& f, int type, float freq, float q, double sr)
    {
        // type: 0 lowpass, 1 highpass, 2 bandpass (constant 0 dB peak)
        const float w = 2.0f * juce::MathConstants<float>::pi * freq / (float) sr;
        const float alpha = std::sin (w) / (2.0f * q);
        const float cw = std::cos (w);
        const float a0 = 1.0f + alpha;
        if (type == 0)
            f.setCoeffs ((1 - cw) * 0.5f / a0, (1 - cw) / a0, (1 - cw) * 0.5f / a0,
                         -2 * cw / a0, (1 - alpha) / a0);
        else if (type == 1)
            f.setCoeffs ((1 + cw) * 0.5f / a0, -(1 + cw) / a0, (1 + cw) * 0.5f / a0,
                         -2 * cw / a0, (1 - alpha) / a0);
        else
            f.setCoeffs (alpha / a0, 0.0f, -alpha / a0, -2 * cw / a0, (1 - alpha) / a0);
        f.lastFreq = freq; f.lastQ = q;
    }
    static void setBandpassEdges (Biquad& f, float lo, float hi, double sr)
    {
        // Two-pole bandpass between lo..hi (prototype scipy butter
        // bandpass approximated by centre + Q from the edge ratio).
        const float centre = std::sqrt (lo * hi);
        const float q = centre / juce::jmax (1.0f, hi - lo);
        setButterworth (f, 2, centre, juce::jmax (0.4f, q), sr);
    }

    void setupFixedFilters()
    {
        setButterworth (bodyFilter, 0, 420.0f, 0.7071f, sampleRate);
        nasalPole1.setResonator (270.0f, 90.0f, sampleRate);
        nasalPole2.setResonator (1050.0f, 220.0f, sampleRate);
        setButterworth (noiseHp, 1, 4500.0f, 0.7071f, sampleRate);
        setBandpassEdges (noiseSh, 2600.0f, 6800.0f, sampleRate);
        setBandpassEdges (noiseMid, 1100.0f, 3000.0f, sampleRate);
        setBandpassEdges (noiseLow, 350.0f, 1300.0f, sampleRate);
        setButterworth (speakerHp, 1, 280.0f, 0.7071f, sampleRate);
        speakerLpCorner = -1.0f;
        updateSpeakerFilters();
    }

    void updateSpeakerFilters()
    {
        const float corner = 6500.0f - 3300.0f * juce::jlimit (0.0f, 1.0f, params.speakerPct * 0.01f);
        if (std::abs (corner - speakerLpCorner) < 1.0f)
            return;
        speakerLpCorner = corner;
        // 4th-order Butterworth lowpass as two biquads.
        setButterworth (speakerLp1, 0, corner, 0.5412f, sampleRate);
        setButterworth (speakerLp2, 0, corner, 1.3066f, sampleRate);
    }

    struct VowelDef { float f[3]; float g[3]; };
    static VowelDef vowelFormants (int vowel)
    {
        // Prototype table (adult Japanese vowels, F1/F2/F3 + gains).
        static const VowelDef table[5] = {
            { { 730, 1090, 2440 }, { 1.00f, 0.55f, 0.30f } }, // a
            { { 270, 2290, 3010 }, { 0.45f, 0.80f, 0.55f } }, // i
            { { 320, 1250, 2400 }, { 0.70f, 0.50f, 0.25f } }, // u
            { { 530, 1840, 2480 }, { 0.85f, 0.65f, 0.40f } }, // e
            { { 570,  840, 2410 }, { 0.95f, 0.50f, 0.28f } }, // o
        };
        return table[juce::jlimit (0, 4, vowel)];
    }
    static void locusFormants (Art art, float& f1, float& f2)
    {
        switch (art)
        {
            case Art::K: case Art::G:   f1 = 250; f2 = 2300; break;
            case Art::Ky: case Art::Gy: f1 = 280; f2 = 2350; break;
            case Art::T: case Art::D:   f1 = 250; f2 = 1700; break;
            case Art::Ch: f1 = 280; f2 = 2100; break;
            case Art::Ts: f1 = 280; f2 = 1600; break;
            case Art::P: case Art::B:   f1 = 250; f2 = 800;  break;
            case Art::Py: case Art::By: f1 = 280; f2 = 2000; break;
            case Art::S: case Art::Z:   f1 = 300; f2 = 1800; break;
            case Art::Sh: case Art::J:  f1 = 300; f2 = 2100; break;
            case Art::N:  f1 = 280; f2 = 1600; break;
            case Art::M:  f1 = 280; f2 = 1000; break;
            case Art::Ny: f1 = 280; f2 = 2100; break;
            case Art::H:  f1 = 350; f2 = 1400; break;
            case Art::F:  f1 = 320; f2 = 1100; break;
            case Art::Hy: f1 = 300; f2 = 2100; break;
            case Art::My: f1 = 280; f2 = 1900; break;
            case Art::Y:  f1 = 270; f2 = 2300; break;
            case Art::W:  f1 = 300; f2 = 600;  break;
            case Art::R:  f1 = 350; f2 = 1600; break;
            case Art::Ry: f1 = 320; f2 = 2000; break;
            case Art::None: case Art::MoraicN:
            case Art::SmallTsu: case Art::Breath:
            default:      f1 = 400; f2 = 1400; break;
        }
    }

    enum class Stage
    {
        Idle, Closure, Burst, FricationBurst, Frication, NasalMurmur,
        GlideSeg, Vowel, Moraic, BreathSeg, TsuSilence, Release
    };
    struct Gains
    {
        float voice = 0, nasal = 0, body = 0, noiseForm = 0;
        float hp = 0, sh = 0, mid = 0, low = 0;
    };

    float breathNoiseLevel() const
    {
        return juce::jlimit (0.0f, 1.0f, params.breathPct * 0.01f) * 0.5f;
    }
    float consonantGain() const
    {
        return juce::Decibels::decibelsToGain (params.consonantLevelDb);
    }

    void setFormantTarget (const VowelDef& v)
    {
        for (int i = 0; i < 3; ++i)
        {
            formantTarget[i] = v.f[i];
            formantGainTarget[i] = v.g[i];
        }
    }
    void setFormantCurrent (float f1, float f2, float f3,
                             float g1, float g2, float g3)
    {
        formantFreq[0] = f1; formantFreq[1] = f2; formantFreq[2] = f3;
        formantGain[0] = g1; formantGain[1] = g2; formantGain[2] = g3;
    }

    void applyVowelMorphIfPending()
    {
        if (! vowelMorphPending.exchange (false))
            return;
        if (stage == Stage::Vowel || stage == Stage::BreathSeg
            || (stage == Stage::Frication && (currentArt == Art::H || currentArt == Art::Hy)))
        {
            // Morph in place, ~60 ms slew (SPEC 3.1).
            formantTau = 0.020f;
            setFormantTarget (vowelFormants (selectedVowel.load()));
            if (stage == Stage::Vowel)
                gainTargets.noiseForm = breathNoiseLevel();
        }
        // During a consonant segment the new vowel is picked up
        // when the vowel stage starts (currentVowel is re-read).
    }

    void articulate()
    {
        const auto special = getSelectedSpecial();
        const bool palatal = palatalPending.exchange (false);
        currentVowel = selectedVowel.load();
        envTarget = 1.0f;
        vibratoRamp = 0.0f;
        aspirationSamplesLeft = 0;
        // Re-articulation snaps pitch (the consonant segment masks
        // the change); legato is the only glide path.
        currentNoteFloat = targetNote;

        if (special == Special::SmallTsu)
        {
            currentArt = Art::SmallTsu;
            enterStage (Stage::TsuSilence, 0.12f);
            envTarget = 0.0f;
            return;
        }
        if (special == Special::MoraicN)
        {
            currentArt = Art::MoraicN;
            enterStage (Stage::Moraic, 0.0f); // sustains
            return;
        }
        if (special == Special::Breath)
        {
            currentArt = Art::Breath;
            enterStage (Stage::BreathSeg, 0.0f); // sustains
            return;
        }

        currentArt = resolveArticulation (getSelectedCons(), palatal, currentVowel);
        const float timeScale = juce::jlimit (0.5f, 2.0f, params.consonantTimePct * 0.01f);

        switch (currentArt)
        {
            case Art::None:
                enterStage (Stage::Vowel, 0.0f);
                break;
            case Art::K: case Art::G: case Art::T: case Art::D:
            case Art::P: case Art::B: case Art::Ky: case Art::Gy:
            case Art::Py: case Art::By:
                enterStage (Stage::Closure, 0.053f * timeScale);
                break;
            case Art::Ch: case Art::Ts:
                enterStage (Stage::Closure, 0.075f * timeScale);
                break;
            case Art::S: case Art::Sh: case Art::Z: case Art::J:
            case Art::H: case Art::F: case Art::Hy:
                enterStage (Stage::Frication, 0.115f * timeScale);
                break;
            case Art::N: case Art::M: case Art::Ny: case Art::My:
                enterStage (Stage::NasalMurmur, 0.075f * timeScale);
                break;
            case Art::Y: case Art::W:
                enterStage (Stage::GlideSeg, 0.060f * timeScale);
                break;
            case Art::R: case Art::Ry:
                enterStage (Stage::GlideSeg, 0.035f * timeScale);
                break;
            case Art::MoraicN: case Art::SmallTsu: case Art::Breath:
                break; // handled above, unreachable
            default:
                enterStage (Stage::Vowel, 0.0f);
                break;
        }
    }

    void advanceStage()
    {
        const float timeScale = juce::jlimit (0.5f, 2.0f, params.consonantTimePct * 0.01f);
        switch (stage)
        {
            case Stage::Closure:
                if (currentArt == Art::Ch || currentArt == Art::Ts)
                    enterStage (Stage::FricationBurst, 0.055f * timeScale);
                else
                    enterStage (Stage::Burst, 0.022f * timeScale);
                break;
            case Stage::Burst:
            case Stage::FricationBurst:
            case Stage::Frication:
            case Stage::NasalMurmur:
            case Stage::GlideSeg:
                enterStage (Stage::Vowel, 0.0f);
                break;
            case Stage::TsuSilence:
            case Stage::Release:
                stage = Stage::Idle;
                stageSamplesLeft = 0;
                gainTargets = {};
                envTarget = 0.0f;
                break;
            case Stage::Idle: case Stage::Vowel:
            case Stage::Moraic: case Stage::BreathSeg:
            default:
                break; // sustaining stages have no timer
        }
    }

    void enterStage (Stage newStage, float durationSec)
    {
        stage = newStage;
        stageTotalSamples = durationSec > 0.0f ? juce::jmax (1, (int) (durationSec * sampleRate)) : 0;
        stageSamplesLeft = stageTotalSamples;
        gainTargets = {};
        const float cg = consonantGain();
        const auto vf = vowelFormants (currentVowel);
        float locus1, locus2;
        locusFormants (currentArt, locus1, locus2);
        const bool palatalised = currentArt == Art::Ky || currentArt == Art::Gy
                              || currentArt == Art::Ny || currentArt == Art::Hy
                              || currentArt == Art::My || currentArt == Art::Ry
                              || currentArt == Art::By || currentArt == Art::Py;
        if (palatalised) { locus1 = 280.0f; locus2 = 2350.0f; }

        switch (newStage)
        {
            case Stage::Closure:
            {
                const bool voiced = currentArt == Art::G || currentArt == Art::D
                                 || currentArt == Art::B || currentArt == Art::Gy
                                 || currentArt == Art::By;
                if (voiced)
                {
                    gainTargets.nasal = 0.35f * cg;
                    gainTargets.body = 0.30f * cg;
                }
                // Voiceless closure: every target stays zero.
                setFormantCurrent (locus1, locus2, vf.f[2],
                                   vf.g[0] * 0.7f, vf.g[1] * 0.8f, vf.g[2]);
                formantTarget[0] = locus1; formantTarget[1] = locus2;
                formantTarget[2] = vf.f[2];
                break;
            }
            case Stage::Burst:
            case Stage::FricationBurst:
            {
                const bool voiced = currentArt == Art::G || currentArt == Art::D
                                 || currentArt == Art::B || currentArt == Art::Gy
                                 || currentArt == Art::By;
                const float amp = (voiced ? 0.45f : 0.85f) * cg;
                switch (currentArt)
                {
                    case Art::K: case Art::G: case Art::Ky: case Art::Gy:
                        gainTargets.mid = amp; break;
                    case Art::T: case Art::D:
                        gainTargets.hp = amp; break;
                    case Art::P: case Art::B: case Art::Py: case Art::By:
                        gainTargets.low = amp; break;
                    case Art::Ch:
                        gainTargets.sh = amp; gainTargets.hp = 0.35f * cg; break;
                    case Art::Ts:
                        gainTargets.mid = amp; gainTargets.hp = 0.35f * cg; break;
                    default: break;
                }
                burstDecayCoeff = std::pow (0.35f, 1.0f / (float) juce::jmax (1, stageTotalSamples));
                break;
            }
            case Stage::Frication:
                switch (currentArt)
                {
                    case Art::S:
                        gainTargets.hp = 0.95f * cg; gainTargets.sh = 0.35f * cg; break;
                    case Art::Sh:
                        gainTargets.sh = 1.00f * cg; gainTargets.hp = 0.30f * cg; break;
                    case Art::Z:
                        gainTargets.hp = 0.60f * cg;
                        gainTargets.voice = 0.45f; gainTargets.body = 0.30f;
                        setFormantCurrent (locus1, locus2, vf.f[2],
                                           vf.g[0] * 0.7f, vf.g[1] * 0.8f, vf.g[2]);
                        formantTarget[0] = locus1; formantTarget[1] = locus2;
                        formantTarget[2] = vf.f[2];
                        break;
                    case Art::J:
                        gainTargets.sh = 0.60f * cg;
                        gainTargets.voice = 0.45f; gainTargets.body = 0.30f;
                        setFormantCurrent (locus1, locus2, vf.f[2],
                                           vf.g[0] * 0.7f, vf.g[1] * 0.8f, vf.g[2]);
                        formantTarget[0] = locus1; formantTarget[1] = locus2;
                        formantTarget[2] = vf.f[2];
                        break;
                    case Art::H: case Art::Hy:
                        gainTargets.noiseForm = 0.85f * cg;
                        setFormantTarget (vf);
                        formantTau = 0.010f;
                        break;
                    case Art::F:
                        gainTargets.mid = 0.55f * cg; gainTargets.hp = 0.25f * cg; break;
                    default: break;
                }
                break;
            case Stage::NasalMurmur:
                gainTargets.nasal = 0.95f * cg;
                gainTargets.body = 0.30f;
                gainTargets.voice = 0.12f;
                setFormantCurrent (280.0f, 1100.0f, 2400.0f, 0.8f, 0.25f, 0.1f);
                formantTarget[0] = locus1; formantTarget[1] = locus2;
                formantTarget[2] = vf.f[2];
                formantTau = 0.025f;
                break;
            case Stage::GlideSeg:
                gainTargets.voice = 0.85f;
                gainTargets.body = 0.30f;
                setFormantCurrent (locus1, locus2, vf.f[2],
                                   vf.g[0] * 0.7f, vf.g[1] * 0.8f, vf.g[2]);
                setFormantTarget (vf);
                formantTau = juce::jmax (0.008f, durationSec / 3.0f);
                break;
            case Stage::Vowel:
            {
                currentVowel = selectedVowel.load();
                const auto vNow = vowelFormants (currentVowel);
                const float breathNorm = juce::jlimit (0.0f, 1.0f, params.breathPct * 0.01f);
                gainTargets.voice = 1.0f - 0.55f * breathNorm * breathNorm;
                gainTargets.body = 0.32f;
                gainTargets.noiseForm = breathNoiseLevel();
                setFormantTarget (vNow);
                formantTau = 0.018f; // ~55 ms transition (prototype)
                const bool afterStop = currentArt == Art::K || currentArt == Art::T
                                    || currentArt == Art::P || currentArt == Art::Ch
                                    || currentArt == Art::Ts || currentArt == Art::Ky
                                    || currentArt == Art::Py;
                if (afterStop)
                {
                    aspirationStart = 0.22f * cg;
                    gainTargets.noiseForm = aspirationStart;
                    aspirationTotal = aspirationSamplesLeft = (int) (0.030 * sampleRate);
                }
                break;
            }
            case Stage::Moraic:
                gainTargets.nasal = 0.90f;
                gainTargets.body = 0.25f;
                gainTargets.voice = 0.15f;
                setFormantCurrent (280.0f, 1100.0f, 2400.0f, 0.8f, 0.25f, 0.1f);
                formantTarget[0] = 280.0f; formantTarget[1] = 1100.0f;
                formantTarget[2] = 2400.0f;
                formantGainTarget[0] = 0.8f; formantGainTarget[1] = 0.25f;
                formantGainTarget[2] = 0.1f;
                break;
            case Stage::BreathSeg:
                gainTargets.noiseForm = 1.2f;
                setFormantTarget (vf);
                formantTau = 0.015f;
                break;
            case Stage::TsuSilence:
            case Stage::Release:
            case Stage::Idle:
                break; // all targets zero
        }
    }

    void pushHeld (int note)
    {
        removeHeld (note);
        if (heldCount < (int) heldNotes.size())
            heldNotes[(size_t) heldCount++] = note;
    }
    void removeHeld (int note)
    {
        for (int i = 0; i < heldCount; ++i)
            if (heldNotes[(size_t) i] == note)
            {
                for (int j = i + 1; j < heldCount; ++j)
                    heldNotes[(size_t) j - 1] = heldNotes[(size_t) j];
                --heldCount;
                return;
            }
    }

    float nextNoise()
    {
        // xorshift32 white noise, -1..1
        noiseState ^= noiseState << 13;
        noiseState ^= noiseState >> 17;
        noiseState ^= noiseState << 5;
        return (float) ((int32_t) noiseState) * (1.0f / 2147483648.0f);
    }

    // Level calibration constants (measured against the prototype:
    // raw vowel RMS 0.064 / peak ~0.2 at 261 Hz; voiceLevel lifts
    // that to a singing level, pwmReference is the duty full-scale,
    // beepGain RMS-matches the beeper path to the clean voice,
    // gateScale is the prototype's env*14 at this level).
    static constexpr float voiceLevel = 2.2f;
    static constexpr float pwmReference = 0.5f;
    static constexpr float beepGain = 0.92f;
    static constexpr float gateScale = 6.5f;
    static constexpr float formantBandwidth[3] = { 90.0f, 110.0f, 160.0f };

    double sampleRate = 44100.0;
    VoiceParams params;

    std::atomic<int> selectedCons { (int) Cons::None };
    std::atomic<int> selectedVowel { 0 };
    std::atomic<int> selectedSpecial { (int) Special::None };
    std::atomic<bool> palatalPending { false };
    std::atomic<bool> vowelMorphPending { false };

    std::array<int, 32> heldNotes {};
    int heldCount = 0;
    int currentNote = -1;
    float targetNote = 60.0f;
    float currentNoteFloat = 60.0f;
    float pitchBend = 0.0f, pitchBendTarget = 0.0f;
    float modWheel = 0.0f;
    float expression = 1.0f, expressionTarget = 1.0f;
    float velocityGain = 1.0f, velocityGainTarget = 1.0f;

    Stage stage = Stage::Idle;
    Art currentArt = Art::None;
    int currentVowel = 0;
    int stageSamplesLeft = 0;
    int stageTotalSamples = 0;
    float burstDecayCoeff = 1.0f;
    int aspirationSamplesLeft = 0;
    int aspirationTotal = 1;
    float aspirationStart = 0.0f;

    Gains gains, gainTargets;
    float envGain = 0.0f, envTarget = 0.0f;
    float formantFreq[3] = { 730, 1090, 2440 };
    float formantTarget[3] = { 730, 1090, 2440 };
    float formantGain[3] = { 1.0f, 0.55f, 0.30f };
    float formantGainTarget[3] = { 1.0f, 0.55f, 0.30f };
    float formantTau = 0.018f;

    double glottalPhase = 0.0;
    float glottalState = 0.0f;
    double vibratoPhase = 0.0;
    float vibratoRamp = 0.0f;
    double pwmPhase = 0.0;
    float gateEnv = 0.0f, gateGain = 0.0f;
    float speakerLpCorner = -1.0f;
    uint32_t noiseState = 0x12345678u;

    std::array<Biquad, 3> formantResonators;
    Biquad bodyFilter, nasalPole1, nasalPole2;
    Biquad noiseHp, noiseSh, noiseMid, noiseLow;
    Biquad speakerHp, speakerLp1, speakerLp2;
};

} // namespace keisoplug

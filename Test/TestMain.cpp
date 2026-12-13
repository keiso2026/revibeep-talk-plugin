// Headless tests for ReviBeep Talk v1.0.0 (SPEC.md section 9).
// Build with -DREVIBEEPTALK_BUILD_TESTS=ON and run the console app.
// Optional: --render-samples <dir> also writes test-syllable WAVs
// (ka / shi / tsu / n / legato phrase) rendered by the plugin DSP.
//
// Coverage: factory presets, Master exclusion (factory / user /
// A/B / snapshot-with-master-entry), user preset round-trip, A/B,
// editor menu sequences (open repeatedly, dismiss, re-select),
// program change (factory + user), vowel formant peaks, consonant
// segment timing, selector latching / queueing / vowel morph /
// legato through the MIDI path, allophones, palatal, specials
// (moraic n / small tsu / breath), beep stage (silence gate,
// closure silence, 0% vs 100%), pitch bend / CC1 / CC11 / CC74,
// extremes finiteness, state round-trip, CPU measurement.
#include <JuceHeader.h>
#include "../Source/PluginProcessor.h"
#include "../Source/PluginEditor.h"
#include "../Source/ParameterSnapshot.h"
#include <chrono>
#include <cmath>
#include <cstdio>
#include <vector>

namespace
{
constexpr double SR = 48000.0;
int failures = 0;
int checks = 0;
void check (bool ok, const char* what)
{
    ++checks;
    std::printf ("%s %s\n", ok ? "PASS" : "FAIL", what);
    if (! ok) ++failures;
}
using P = ReviBeepTalkAudioProcessor;

void setParam (P& p, const char* id, float v)
{
    if (auto* pr = p.getValueTreeState().getParameter (id))
        pr->setValueNotifyingHost (pr->convertTo0to1 (v));
}
float getParam (P& p, const char* id)
{
    return p.getValueTreeState().getRawParameterValue (id)->load();
}

struct Event { double time; juce::MidiMessage msg; };
Event noteOn (double t, int note, float vel = 0.9f)
{ return { t, juce::MidiMessage::noteOn (1, note, vel) }; }
Event noteOff (double t, int note)
{ return { t, juce::MidiMessage::noteOff (1, note) }; }

// Renders `seconds` of audio with the given MIDI events (times in
// seconds from render start), keeping processor state across calls
// is NOT done: each call is one continuous stretch.
std::vector<float> render (P& proc, double seconds, std::vector<Event> events)
{
    const int bs = 512;
    const int total = (int) std::ceil (seconds * SR);
    std::vector<float> out;
    out.reserve ((size_t) total);
    juce::AudioBuffer<float> buf (2, bs);
    size_t evIdx = 0;
    std::sort (events.begin(), events.end(),
               [] (const Event& a, const Event& b) { return a.time < b.time; });
    for (int pos = 0; pos < total; pos += bs)
    {
        const int n = juce::jmin (bs, total - pos);
        buf.clear();
        juce::MidiBuffer midi;
        while (evIdx < events.size()
               && (int) (events[evIdx].time * SR) < pos + n)
        {
            const int at = juce::jlimit (0, n - 1,
                                         (int) (events[evIdx].time * SR) - pos);
            midi.addEvent (events[evIdx].msg, at);
            ++evIdx;
        }
        juce::AudioBuffer<float> view (buf.getArrayOfWritePointers(), 2, n);
        proc.processBlock (view, midi);
        for (int i = 0; i < n; ++i)
            out.push_back (view.getSample (0, i));
    }
    return out;
}

double rms (const std::vector<float>& x, double t0, double t1)
{
    const int a = juce::jlimit (0, (int) x.size(), (int) (t0 * SR));
    const int b = juce::jlimit (0, (int) x.size(), (int) (t1 * SR));
    if (b <= a) return 0;
    double sum = 0;
    for (int i = a; i < b; ++i) sum += (double) x[(size_t) i] * x[(size_t) i];
    return std::sqrt (sum / (b - a));
}
double peak (const std::vector<float>& x)
{
    double p = 0;
    for (float v : x) p = juce::jmax (p, (double) std::abs (v));
    return p;
}
bool allFinite (const std::vector<float>& x)
{
    for (float v : x) if (! std::isfinite (v)) return false;
    return true;
}
// Energy above ~5 kHz via a one-pole highpass difference proxy.
double highBandRatio (const std::vector<float>& x, double t0, double t1)
{
    const int a = juce::jlimit (0, (int) x.size(), (int) (t0 * SR));
    const int b = juce::jlimit (0, (int) x.size(), (int) (t1 * SR));
    double hi = 0, tot = 0;
    for (int i = juce::jmax (1, a); i < b; ++i)
    {
        const double d = (double) x[(size_t) i] - x[(size_t) i - 1];
        hi += d * d;
        tot += (double) x[(size_t) i] * x[(size_t) i];
    }
    return tot > 0 ? hi / tot : 0;
}
// Spectral peak (Hz) inside [lo,hi] for a steady segment.
double spectralPeak (const std::vector<float>& x, double t0, double t1,
                     double lo, double hi)
{
    const int a = (int) (t0 * SR);
    const int len = juce::jmin ((int) x.size() - a, (int) ((t1 - t0) * SR));
    constexpr int fftOrder = 15;
    constexpr int fftSize = 1 << fftOrder;
    juce::dsp::FFT fft (fftOrder);
    std::vector<float> data ((size_t) fftSize * 2, 0.0f);
    for (int i = 0; i < juce::jmin (len, fftSize); ++i)
    {
        const float w = 0.5f - 0.5f * std::cos (
            2.0f * juce::MathConstants<float>::pi * (float) i / (float) len);
        data[(size_t) i] = x[(size_t) (a + i)] * w;
    }
    fft.performFrequencyOnlyForwardTransform (data.data());
    double bestFreq = 0, bestMag = -1;
    for (int bin = 1; bin < fftSize / 2; ++bin)
    {
        const double freq = bin * SR / fftSize;
        if (freq < lo || freq > hi) continue;
        if (data[(size_t) bin] > bestMag)
        {
            bestMag = data[(size_t) bin];
            bestFreq = freq;
        }
    }
    return bestFreq;
}
// Rough f0 by autocorrelation in [70, 700] Hz.
double estimateF0 (const std::vector<float>& x, double t0, double t1)
{
    const int a = (int) (t0 * SR);
    const int len = juce::jmin ((int) x.size() - a, (int) ((t1 - t0) * SR));
    const int minLag = (int) (SR / 700), maxLag = (int) (SR / 70);
    double best = -1;
    int bestLag = minLag;
    for (int lag = minLag; lag <= maxLag && lag < len; ++lag)
    {
        double sum = 0;
        for (int i = 0; i + lag < len; ++i)
            sum += (double) x[(size_t) (a + i)] * x[(size_t) (a + i + lag)];
        if (sum > best) { best = sum; bestLag = lag; }
    }
    return SR / bestLag;
}

// A processor set up for clean measurement: beep off, breath low,
// vibrato off, defaults otherwise.
std::unique_ptr<P> makeCleanProc()
{
    auto p = std::make_unique<P>();
    p->prepareToPlay (SR, 512);
    setParam (*p, P::beepAmountParameterID, 0.0f);
    setParam (*p, P::breathParameterID, 0.0f);
    setParam (*p, P::vibratoDepthParameterID, 0.0f);
    return p;
}
// Selector notes: consonant table and vowel table (SPEC 3.1).
int consNote (const char* name)
{
    // 24=none 25=g 26=k 27=z 28=s 29=t 30=d 31=n 32=b 33=h 34=p 35=m
    // 36=y 37=r 38=w 39=palatal 40=moraic n 41=small tsu 42=breath
    const juce::String n (name);
    if (n == "none") return 24; if (n == "g") return 25;
    if (n == "k") return 26;    if (n == "z") return 27;
    if (n == "s") return 28;    if (n == "t") return 29;
    if (n == "d") return 30;    if (n == "n") return 31;
    if (n == "b") return 32;    if (n == "h") return 33;
    if (n == "p") return 34;    if (n == "m") return 35;
    if (n == "y") return 36;    if (n == "r") return 37;
    if (n == "w") return 38;    if (n == "palatal") return 39;
    if (n == "moraic") return 40; if (n == "tsu") return 41;
    if (n == "breath") return 42;
    return 24;
}
int vowelNote (int v) { static const int t[5] = { 12, 14, 16, 17, 19 }; return t[v]; }

// Select cons+vowel at t=0, pitch note at t=0.01, off at t=off.
std::vector<float> renderSyllable (P& p, const char* cons, int vowel,
                                   int pitch = 60, double seconds = 0.7,
                                   double offAt = 0.55)
{
    return render (p, seconds, {
        noteOn (0.0, consNote (cons)), noteOn (0.0, vowelNote (vowel)),
        noteOn (0.01, pitch), noteOff (offAt, pitch)
    });
}

bool writeWav (const juce::File& file, const std::vector<float>& x)
{
    juce::WavAudioFormat format;
    auto stream = std::unique_ptr<juce::FileOutputStream> (file.createOutputStream());
    if (stream == nullptr) return false;
    auto writer = std::unique_ptr<juce::AudioFormatWriter> (
        format.createWriterFor (stream.get(), SR, 1, 16, {}, 0));
    if (writer == nullptr) return false;
    stream.release();
    juce::AudioBuffer<float> buf (1, (int) x.size());
    for (int i = 0; i < (int) x.size(); ++i)
        buf.setSample (0, i, x[(size_t) i]);
    return writer->writeFromAudioSampleBuffer (buf, 0, (int) x.size());
}
} // namespace

int main (int argc, char* argv[])
{
    juce::ScopedJuceInitialiser_GUI init;

    // --- Basics: presets, instrument shape ---
    {
        P p;
        check (P::factoryPresetNames().size() == 12, "factory presets == 12");
        check (p.acceptsMidi(), "accepts MIDI (instrument)");
        check (p.getValueTreeState().getParameter ("bypass") == nullptr,
               "no bypass parameter (instrument rule)");
        check (p.getValueTreeState().getParameter ("mix") == nullptr
               && p.getValueTreeState().getParameter ("output") == nullptr,
               "no Mix/Output parameters");
        check (p.getLatencySamples() == 0, "latency 0");
    }

    // --- Silence: selector notes alone make no sound; beep stage
    // does not leak carrier in silence ---
    {
        auto p = makeCleanProc();
        setParam (*p, P::beepAmountParameterID, 100.0f);
        auto x = render (*p, 0.5, { noteOn (0.0, consNote ("k")),
                                    noteOn (0.0, vowelNote (0)),
                                    noteOn (0.1, consNote ("s")) });
        std::printf ("silence peak (beep 100%%): %.6f\n", peak (x));
        check (peak (x) < 1.0e-4, "selectors silent + no PWM carrier leak");
    }

    // --- Vowel formant peaks (clean, pitch 48 = 130.8 Hz) ---
    {
        const double targets[5][2] = {
            { 730, 1090 }, { 270, 2290 }, { 320, 1250 },
            { 530, 1840 }, { 570, 840 }
        };
        const char* names[5] = { "a", "i", "u", "e", "o" };
        for (int v = 0; v < 5; ++v)
        {
            auto p = makeCleanProc();
            auto x = renderSyllable (*p, "none", v, 48, 0.8, 0.7);
            const double f1 = spectralPeak (x, 0.35, 0.65,
                                            targets[v][0] * 0.7, targets[v][0] * 1.4);
            const double f2 = spectralPeak (x, 0.35, 0.65,
                                            targets[v][1] * 0.75, targets[v][1] * 1.3);
            std::printf ("vowel %s: F1 target %.0f peak %.0f, F2 target %.0f peak %.0f, rms %.4f\n",
                         names[v], targets[v][0], f1, targets[v][1], f2,
                         rms (x, 0.35, 0.65));
            char msg[64];
            std::snprintf (msg, sizeof (msg), "vowel %s formant peaks in band", names[v]);
            check (std::abs (f1 - targets[v][0]) < targets[v][0] * 0.35
                   && std::abs (f2 - targets[v][1]) < targets[v][1] * 0.25, msg);
            check (rms (x, 0.35, 0.65) > 0.03, "vowel audible");
        }
    }

    // --- Consonant segment timing ---
    {
        auto p = makeCleanProc();
        auto ka = renderSyllable (*p, "k", 0);
        std::printf ("ka closure rms %.5f, vowel rms %.4f\n",
                     rms (ka, 0.015, 0.05), rms (ka, 0.25, 0.45));
        check (rms (ka, 0.015, 0.05) < 0.15 * rms (ka, 0.25, 0.45),
               "k closure is (near) silent before the vowel");
        check (rms (ka, 0.25, 0.45) > 0.03, "ka vowel sounds after closure");

        auto p2 = makeCleanProc();
        auto sa = renderSyllable (*p2, "s", 0);
        std::printf ("sa frication rms %.4f hi-ratio %.2f, vowel hi-ratio %.2f\n",
                     rms (sa, 0.03, 0.10), highBandRatio (sa, 0.03, 0.10),
                     highBandRatio (sa, 0.30, 0.45));
        check (rms (sa, 0.03, 0.10) > 0.01
               && highBandRatio (sa, 0.03, 0.10) > 2.0 * highBandRatio (sa, 0.30, 0.45),
               "s frication is noisy/high before the vowel");

        // Closure stays silent even at Beep 100% (gate).
        auto p3 = makeCleanProc();
        setParam (*p3, P::beepAmountParameterID, 100.0f);
        auto kaBeep = renderSyllable (*p3, "k", 0);
        std::printf ("ka beep closure rms %.5f, vowel rms %.4f\n",
                     rms (kaBeep, 0.015, 0.05), rms (kaBeep, 0.25, 0.45));
        check (rms (kaBeep, 0.015, 0.05) < 0.2 * rms (kaBeep, 0.25, 0.45),
               "k closure silent at Beep 100% (gate works)");
    }

    // --- Selector latching: second note re-articulates without
    // re-selecting ---
    {
        auto p = makeCleanProc();
        auto x = render (*p, 1.2, {
            noteOn (0.0, consNote ("k")), noteOn (0.0, vowelNote (0)),
            noteOn (0.01, 60), noteOff (0.45, 60),
            noteOn (0.55, 62), noteOff (1.05, 62) // no re-selection
        });
        std::printf ("latch: 2nd closure rms %.5f vs vowel %.4f\n",
                     rms (x, 0.56, 0.59), rms (x, 0.8, 1.0));
        check (rms (x, 0.56, 0.59) < 0.2 * rms (x, 0.8, 1.0),
               "selection latches across notes (k re-articulates)");
        check (p->getSyllableRomaji() == "ka", "romaji display state = ka");
    }

    // --- Legato: consonant none + overlap glides, no re-attack ---
    {
        auto p = makeCleanProc();
        auto x = render (*p, 1.1, {
            noteOn (0.0, consNote ("none")), noteOn (0.0, vowelNote (0)),
            noteOn (0.01, 60),
            noteOn (0.45, 67),           // overlap: legato up
            noteOff (0.45, 60), noteOff (0.95, 67)
        });
        const double dip = rms (x, 0.45, 0.52);
        const double before = rms (x, 0.30, 0.43);
        const double f0After = estimateF0 (x, 0.65, 0.9);
        std::printf ("legato dip rms %.4f vs before %.4f, f0 after %.1f (G4=392)\n",
                     dip, before, f0After);
        check (dip > 0.55 * before, "legato has no silence dip / re-attack");
        check (std::abs (f0After - 392.0) < 25.0, "legato pitch reaches new note");
    }

    // --- Vowel morph while sounding; consonant queued ---
    {
        auto p = makeCleanProc();
        auto x = render (*p, 1.1, {
            noteOn (0.0, consNote ("k")), noteOn (0.0, vowelNote (0)),
            noteOn (0.01, 48),
            noteOn (0.45, vowelNote (1)),  // a -> i morph
            noteOff (0.95, 48)
        });
        const double f2Before = spectralPeak (x, 0.25, 0.42, 800, 1500);
        const double f2After = spectralPeak (x, 0.65, 0.9, 1700, 2900);
        std::printf ("morph F2 before %.0f (a~1090), after %.0f (i~2290)\n",
                     f2Before, f2After);
        check (f2After > 1700.0, "vowel selector morphs sounding vowel a->i");

        auto p2 = makeCleanProc();
        auto y = render (*p2, 1.3, {
            noteOn (0.0, consNote ("k")), noteOn (0.0, vowelNote (0)),
            noteOn (0.01, 60),
            noteOn (0.30, consNote ("s")),  // queued, must not interrupt
            noteOff (0.55, 60),
            noteOn (0.65, 60), noteOff (1.15, 60)
        });
        std::printf ("queue: during-ka hi-ratio %.2f, next-note frication rms %.4f\n",
                     highBandRatio (y, 0.32, 0.42), rms (y, 0.68, 0.75));
        check (highBandRatio (y, 0.32, 0.42) < 1.0,
               "consonant selector does not interrupt current syllable");
        check (rms (y, 0.68, 0.75) > 0.01
               && highBandRatio (y, 0.68, 0.75) > 1.0,
               "queued consonant applies to next note (sa frication)");
    }

    // --- Allophones: shi vs sa, tsu, fu vs ha ---
    {
        auto fricHi = [] (const char* cons, int vowel)
        {
            auto p = makeCleanProc();
            auto x = renderSyllable (*p, cons, vowel);
            return highBandRatio (x, 0.03, 0.10);
        };
        const double saHi = fricHi ("s", 0);
        const double shiHi = fricHi ("s", 1);
        std::printf ("allophone hi-ratio sa %.2f shi %.2f\n", saHi, shiHi);
        check (shiHi < saHi, "s+i becomes shi (darker frication than sa)");

        auto p = makeCleanProc();
        auto tsu = renderSyllable (*p, "t", 2);
        std::printf ("tsu closure rms %.5f frication rms %.4f vowel %.4f\n",
                     rms (tsu, 0.015, 0.06), rms (tsu, 0.10, 0.13),
                     rms (tsu, 0.30, 0.45));
        check (rms (tsu, 0.015, 0.06) < 0.2 * rms (tsu, 0.30, 0.45)
               && rms (tsu, 0.10, 0.13) > 0.008,
               "t+u becomes tsu (closure then frication)");
        check (keisoplug::syllableRomaji (keisoplug::Cons::T, false,
                                          keisoplug::Special::None, 2) == "tsu"
               && keisoplug::syllableRomaji (keisoplug::Cons::H, false,
                                             keisoplug::Special::None, 2) == "fu"
               && keisoplug::syllableRomaji (keisoplug::Cons::Z, false,
                                             keisoplug::Special::None, 1) == "ji",
               "romaji allophones tsu/fu/ji");
    }

    // --- Palatal modifier: consumed by next note ---
    {
        auto p = makeCleanProc();
        auto x = render (*p, 1.2, {
            noteOn (0.0, consNote ("palatal")), noteOn (0.0, consNote ("k")),
            noteOn (0.0, vowelNote (0)),
            noteOn (0.01, 60), noteOff (0.45, 60),
            noteOn (0.55, 60), noteOff (1.05, 60)
        });
        check (rms (x, 0.25, 0.42) > 0.03 && rms (x, 0.8, 1.0) > 0.03,
               "kya then ka both sound");
        check (! p->getPalatalPending(), "palatal modifier consumed by note");
        check (keisoplug::syllableRomaji (keisoplug::Cons::K, true,
                                          keisoplug::Special::None, 0) == "kya",
               "romaji kya");
    }

    // --- Specials: moraic n, small tsu, breath ---
    {
        auto p = makeCleanProc();
        auto n = render (*p, 0.7, {
            noteOn (0.0, consNote ("moraic")), noteOn (0.01, 60),
            noteOff (0.55, 60)
        });
        std::printf ("moraic n rms %.4f peakFreq %.0f\n",
                     rms (n, 0.2, 0.45), spectralPeak (n, 0.2, 0.45, 100, 600));
        check (rms (n, 0.2, 0.45) > 0.01
               && spectralPeak (n, 0.2, 0.45, 100, 600) < 450.0,
               "moraic n sustains a low nasal hum");

        auto p2 = makeCleanProc();
        auto q = render (*p2, 0.7, {
            noteOn (0.0, consNote ("k")), noteOn (0.0, vowelNote (0)),
            noteOn (0.01, 60), noteOff (0.25, 60),
            noteOn (0.30, consNote ("tsu")),
            noteOn (0.32, 60), noteOff (0.60, 60)
        });
        std::printf ("small tsu rms %.5f vs ka vowel %.4f\n",
                     rms (q, 0.38, 0.55), rms (q, 0.15, 0.23));
        check (rms (q, 0.38, 0.55) < 0.1 * rms (q, 0.15, 0.23),
               "small tsu note is silence (rest)");

        auto p3 = makeCleanProc();
        auto br = render (*p3, 0.7, {
            noteOn (0.0, consNote ("breath")), noteOn (0.0, vowelNote (0)),
            noteOn (0.01, 60), noteOff (0.55, 60)
        });
        std::printf ("breath rms %.4f hi-ratio %.2f\n",
                     rms (br, 0.2, 0.45), highBandRatio (br, 0.2, 0.45));
        check (rms (br, 0.2, 0.45) > 0.005, "breath sustains whispered noise");
    }

    // --- Beep stage: 0% vs 100% ---
    {
        auto renderBeep = [] (float amount)
        {
            auto p = makeCleanProc();
            setParam (*p, P::beepAmountParameterID, amount);
            return renderSyllable (*p, "k", 0, 60, 0.8, 0.7);
        };
        auto clean = renderBeep (0.0f);
        auto beep = renderBeep (100.0f);
        std::printf ("beep0 rms %.4f hi %.2f | beep100 rms %.4f hi %.2f peak %.3f\n",
                     rms (clean, 0.3, 0.6), highBandRatio (clean, 0.3, 0.6),
                     rms (beep, 0.3, 0.6), highBandRatio (beep, 0.3, 0.6),
                     peak (beep));
        check (allFinite (beep) && peak (beep) <= 1.0, "beep 100% bounded/finite");
        check (rms (beep, 0.3, 0.6) > 0.7 * rms (clean, 0.3, 0.6)
               && rms (beep, 0.3, 0.6) < 1.4 * rms (clean, 0.3, 0.6),
               "beep 100% loudness comparable to clean (RMS-matched)");
        check (std::abs (rms (beep, 0.3, 0.6) - rms (clean, 0.3, 0.6)) > 0.001
               || highBandRatio (beep, 0.3, 0.6) != highBandRatio (clean, 0.3, 0.6),
               "beep 100% audibly differs from clean");
    }

    // --- Pitch bend / CC11 / CC74 / CC1 ---
    {
        auto p = makeCleanProc();
        auto x = render (*p, 0.9, {
            noteOn (0.0, consNote ("none")), noteOn (0.0, vowelNote (0)),
            noteOn (0.01, 60),
            { 0.05, juce::MidiMessage::pitchWheel (1, 16383) }, // +2 semis
            noteOff (0.8, 60)
        });
        const double f0 = estimateF0 (x, 0.4, 0.75);
        std::printf ("pitch bend +2 f0 %.1f (D4=293.7)\n", f0);
        check (std::abs (f0 - 293.7) < 18.0, "pitch bend +-2 semitones");

        auto p2 = makeCleanProc();
        auto loud = renderSyllable (*p2, "none", 0, 60, 0.7, 0.6);
        auto p3 = makeCleanProc();
        auto quiet = render (*p3, 0.7, {
            noteOn (0.0, consNote ("none")), noteOn (0.0, vowelNote (0)),
            { 0.0, juce::MidiMessage::controllerEvent (1, 11, 32) },
            noteOn (0.01, 60), noteOff (0.6, 60)
        });
        std::printf ("CC11 rms loud %.4f quiet %.4f\n",
                     rms (loud, 0.3, 0.55), rms (quiet, 0.3, 0.55));
        check (rms (quiet, 0.3, 0.55) < 0.5 * rms (loud, 0.3, 0.55),
               "CC11 expression lowers level");

        auto p4 = makeCleanProc();
        render (*p4, 0.1, { { 0.0, juce::MidiMessage::controllerEvent (1, 74, 127) } });
        std::printf ("CC74 formant param %.1f\n", getParam (*p4, P::formantParameterID));
        check (std::abs (getParam (*p4, P::formantParameterID) - 50.0f) < 1.0f,
               "CC74 writes Formant parameter (+50%)");

        auto p5 = makeCleanProc();
        auto vib = render (*p5, 1.2, {
            noteOn (0.0, consNote ("none")), noteOn (0.0, vowelNote (0)),
            { 0.0, juce::MidiMessage::controllerEvent (1, 1, 127) },
            noteOn (0.01, 60), noteOff (1.1, 60)
        });
        check (allFinite (vib) && rms (vib, 0.5, 1.0) > 0.03,
               "CC1 vibrato sounds and stays finite");
    }

    // --- Master exclusion: factory / snapshot / A/B / user preset ---
    {
        P p;
        p.prepareToPlay (SR, 512);
        setParam (p, P::masterParameterID, -6.0f);
        setParam (p, P::glideParameterID, 123.0f);
        // Factory preset 1 (PC Beeper) via parameter + processBlock.
        setParam (p, P::presetParameterID, 1.0f);
        render (p, 0.05, {});
        std::printf ("after factory preset: master %.1f beep %.0f glide %.0f\n",
                     getParam (p, P::masterParameterID),
                     getParam (p, P::beepAmountParameterID),
                     getParam (p, P::glideParameterID));
        check (std::abs (getParam (p, P::masterParameterID) + 6.0f) < 0.01f,
               "factory preset does not touch Master");
        check (std::abs (getParam (p, P::beepAmountParameterID) - 100.0f) < 0.01f,
               "factory preset values applied (PC Beeper beep=100)");
        check (std::abs (getParam (p, P::glideParameterID) - 123.0f) < 0.01f,
               "preset leaves unlisted parameters alone (glide)");

        auto snap = p.captureParameterSnapshot();
        check (snap.values.find (P::masterParameterID) == snap.values.end(),
               "snapshot capture excludes Master");
        snap.values[P::masterParameterID] = 12.0f; // old-format entry
        snap.values[P::beepAmountParameterID] = 33.0f;
        p.applyParameterSnapshot (snap);
        check (std::abs (getParam (p, P::masterParameterID) + 6.0f) < 0.01f
               && std::abs (getParam (p, P::beepAmountParameterID) - 33.0f) < 0.01f,
               "snapshot apply ignores a master entry");

        // A/B switch keeps Master.
        setParam (p, P::beepAmountParameterID, 20.0f);
        p.copyABSlotAToB();
        setParam (p, P::beepAmountParameterID, 80.0f);
        setParam (p, P::masterParameterID, -3.0f);
        p.setActiveABSlot (1);
        check (std::abs (getParam (p, P::beepAmountParameterID) - 20.0f) < 0.01f
               && std::abs (getParam (p, P::masterParameterID) + 3.0f) < 0.01f,
               "A/B switch restores values, Master untouched");
        p.setActiveABSlot (0);
        check (std::abs (getParam (p, P::beepAmountParameterID) - 80.0f) < 0.01f,
               "A/B switch back restores edits");

        // User preset round-trip keeps Master.
        const juce::String name = "ReviBeepTalk Self Test";
        keisoplug::deleteUserPreset (name);
        setParam (p, P::beepAmountParameterID, 42.0f);
        check (p.saveUserPreset (name), "user preset save");
        setParam (p, P::beepAmountParameterID, 5.0f);
        setParam (p, P::masterParameterID, -9.0f);
        check (p.loadUserPreset (name)
               && std::abs (getParam (p, P::beepAmountParameterID) - 42.0f) < 0.01f
               && std::abs (getParam (p, P::masterParameterID) + 9.0f) < 0.01f,
               "user preset load restores values, Master untouched");
        check (p.deleteUserPreset (name), "user preset delete");
    }

    // --- Editor sequences: menu open/reopen/dismiss/re-select ---
    {
        P p;
        p.prepareToPlay (SR, 512);
        std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
        auto* editor = static_cast<ReviBeepTalkAudioProcessorEditor*> (ed.get());
        check (editor != nullptr, "editor created");
        int presenterCalls = 0;
        std::function<void (int)> menuCallback;
        editor->setPresetMenuPresenter (
            [&] (juce::PopupMenu, std::function<void (int)> cb)
            {
                ++presenterCalls;
                menuCallback = cb;
            });
        // Select preset 2 (Toy Speech, menu id 3) through the menu.
        editor->openPresetMenu();
        menuCallback (3);
        render (p, 0.05, {});
        check (std::abs (getParam (p, P::beepAmountParameterID) - 85.0f) < 0.01f,
               "editor menu selects factory preset");
        // Tweak, then re-select the SAME preset: must re-apply.
        setParam (p, P::beepAmountParameterID, 10.0f);
        editor->openPresetMenu();
        menuCallback (3);
        render (p, 0.05, {});
        check (std::abs (getParam (p, P::beepAmountParameterID) - 85.0f) < 0.01f,
               "re-selecting current preset re-applies it");
        // Dismiss changes nothing.
        setParam (p, P::beepAmountParameterID, 10.0f);
        editor->openPresetMenu();
        menuCallback (0);
        render (p, 0.05, {});
        check (std::abs (getParam (p, P::beepAmountParameterID) - 10.0f) < 0.01f,
               "dismissing preset menu changes nothing");
        // Menu opens repeatedly (no latched state).
        editor->openPresetMenu();
        menuCallback (0);
        editor->openPresetMenu();
        menuCallback (0);
        std::printf ("preset menu presenter calls %d, open count %d, display \"%s\"\n",
                     presenterCalls, editor->getPresetMenuOpenCount(),
                     editor->getDisplayedPresetText().toRawUTF8());
        check (presenterCalls == 5 && editor->getPresetMenuOpenCount() == 5,
               "preset menu opens every time");
        check (editor->getDisplayedPresetText() == "Toy Speech",
               "editor display follows selected preset");
    }

    // --- Program change: factory + user + out of range ---
    {
        P p;
        p.prepareToPlay (SR, 512);
        render (p, 0.05, { { 0.0, juce::MidiMessage::programChange (1, 3) } });
        p.applyPendingProgramChange(); // message-thread step
        render (p, 0.05, {});
        check (std::abs (getParam (p, P::beepAmountParameterID) - 0.0f) < 0.01f,
               "PC 3 selects Clean Formant (beep=0)");

        const juce::String name = "ReviBeepTalk PC Test";
        keisoplug::deleteUserPreset (name);
        setParam (p, P::beepAmountParameterID, 66.0f);
        check (p.saveUserPreset (name), "PC test user preset saved");
        const int userIndex = p.getUserPresetNames().indexOf (name);
        setParam (p, P::beepAmountParameterID, 5.0f);
        render (p, 0.05, { { 0.0, juce::MidiMessage::programChange (
                                 1, 12 + userIndex) } });
        p.applyPendingProgramChange();
        render (p, 0.05, {});
        std::printf ("PC user preset beep %.0f display \"%s\"\n",
                     getParam (p, P::beepAmountParameterID),
                     p.getCurrentUserPresetName().toRawUTF8());
        check (std::abs (getParam (p, P::beepAmountParameterID) - 66.0f) < 0.01f,
               "PC 12+ selects user preset in menu order");
        // Out of range: ignored.
        render (p, 0.05, { { 0.0, juce::MidiMessage::programChange (1, 120) } });
        p.applyPendingProgramChange();
        render (p, 0.05, {});
        check (std::abs (getParam (p, P::beepAmountParameterID) - 66.0f) < 0.01f,
               "out-of-range PC ignored");
        p.deleteUserPreset (name);
    }

    // --- State round-trip (Master preserved in DAW state) ---
    {
        P p;
        p.prepareToPlay (SR, 512);
        setParam (p, P::masterParameterID, -4.5f);
        setParam (p, P::beepAmountParameterID, 55.0f);
        juce::MemoryBlock state;
        p.getStateInformation (state);
        P p2;
        p2.prepareToPlay (SR, 512);
        p2.setStateInformation (state.getData(), (int) state.getSize());
        check (std::abs (getParam (p2, P::masterParameterID) + 4.5f) < 0.01f
               && std::abs (getParam (p2, P::beepAmountParameterID) - 55.0f) < 0.01f,
               "state round-trip restores Master and parameters");
    }

    // --- Extremes: finite and bounded ---
    {
        const float combos[][2] = { { -50, 0 }, { 50, 100 } };
        for (auto& combo : combos)
        {
            auto p = makeCleanProc();
            setParam (*p, P::formantParameterID, combo[0]);
            setParam (*p, P::breathParameterID, combo[1]);
            setParam (*p, P::consonantLevelParameterID, 12.0f);
            setParam (*p, P::consonantTimeParameterID, 200.0f);
            setParam (*p, P::vibratoDepthParameterID, 100.0f);
            setParam (*p, P::beepAmountParameterID, 100.0f);
            setParam (*p, P::pwmRateParameterID, 4000.0f);
            setParam (*p, P::speakerParameterID, 100.0f);
            auto x = render (*p, 1.0, {
                noteOn (0.0, consNote ("s")), noteOn (0.0, vowelNote (1)),
                noteOn (0.01, 84), noteOff (0.5, 84),
                noteOn (0.55, consNote ("k")), noteOn (0.56, 48),
                noteOff (0.95, 48)
            });
            std::printf ("extremes formant %.0f breath %.0f peak %.3f\n",
                         combo[0], combo[1], peak (x));
            check (allFinite (x) && peak (x) <= 1.0,
                   "parameter extremes finite and bounded");
        }
        // Sample-rate extremes.
        for (double sr : { 22050.0, 192000.0 })
        {
            P p;
            p.prepareToPlay (sr, 512);
            juce::AudioBuffer<float> buf (2, 512);
            juce::MidiBuffer midi;
            midi.addEvent (juce::MidiMessage::noteOn (1, 26, 0.9f), 0);
            midi.addEvent (juce::MidiMessage::noteOn (1, 60, 0.9f), 10);
            bool finite = true;
            for (int b = 0; b < 100; ++b)
            {
                buf.clear();
                p.processBlock (buf, midi);
                midi.clear();
                for (int i = 0; i < 512; ++i)
                    if (! std::isfinite (buf.getSample (0, i))) finite = false;
            }
            char msg[64];
            std::snprintf (msg, sizeof (msg), "finite at %.0f Hz sample rate", sr);
            check (finite, msg);
        }
    }

    // --- CPU measurement: 10 s of singing at 48 kHz, beep 100% ---
    {
        P p;
        p.prepareToPlay (SR, 512);
        setParam (p, P::beepAmountParameterID, 100.0f);
        std::vector<Event> events;
        const char* consSeq[5] = { "k", "s", "t", "n", "m" };
        for (int i = 0; i < 25; ++i)
        {
            const double t = i * 0.4;
            events.push_back (noteOn (t, consNote (consSeq[i % 5])));
            events.push_back (noteOn (t, vowelNote (i % 5)));
            events.push_back (noteOn (t + 0.01, 60 + (i % 12)));
            events.push_back (noteOff (t + 0.38, 60 + (i % 12)));
        }
        const auto start = std::chrono::steady_clock::now();
        auto x = render (p, 10.0, events);
        const double elapsed = std::chrono::duration<double> (
            std::chrono::steady_clock::now() - start).count();
        std::printf ("CPU: 10.0 s audio in %.3f s = %.2f%% of one core (48 kHz, beep 100%%)\n",
                     elapsed, elapsed / 10.0 * 100.0);
        check (allFinite (x) && elapsed / 10.0 < 0.20,
               "CPU under 20% of one core");
    }

    // --- Optional WAV renders for listening (SPEC section 9) ---
    for (int i = 1; i + 1 < argc; ++i)
    {
        if (juce::String (argv[i]) == "--render-samples")
        {
            const juce::File dir = juce::File::getCurrentWorkingDirectory()
                                       .getChildFile (argv[i + 1]);
            dir.createDirectory();
            auto renderNamed = [&] (const char* file, std::vector<Event> ev,
                                    double seconds)
            {
                P p;
                p.prepareToPlay (SR, 512); // factory defaults (Beep Talk)
                auto x = render (p, seconds, ev);
                const bool ok = writeWav (dir.getChildFile (file), x);
                std::printf ("render %s: %s (%.2f s, peak %.3f)\n",
                             file, ok ? "ok" : "FAILED", seconds, peak (x));
                check (ok, "sample WAV written");
            };
            renderNamed ("ka.wav", {
                noteOn (0.0, consNote ("k")), noteOn (0.0, vowelNote (0)),
                noteOn (0.02, 60), noteOff (0.6, 60) }, 0.8);
            renderNamed ("shi.wav", {
                noteOn (0.0, consNote ("s")), noteOn (0.0, vowelNote (1)),
                noteOn (0.02, 60), noteOff (0.6, 60) }, 0.8);
            renderNamed ("tsu.wav", {
                noteOn (0.0, consNote ("t")), noteOn (0.0, vowelNote (2)),
                noteOn (0.02, 60), noteOff (0.6, 60) }, 0.8);
            renderNamed ("n.wav", {
                noteOn (0.0, consNote ("moraic")),
                noteOn (0.02, 60), noteOff (0.6, 60) }, 0.8);
            // Legato phrase: ka -> (none) e -> ru, overlapping.
            renderNamed ("legato-phrase.wav", {
                noteOn (0.0, consNote ("k")), noteOn (0.0, vowelNote (0)),
                noteOn (0.02, 60),
                noteOn (0.45, consNote ("none")), noteOn (0.45, vowelNote (3)),
                noteOn (0.47, 62), noteOff (0.47, 60),
                noteOn (0.9, consNote ("r")), noteOn (0.9, vowelNote (2)),
                noteOff (0.92, 62), noteOn (0.94, 64), noteOff (1.5, 64)
            }, 1.7);
        }
    }

    std::printf ("%d checks, %d failures\n", checks, failures);
    std::printf (failures == 0 ? "ALL CHECKS PASSED\n" : "SOME CHECKS FAILED\n");
    return failures == 0 ? 0 : 1;
}

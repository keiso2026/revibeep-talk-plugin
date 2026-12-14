#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <cmath>

// ReviBeep Talk processor (SPEC.md). Common template machinery
// (user presets, A/B, preset re-selection) with instrument
// adaptations: no bypass/Mix/Output, Master excluded from
// snapshots, MIDI selector mapping (SPEC 3.1), program change and
// CC1/CC11/CC74 (ReviChip 77 pattern).

ReviBeepTalkAudioProcessor::ReviBeepTalkAudioProcessor()
    : AudioProcessor (BusesProperties()
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "Parameters", createParameterLayout())
{
    presetParameter = apvts.getRawParameterValue (presetParameterID);
}
ReviBeepTalkAudioProcessor::~ReviBeepTalkAudioProcessor() = default;

const juce::StringArray& ReviBeepTalkAudioProcessor::factoryPresetNames()
{
    // Display names carry the 1-based number matching program
    // change + 1 (PC 0 = "001: Clean Formant", v1.1.0). Clean
    // Formant is first and is the power-on default.
    static const juce::StringArray names {
        "001: Clean Formant", "002: Beep Talk", "003: PC Beeper",
        "004: Toy Speech", "005: Chip Singer", "006: Child Beep",
        "007: Deep Narrator", "008: Robot Announcer",
        "009: Whisper Beep", "010: Telephone Voice",
        "011: Bright Voice", "012: Broken Speaker"
    };
    return names;
}

juce::AudioProcessorValueTreeState::ParameterLayout
ReviBeepTalkAudioProcessor::createParameterLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    auto pct = juce::AudioParameterFloatAttributes().withLabel ("%")
        .withStringFromValueFunction ([] (float v, int) { return juce::String ((int) std::lround (v)) + " %"; });
    auto signedPct = juce::AudioParameterFloatAttributes().withLabel ("%")
        .withStringFromValueFunction ([] (float v, int)
        {
            return (v > 0 ? "+" : "") + juce::String ((int) std::lround (v)) + " %";
        });
    auto db = juce::AudioParameterFloatAttributes().withLabel ("dB")
        .withStringFromValueFunction ([] (float v, int) { return juce::String (v, 1) + " dB"; });

    // Parameter defaults are the 001 Clean Formant values (v1.1.0),
    // so a fresh instance, double-click reset and the displayed
    // preset all agree. State restore overwrites every parameter
    // from the saved tree, so existing projects are unaffected.
    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { formantParameterID, 1 }, "Formant",
        juce::NormalisableRange<float> (-50.0f, 50.0f, 0.5f), 0.0f, signedPct));
    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { breathParameterID, 1 }, "Breath",
        juce::NormalisableRange<float> (0.0f, 100.0f, 0.5f), 20.0f, pct));
    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { consonantLevelParameterID, 1 }, "Consonant Level",
        juce::NormalisableRange<float> (-24.0f, 12.0f, 0.1f), 0.0f, db));
    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { consonantTimeParameterID, 1 }, "Consonant Time",
        juce::NormalisableRange<float> (50.0f, 200.0f, 1.0f), 100.0f, pct));
    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { vibratoRateParameterID, 1 }, "Vibrato Rate",
        juce::NormalisableRange<float> (3.0f, 8.0f, 0.05f), 5.5f,
        juce::AudioParameterFloatAttributes().withLabel ("Hz")
            .withStringFromValueFunction ([] (float v, int) { return juce::String (v, 2) + " Hz"; })));
    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { vibratoDepthParameterID, 1 }, "Vibrato Depth",
        juce::NormalisableRange<float> (0.0f, 100.0f, 0.5f), 25.0f,
        juce::AudioParameterFloatAttributes().withLabel ("cents")
            .withStringFromValueFunction ([] (float v, int) { return juce::String ((int) std::lround (v)) + " cents"; })));
    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { glideParameterID, 1 }, "Glide",
        juce::NormalisableRange<float> (0.0f, 300.0f, 1.0f), 60.0f,
        juce::AudioParameterFloatAttributes().withLabel ("ms")
            .withStringFromValueFunction ([] (float v, int) { return juce::String ((int) std::lround (v)) + " ms"; })));
    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { beepAmountParameterID, 1 }, "Beep Amount",
        juce::NormalisableRange<float> (0.0f, 100.0f, 0.5f), 0.0f, pct));
    // PWM rate: skew so the low end (where the character changes
    // fastest) gets most of the knob travel.
    auto pwmRange = juce::NormalisableRange<float> (4000.0f, 32000.0f, 10.0f);
    pwmRange.setSkewForCentre (12000.0f);
    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { pwmRateParameterID, 1 }, "PWM Rate",
        pwmRange, 16000.0f,
        juce::AudioParameterFloatAttributes().withLabel ("kHz")
            .withStringFromValueFunction ([] (float v, int) { return juce::String (v / 1000.0f, 1) + " kHz"; })));
    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { speakerParameterID, 1 }, "Speaker",
        juce::NormalisableRange<float> (0.0f, 100.0f, 0.5f), 0.0f, pct));
    // Master: dB slider, excluded from presets/A/B (see header).
    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { masterParameterID, 1 }, "Master",
        juce::NormalisableRange<float> (-24.0f, 12.0f, 0.1f), 0.0f, db));
    layout.add (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { presetParameterID, 1 }, "Preset",
        factoryPresetNames(), 0));
    return layout;
}

void ReviBeepTalkAudioProcessor::setParameterValue (const char* id, float v)
{
    if (auto* p = apvts.getParameter (id))
        p->setValueNotifyingHost (p->convertTo0to1 (v));
}

namespace
{
// Parameters captured in A/B snapshots and user presets. Master is
// deliberately NOT in this list: preset changes must not reset the
// output level, and A/B must not mix in a volume difference. A
// snapshot file containing a "master" entry has it ignored, because
// apply only reads the IDs below. Master is still saved/restored
// as part of the DAW project state (the whole APVTS tree).
const char* const snapIDs[] = {
    ReviBeepTalkAudioProcessor::formantParameterID,
    ReviBeepTalkAudioProcessor::breathParameterID,
    ReviBeepTalkAudioProcessor::consonantLevelParameterID,
    ReviBeepTalkAudioProcessor::consonantTimeParameterID,
    ReviBeepTalkAudioProcessor::vibratoRateParameterID,
    ReviBeepTalkAudioProcessor::vibratoDepthParameterID,
    ReviBeepTalkAudioProcessor::glideParameterID,
    ReviBeepTalkAudioProcessor::beepAmountParameterID,
    ReviBeepTalkAudioProcessor::pwmRateParameterID,
    ReviBeepTalkAudioProcessor::speakerParameterID
};
} // namespace

keisoplug::ParameterSnapshot ReviBeepTalkAudioProcessor::captureParameterSnapshot()
{
    keisoplug::ParameterSnapshot s;
    s.initialised = true;
    for (auto* id : snapIDs)
        if (auto* r = apvts.getRawParameterValue (id))
            s.values[id] = r->load();
    return s;
}

void ReviBeepTalkAudioProcessor::applyParameterSnapshot (const keisoplug::ParameterSnapshot& s)
{
    if (! s.initialised)
        return;
    for (auto* id : snapIDs)
    {
        auto it = s.values.find (id);
        if (it != s.values.end())
            setParameterValue (id, it->second);
    }
}

void ReviBeepTalkAudioProcessor::setActiveABSlot (int slot)
{
    slot = juce::jlimit (0, 1, slot);
    if (slot == activeABSlot)
        return;
    auto cur = captureParameterSnapshot();
    (activeABSlot == 0 ? abSlotA : abSlotB) = cur;
    activeABSlot = slot;
    auto& incoming = (slot == 0 ? abSlotA : abSlotB);
    if (! incoming.initialised)
        incoming = cur;
    else
        applyParameterSnapshot (incoming);
}

void ReviBeepTalkAudioProcessor::copyABSlotAToB()
{
    if (activeABSlot == 0 || ! abSlotA.initialised)
        abSlotA = captureParameterSnapshot();
    abSlotB = abSlotA;
}

bool ReviBeepTalkAudioProcessor::saveUserPreset (const juce::String& name)
{
    if (! keisoplug::saveUserPreset (name, captureParameterSnapshot()))
        return false;
    currentUserPresetName = keisoplug::sanitiseUserPresetName (name);
    presetDisplayVersion.fetch_add (1);
    return true;
}

bool ReviBeepTalkAudioProcessor::loadUserPreset (const juce::String& name)
{
    keisoplug::ParameterSnapshot s;
    if (! keisoplug::loadUserPreset (name, s))
        return false;
    applyParameterSnapshot (s);
    currentUserPresetName = keisoplug::sanitiseUserPresetName (name);
    presetDisplayVersion.fetch_add (1);
    return true;
}

bool ReviBeepTalkAudioProcessor::deleteUserPreset (const juce::String& name)
{
    const bool ok = keisoplug::deleteUserPreset (name);
    if (ok && currentUserPresetName == keisoplug::sanitiseUserPresetName (name))
        clearCurrentUserPresetName();
    return ok;
}

void ReviBeepTalkAudioProcessor::applyPresetIfChanged()
{
    const int p = (int) presetParameter->load();
    if (lastPreset < 0)
    {
        lastPreset = p;
        pendingPresetReapply.exchange (-1);
        return;
    }
    // Explicit re-apply of the current preset (editor menu
    // re-selection / program change): applies even though the
    // preset parameter value itself did not change. A request for
    // any other index is stale and dropped.
    const bool reapply = pendingPresetReapply.exchange (-1) == p;
    if (p == lastPreset && ! reapply)
        return;
    lastPreset = p;
    applyFactoryPreset (p);
}

void ReviBeepTalkAudioProcessor::applyFactoryPreset (int index)
{
    // SPEC section 5. Since v1.1.0 every factory preset sets ALL
    // ten voice parameters (the v1.0.0 "only listed parameters"
    // behaviour confused the user: e.g. Consonant Level never
    // changed). Values not listed in the original spec are the
    // former parameter defaults. Master and the selected syllable
    // are never touched.
    struct P
    {
        float formant, breath, consLevel, consTime, vibRate, vibDepth,
              glide, beep, pwmKHz, speaker;
    };
    //        form breath consL consT vibR  vibD glide beep pwm  spk
    static const P presets[12] = {
        {    0,   20,    0,  100, 5.5f,  25,   60,   0, 16,   0 }, // 001 Clean Formant (default)
        {    0,   15,    0,  100, 5.5f,  25,   60,  70, 16,  60 }, // 002 Beep Talk
        {    0,    5,    0,  100, 5.5f,  25,   60, 100, 12,  85 }, // 003 PC Beeper
        {  -10,   15,    0,  130, 5.5f,  25,   60,  85,  8,  75 }, // 004 Toy Speech
        {    0,   15,    0,  100, 6.0f,  45,   40,  55, 20,  60 }, // 005 Chip Singer
        {   35,   25,    0,  100, 5.5f,  25,   60,  60, 16,  60 }, // 006 Child Beep
        {  -30,    8,    0,  100, 5.5f,  10,   90,  70, 16,  60 }, // 007 Deep Narrator
        {  -15,   15,    0,   80, 5.5f,   0,    0,  80, 16,  60 }, // 008 Robot Announcer
        {    0,   85,    0,  100, 5.5f,  25,   60,  50, 16,  50 }, // 009 Whisper Beep
        {    5,   15,    0,  100, 5.5f,  25,   60,  25, 16, 100 }, // 010 Telephone Voice
        {   18,   30,    0,  100, 5.8f,  35,   60,  70, 16,  60 }, // 011 Bright Voice
        {    0,   15,    4,  100, 5.5f,  25,   60, 100,  5,  90 }, // 012 Broken Speaker
    };
    const auto& pr = presets[juce::jlimit (0, 11, index)];
    setParameterValue (formantParameterID, pr.formant);
    setParameterValue (breathParameterID, pr.breath);
    setParameterValue (consonantLevelParameterID, pr.consLevel);
    setParameterValue (consonantTimeParameterID, pr.consTime);
    setParameterValue (vibratoRateParameterID, pr.vibRate);
    setParameterValue (vibratoDepthParameterID, pr.vibDepth);
    setParameterValue (glideParameterID, pr.glide);
    setParameterValue (beepAmountParameterID, pr.beep);
    setParameterValue (pwmRateParameterID, pr.pwmKHz * 1000.0f);
    setParameterValue (speakerParameterID, pr.speaker);
}

// MIDI program change -> preset (SPEC 3.1, ReviChip 77 pattern).
// processBlock (audio thread) only records the number and triggers
// this; the change itself happens here on the message thread.
// PC 0..11 = factory presets, PC 12.. = user presets in menu
// (name-sorted) order. Out-of-range PCs are ignored.
void ReviBeepTalkAudioProcessor::applyPendingProgramChange()
{
    const int prog = pendingProgram.exchange (-1);
    const int numFactory = factoryPresetNames().size();
    if (prog < 0)
        return;
    if (prog < numFactory)
    {
        clearCurrentUserPresetName();
        setParameterValue (presetParameterID, (float) prog);
        requestPresetReapply (prog);
        presetDisplayVersion.fetch_add (1);
        return;
    }
    const auto userNames = getUserPresetNames();
    const int userIndex = prog - numFactory;
    if (userIndex < userNames.size())
        loadUserPreset (userNames[userIndex]);
}

keisoplug::VoiceParams ReviBeepTalkAudioProcessor::readVoiceParams()
{
    keisoplug::VoiceParams vp;
    auto get = [this] (const char* id) { return apvts.getRawParameterValue (id)->load(); };
    vp.formantPct = get (formantParameterID);
    vp.breathPct = get (breathParameterID);
    vp.consonantLevelDb = get (consonantLevelParameterID);
    vp.consonantTimePct = get (consonantTimeParameterID);
    vp.vibratoRateHz = get (vibratoRateParameterID);
    vp.vibratoDepthCents = get (vibratoDepthParameterID);
    vp.glideMs = get (glideParameterID);
    vp.beepAmountPct = get (beepAmountParameterID);
    vp.pwmRateHz = get (pwmRateParameterID);
    vp.speakerPct = get (speakerParameterID);
    vp.masterDb = get (masterParameterID);
    return vp;
}

void ReviBeepTalkAudioProcessor::handleMidiMessage (const juce::MidiMessage& msg)
{
    using keisoplug::Cons;
    using keisoplug::Special;
    if (msg.isNoteOn())
    {
        const int note = msg.getNoteNumber();
        if (note >= 48)
        {
            dsp.noteOn (note, msg.getFloatVelocity());
        }
        else if (note >= 36)
        {
            // Second consonant group (SPEC 3.1).
            switch (note - 36)
            {
                case 0: dsp.selectConsonant (Cons::Y); break;  // C
                case 1: dsp.selectConsonant (Cons::R); break;  // C#
                case 2: dsp.selectConsonant (Cons::W); break;  // D
                case 3: dsp.togglePalatal(); break;            // D#
                case 4: dsp.selectSpecial (Special::MoraicN); break;  // E
                case 5: dsp.selectSpecial (Special::SmallTsu); break; // F
                case 6: dsp.selectSpecial (Special::Breath); break;   // F#
                default: break; // G..B reserved
            }
        }
        else if (note >= 24)
        {
            // Main consonant group: white keys = gojuon rows,
            // black keys = voiced/related.
            static const Cons table[12] = {
                Cons::None, Cons::G, Cons::K, Cons::Z, Cons::S, Cons::T,
                Cons::D, Cons::N, Cons::B, Cons::H, Cons::P, Cons::M
            };
            dsp.selectConsonant (table[note - 24]);
        }
        else if (note >= 12)
        {
            // Vowel group: white keys C D E F G = a i u e o.
            switch (note - 12)
            {
                case 0: dsp.selectVowel (0); break;
                case 2: dsp.selectVowel (1); break;
                case 4: dsp.selectVowel (2); break;
                case 5: dsp.selectVowel (3); break;
                case 7: dsp.selectVowel (4); break;
                default: break; // reserved
            }
        }
        // Notes below 12: ignored.
    }
    else if (msg.isNoteOff())
    {
        const int note = msg.getNoteNumber();
        if (note >= 48)
            dsp.noteOff (note);
        // Selector note-offs do nothing (latched selection).
    }
    else if (msg.isPitchWheel())
    {
        const float semis = ((float) msg.getPitchWheelValue() - 8192.0f) / 8192.0f * 2.0f;
        dsp.setPitchBendSemitones (semis);
    }
    else if (msg.isProgramChange())
    {
        pendingProgram.store (msg.getProgramChangeNumber());
        triggerAsyncUpdate();
    }
    else if (msg.isController())
    {
        const int cc = msg.getControllerNumber();
        const int value = msg.getControllerValue();
        switch (cc)
        {
            case 1:  dsp.setModWheel ((float) value / 127.0f); break;
            case 11: dsp.setExpression ((float) value / 127.0f); break;
            case 74: // Formant shift: writes the parameter (GUI follows)
                setParameterValue (formantParameterID,
                                   -50.0f + (float) value / 127.0f * 100.0f);
                break;
            case 120: case 123: // all sound off / all notes off
                dsp.panic();
                break;
            default: break;
        }
    }
}

void ReviBeepTalkAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    currentSampleRate = sampleRate;
    dsp.prepare (sampleRate, samplesPerBlock);
    // Remember the preset that is current at prepare time, so a
    // preset change made before the first processBlock (e.g. from
    // the editor while the host is not yet rendering) still
    // applies. After a state restore, lastPreset is -1 and the
    // first block only records it, because the APVTS values were
    // restored along with the preset index.
    lastPreset = (int) presetParameter->load();
    setLatencySamples (dsp.getLatencySamples());
}

void ReviBeepTalkAudioProcessor::releaseResources() {}

bool ReviBeepTalkAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto& out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::mono()
        || out == juce::AudioChannelSet::stereo();
}

void ReviBeepTalkAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer,
                                               juce::MidiBuffer& midiMessages)
{
    juce::ScopedNoDenormals noDenormals;
    buffer.clear();
    applyPresetIfChanged();
    dsp.setParams (readVoiceParams());
    dsp.applyPendingSelectionChanges();
    if (panicRequested.exchange (false))
        dsp.panic();

    const int numSamples = buffer.getNumSamples();
    const int numChannels = buffer.getNumChannels();
    if (numSamples == 0 || numChannels == 0)
        return;

    int pos = 0;
    auto renderRange = [&] (int from, int to)
    {
        for (int n = from; n < to; ++n)
        {
            const float s = dsp.processSample();
            for (int ch = 0; ch < numChannels; ++ch)
                buffer.setSample (ch, n, s);
        }
    };

    for (const auto metadata : midiMessages)
    {
        const int at = juce::jlimit (0, numSamples, metadata.samplePosition);
        if (at > pos)
        {
            renderRange (pos, at);
            pos = at;
        }
        handleMidiMessage (metadata.getMessage());
        // A CC74 in this block should be audible in this block.
        dsp.setParams (readVoiceParams());
    }
    renderRange (pos, numSamples);
}

juce::AudioProcessorEditor* ReviBeepTalkAudioProcessor::createEditor()
{
    return new ReviBeepTalkAudioProcessorEditor (*this);
}

void ReviBeepTalkAudioProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    if (auto state = apvts.copyState(); state.isValid())
    {
        juce::ValueTree ab ("ABState");
        ab.setProperty ("activeSlot", activeABSlot, nullptr);
        ab.setProperty ("slotA", keisoplug::snapshotToJSONString (abSlotA), nullptr);
        ab.setProperty ("slotB", keisoplug::snapshotToJSONString (abSlotB), nullptr);
        state.addChild (ab, -1, nullptr);
        std::unique_ptr<juce::XmlElement> xml (state.createXml());
        copyXmlToBinary (*xml, dest);
    }
}

void ReviBeepTalkAudioProcessor::setStateInformation (const void* data, int size)
{
    std::unique_ptr<juce::XmlElement> xml (getXmlFromBinary (data, size));
    if (xml != nullptr && xml->hasTagName (apvts.state.getType()))
    {
        auto tree = juce::ValueTree::fromXml (*xml);
        auto ab = tree.getChildWithName ("ABState");
        abSlotA = {};
        abSlotB = {};
        activeABSlot = 0;
        if (ab.isValid())
        {
            abSlotA = keisoplug::snapshotFromJSONString (ab.getProperty ("slotA", "").toString());
            abSlotB = keisoplug::snapshotFromJSONString (ab.getProperty ("slotB", "").toString());
            activeABSlot = juce::jlimit (0, 1, (int) ab.getProperty ("activeSlot", 0));
        }
        apvts.replaceState (tree);
        lastPreset = -1;
    }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new ReviBeepTalkAudioProcessor();
}

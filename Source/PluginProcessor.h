#pragma once
#include <JuceHeader.h>
#include "ParameterSnapshot.h"
#include "PluginDSP.h"

// ReviBeep Talk processor. Instrument (VSTi): no ON checkbox /
// bypass, no Mix/Output (standing instrument rule, 2026-12-12).
// Master is excluded from factory presets, user presets and A/B
// snapshots (ReviChip 77 / ReviDrum V lesson, 2026-12-12): snapshot
// capture/apply only touches the explicit ID list in the .cpp, so a
// "master" entry in an older snapshot file would be ignored.
// Program change is handled the ReviChip 77 way: the audio thread
// only records the number, the message thread applies it.
class ReviBeepTalkAudioProcessor final : public juce::AudioProcessor,
                                         private juce::AsyncUpdater
{
public:
    ReviBeepTalkAudioProcessor();
    ~ReviBeepTalkAudioProcessor() override;
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.2; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;
    juce::AudioProcessorValueTreeState& getValueTreeState() { return apvts; }

    keisoplug::ParameterSnapshot captureParameterSnapshot();
    void applyParameterSnapshot (const keisoplug::ParameterSnapshot& snapshot);
    int getActiveABSlot() const { return activeABSlot; }
    void setActiveABSlot (int slot);
    void copyABSlotAToB();
    const keisoplug::ParameterSnapshot& getABSlot (int slot) const { return slot == 1 ? abSlotB : abSlotA; }
    juce::StringArray getUserPresetNames() const { return keisoplug::listUserPresetNames(); }
    bool userPresetExists (const juce::String& name) const { return keisoplug::userPresetExists (name); }
    bool saveUserPreset (const juce::String& name);
    bool loadUserPreset (const juce::String& name);
    bool deleteUserPreset (const juce::String& name);
    // Editor preset-menu re-selection (template pattern): choosing
    // the already-current factory preset must re-apply it.
    void requestPresetReapply (int index) { pendingPresetReapply.store (index); }
    // Applies a program change recorded by processBlock. Called on
    // the message thread via AsyncUpdater; public for the tests.
    void applyPendingProgramChange();
    // Display name of the loaded user preset ("" = factory preset).
    // presetDisplayVersion bumps whenever it changes so the editor
    // timer can sync after a program change.
    juce::String getCurrentUserPresetName() const { return currentUserPresetName; }
    int getPresetDisplayVersion() const { return presetDisplayVersion.load(); }
    void clearCurrentUserPresetName()
    {
        if (currentUserPresetName.isNotEmpty())
        {
            currentUserPresetName.clear();
            presetDisplayVersion.fetch_add (1);
        }
    }

    // Syllable selection, shared by MIDI selectors and GUI buttons.
    void selectConsonant (keisoplug::Cons c) { dsp.selectConsonant (c); }
    void selectVowel (int v) { dsp.selectVowel (v); }
    void togglePalatal() { dsp.togglePalatal(); }
    void selectSpecial (keisoplug::Special s) { dsp.selectSpecial (s); }
    keisoplug::Cons getSelectedCons() const { return dsp.getSelectedCons(); }
    int getSelectedVowel() const { return dsp.getSelectedVowel(); }
    bool getPalatalPending() const { return dsp.getPalatalPending(); }
    keisoplug::Special getSelectedSpecial() const { return dsp.getSelectedSpecial(); }
    juce::String getSyllableRomaji() const { return dsp.getSyllableRomaji(); }
    void panic() { panicRequested.store (true); }

    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();
    static const juce::StringArray& factoryPresetNames();
    // Parameter IDs (identifiers: never change after shipping).
    static constexpr const char* formantParameterID = "formant";
    static constexpr const char* breathParameterID = "breath";
    static constexpr const char* consonantLevelParameterID = "consonantLevel";
    static constexpr const char* consonantTimeParameterID = "consonantTime";
    static constexpr const char* vibratoRateParameterID = "vibratoRate";
    static constexpr const char* vibratoDepthParameterID = "vibratoDepth";
    static constexpr const char* glideParameterID = "glide";
    static constexpr const char* beepAmountParameterID = "beepAmount";
    static constexpr const char* pwmRateParameterID = "pwmRate";
    static constexpr const char* speakerParameterID = "speaker";
    static constexpr const char* masterParameterID = "master";
    static constexpr const char* presetParameterID = "preset";

private:
    void handleAsyncUpdate() override { applyPendingProgramChange(); }
    void applyPresetIfChanged();
    void applyFactoryPreset (int index);
    void setParameterValue (const char* parameterID, float plainValue);
    keisoplug::VoiceParams readVoiceParams();
    void handleMidiMessage (const juce::MidiMessage& msg);

    juce::AudioProcessorValueTreeState apvts;
    std::atomic<float>* presetParameter = nullptr;
    int lastPreset = -1;
    std::atomic<int> pendingPresetReapply { -1 };
    std::atomic<int> pendingProgram { -1 };
    std::atomic<bool> panicRequested { false };
    keisoplug::ParameterSnapshot abSlotA, abSlotB;
    int activeABSlot = 0;
    juce::String currentUserPresetName;
    std::atomic<int> presetDisplayVersion { 0 };
    double currentSampleRate = 44100.0;
    keisoplug::PluginDSP dsp;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ReviBeepTalkAudioProcessor)
};

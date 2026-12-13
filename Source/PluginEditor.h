#pragma once
#include <JuceHeader.h>
#include "PluginProcessor.h"
#include <array>

// ReviBeep Talk editor. Template machinery kept: title (plugin name
// ONLY), preset menu with factory + "User: <name>" presets and
// Save / Delete, A / ">" copy / B buttons (">" ASCII, 28 px),
// version label bottom-right from the project version. Instrument
// adaptations: no ON toggle; syllable display + consonant / vowel /
// special buttons sharing the MIDI selection state; Master slider
// (excluded from presets/A/B); small PANIC button.

// Preset menu trigger - a plain juce::Button, NOT a ComboBox
// (ReviDrum V v1.2.2 correction: a ComboBox showPopup override
// latches menuActive and the menu opens exactly once). Every click
// fires onClick, the editor shows its own PopupMenu, and the
// processor's requestPresetReapply() makes re-selection apply.
class PresetMenuButton final : public juce::Button
{
public:
    PresetMenuButton() : juce::Button ({}) {}
    void setDisplayedText (const juce::String& text) { displayedText = text; repaint(); }
    juce::String getDisplayedText() const { return displayedText; }
    void paintButton (juce::Graphics& g, bool highlighted, bool down) override
    {
        auto bounds = getLocalBounds().toFloat();
        g.setColour (juce::Colour (0xff2f3b46));
        g.fillRoundedRectangle (bounds, 3.0f);
        g.setColour (juce::Colour (0xff9aa4ac));
        g.drawRoundedRectangle (bounds.reduced (0.5f), 3.0f, 1.0f);
        const float arrowW = 26.0f;
        g.setColour (highlighted || down ? juce::Colour (0xff4da3ff) : juce::Colour (0xff8e8e96));
        juce::Path arrow;
        const float cx = bounds.getRight() - arrowW * 0.5f, cy = bounds.getCentreY();
        arrow.addTriangle (cx - 5.0f, cy - 3.0f, cx + 5.0f, cy - 3.0f, cx, cy + 4.0f);
        g.fillPath (arrow);
        g.setColour (juce::Colours::whitesmoke);
        g.setFont (juce::FontOptions (13.5f));
        g.drawText (displayedText, getLocalBounds().withWidth ((int) (bounds.getWidth() - arrowW - 4)).reduced (8, 0),
                    juce::Justification::centredLeft, true);
    }
private:
    juce::String displayedText;
};

class ReviBeepTalkAudioProcessorEditor final : public juce::AudioProcessorEditor,
                                                private juce::Timer
{
public:
    explicit ReviBeepTalkAudioProcessorEditor (ReviBeepTalkAudioProcessor& processor);
    ~ReviBeepTalkAudioProcessorEditor() override;
    void paint (juce::Graphics& g) override;
    void resized() override;
    // Preset menu path (public for the headless editor-sequence
    // tests, with a presenter hook - template pattern).
    void applyPresetMenuChoice (int itemId);
    void openPresetMenu();
    void handlePresetMenuResult (int result);
    int getPresetMenuOpenCount() const noexcept { return presetMenuOpenCount; }
    juce::String getDisplayedPresetText() const { return presetBox.getDisplayedText(); }
    using PresetMenuPresenter = std::function<void (juce::PopupMenu, std::function<void (int)>)>;
    void setPresetMenuPresenter (PresetMenuPresenter presenter) { presetMenuPresenter = std::move (presenter); }

private:
    void timerCallback() override;
    void setupRotarySlider (juce::Slider& slider, juce::Label& label,
                            const juce::String& name);
    void setupSelectButton (juce::TextButton& button, const juce::String& text);
    void refreshSelectionButtons();
    int currentPresetMenuId();
    void rebuildPresetMenu();
    void refreshPresetSelectionDisplay();
    void saveUserPresetFlow();
    void deleteUserPresetFlow();
    void updateABButtons();

    ReviBeepTalkAudioProcessor& audioProcessor;
    juce::Label titleLabel, presetLabel, versionLabel;
    PresetMenuButton presetBox;
    int displayedPresetId = 0;
    int presetMenuOpenCount = 0;
    PresetMenuPresenter presetMenuPresenter;
    juce::TextButton abButtonA { "A" }, abCopyButton, abButtonB { "B" };
    juce::StringArray userPresetNames;
    juce::StringArray factoryPresetNames;
    juce::String currentUserPresetName;
    int seenPresetDisplayVersion = 0;

    // Syllable selection row.
    juce::Label syllableCaption, syllableLabel, hintLabel, consonantCaption;
    std::array<juce::TextButton, 5> vowelButtons;
    juce::TextButton palatalButton, moraicButton, smallTsuButton, breathButton;
    std::array<juce::TextButton, 15> consonantButtons;

    struct SliderWithLabel { juce::Slider slider; juce::Label label; };
    SliderWithLabel formantSlider, breathSlider, consLevelSlider, consTimeSlider;
    SliderWithLabel vibRateSlider, vibDepthSlider, glideSlider;
    SliderWithLabel beepSlider, pwmSlider, speakerSlider;
    juce::Label masterLabel;
    juce::Slider masterSlider;
    juce::TextButton panicButton { "PANIC" };

    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    std::array<std::unique_ptr<SliderAttachment>, 11> attachments;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ReviBeepTalkAudioProcessorEditor)
};

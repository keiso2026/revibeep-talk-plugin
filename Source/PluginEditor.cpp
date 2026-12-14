#include "PluginProcessor.h"
#include "PluginEditor.h"

// Layout budget (verified arithmetically; FM Synth lesson).
// Window 760x516, padding 16 -> inner 728 wide, y 16..500 (484 high):
//  title 30 + gap6 + selector 28 + gap12 + syllable row 56 + gap10
//  + consonant area 92 (caption 20 + row 33 + gap6 + row 33)
//  + gap12 + knob row 1: 110 (label 20 + slider 90)
//  + gap8  + knob row 2 / master: 110
//  total = 474 <= 484, 10 px spare; version label bottom-right.
// Selector row: A26+4+copy28+4+B26 = 88 from the right;
//  Preset label 56+6 + trigger 240 = 302 from the left; 390 <= 728.
// Syllable row: display 170 + gap10 + vowels 5x52+4x6=284 + gap10
//  + specials (68+6+36+6+76+6+56=254) = 728.
// Consonant rows: 8 buttons, (728 - 7x6) / 8 = 85 each (8x85+42=722).
// Knob row 1: 7 knobs x 104 = 728. Row 2: 3 knobs x 116 = 348,
//  master area 728-348-16 = 364.

namespace
{
constexpr int userPresetIdBase = 1000;
constexpr int saveActionId = 9001;
constexpr int deleteActionId = 9002;
// User presets continue the factory numbering: the first user
// preset is program change 12, displayed as "013: User: <name>".
juce::String numberedUserPresetName (int userIndex, const juce::String& name,
                                     int numFactory)
{
    return juce::String (numFactory + userIndex + 1).paddedLeft ('0', 3)
           + ": User: " + name;
}
const char* const consonantLabels[15] = {
    "none", "k", "g", "s", "z", "t", "d", "n",
    "h", "b", "p", "m", "y", "r", "w"
};
} // namespace

ReviBeepTalkAudioProcessorEditor::ReviBeepTalkAudioProcessorEditor (ReviBeepTalkAudioProcessor& p)
    : AudioProcessorEditor (&p), audioProcessor (p)
{
    auto& apvts = audioProcessor.getValueTreeState();
    if (auto* choice = dynamic_cast<juce::AudioParameterChoice*> (
            apvts.getParameter (ReviBeepTalkAudioProcessor::presetParameterID)))
        factoryPresetNames = choice->choices;

    titleLabel.setText (JucePlugin_Name, juce::dontSendNotification);
    titleLabel.setFont (juce::FontOptions (20.0f, juce::Font::bold));
    titleLabel.setColour (juce::Label::textColourId, juce::Colours::whitesmoke);
    titleLabel.setJustificationType (juce::Justification::centred);
    addAndMakeVisible (titleLabel);

    presetLabel.setText ("Preset", juce::dontSendNotification);
    presetLabel.setColour (juce::Label::textColourId, juce::Colours::lightgrey);
    presetLabel.setJustificationType (juce::Justification::centredRight);
    addAndMakeVisible (presetLabel);
    addAndMakeVisible (presetBox);
    rebuildPresetMenu();
    presetBox.onClick = [this] { openPresetMenu(); };

    for (auto* b : { &abButtonA, &abButtonB })
    {
        b->setColour (juce::TextButton::buttonColourId, juce::Colour (0xff3a3a40));
        b->setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xff4da3ff));
        b->setColour (juce::TextButton::textColourOffId, juce::Colours::lightgrey);
        b->setColour (juce::TextButton::textColourOnId, juce::Colours::white);
        b->setClickingTogglesState (true);
        addAndMakeVisible (*b);
    }
    abButtonA.onClick = [this] { audioProcessor.setActiveABSlot (0); updateABButtons(); };
    abButtonB.onClick = [this] { audioProcessor.setActiveABSlot (1); updateABButtons(); };
    // ">" ASCII at 28 px wide - do NOT change back to U+2192.
    abCopyButton.setButtonText (">");
    abCopyButton.setTitle ("Copy A to B");
    abCopyButton.setTooltip ("Copy A to B");
    abCopyButton.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff3a3a40));
    abCopyButton.setColour (juce::TextButton::textColourOffId, juce::Colours::lightgrey);
    abCopyButton.onClick = [this] { audioProcessor.copyABSlotAToB(); updateABButtons(); };
    addAndMakeVisible (abCopyButton);
    updateABButtons();

    // --- Syllable selection ---
    syllableCaption.setText ("Syllable", juce::dontSendNotification);
    syllableCaption.setColour (juce::Label::textColourId, juce::Colours::lightgrey);
    syllableCaption.setJustificationType (juce::Justification::centred);
    addAndMakeVisible (syllableCaption);
    syllableLabel.setText (audioProcessor.getSyllableRomaji(), juce::dontSendNotification);
    syllableLabel.setFont (juce::FontOptions (32.0f, juce::Font::bold));
    syllableLabel.setColour (juce::Label::textColourId, juce::Colour (0xffffb74d));
    syllableLabel.setColour (juce::Label::backgroundColourId, juce::Colour (0xff2f3b46));
    syllableLabel.setJustificationType (juce::Justification::centred);
    addAndMakeVisible (syllableLabel);

    const char* vowelLabels[5] = { "a", "i", "u", "e", "o" };
    for (int i = 0; i < 5; ++i)
    {
        setupSelectButton (vowelButtons[(size_t) i], vowelLabels[i]);
        vowelButtons[(size_t) i].onClick = [this, i]
        {
            audioProcessor.selectVowel (i);
            refreshSelectionButtons();
        };
    }
    setupSelectButton (palatalButton, "palatal");
    palatalButton.setTooltip ("Insert a y-glide in the next note (kya, mya...)");
    palatalButton.onClick = [this] { audioProcessor.togglePalatal(); refreshSelectionButtons(); };
    setupSelectButton (moraicButton, "n");
    moraicButton.setTooltip ("Moraic nasal (sustained hum)");
    moraicButton.onClick = [this]
    {
        audioProcessor.selectSpecial (keisoplug::Special::MoraicN);
        refreshSelectionButtons();
    };
    setupSelectButton (smallTsuButton, "small tsu");
    smallTsuButton.setTooltip ("Stop / silence note");
    smallTsuButton.onClick = [this]
    {
        audioProcessor.selectSpecial (keisoplug::Special::SmallTsu);
        refreshSelectionButtons();
    };
    setupSelectButton (breathButton, "breath");
    breathButton.setTooltip ("Whispered vowel (noise only)");
    breathButton.onClick = [this]
    {
        audioProcessor.selectSpecial (keisoplug::Special::Breath);
        refreshSelectionButtons();
    };

    consonantCaption.setText ("Consonant", juce::dontSendNotification);
    consonantCaption.setColour (juce::Label::textColourId, juce::Colours::lightgrey);
    addAndMakeVisible (consonantCaption);
    hintLabel.setText ("MIDI: pitch 48+ / consonant 24-47 / vowel 12-23 (latched)",
                       juce::dontSendNotification);
    hintLabel.setFont (juce::FontOptions (11.5f));
    hintLabel.setColour (juce::Label::textColourId, juce::Colours::grey);
    hintLabel.setJustificationType (juce::Justification::centredRight);
    addAndMakeVisible (hintLabel);

    for (int i = 0; i < 15; ++i)
    {
        setupSelectButton (consonantButtons[(size_t) i], consonantLabels[i]);
        consonantButtons[(size_t) i].onClick = [this, i]
        {
            audioProcessor.selectConsonant ((keisoplug::Cons) i);
            refreshSelectionButtons();
        };
    }
    refreshSelectionButtons();

    // --- Knobs ---
    struct KnobDef { SliderWithLabel* item; const char* name; const char* id; };
    const KnobDef knobs[] = {
        { &formantSlider,   "Formant",    ReviBeepTalkAudioProcessor::formantParameterID },
        { &breathSlider,    "Breath",     ReviBeepTalkAudioProcessor::breathParameterID },
        { &consLevelSlider, "Cons Level", ReviBeepTalkAudioProcessor::consonantLevelParameterID },
        { &consTimeSlider,  "Cons Time",  ReviBeepTalkAudioProcessor::consonantTimeParameterID },
        { &vibRateSlider,   "Vib Rate",   ReviBeepTalkAudioProcessor::vibratoRateParameterID },
        { &vibDepthSlider,  "Vib Depth",  ReviBeepTalkAudioProcessor::vibratoDepthParameterID },
        { &glideSlider,     "Glide",      ReviBeepTalkAudioProcessor::glideParameterID },
        { &beepSlider,      "Beep",       ReviBeepTalkAudioProcessor::beepAmountParameterID },
        { &pwmSlider,       "PWM Rate",   ReviBeepTalkAudioProcessor::pwmRateParameterID },
        { &speakerSlider,   "Speaker",    ReviBeepTalkAudioProcessor::speakerParameterID },
    };
    int attIdx = 0;
    for (const auto& k : knobs)
    {
        setupRotarySlider (k.item->slider, k.item->label, k.name);
        attachments[(size_t) attIdx++] = std::make_unique<SliderAttachment> (
            apvts, k.id, k.item->slider);
    }

    // --- Master + PANIC ---
    masterLabel.setText ("Master", juce::dontSendNotification);
    masterLabel.setColour (juce::Label::textColourId, juce::Colours::lightgrey);
    masterLabel.setJustificationType (juce::Justification::centred);
    addAndMakeVisible (masterLabel);
    masterSlider.setSliderStyle (juce::Slider::LinearHorizontal);
    masterSlider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 76, 20);
    masterSlider.setColour (juce::Slider::trackColourId, juce::Colour (0xffffb74d));
    masterSlider.setColour (juce::Slider::thumbColourId, juce::Colours::whitesmoke);
    masterSlider.setColour (juce::Slider::textBoxTextColourId, juce::Colours::lightgrey);
    addAndMakeVisible (masterSlider);
    attachments[(size_t) attIdx] = std::make_unique<SliderAttachment> (
        apvts, ReviBeepTalkAudioProcessor::masterParameterID, masterSlider);

    panicButton.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff5a2d2d));
    panicButton.setColour (juce::TextButton::textColourOffId, juce::Colours::lightgrey);
    panicButton.onClick = [this] { audioProcessor.panic(); };
    addAndMakeVisible (panicButton);

    versionLabel.setText ("v" + juce::String (ProjectInfo::versionString),
                          juce::dontSendNotification);
    versionLabel.setFont (juce::FontOptions (11.0f));
    versionLabel.setJustificationType (juce::Justification::bottomRight);
    versionLabel.setColour (juce::Label::textColourId, juce::Colours::grey);
    addAndMakeVisible (versionLabel);

    seenPresetDisplayVersion = audioProcessor.getPresetDisplayVersion();
    currentUserPresetName = audioProcessor.getCurrentUserPresetName();
    refreshPresetSelectionDisplay();
    setSize (760, 516);
    startTimerHz (15);
}

ReviBeepTalkAudioProcessorEditor::~ReviBeepTalkAudioProcessorEditor() { stopTimer(); }

void ReviBeepTalkAudioProcessorEditor::setupRotarySlider (juce::Slider& slider,
                                                          juce::Label& label,
                                                          const juce::String& name)
{
    slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 88, 18);
    slider.setColour (juce::Slider::rotarySliderFillColourId, juce::Colour (0xffffb74d));
    slider.setColour (juce::Slider::rotarySliderOutlineColourId, juce::Colour (0xff3a3a3a));
    slider.setColour (juce::Slider::thumbColourId, juce::Colours::whitesmoke);
    slider.setColour (juce::Slider::textBoxTextColourId, juce::Colours::lightgrey);
    addAndMakeVisible (slider);
    label.setText (name, juce::dontSendNotification);
    label.setColour (juce::Label::textColourId, juce::Colours::lightgrey);
    label.setJustificationType (juce::Justification::centred);
    addAndMakeVisible (label);
}

void ReviBeepTalkAudioProcessorEditor::setupSelectButton (juce::TextButton& button,
                                                          const juce::String& text)
{
    button.setButtonText (text);
    button.setClickingTogglesState (true);
    button.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff3a3a40));
    button.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xff4da3ff));
    button.setColour (juce::TextButton::textColourOffId, juce::Colours::lightgrey);
    button.setColour (juce::TextButton::textColourOnId, juce::Colours::white);
    addAndMakeVisible (button);
}

void ReviBeepTalkAudioProcessorEditor::refreshSelectionButtons()
{
    const auto cons = audioProcessor.getSelectedCons();
    const auto special = audioProcessor.getSelectedSpecial();
    for (int i = 0; i < 15; ++i)
        consonantButtons[(size_t) i].setToggleState (
            special == keisoplug::Special::None && (int) cons == i,
            juce::dontSendNotification);
    for (int i = 0; i < 5; ++i)
        vowelButtons[(size_t) i].setToggleState (
            audioProcessor.getSelectedVowel() == i, juce::dontSendNotification);
    palatalButton.setToggleState (audioProcessor.getPalatalPending(),
                                  juce::dontSendNotification);
    moraicButton.setToggleState (special == keisoplug::Special::MoraicN,
                                 juce::dontSendNotification);
    smallTsuButton.setToggleState (special == keisoplug::Special::SmallTsu,
                                   juce::dontSendNotification);
    breathButton.setToggleState (special == keisoplug::Special::Breath,
                                 juce::dontSendNotification);
    syllableLabel.setText (audioProcessor.getSyllableRomaji(),
                           juce::dontSendNotification);
}

void ReviBeepTalkAudioProcessorEditor::timerCallback()
{
    updateABButtons();
    refreshSelectionButtons();
    // Program change / user preset load on the processor side:
    // sync the displayed preset name.
    const int version = audioProcessor.getPresetDisplayVersion();
    if (version != seenPresetDisplayVersion)
    {
        seenPresetDisplayVersion = version;
        currentUserPresetName = audioProcessor.getCurrentUserPresetName();
        userPresetNames = audioProcessor.getUserPresetNames();
        refreshPresetSelectionDisplay();
    }
    else if (currentUserPresetName.isEmpty())
    {
        refreshPresetSelectionDisplay();
    }
}

void ReviBeepTalkAudioProcessorEditor::openPresetMenu()
{
    juce::PopupMenu menu;
    const int currentId = currentPresetMenuId();
    for (int i = 0; i < factoryPresetNames.size(); ++i)
        menu.addItem (i + 1, factoryPresetNames[i], true, currentId == i + 1);
    if (! userPresetNames.isEmpty())
    {
        menu.addSeparator();
        menu.addSectionHeader ("User Presets");
        for (int i = 0; i < userPresetNames.size(); ++i)
            menu.addItem (userPresetIdBase + i,
                          numberedUserPresetName (i, userPresetNames[i],
                                                  factoryPresetNames.size()),
                          true, currentId == userPresetIdBase + i);
    }
    menu.addSeparator();
    menu.addItem (saveActionId, "Save Current as User Preset...");
    menu.addItem (deleteActionId, "Delete User Preset...");
    ++presetMenuOpenCount;
    juce::Component::SafePointer<ReviBeepTalkAudioProcessorEditor> safeThis (this);
    auto callback = [safeThis] (int result)
    {
        if (auto* self = safeThis.getComponent())
            self->handlePresetMenuResult (result);
    };
    if (presetMenuPresenter != nullptr)
        presetMenuPresenter (menu, callback);   // test hook only
    else
        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&presetBox), callback);
}

void ReviBeepTalkAudioProcessorEditor::handlePresetMenuResult (int result)
{
    if (result == 0)
        return;   // dismissed: change nothing
    displayedPresetId = result;
    applyPresetMenuChoice (result);
    refreshPresetSelectionDisplay();
}

int ReviBeepTalkAudioProcessorEditor::currentPresetMenuId()
{
    if (currentUserPresetName.isNotEmpty())
    {
        const int idx = userPresetNames.indexOf (currentUserPresetName);
        if (idx >= 0)
            return userPresetIdBase + idx;
        currentUserPresetName.clear();
    }
    const int fi = (int) audioProcessor.getValueTreeState()
                       .getRawParameterValue (ReviBeepTalkAudioProcessor::presetParameterID)->load();
    return juce::jlimit (0, factoryPresetNames.size() - 1, fi) + 1;
}

void ReviBeepTalkAudioProcessorEditor::rebuildPresetMenu()
{
    userPresetNames = audioProcessor.getUserPresetNames();
    refreshPresetSelectionDisplay();
}

void ReviBeepTalkAudioProcessorEditor::refreshPresetSelectionDisplay()
{
    displayedPresetId = currentPresetMenuId();
    juce::String text;
    if (displayedPresetId >= userPresetIdBase
        && displayedPresetId < userPresetIdBase + userPresetNames.size())
        text = numberedUserPresetName (displayedPresetId - userPresetIdBase,
                                       userPresetNames[displayedPresetId - userPresetIdBase],
                                       factoryPresetNames.size());
    else if (displayedPresetId >= 1 && displayedPresetId <= factoryPresetNames.size())
        text = factoryPresetNames[displayedPresetId - 1];
    presetBox.setDisplayedText (text);
}

void ReviBeepTalkAudioProcessorEditor::applyPresetMenuChoice (int id)
{
    if (id >= 1 && id <= factoryPresetNames.size())
    {
        currentUserPresetName.clear();
        audioProcessor.clearCurrentUserPresetName();
        if (auto* param = audioProcessor.getValueTreeState()
                              .getParameter (ReviBeepTalkAudioProcessor::presetParameterID))
        {
            param->beginChangeGesture();
            param->setValueNotifyingHost (param->convertTo0to1 ((float) (id - 1)));
            param->endChangeGesture();
            // Re-selection of the current preset must re-apply it.
            audioProcessor.requestPresetReapply (id - 1);
        }
        return;
    }
    if (id >= userPresetIdBase && id < userPresetIdBase + userPresetNames.size())
    {
        const auto name = userPresetNames[id - userPresetIdBase];
        if (audioProcessor.loadUserPreset (name))
            currentUserPresetName = name;
        refreshPresetSelectionDisplay();
        return;
    }
    if (id == saveActionId) { saveUserPresetFlow(); return; }
    if (id == deleteActionId) { deleteUserPresetFlow(); return; }
}

void ReviBeepTalkAudioProcessorEditor::saveUserPresetFlow()
{
    auto* window = new juce::AlertWindow ("Save User Preset",
                                          "Enter a name for the current settings:",
                                          juce::AlertWindow::NoIcon);
    window->addTextEditor ("name", currentUserPresetName);
    window->addButton ("Save", 1, juce::KeyPress (juce::KeyPress::returnKey));
    window->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    window->enterModalState (true, juce::ModalCallbackFunction::create (
        [this, window] (int result)
        {
            if (result != 1) { refreshPresetSelectionDisplay(); return; }
            const auto name = keisoplug::sanitiseUserPresetName (
                window->getTextEditorContents ("name"));
            if (name.isEmpty()) { refreshPresetSelectionDisplay(); return; }
            auto doSave = [this, name]
            {
                if (audioProcessor.saveUserPreset (name))
                    currentUserPresetName = name;
                rebuildPresetMenu();
            };
            if (audioProcessor.userPresetExists (name) && name != currentUserPresetName)
                juce::AlertWindow::showOkCancelBox (
                    juce::AlertWindow::QuestionIcon, "Overwrite User Preset?",
                    "A user preset named \"" + name + "\" already exists. Overwrite it?",
                    "Overwrite", "Cancel", nullptr,
                    juce::ModalCallbackFunction::create (
                        [this, doSave] (int c)
                        {
                            if (c == 1) doSave();
                            else refreshPresetSelectionDisplay();
                        }));
            else
                doSave();
        }), true);
}

void ReviBeepTalkAudioProcessorEditor::deleteUserPresetFlow()
{
    if (userPresetNames.isEmpty())
    {
        juce::AlertWindow::showMessageBoxAsync (
            juce::AlertWindow::InfoIcon, "Delete User Preset",
            "There are no user presets to delete.");
        refreshPresetSelectionDisplay();
        return;
    }
    auto* window = new juce::AlertWindow ("Delete User Preset",
                                          "Choose the user preset to delete:",
                                          juce::AlertWindow::NoIcon);
    window->addComboBox ("presetList", userPresetNames);
    if (currentUserPresetName.isNotEmpty())
        if (auto* box = window->getComboBoxComponent ("presetList"))
            box->setSelectedItemIndex (userPresetNames.indexOf (currentUserPresetName),
                                       juce::dontSendNotification);
    window->addButton ("Delete", 1, juce::KeyPress (juce::KeyPress::returnKey));
    window->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    window->enterModalState (true, juce::ModalCallbackFunction::create (
        [this, window] (int result)
        {
            if (result != 1) { refreshPresetSelectionDisplay(); return; }
            juce::String name;
            if (auto* box = window->getComboBoxComponent ("presetList"))
            {
                const int idx = box->getSelectedItemIndex();
                if (idx >= 0 && idx < userPresetNames.size())
                    name = userPresetNames[idx];
            }
            if (name.isEmpty()) { refreshPresetSelectionDisplay(); return; }
            juce::AlertWindow::showOkCancelBox (
                juce::AlertWindow::WarningIcon, "Delete User Preset?",
                "Delete the user preset \"" + name + "\"? This cannot be undone.",
                "Delete", "Cancel", nullptr,
                juce::ModalCallbackFunction::create (
                    [this, name] (int c)
                    {
                        if (c == 1)
                        {
                            audioProcessor.deleteUserPreset (name);
                            if (currentUserPresetName == name)
                                currentUserPresetName.clear();
                        }
                        rebuildPresetMenu();
                    }));
        }), true);
}

void ReviBeepTalkAudioProcessorEditor::updateABButtons()
{
    const bool aActive = audioProcessor.getActiveABSlot() == 0;
    if (abButtonA.getToggleState() != aActive)
        abButtonA.setToggleState (aActive, juce::dontSendNotification);
    if (abButtonB.getToggleState() == aActive)
        abButtonB.setToggleState (! aActive, juce::dontSendNotification);
}

void ReviBeepTalkAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff202024));
}

void ReviBeepTalkAudioProcessorEditor::resized()
{
    auto area = getLocalBounds().reduced (16); // 728 x 484 at 760x516
    titleLabel.setBounds (area.removeFromTop (30));
    area.removeFromTop (6);
    auto selectorRow = area.removeFromTop (28);
    abButtonB.setBounds (selectorRow.removeFromRight (26));
    selectorRow.removeFromRight (4);
    abCopyButton.setBounds (selectorRow.removeFromRight (28));
    selectorRow.removeFromRight (4);
    abButtonA.setBounds (selectorRow.removeFromRight (26));
    selectorRow.removeFromRight (12);
    presetLabel.setBounds (selectorRow.removeFromLeft (56));
    selectorRow.removeFromLeft (6);
    presetBox.setBounds (selectorRow.removeFromLeft (240));
    area.removeFromTop (12);

    // Syllable row (56 high): caption+display | vowels | specials.
    auto syllableRow = area.removeFromTop (56);
    {
        auto display = syllableRow.removeFromLeft (170);
        syllableCaption.setBounds (display.removeFromTop (16));
        syllableLabel.setBounds (display);
    }
    syllableRow.removeFromLeft (10);
    for (int i = 0; i < 5; ++i)
    {
        auto cell = syllableRow.removeFromLeft (52);
        vowelButtons[(size_t) i].setBounds (cell.withTrimmedTop (16));
        if (i < 4)
            syllableRow.removeFromLeft (6);
    }
    syllableRow.removeFromLeft (10);
    palatalButton.setBounds (syllableRow.removeFromLeft (68).withTrimmedTop (16));
    syllableRow.removeFromLeft (6);
    moraicButton.setBounds (syllableRow.removeFromLeft (36).withTrimmedTop (16));
    syllableRow.removeFromLeft (6);
    smallTsuButton.setBounds (syllableRow.removeFromLeft (76).withTrimmedTop (16));
    syllableRow.removeFromLeft (6);
    breathButton.setBounds (syllableRow.removeFromLeft (56).withTrimmedTop (16));
    area.removeFromTop (10);

    // Consonant area (92 high).
    auto captionRow = area.removeFromTop (20);
    consonantCaption.setBounds (captionRow.removeFromLeft (120));
    hintLabel.setBounds (captionRow);
    for (int row = 0; row < 2; ++row)
    {
        auto buttonRow = area.removeFromTop (33);
        const int count = row == 0 ? 8 : 7;
        for (int col = 0; col < count; ++col)
        {
            consonantButtons[(size_t) (row * 8 + col)].setBounds (
                buttonRow.removeFromLeft (85));
            buttonRow.removeFromLeft (6);
        }
        if (row == 0)
            area.removeFromTop (6);
    }
    area.removeFromTop (12);

    // Knob row 1: 7 x 104.
    auto knobRow1 = area.removeFromTop (110);
    SliderWithLabel* row1[] = { &formantSlider, &breathSlider, &consLevelSlider,
                                &consTimeSlider, &vibRateSlider, &vibDepthSlider,
                                &glideSlider };
    for (auto* item : row1)
    {
        auto col = knobRow1.removeFromLeft (104);
        item->label.setBounds (col.removeFromTop (20));
        item->slider.setBounds (col);
    }
    area.removeFromTop (8);

    // Knob row 2 + master area.
    auto knobRow2 = area.removeFromTop (110);
    SliderWithLabel* row2[] = { &beepSlider, &pwmSlider, &speakerSlider };
    for (auto* item : row2)
    {
        auto col = knobRow2.removeFromLeft (116);
        item->label.setBounds (col.removeFromTop (20));
        item->slider.setBounds (col);
    }
    knobRow2.removeFromLeft (16);
    auto masterArea = knobRow2; // 364 x 110
    masterLabel.setBounds (masterArea.removeFromTop (20));
    auto masterRow = masterArea.removeFromTop (34);
    panicButton.setBounds (masterRow.removeFromRight (72).reduced (0, 4));
    masterRow.removeFromRight (10);
    masterSlider.setBounds (masterRow);

    versionLabel.setBounds (getWidth() - 8 - 70, getHeight() - 16, 70, 14);
}

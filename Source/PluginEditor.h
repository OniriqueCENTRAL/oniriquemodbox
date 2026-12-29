// Onirique ModBox — editor
#pragma once
#include "ui/OniriqueBar.h"   // la barre « Nuit » de VOCALBOX

#include <juce_audio_processors/juce_audio_processors.h>
#include "../License/OniriqueThemeButton.h"
#include "ui/OniriqueDA.h"

#include "License/LicenseOverlay.h"
#include "PluginProcessor.h"
#include "ui/Controls.h"
#include "ui/PresetBrowser.h"
#include "ui/SweepDisplay.h"
#include "ui/Theme.h"

namespace onirique
{

/** Three zones, each with one job: the header is which settings are loaded,
    the sweep shows what they do to the sound just now, and under it the
    five families of controls stand side by side: what the line is made of,
    how thick the sound is, how it moves, how much of it there is, and how
    rough it comes out. */
class ModBoxEditor final : public AudioProcessorEditor,
                           private Timer
{
public:
    explicit ModBoxEditor (ModBoxProcessor&);
    ~ModBoxEditor() override;

    void paint (Graphics&) override;
    void resized() override;

    /** Turns the preset's name into the field its new name is typed in. */
    void beginSaving();

    /** Opens the preset browser, as a click on the preset's name does. */
    void showBrowser() { browser.open(); }
    void closeBrowser (bool keepPreset) { browser.close (keepPreset); }
    bool isBrowserOpen() const { return browser.isVisible(); }

    /** What is clicked to open it. */
    Component& getPresetField() noexcept { return presetBox; }

private:
    using ButtonAttachment = AudioProcessorValueTreeState::ButtonAttachment;
    using SliderAttachment = AudioProcessorValueTreeState::SliderAttachment;

    void timerCallback() override;

    /** The small dials, by what they act on. */
    struct Family { const char* name; std::vector<Knob*> knobs; };
    std::array<Family, 4> families();

    /** Fills the preset menu from what is built in and what is on disk. */
    void refreshPresets();
    void stepPreset (int direction);
    void deleteClicked();

    /** The name of the preset, drawn as a menu is; but what it opens is the
        browser, not a list of its own. */
    struct PresetField final : ComboBox
    {
        void showPopup() override
        {
            // A menu counts as open from the click until it is hidden, and
            // takes no other click meanwhile: there being no menu, it is
            // hidden at once.
            hidePopup();

            if (onOpen != nullptr)
                onOpen();
        }

        std::function<void()> onOpen;
    };

    ModBoxProcessor& processor;


    // la barre « Nuit » (presets, IN, A/B, copier/coller, menu ⋯ avec la couleur de l'interface), à la place de l'en-tête

    static constexpr int kBarUnits = 1240;
    static constexpr float kSheetWidth = 1240.0f, kSheetHeight = 690.0f;   // la fenêtre à 100 %

    static Image barSigil();

    onirique::nuit::Bar bar { processor.presets, processor.apvts, "MODBOX", barSigil(), kBarUnits, 1240 };


    SweepDisplay sweep;

    // The header: presets, the two slots, and bypass.
    TextButton previousButton { "<" }, nextButton { ">" }, saveButton { "SAVE" }, deleteButton { "DELETE" };
    PresetField presetBox;
    PresetBrowser browser;
    Label presetNameEditor;
    StringArray presetNames;
    int deleteArmed = 0;    // ticks left in which a second click deletes

    TextButton slotAButton { "A" }, slotBButton { "B" }, copyButton;
    TextButton bypassButton { "BYPASS" }, autoGainButton { "Auto gain" };

    // Circuit: from digital to analog, and what analog brings with it.
    Knob circuit { "Analog" }, drive { "Drive" }, drift { "Drift" }, noise { "Noise" };

    // Density: how many voices, how far apart, on how many stages, and
    // what of the bass is kept out of it.
    Knob voices { "Voices" }, spread { "Spread" }, stages { "Stages" }, keep { "Bass keep" };

    // Modulation: two LFOs, and the right one ahead of the left.
    Knob rate { "Rate" }, depth { "Depth" }, stereo { "Stereo" }, rate2 { "Rate 2" }, lfo2 { "LFO 2" };
    TextButton sineButton { "Sine" }, triangleButton { "Triangle" };
    std::unique_ptr<ParameterAttachment> shapeAttachment;

    // Intensity.
    Knob delay { "Delay" }, feedback { "Feedback" }, cross { "Cross" }, mix { "Mix" };

    // Texture: what roughens the voices once they have been read.
    Knob crush { "Crush" }, downsample { "Downsample" }, distortion { "Distortion" };

    // The foot.
    ValueField output { "Output" };

    std::vector<std::unique_ptr<ButtonAttachment>> buttonAttachments;
    std::vector<std::unique_ptr<SliderAttachment>> sliderAttachments;

    // The name of each family and where it is written, set by resized().
    std::vector<std::pair<const char*, float>> headings;

    //==============================================================================
    /** The description of whatever the pointer is resting on.

        Shown only once the pointer has been still on a control for two full
        seconds. From then on it stays for as long as the pointer is on that
        control, moving or not, and goes when it leaves. */
    struct HoverTip final : Component
    {
        void paint (Graphics& g) override
        {
            getLookAndFeel().drawTooltip (g, text, getWidth(), getHeight());
        }

        String text;
    };

    struct Described
    {
        Component* component;
        String text;
    };

    void describe (std::initializer_list<Component*>, const char* text);
    void updateHoverTip();

    std::vector<Described> described;
    HoverTip hoverTip;
    int resting = -1;           // which of the described, or none
    Point<int> restingAt;
    uint32 restingSince = 0;

    /** The licence badge and its activation page. Declared last and added
        last: it lies over everything else. */
    std::unique_ptr<onirique::license::Overlay> licenseOverlay;

    onirique::look::ThemeButton themeButton;   // ⋯ : la couleur de l'interface

    int themeSeen = -1;


    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ModBoxEditor)
};

} // namespace onirique

#include "PluginEditor.h"
#include "ui/OniriqueWindowSize.h"

#include <BinaryData.h>

namespace onirique
{

using namespace theme;

namespace
{
    OniriqueLookAndFeel& sharedLookAndFeel()
    {
        static OniriqueLookAndFeel laf;
        return laf;
    }
}

ModBoxEditor::ModBoxEditor (ModBoxProcessor& p)
    : AudioProcessorEditor (&p),
      processor (p),
      sweep (p),
      browser (p)
{
    setLookAndFeel (&sharedLookAndFeel());

    auto& state = processor.apvts;

    addAndMakeVisible (sweep);

    // Presets.
    for (auto* b : { &previousButton, &nextButton, &saveButton, &deleteButton,
                     &slotAButton, &slotBButton, &copyButton, &sineButton, &triangleButton })
    {
        b->getProperties().set ("plain", true);
        addAndMakeVisible (*b);
    }

    previousButton.onClick = [this] { stepPreset (-1); };
    nextButton.onClick = [this] { stepPreset (1); };
    saveButton.onClick = [this] { beginSaving(); };
    deleteButton.onClick = [this] { deleteClicked(); };

    // The preset's name is what opens the browser, where one is chosen.
    presetBox.onOpen = [this] { browser.open(); };
    addAndMakeVisible (presetBox);

    browser.onClose = [this] { refreshPresets(); };
    addChildComponent (browser);

    // The name of a preset being saved is typed where its name is shown.
    // It lies over the menu and looks like it, with the text where the menu
    // had it, so that the name seems to be typed into the menu itself.
    presetNameEditor.getProperties().set ("box", true);
    presetNameEditor.setJustificationType (Justification::centredLeft);
    presetNameEditor.setBorderSize ({ 0, 13, 0, 30 });
    presetNameEditor.setEditable (true);
    presetNameEditor.onTextChange = [this]
    {
        const auto saved = processor.saveUserPreset (presetNameEditor.getText());

        if (saved.isNotEmpty())
            refreshPresets();
    };
    presetNameEditor.onEditorHide = [this] { presetNameEditor.setVisible (false); };
    addChildComponent (presetNameEditor);

    refreshPresets();

    // A and B.
    slotAButton.onClick = [this] { processor.switchToSlot (0); };
    slotBButton.onClick = [this] { processor.switchToSlot (1); };
    copyButton.onClick = [this] { processor.copyToOtherSlot(); };

    const std::pair<Knob*, const char*> knobs[] = { { &circuit, "circuit" }, { &drive, "drive" }, { &drift, "drift" }, { &noise, "noise" },
                                                    { &voices, "voices" }, { &spread, "spread" }, { &stages, "stages" }, { &keep, "keep" },
                                                    { &rate, "rate" }, { &depth, "depth" }, { &stereo, "stereo" },
                                                    { &rate2, "rate2" }, { &lfo2, "lfo2" },
                                                    { &delay, "delay" }, { &feedback, "feedback" }, { &cross, "cross" }, { &mix, "mix" },
                                                    { &crush, "crush" }, { &downsample, "downsample" }, { &distortion, "distortion" } };

    for (const auto& [knob, id] : knobs)
    {
        knob->attach (state, id);
        addAndMakeVisible (*knob);
    }


    bypassButton.setClickingTogglesState (true);
    buttonAttachments.push_back (std::make_unique<ButtonAttachment> (state, "bypass", bypassButton));
    addAndMakeVisible (bypassButton);

    autoGainButton.setClickingTogglesState (true);
    buttonAttachments.push_back (std::make_unique<ButtonAttachment> (state, "autogain", autoGainButton));
    addAndMakeVisible (autoGainButton);

    // Sine and triangle are the two halves of one switch.
    shapeAttachment = std::make_unique<ParameterAttachment> (*state.getParameter ("shape"), [this] (float value)
    {
        sineButton.setToggleState (value < 0.5f, dontSendNotification);
        triangleButton.setToggleState (value >= 0.5f, dontSendNotification);
    });

    sineButton.onClick = [this] { shapeAttachment->setValueAsCompleteGesture (0.0f); };
    triangleButton.onClick = [this] { shapeAttachment->setValueAsCompleteGesture (1.0f); };
    shapeAttachment->sendInitialUpdate();

    sliderAttachments.push_back (std::make_unique<SliderAttachment> (state, "out", output));
    addAndMakeVisible (output);

    // What each control does, for a pointer that rests on it.
    describe ({ &presetBox }, "Le preset chargé. Un clic ouvre le navigateur : les presets en colonnes, à filtrer par origine et par type d'effet, ou à chercher par nom.");
    describe ({ &previousButton, &nextButton }, "Le preset d'avant, le preset d'après, parmi ceux que les filtres du navigateur laissent passer.");
    describe ({ &crush }, "Crush : réduit le nombre de bits des voix, de 16 à 3. Tout en bas : Off.");
    describe ({ &downsample }, "Downsample : abaisse la fréquence d'échantillonnage des voix, de 40 kHz à 300 Hz, avec le repliement qui va avec. Tout en bas : Off.");
    describe ({ &distortion }, "Distortion : pousse les voix dans une saturation franche, quel que soit le circuit. Le son direct reste propre.");
    describe ({ &saveButton }, "Enregistre les réglages comme un preset à toi : tape son nom, puis Entrée.");
    describe ({ &deleteButton }, "Supprime le preset affiché, si c'est l'un des tiens. Il demande une confirmation.");
    describe ({ &slotAButton, &slotBButton }, "A et B : deux réglages côte à côte, pour comparer.");
    describe ({ &copyButton }, "Copie les réglages qu'on écoute dans l'autre slot.");
    describe ({ &bypassButton }, "Bypass : l'entrée telle qu'elle est arrivée.");
    describe ({ &autoGainButton }, "Auto Gain : ramène la sortie au niveau de l'entrée, jusqu'à 12 dB dans un sens ou dans l'autre, pour comparer et régler sans être trompé par le volume. Le réglage Out s'ajoute par-dessus.");
    describe ({ &sweep }, "Ce que le plugin fait au spectre à cet instant, côté gauche et côté droit.");

    describe ({ &circuit }, "Circuit : de la ligne à retard numérique parfaite (à 0) au circuit analogique BBD (à 100). À 0, ni saturation, ni filtre, ni dérive, ni souffle.");
    describe ({ &drive }, "Drive : la saturation douce à l'entrée de la ligne et dans la boucle de feedback. Compte d'autant plus que Circuit est haut.");
    describe ({ &drift }, "Drift : les petites variations de vitesse de l'horloge, lentes et rapides, propres à chaque voix. Compte d'autant plus que Circuit est haut.");
    describe ({ &noise }, "Noise : le souffle du circuit. À 0, il n'y en a pas.");
    describe ({ &voices }, "Voices : le nombre de voix empilées, de 1 (fin) à 8 (mur de son). Leurs LFO sont répartis sur le cycle.");
    describe ({ &spread }, "Spread : l'écart entre les retards des voix. À 0, elles sont toutes au même retard.");
    describe ({ &stages }, "Stages : le nombre d'étages du circuit BBD. Moins il y en a, plus le filtre se ferme tôt quand le retard s'allonge : plus sombre, plus lofi. Sans effet en numérique.");
    describe ({ &keep }, "Bass Keep : en dessous de cette fréquence, le son passe sans être traité, pour garder le punch. Tout en bas : Off.");
    describe ({ &rate }, "Rate : la vitesse du LFO principal.");
    describe ({ &depth }, "Depth : l'amplitude du balayage autour du retard choisi, de l'imperceptible à l'extrême.");
    describe ({ &stereo }, "Stereo : le décalage du LFO de droite par rapport à celui de gauche. À 0, l'effet est mono et centré ; à 180, les deux côtés balaient en sens opposés.");
    describe ({ &rate2 }, "Rate 2 : la vitesse du second LFO.");
    describe ({ &lfo2 }, "LFO 2 : la part du balayage confiée au second LFO. À 0, il ne fait rien ; au milieu, les deux se mêlent et le mouvement ne se répète plus.");
    describe ({ &sineButton, &triangleButton }, "La forme des LFO : sinus, ou triangle.");
    describe ({ &delay }, "Delay : le retard au centre du balayage. Court pour un flanger, plus long pour un chorus.");
    describe ({ &feedback }, "Feedback : ce qui est renvoyé dans la ligne. En positif, un son métallique et tranchant ; en négatif, la phase est inversée et le son se creuse, liquide.");
    describe ({ &cross }, "Cross : la part du feedback qui change de côté, de la gauche vers la droite et inversement.");
    describe ({ &mix }, "Mix : de l'entrée seule (0) à l'effet seul (100). À 50, les creux du flanger sont les plus profonds.");
    describe ({ &output }, "Out : le niveau de tout ce qui sort.");
    hoverTip.setInterceptsMouseClicks (false, false);
    hoverTip.setAlwaysOnTop (true);
    addChildComponent (hoverTip);

    // la barre « Nuit » à la place de l'ancien en-tête (ses boutons restent, cachés : la barre fait leur travail)
    addAndMakeVisible (bar);
    bar.onThemeChanged = [this] { themeSeen = -1; };
    for (auto* c : std::initializer_list<Component*> { &previousButton, &nextButton, &saveButton, &deleteButton, &presetBox, &presetNameEditor, &slotAButton, &slotBButton, &copyButton, &bypassButton })
        c->setVisible (false);

    licenseOverlay = std::make_unique<onirique::license::Overlay> ("MODBOX", processor.license);
    addAndMakeVisible (*licenseOverlay);
    bar.setLicenceAction ([this] { licenseOverlay->openPage(); });

    setResizable (true, true);
    setResizeLimits (1120, 620, 2200, 1250);
    // taille d'ouverture : la règle commune des plugins ONIRIQUE (ui/OniriqueWindowSize.h)
    const auto opening = onirique::window::openingSize ({}, "ONIRIQUE MODBOX", { 1240, 690 }, { 1120, 620 }, { 2200, 1250 });
    setSize (opening.x, opening.y);

    timerCallback();
    startTimerHz (30);
}

ModBoxEditor::~ModBoxEditor()
{
    onirique::window::rememberOnThisComputer ("ONIRIQUE MODBOX", getWidth(), getHeight());
    setLookAndFeel (nullptr);
}

Image ModBoxEditor::barSigil()
{
    return ImageCache::getFromMemory (BinaryData::sigil_png, BinaryData::sigil_pngSize);
}

//==============================================================================
void ModBoxEditor::refreshPresets()
{
    // What the two arrows step through: the presets the browser is narrowed to.
    presetNames = processor.getFilteredPresets();
}

void ModBoxEditor::stepPreset (int direction)
{
    if (presetNames.isEmpty())
        return;

    const auto count = presetNames.size();
    const auto current = presetNames.indexOf (processor.getPresetName());
    const auto next = current < 0 ? 0 : (current + direction + count) % count;

    processor.loadPreset (presetNames[next]);
}

void ModBoxEditor::beginSaving()
{
    const auto current = processor.getPresetName();

    presetNameEditor.setText ({}, dontSendNotification);
    presetNameEditor.setVisible (true);
    presetNameEditor.showEditor();

    // The name on show is there, selected: Enter keeps it, typing replaces
    // it, Escape gives up. A stock preset's name comes back with "(user)".
    if (auto* editor = presetNameEditor.getCurrentTextEditor())
    {
        // Where the menu wrote it: the same inset, on the middle line.
        editor->setBorder ({ 0, 13, 0, 30 });
        editor->setIndents (0, 0);
        editor->setJustification (Justification::centredLeft);
        editor->setText (current, false);
        editor->selectAll();
    }
}

void ModBoxEditor::deleteClicked()
{
    // Deleting is for good, so it takes two clicks: the first asks.
    if (deleteArmed == 0)
    {
        deleteArmed = 90;
        return;
    }

    deleteArmed = 0;
    processor.deleteUserPreset (processor.getPresetName());
    refreshPresets();
}

void ModBoxEditor::timerCallback()
{
    // la couleur de l'interface (menu ⋯, ou changée dans un autre plugin ONIRIQUE) : tout se redessine
    if (onirique::look::changedSince (themeSeen))
    {
        // les menus, champs et boutons reprennent la nouvelle couleur tout de suite
        if (auto* lf = dynamic_cast<onirique::theme::OniriqueLookAndFeel*> (&getLookAndFeel())) { lf->applyColours(); sendLookAndFeelChange(); }
        std::function<void (juce::Component&)> all = [&all] (juce::Component& k) { k.repaint(); for (auto* ch : k.getChildren()) all (*ch); };
        all (*this);
    }
    // What a preset, the other slot or the host may have changed under us.
    const auto name = processor.getPresetName();

    if (presetBox.getText() != name)
        presetBox.setText (name, dontSendNotification);

    if (browser.isVisible())
        browser.repaint();

    if (deleteArmed > 0)
        --deleteArmed;

    deleteButton.setEnabled (processor.isUserPreset (name));
    deleteButton.setButtonText (deleteArmed > 0 ? "SURE ?" : "DELETE");
    deleteButton.setToggleState (deleteArmed > 0, dontSendNotification);

    const auto slot = processor.getActiveSlot();

    slotAButton.setToggleState (slot == 0, dontSendNotification);
    slotBButton.setToggleState (slot == 1, dontSendNotification);
    copyButton.setButtonText (slot == 0 ? "A > B" : "B > A");

    // What counts for nothing as things stand is drawn fainter, or not at
    // all: the spread of a single voice, the stages of a circuit there is
    // none of, the rate of an LFO that is not used. Never under a hand that
    // is turning something: the row would move from under it.
    const auto analog = circuit.slider.getValue() > 0.0;

    for (auto* knob : { &drive, &drift, &noise })
        knob->setAlpha (analog ? 1.0f : 0.4f);

    cross.setAlpha (feedback.slider.getValue() != 0.0 ? 1.0f : 0.4f);

    if (! ModifierKeys::currentModifiers.isAnyMouseButtonDown())
    {
        const std::pair<Knob*, bool> optional[] = { { &spread, voices.slider.getValue() > 1.0 }, { &stages, analog },
                                                    { &rate2, lfo2.slider.getValue() > 0.0 } };
        auto changed = false;

        for (const auto& [knob, wanted] : optional)
            if (knob->isVisible() != wanted)
            {
                knob->setVisible (wanted);
                changed = true;
            }

        if (changed)
        {
            resized();
            repaint();
        }
    }

    sweep.repaint();
    updateHoverTip();

}

void ModBoxEditor::describe (std::initializer_list<Component*> components, const char* text)
{
    // The descriptions are written in French, accents and all.
    for (auto* c : components)
        described.push_back ({ c, String::fromUTF8 (text) });
}

void ModBoxEditor::updateHoverTip()
{
    const auto now = Time::getMillisecondCounter();
    const auto at = getMouseXYRelative();

    // Only while the pointer is over this window with no button held.
    auto* under = Desktop::getInstance().getMainMouseSource().getComponentUnderMouse();
    const auto here = under != nullptr && (under == this || isParentOf (under))
                      && ! ModifierKeys::currentModifiers.isAnyMouseButtonDown();

    int over = -1;

    // Nothing under the browser is being pointed at.
    if (here && ! browser.isVisible())
        for (int i = 0; i < (int) described.size(); ++i)
            if (auto* c = described[(size_t) i].component; c->isShowing() && getLocalArea (c, c->getLocalBounds()).contains (at))
                over = i;

    // Leaving the control takes the description away, and starts the wait
    // for the next one.
    if (over != resting)
    {
        resting = over;
        restingAt = at;
        restingSince = now;
        hoverTip.setVisible (false);
        return;
    }

    // Once it is there it stays for as long as the pointer is on the
    // control, moving or not.
    if (resting < 0 || hoverTip.isVisible())
        return;

    // Until then, any movement starts the two seconds again.
    if (at.getDistanceFrom (restingAt) > 3)
    {
        restingAt = at;
        restingSince = now;
        return;
    }

    if (now - restingSince < 2000)
        return;

    const auto& text = described[(size_t) resting].text;

    hoverTip.text = text;
    hoverTip.setBounds (getLookAndFeel().getTooltipBounds (text, at, getLocalBounds().reduced (6)));
    hoverTip.setVisible (true);
    hoverTip.toFront (false);
    hoverTip.repaint();
}

std::array<ModBoxEditor::Family, 4> ModBoxEditor::families()
{
    return { { { "Movement", { &delay, &cross, &stereo, &lfo2, &rate2 } },
               { "Voices", { &voices, &spread, &keep } },
               { "Circuit", { &circuit, &stages, &drive, &drift, &noise } },
               { "Texture", { &crush, &downsample, &distortion } } } };
}

void ModBoxEditor::paint (Graphics& g)
{
    sobre::backdrop (g, getLocalBounds().toFloat());

    const sobre::Sheet sheet (*this, kSheetWidth, kSheetHeight);
    Graphics::ScopedSaveState state (g);
    g.addTransform (sheet.transform());
    const auto dy = sheet.dy();

    sobre::write (g, "Shape", sheet.x (966.0f), 344.0f + dy, sobre::text (13.0f), sobre::ink, Justification::left);
    sobre::write (g, "Output", sheet.x (966.0f), 418.0f + dy, sobre::text (13.0f), sobre::ink, Justification::left);
    sobre::hline (g, 28.0f, sheet.width - 28.0f, 498.0f + dy);

    for (size_t i = 0; i < headings.size(); ++i)
    {
        sobre::write (g, headings[i].first, headings[i].second, 522.0f + dy, sobre::text (14.0f), sobre::dim, Justification::left);

        if (i > 0)
            sobre::vline (g, headings[i].second - 18.0f, 512.0f + dy, 664.0f + dy);
    }
}

void ModBoxEditor::resized()
{
    const sobre::Sheet sheet (*this, kSheetWidth, kSheetHeight);

    // la barre en haut, la pastille de licence à sa place dans la barre
    bar.setPillWidth (licenseOverlay != nullptr ? licenseOverlay->pillWidth() : 0);
    bar.place (sheet.scale, getLocalBounds());
    if (licenseOverlay != nullptr)
        licenseOverlay->fit (getLocalBounds(), sheet.scale, bar.getPillArea(), Justification::centredRight);

    // What the window has to spare in height goes to the curves.
    const auto dy = sheet.dy();
    sheet.put (sweep, 0.0f, 64.0f, sheet.width, 240.0f + dy);

    // The four that make the effect, large.
    Knob* const main[] = { &rate, &depth, &feedback, &mix };

    for (int i = 0; i < 4; ++i)
        main[i]->place (sheet, sheet.x (150.0f + 230.0f * (float) i), 400.0f + dy, 44.0f, 16.0f);

    const auto side = sheet.x (966.0f);
    sheet.put (sineButton, side, 358.0f + dy, 73.0f, 30.0f);
    sheet.put (triangleButton, side + 77.0f, 358.0f + dy, 73.0f, 30.0f);
    sheet.put (output, side, 430.0f + dy, 150.0f, 30.0f);
    sheet.put (autoGainButton, side + 160.0f, 430.0f + dy, 88.0f, 30.0f);

    // The rest by family, in one row: each takes the room of what it shows.
    constexpr float gap = 34.0f, margin = 30.0f;
    int shown = 0;

    for (const auto& family : families())
        for (auto* knob : family.knobs)
            shown += knob->isVisible() ? 1 : 0;

    const auto step = (sheet.width - 2.0f * margin - 3.0f * gap) / (float) jmax (1, shown);
    auto x = margin;
    headings.clear();

    for (const auto& family : families())
    {
        headings.push_back ({ family.name, x + 6.0f });

        for (auto* knob : family.knobs)
            if (knob->isVisible())
            {
                knob->place (sheet, x + step * 0.5f, 600.0f + dy, 22.0f);
                x += step;
            }

        x += gap;
    }

    // The browser lies over everything under the header.
    browser.setBounds (getLocalBounds().withTrimmedTop (roundToInt (52.0f * sheet.scale)).reduced (14, 12));
}

} // namespace onirique

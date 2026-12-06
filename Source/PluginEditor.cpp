#include "PluginEditor.h"
#include <map>

D70Editor::D70Editor (D70Processor& p)
    : AudioProcessorEditor (&p), processor (p),
      keyboard (p.keyboardState, juce::MidiKeyboardComponent::horizontalKeyboard)
{
    setLookAndFeel (&lookAndFeel);

    for (const auto& c : kPanelControls)
    {
        auto* s = faders.add (new juce::Slider (juce::Slider::LinearVertical, juce::Slider::NoTextBox));
        addAndMakeVisible (s);
        s->addMouseListener (this, false);
        if (faders.size() < 2 || faders.size() > 5)   // sliders 1-4 da Tone Palette sao tratados em syncPaletteSliders()
            attachments.add (new juce::AudioProcessorValueTreeState::SliderAttachment (p.apvts, c.id, *s));
        else
            s->setRange (0.0, 1.0, 0.0);

        auto* lbl = faderLabels.add (new juce::Label ({}, juce::String (c.name).toUpperCase()));
        lbl->setJustificationType (juce::Justification::centred);
        lbl->setFont (juce::FontOptions (8.0f, juce::Font::bold));
        lbl->setColour (juce::Label::textColourId, d70ui::kLegend);
        lbl->setInterceptsMouseClicks (false, false);
        addAndMakeVisible (lbl);
    }

    // ---- botoes do painel (sem texto; legendas desenhadas no fundo) ----
    for (auto* b : { &loadSyxButton, &loadSf2Button, &syxTonesButton, &syxPatchesButton, &syxPerfButton,
                     &prevButton, &nextButton, &holdButton, &panicButton })
    {
        b->setButtonText ({});
        addAndMakeVisible (b);
    }

    loadSyxButton.onClick = [this]
    {
        flash ("SYX: escolha um arquivo .syx");
        chooser = std::make_unique<juce::FileChooser> ("Escolha um arquivo .syx", juce::File{}, "*.syx");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [this] (const juce::FileChooser& fc)
        {
            if (fc.getResult().existsAsFile() && processor.sysexBank.loadFromFile (fc.getResult()))
            {
                refreshSysexLists();
                flash (juce::String (syxTones.size()) + " Tones " + juce::String (syxPatches.size()) + " Patches do .syx");
            }
        });
    };
    loadSf2Button.onClick = [this]
    {
        flash ("SF2: escolha um SoundFont (.sf2)");
        chooser = std::make_unique<juce::FileChooser> ("Escolha o SoundFont (.sf2)", juce::File{}, "*.sf2");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [this] (const juce::FileChooser& fc)
        {
            if (! fc.getResult().existsAsFile()) return;
            if (processor.loadSoundFont (fc.getResult())) { refreshPresetList(); flash ("SF2 carregado: " + juce::String (processor.getPresetNames().size()) + " tones"); }
            else flash ("Falha no SF2: " + processor.soundFont.getLastError());
        });
    };
    syxTonesButton.setEnabled (false);
    syxPatchesButton.setEnabled (false);
    syxPerfButton.setEnabled (false);
    syxTonesButton.onClick   = [this] { setMode (2, true); };   // F1
    syxPatchesButton.onClick = [this] { setMode (1, true); };   // F2
    syxPerfButton.onClick    = [this] { setMode (0, true); };   // F3
    refreshSysexLists(); // banco de fabrica embutido ja vem carregado

    prevButton.onClick  = [this] { processor.stepPreset (-1); refreshPresetList(); flash ("DEC: tone anterior"); };
    nextButton.onClick  = [this] { processor.stepPreset (+1); refreshPresetList(); flash ("INC: proximo tone"); };
    holdButton.setClickingTogglesState (true);
    holdButton.onClick  = [this] { processor.setHold (holdButton.getToggleState()); flash (holdButton.getToggleState() ? "F4: Hold ON" : "F4: Hold OFF"); };
    panicButton.onClick = [this] { processor.panic(); holdButton.setToggleState (false, juce::dontSendNotification); flash ("F5: Panic (all notes off)"); };

    // extras: USER, EXIT, cursor, modos, A/B, BANK, NUMBER
    addPanelButton ("", [this] { showCategoryMenu (panelBtns[0]); });                 // 0 USER
    addPanelButton ("", [this] { bootUntilMs = 0; flashUntilMs = 0; lastTouchedFader = -1; }); // 1 EXIT
    addPanelButton ("", [this] { processor.stepPreset (+1); refreshPresetList(); });  // 2 cima
    addPanelButton ("", [this] { processor.stepPreset (-1); refreshPresetList(); });  // 3 esquerda
    addPanelButton ("", [this] { processor.stepPreset (+1); refreshPresetList(); });  // 4 direita
    addPanelButton ("", [this] { processor.stepPreset (-1); refreshPresetList(); });  // 5 baixo
    addPanelButton ("", [this] { setMode (0, true); });                               // 6 PERFORMANCE
    addPanelButton ("", [this] { setMode (1, true); });                               // 7 PATCH
    addPanelButton ("", [this] { setMode (2, true); });                               // 8 TONE
    addPanelButton ("", [this] { abState = ! abState; flash (abState ? "Grupo B" : "Grupo A"); repaint(); }); // 9 A/B
    for (int i = 0; i < 8; ++i)
        addPanelButton ("", [this, i] { bankSel = i; flash ("BANK " + juce::String (i + 1) + "  (agora NUMBER 1-8)"); });
    for (int i = 0; i < 8; ++i)
        addPanelButton ("", [this, i] { applyListItem (bankSel * 8 + i); });

    // fontes de texto do visor (ocultas)
    lcdLine1 = D70Lcd::fit ("   Super LA Synthesizer  D-70 clone");
    lcdLine2 = D70Lcd::fit ("          Iniciando...");
    bootUntilMs = juce::Time::getMillisecondCounter() + 2500;
    lastFaderValues.assign ((size_t) faders.size(), -1.0f);
    startTimerHz (20);
    addChildComponent (currentToneLabel);
    addChildComponent (sf2StatusLabel);

    // Teclado de 76 teclas (E1 = nota 28 ate G7 = nota 103), teclas de marfim/pretas.
    keyboard.setAvailableRange (28, 103);
    keyboard.setLowestVisibleKey (28);
    keyboard.setScrollButtonsVisible (false);
    keyboard.setBlackNoteWidthProportion (0.56f);
    keyboard.setBlackNoteLengthProportion (0.60f);
    keyboard.setColour (juce::MidiKeyboardComponent::whiteNoteColourId, juce::Colour (0xffebe4c4));
    keyboard.setColour (juce::MidiKeyboardComponent::blackNoteColourId, juce::Colour (0xff131314));
    keyboard.setColour (juce::MidiKeyboardComponent::keySeparatorLineColourId, juce::Colour (0xff8d8a7c));
    keyboard.setColour (juce::MidiKeyboardComponent::mouseOverKeyOverlayColourId, juce::Colour (0x20ffffff));
    keyboard.setColour (juce::MidiKeyboardComponent::keyDownOverlayColourId, juce::Colour (0x604a6f5a));
    addAndMakeVisible (keyboard);
    lever.onChange = [this] (float bend, float mod)
    {
        processor.bendNorm.store (bend);
        leverMod = mod;
        processor.modNorm.store (juce::jmax (mod, (float) c1Slider.getValue()));
    };
    c1Slider.setRange (0.0, 1.0, 0.0);
    c1Slider.onValueChange = [this] { processor.modNorm.store (juce::jmax (leverMod, (float) c1Slider.getValue())); };
    addAndMakeVisible (lever);
    addAndMakeVisible (c1Slider);
    faderLabels[0]->setVisible (false);
    faderLabels[8]->setVisible (false);

    // Tone Palette: LEVEL PAN TUNING CUTOFF RESONANCE ATTACK RELEASE escolhem o que os sliders 1-4 editam
    // (um por Secao do Patch, como no D-70 real). Sem Patch (preset avulso): sliders = Cutoff/Reson/Attack/Release.
    {
        const int idx[7] = { 0, 1, 2, 3, 4, 5, 8 };
        for (int fn = 0; fn < 7; ++fn)
        {
            auto* b = paletteBtns.add (new juce::TextButton());
            b->setClickingTogglesState (true);
            b->setRadioGroupId (701);
            b->setToggleState (fn == paletteFn, juce::dontSendNotification);
            b->setComponentID ("P" + juce::String (idx[fn]));
            b->onClick = [this, fn]
            {
                paletteFn = fn; processor.paletteFnSel.store (fn);
                flash (paletteMode ? juce::String ("Palette: ") + D70Processor::paletteFnName (fn) + " (sliders 1-4)"
                                   : juce::String ("Palette: so com Patch carregado (F2)"));
            };
            addAndMakeVisible (b);
        }
        for (int i = 0; i < 4; ++i)
            faders[1 + i]->onValueChange = [this, i]
            {
                const float v = (float) faders[1 + i]->getValue();
                if (paletteMode) { if (i < processor.getNumEditableSections()) processor.setSectionParam (i, paletteFn, v); }
                else if (auto* p = processor.apvts.getParameter (kPanelControls[1 + i].id)) p->setValueNotifyingHost (v);
            };
    }

    // MODE EDIT: liga/desliga o motor de Tone (TVF/TVA/LFO reais do Tone). Desligado = som antigo (SF2 + faders).
    addAndMakeVisible (toneEngineButton);
    toneEngineButton.setClickingTogglesState (true);
    toneEngineButton.setToggleState (processor.toneEngine.load(), juce::dontSendNotification);
    toneEngineButton.onClick = [this]
    {
        processor.toneEngine.store (toneEngineButton.getToggleState());
        flash (toneEngineButton.getToggleState() ? "Motor de Tone ON (TVF/TVA/LFO do Tone)" : "Motor de Tone OFF (som simples)");
    };

    // PORTAMENTO (liga/desliga) + Value Dial (tempo)
    addAndMakeVisible (portaButton);
    portaButton.setClickingTogglesState (true);
    portaButton.onClick = [this]
    {
        processor.portaManual.store (portaButton.getToggleState());
        flash (portaButton.getToggleState() ? "Portamento ON  time " + juce::String (processor.portaManualTime.load()) : "Portamento OFF (usa o do Patch)");
    };
    addAndMakeVisible (dialArea);
    dialArea.onDelta = [this] (int d)
    {
        const int t = juce::jlimit (0, 127, processor.portaManualTime.load() + d);
        processor.portaManualTime.store (t);
        flash ("Portamento Time " + juce::String (t) + (processor.portaManual.load() ? "" : "  (botao PORTAMENTO desligado)"));
    };

    // INT/CARD, COMMAND, WRITE, ENTER: presentes no original, sem funcao neste clone
    for (const char* n : { "INT/CARD", "COMMAND", "WRITE", "ENTER" })
        addPanelButton ("", [this, n]
        {
            if (juce::String (n) != "WRITE") { flash (juce::String (n) + ": sem funcao neste clone"); return; }
            // WRITE: exporta o banco .syx carregado (memoria do D-70: Tones, Patches, Performances, Rhythm)
            if (processor.sysexBank.numMessages() == 0) { flash ("WRITE: nenhum .syx carregado"); return; }
            chooser = std::make_unique<juce::FileChooser> ("Salvar banco .syx", juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("D70 export.syx"), "*.syx");
            chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting,
                                  [this] (const juce::FileChooser& fc)
            {
                auto f = fc.getResult();
                if (f == juce::File()) return;
                if (! f.hasFileExtension ("syx")) f = f.withFileExtension ("syx");
                juce::TemporaryFile tmp (f);
                bool ok = false;
                if (auto os = tmp.getFile().createOutputStream())
                {
                    for (const auto& m : processor.sysexBank.getMessages()) os->write (m.data(), m.size());
                    os->flush(); ok = os->getStatus().wasOk();
                    os.reset();
                    ok = ok && tmp.overwriteTargetFileWithTemporary();
                }
                flash (ok ? "WRITE: salvo " + f.getFileName() : "WRITE: falhou ao salvar");
            });
        });

    refreshPresetList();

    setSize (1480, 470);
    glContext.setRenderer (this);
    glContext.attachTo (*this);
}

D70Editor::~D70Editor() { stopTimer(); setLookAndFeel (nullptr); glContext.detach(); }

juce::TextButton* D70Editor::addPanelButton (const juce::String&, std::function<void()> fn)
{
    auto* b = panelBtns.add (new juce::TextButton());
    b->onClick = std::move (fn);
    addAndMakeVisible (b);
    return b;
}

void D70Editor::setMode (int m, bool openList)
{
    mode = m;
    repaint (layout.panel);
    if (! openList) return;
    juce::Component* anchor = m == 0 ? (juce::Component*) &syxPerfButton : m == 1 ? (juce::Component*) &syxPatchesButton : (juce::Component*) &syxTonesButton;
    (void) anchor;
    if (m == 0) showSysexPerfList(); else if (m == 1) showSysexPatchList(); else showSysexToneList();
}

void D70Editor::applyListItem (int idx)
{
    auto done = [this] { currentToneLabel.setText ("[.syx] " + processor.lastAppliedSysexToneName, juce::dontSendNotification); };
    if (mode == 0 && idx < (int) syxPerfs.size())        { processor.applySysexPerformance (syxPerfs[(size_t) idx]); done(); }
    else if (mode == 1 && idx < (int) syxPatches.size()) { processor.applySysexPatch (syxPatches[(size_t) idx]);     done(); }
    else if (mode == 2 && idx < (int) syxTones.size())   { processor.applySysexTone (syxTones[(size_t) idx]);        done(); }
    else flash ("Sem item " + juce::String (idx + 1) + " neste modo");
}

void D70Editor::showCategoryMenu (juce::Component* anchor)
{
    juce::PopupMenu menu;
    int id = 1;
    std::vector<int> ids;
    const auto& presets = processor.soundFont.getPresets();
    for (auto& cat : toneCategoryOrder())
    {
        auto it = categoryIndex.find (cat);
        if (it == categoryIndex.end() || it->second.empty()) continue;
        juce::PopupMenu sub;
        for (int idx : it->second)
            sub.addItem (idx + 1, presets[(size_t) idx].name.trim(), true, idx == processor.getCurrentPresetIndex());
        menu.addSubMenu (cat + " (" + juce::String (it->second.size()) + ")", sub);
        ++id;
    }
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (anchor), [this] (int result)
    {
        if (result > 0)
        {
            processor.setCurrentPresetByIndex (result - 1);
            currentToneLabel.setText (processor.getPresetNames()[result - 1], juce::dontSendNotification);
        }
    });
}

void D70Editor::mouseDown (const juce::MouseEvent& e)
{
    if (! e.mods.isPopupMenu()) return;
    for (int i = 0; i < faders.size(); ++i)
        if (e.eventComponent == faders[i])
        {
            juce::PopupMenu m;
            const int cc = processor.ccFor (i);
            m.addItem (1, "MIDI Learn: " + juce::String (kPanelControls[i].name) + " (CC" + juce::String (cc) + ")");
            m.addItem (2, "Voltar ao CC padrao (CC" + juce::String (kPanelControls[i].defaultCC) + ")", processor.learnedCC[i] >= 0);
            m.showMenuAsync (juce::PopupMenu::Options(), [this, i] (int r)
            {
                if (r == 1) { processor.learnTarget.store (i); flash ("LEARN: mexa um controle MIDI..."); }
                else if (r == 2) { processor.learnedCC[i] = -1; flash ("CC padrao restaurado"); }
            });
            return;
        }
}

juce::String D70Editor::faderName (int i) const
{
    if (paletteMode && i >= 1 && i <= 4) return juce::String (D70Processor::paletteFnName (paletteFn)) + " " + juce::String (i);
    return kPanelControls[i].name;
}

void D70Editor::syncPaletteSliders()
{
    const int n = processor.getNumEditableSections();
    paletteMode = n > 0;
    for (int i = 0; i < 4; ++i)
    {
        auto& sl = *faders[1 + i];
        sl.setEnabled (! paletteMode || i < n);
        faderLabels[1 + i]->setText (paletteMode ? juce::String (D70Processor::paletteFnName (paletteFn)).toUpperCase()
                                                 : juce::String (kPanelControls[1 + i].name).toUpperCase(), juce::dontSendNotification);
        if (sl.isMouseButtonDown()) continue;
        float v = 0.0f;
        if (paletteMode) v = i < n ? processor.getSectionParam (i, paletteFn) : 0.0f;
        else if (auto* p = processor.apvts.getParameter (kPanelControls[1 + i].id)) v = p->getValue();
        if (std::abs ((float) sl.getValue() - v) > 1.0e-4f)
        {
            sl.setValue (v, juce::dontSendNotification);
            lastFaderValues[(size_t) (1 + i)] = v; // mudanca vinda do Patch/preset nao conta como "mexeu no fader"
        }
    }
}

void D70Editor::timerCallback()
{
    const auto now = juce::Time::getMillisecondCounter();
    syncPaletteSliders();
    if (keyboard.getMidiChannel() != processor.keyboardChannel.load()) { keyboard.setMidiChannel (processor.keyboardChannel.load()); }

    for (int i = 0; i < faders.size(); ++i)
    {
        const float v = (float) faders[i]->getValue();
        auto& last = lastFaderValues[(size_t) i];
        if (last >= 0.0f && std::abs (v - last) > 1.0e-4f) { lastTouchedFader = i; touchedAtMs = now; }
        last = v;
    }

    juce::String l1, l2;
    if (now < bootUntilMs)
    {
        l1 = "   Super LA Synthesizer  D-70 clone";
        l2 = processor.getPresetNames().isEmpty() ? "  Carregue um .sf2 (botao SF2)" : "          Ready";
    }
    else
    {
        l1 = currentToneLabel.getText().replace ("[.syx] ", "Pc ");
        if (l1.isEmpty()) l1 = "(nenhum tone selecionado)";

        if (now < flashUntilMs)
            l2 = flashMsg;
        else if (lastTouchedFader >= 0 && now - touchedAtMs < 1800)
        {
            auto& sl = *faders[lastTouchedFader];
            const double lo = sl.getMinimum(), hi = sl.getMaximum();
            const double norm = hi > lo ? (sl.getValue() - lo) / (hi - lo) : 0.0;
            const int bars = juce::jlimit (0, 20, (int) std::lround (norm * 20.0));
            l2 = faderName (lastTouchedFader).paddedRight (' ', 10)
                 + "[" + juce::String::repeatedString ("#", bars) + juce::String::repeatedString ("-", 20 - bars) + "] "
                 + juce::String ((int) std::lround (norm * 127.0));
        }
        else
        {
            auto val = [this] (int idx) { auto& sl = *faders[idx]; const double lo = sl.getMinimum(), hi = sl.getMaximum();
                                          return (int) std::lround ((hi > lo ? (sl.getValue() - lo) / (hi - lo) : 0.0) * 127.0); };
            if (paletteMode)
            {
                const int n = processor.getNumEditableSections();
                l2 = juce::String (D70Processor::paletteFnName (paletteFn)).paddedRight (' ', 8);
                for (int i = 0; i < 4; ++i)
                    l2 += juce::String (i + 1) + ":" + (i < n ? juce::String (val (1 + i)).paddedLeft (' ', 3) : juce::String ("---")) + " ";
            }
            else
                l2 = "Cut " + juce::String (val (1)) + " Res " + juce::String (val (2))
                   + " Atk " + juce::String (val (3)) + " Rel " + juce::String (val (4));
            if (processor.isHoldOn()) l2 = l2.paddedRight (' ', 33) + "Hold";
        }
    }
    l1 = D70Lcd::fit (l1); l2 = D70Lcd::fit (l2);
    if (l1 != lcdLine1 || l2 != lcdLine2)
    {
        lcdLine1 = l1; lcdLine2 = l2;
        repaint (layout.lcdBezel.expanded (6));
    }
}

void D70Editor::renderOpenGL()
{
    juce::OpenGLHelpers::clear (juce::Colour (0xff0b0b0d));
}

void D70Editor::paint (juce::Graphics& g)
{
    d70ui::State st;
    st.mode = mode; st.ab = abState; st.hold = processor.isHoldOn();
    st.line1 = lcdLine1; st.line2 = lcdLine2;
    d70ui::paintBackground (g, layout, st);
}

void D70Editor::resized()
{
    layout = d70ui::Layout::make (getWidth(), getHeight());
    lcdPanelBounds = layout.lcdGlass;
    const auto& L = layout;

    // sliders: 0 volume, 1-4 Tone Palette, 5-7 Level/Effect
    faders[0]->setBounds (L.volume);
    for (int i = 0; i < 4; ++i) faders[1 + i]->setBounds (L.palSlider[i]);
    for (int i = 0; i < 3; ++i) faders[5 + i]->setBounds (L.fxSlider[i]);
    for (int i = 1; i < 8; ++i)
    {
        auto sb = faders[i]->getBounds();
        faderLabels[i]->setBounds (sb.getX() - 6, 184, sb.getWidth() + 12, 12);
    }
    
    currentToneLabel.setBounds (L.lcdGlass);
    sf2StatusLabel.setBounds (L.lcdGlass);

    // botoes nomeados -> posicoes do painel
    syxTonesButton.setBounds   (L.softBtn[1]);   // F1
    syxPatchesButton.setBounds (L.softBtn[2]);   // F2
    syxPerfButton.setBounds    (L.softBtn[3]);   // F3
    holdButton.setBounds       (L.softBtn[4]);   // F4
    panicButton.setBounds      (L.softBtn[5]);   // F5
    loadSf2Button.setBounds    (L.sfBtn);        // SF2
    loadSyxButton.setBounds    (L.syxBtn);       // SYX
    prevButton.setBounds       (L.decBtn);
    nextButton.setBounds       (L.incBtn);

    panelBtns[0]->setBounds (L.softBtn[0]);      // USER
    panelBtns[1]->setBounds (L.softBtn[6]);      // EXIT
    for (int i = 0; i < 4; ++i) { panelBtns[2 + i]->setBounds (L.cursorBtn[i]); panelBtns[2 + i]->setComponentID (juce::String::charToString ("^<>v"[i])); }
    for (int i = 0; i < 3; ++i) panelBtns[6 + i]->setBounds (L.modeBtn[i]);
    for (int i = 0; i < 5; ++i) panelBtns[i == 0 ? 9 : 26 + i - 1]->setBounds (L.topBtn[i]);
    for (int i = 0; i < 8; ++i) { panelBtns[10 + i]->setBounds (L.bankBtn[i]); panelBtns[18 + i]->setBounds (L.numBtn[i]); }

    // categorias: faixa horizontal abaixo do painel
    if (! categoryButtons.isEmpty())
    {
        const int n = categoryButtons.size(), gap = 3;
        const int cw = (L.categoryStrip.getWidth() - (n - 1) * gap) / n;
        for (int i = 0; i < n; ++i)
            categoryButtons[i]->setBounds (L.categoryStrip.getX() + i * (cw + gap), L.categoryStrip.getY(), cw, L.categoryStrip.getHeight());
    }

    {
        const int idx[7] = { 0, 1, 2, 3, 4, 5, 8 };
        for (int fn = 0; fn < 7; ++fn) paletteBtns[fn]->setBounds (L.palBtn[idx[fn]]);
    }
    portaButton.setBounds (L.palBtn[7]);
    toneEngineButton.setBounds (L.palBtn[10]);
    dialArea.setBounds (L.dial);
    c1Slider.setBounds (L.c1);
    faders[8]->setBounds (L.brightness);
    lever.setBounds (L.lever);
    keyboard.setBounds (L.keyboard);
    keyboard.setKeyWidth ((float) keyboard.getWidth() / 45.0f); // 45 teclas brancas em 76 teclas (E1-G7)
}

void D70Editor::refreshPresetList()
{
    const auto idx = processor.getCurrentPresetIndex();
    const auto names = processor.getPresetNames();
    currentToneLabel.setText (idx >= 0 && idx < names.size() ? names[idx] : "(nenhum tone selecionado)",
                              juce::dontSendNotification);

    sf2StatusLabel.setText (
        processor.getLoadedSoundFontPath().isNotEmpty()
            ? "SoundFont: " + processor.getLoadedSoundFontPath() + "  (" + juce::String (names.size()) + " tones)"
            : "Nenhum SoundFont carregado. Use \"Carregar .sf2\".",
        juce::dontSendNotification);

    // Reclassifica os tones por categoria de instrumento e recria os botoes.
    categoryIndex.clear();
    const auto& presets = processor.soundFont.getPresets();
    for (int i = 0; i < (int) presets.size(); ++i)
        categoryIndex[categorizeToneName (presets[(size_t) i].name)].push_back (i);

    categoryButtons.clear();
    for (auto& cat : toneCategoryOrder())
    {
        auto it = categoryIndex.find (cat);
        if (it == categoryIndex.end() || it->second.empty()) continue;

        auto* b = categoryButtons.add (new juce::TextButton (cat + " (" + juce::String (it->second.size()) + ")"));
        addAndMakeVisible (b);
        b->onClick = [this, cat, btn = b] { showToneListForCategory (cat, btn); };
    }

    resized();
}

void D70Editor::showSysexToneList()
{
    if (syxTones.empty()) return;

    juce::PopupMenu menu;
    for (int i = 0; i < (int) syxTones.size(); ++i)
    {
        const auto& t = syxTones[(size_t) i];
        menu.addItem (i + 1, t.bank + " #" + juce::String (t.slot + 1) + "  " + t.name);
    }

    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&syxTonesButton),
                        [this] (int result)
    {
        if (result <= 0) return;
        const auto& t = syxTones[(size_t) (result - 1)];
        processor.applySysexTone (t);
        currentToneLabel.setText ("[.syx] " + processor.lastAppliedSysexToneName, juce::dontSendNotification);
    });
}

void D70Editor::showSysexPatchList()
{
    if (syxPatches.empty()) return;

    juce::PopupMenu menu;
    for (int i = 0; i < (int) syxPatches.size(); ++i)
    {
        const auto& p = syxPatches[(size_t) i];
        menu.addItem (i + 1, p.bank + " #" + juce::String (p.slot + 1) + "  " + p.name);
    }

    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&syxPatchesButton),
                        [this] (int result)
    {
        if (result <= 0) return;
        const auto& p = syxPatches[(size_t) (result - 1)];
        processor.applySysexPatch (p);
        currentToneLabel.setText ("[.syx] " + processor.lastAppliedSysexToneName, juce::dontSendNotification);
    });
}

void D70Editor::refreshSysexLists()
{
    syxTones = processor.parseSysexTones();
    syxPatches = processor.parseSysexPatches();
    syxPerfs = processor.parseSysexPerformances();
    syxTonesButton.setEnabled (! syxTones.empty());
    syxPatchesButton.setEnabled (! syxPatches.empty());
    syxPerfButton.setEnabled (! syxPerfs.empty());
}

void D70Editor::showSysexPerfList()
{
    if (syxPerfs.empty()) return;

    juce::PopupMenu menu;
    for (int i = 0; i < (int) syxPerfs.size(); ++i)
        menu.addItem (i + 1, "Perf " + juce::String (syxPerfs[(size_t) i].slot + 1) + "  " + syxPerfs[(size_t) i].name);

    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&syxPerfButton),
                        [this] (int result)
    {
        if (result <= 0) return;
        processor.applySysexPerformance (syxPerfs[(size_t) (result - 1)]);
        currentToneLabel.setText ("[.syx] " + processor.lastAppliedSysexToneName, juce::dontSendNotification);
    });
}

void D70Editor::showToneListForCategory (const juce::String& category, juce::Component* anchor)
{
    auto it = categoryIndex.find (category);
    if (it == categoryIndex.end()) return;

    const auto& presets = processor.soundFont.getPresets();
    juce::PopupMenu menu;
    for (int idx : it->second)
        menu.addItem (idx + 1, presets[(size_t) idx].name.trim(), true, idx == processor.getCurrentPresetIndex());

    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (anchor),
                        [this] (int result)
    {
        if (result > 0)
        {
            processor.setCurrentPresetByIndex (result - 1);
            currentToneLabel.setText (processor.getPresetNames()[result - 1], juce::dontSendNotification);
        }
    });
}

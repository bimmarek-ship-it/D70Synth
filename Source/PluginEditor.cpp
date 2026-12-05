#include "PluginEditor.h"
#include <map>

D70Editor::D70Editor (D70Processor& p)
    : AudioProcessorEditor (&p), processor (p),
      keyboard (p.keyboardState, juce::MidiKeyboardComponent::horizontalKeyboard)
{
    setLookAndFeel (&lookAndFeel);

    for (const auto& c : kPanelControls)
    {
        auto* s = faders.add (new juce::Slider (juce::Slider::LinearVertical, juce::Slider::TextBoxBelow));
        s->setTextBoxStyle (juce::Slider::TextBoxBelow, false, 44, 14);
        s->setColour (juce::Slider::textBoxTextColourId, juce::Colour (0xffb7c9b9));
        s->setColour (juce::Slider::textBoxBackgroundColourId, juce::Colour (0xff101211));
        s->setColour (juce::Slider::textBoxOutlineColourId, juce::Colour (0xff3a3b40));
        addAndMakeVisible (s);
        attachments.add (new juce::AudioProcessorValueTreeState::SliderAttachment (p.apvts, c.id, *s));

        auto* lbl = faderLabels.add (new juce::Label ({}, juce::String (c.name).toUpperCase()));
        lbl->setJustificationType (juce::Justification::centred);
        lbl->setFont (juce::FontOptions (11.0f, juce::Font::bold));
        lbl->setColour (juce::Label::textColourId, juce::Colour (0xffcfcac0));
        addAndMakeVisible (lbl);
    }

    addAndMakeVisible (loadSyxButton);
    loadSyxButton.onClick = [this]
    {
        chooser = std::make_unique<juce::FileChooser> ("Escolha um arquivo .syx", juce::File{}, "*.syx");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [this] (const juce::FileChooser& fc)
        {
            if (fc.getResult().existsAsFile() && processor.sysexBank.loadFromFile (fc.getResult()))
            {
                refreshSysexLists();
                sf2StatusLabel.setText (
                    (syxTones.empty() && syxPatches.empty())
                        ? "Nenhum Tone/Patch reconhecido no .syx."
                        : juce::String (syxTones.size()) + " Tones e " + juce::String (syxPatches.size())
                              + " Patches reais decodificados do .syx.",
                    juce::dontSendNotification);
            }
        });
    };

    addAndMakeVisible (syxTonesButton);
    syxTonesButton.setEnabled (false);
    syxTonesButton.onClick = [this] { showSysexToneList(); };

    addAndMakeVisible (syxPatchesButton);
    syxPatchesButton.setEnabled (false);
    syxPatchesButton.onClick = [this] { showSysexPatchList(); };
    addAndMakeVisible (syxPerfButton);
    syxPerfButton.setEnabled (false);
    syxPerfButton.onClick = [this] { showSysexPerfList(); };
    refreshSysexLists(); // banco de fabrica embutido ja vem carregado

    addAndMakeVisible (loadSf2Button);
    loadSf2Button.onClick = [this]
    {
        chooser = std::make_unique<juce::FileChooser> ("Escolha o SoundFont (.sf2)", juce::File{}, "*.sf2");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [this] (const juce::FileChooser& fc)
        {
            if (fc.getResult().existsAsFile() && processor.loadSoundFont (fc.getResult()))
                refreshPresetList();
        });
    };

    // "Tela LCD" retroiluminada mostrando o tone atual (como no visor do D-70 real).
    lcdLine1 = D70Lcd::fit ("   Super LA Synthesizer  D-70 clone");
    lcdLine2 = D70Lcd::fit ("          Iniciando...");
    bootUntilMs = juce::Time::getMillisecondCounter() + 2500;
    lastFaderValues.assign ((size_t) faders.size(), -1.0f);
    startTimerHz (20);
    addChildComponent (currentToneLabel);
    currentToneLabel.setJustificationType (juce::Justification::centredLeft);
    // LCD do D-70 real: fundo verde-amarelado palido, caracteres escuros.
    currentToneLabel.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 17.0f, juce::Font::bold));
    currentToneLabel.setColour (juce::Label::textColourId, juce::Colour (0xff1d2410));
    currentToneLabel.setColour (juce::Label::backgroundColourId, juce::Colours::transparentBlack);

    addChildComponent (sf2StatusLabel);
    sf2StatusLabel.setJustificationType (juce::Justification::centredLeft);
    sf2StatusLabel.setFont (juce::FontOptions (10.0f));
    sf2StatusLabel.setColour (juce::Label::textColourId, juce::Colour (0xff3b4526));

    // Teclado de 76 teclas (E1 = nota 28 ate G7 = nota 103), teclas de marfim/pretas.
    keyboard.setAvailableRange (28, 103);
    keyboard.setLowestVisibleKey (28);
    keyboard.setScrollButtonsVisible (false);
    keyboard.setColour (juce::MidiKeyboardComponent::whiteNoteColourId, juce::Colour (0xffe6e1cc));
    keyboard.setColour (juce::MidiKeyboardComponent::blackNoteColourId, juce::Colour (0xff131314));
    keyboard.setColour (juce::MidiKeyboardComponent::keySeparatorLineColourId, juce::Colour (0xff8d8a7c));
    keyboard.setColour (juce::MidiKeyboardComponent::mouseOverKeyOverlayColourId, juce::Colour (0x20ffffff));
    keyboard.setColour (juce::MidiKeyboardComponent::keyDownOverlayColourId, juce::Colour (0x604a6f5a));
    addAndMakeVisible (keyboard);
    for (auto* b : { &prevButton, &nextButton, &holdButton, &panicButton }) addAndMakeVisible (b);
    prevButton.onClick  = [this] { processor.stepPreset (-1); refreshPresetList(); };
    nextButton.onClick  = [this] { processor.stepPreset (+1); refreshPresetList(); };
    holdButton.setClickingTogglesState (true);
    holdButton.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xff4a8f5e));
    holdButton.onClick  = [this] { processor.setHold (holdButton.getToggleState()); };
    panicButton.onClick = [this] { processor.panic(); holdButton.setToggleState (false, juce::dontSendNotification); };
    bender.springs = true;
    bender.onChange = [this] (float v) { processor.bendNorm.store (v); };
    modWheel.springs = false;
    modWheel.onChange = [this] (float v) { processor.modNorm.store (v); };
    addAndMakeVisible (bender);
    addAndMakeVisible (modWheel);

    refreshPresetList();

    setSize (1180, 470);
    glContext.setRenderer (this);
    glContext.attachTo (*this);
}

D70Editor::~D70Editor() { stopTimer(); setLookAndFeel (nullptr); glContext.detach(); }

void D70Editor::timerCallback()
{
    const auto now = juce::Time::getMillisecondCounter();

    // detecta qual fader mexeu (por mouse, MIDI CC ou automacao)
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
        l2 = processor.getPresetNames().isEmpty() ? "  Carregue um .sf2 para tocar" : "          Ready";
        
    }
    else
    {
        l1 = currentToneLabel.getText().replace ("[.syx] ", "Pc ");
        if (l1.isEmpty()) l1 = "(nenhum tone selecionado)";

        if (lastTouchedFader >= 0 && now - touchedAtMs < 1800)
        {
            auto& sl = *faders[lastTouchedFader];
            const double lo = sl.getMinimum(), hi = sl.getMaximum();
            const double norm = hi > lo ? (sl.getValue() - lo) / (hi - lo) : 0.0;
            const int bars = juce::jlimit (0, 20, (int) std::lround (norm * 20.0));
            l2 = juce::String (kPanelControls[lastTouchedFader].name).paddedRight (' ', 10)
                 + "[" + juce::String::repeatedString ("#", bars) + juce::String::repeatedString ("-", 20 - bars) + "] "
                 + juce::String ((int) std::lround (norm * 127.0));
        }
        else
        {
            // linha 2: valores dos 4 faders da Tone Palette (como a tela de Palette do original)
            auto val = [this] (int idx) { auto& sl = *faders[idx]; const double lo = sl.getMinimum(), hi = sl.getMaximum();
                                          return (int) std::lround ((hi > lo ? (sl.getValue() - lo) / (hi - lo) : 0.0) * 127.0); };
            l2 = "Cut " + juce::String (val (1)) + " Res " + juce::String (val (2))
               + " Atk " + juce::String (val (3)) + " Rel " + juce::String (val (4));
            if (processor.isHoldOn()) l2 = l2.paddedRight (' ', 33) + "Hold";
        }
    }
    l1 = D70Lcd::fit (l1); l2 = D70Lcd::fit (l2);
    if (l1 != lcdLine1 || l2 != lcdLine2)
    {
        lcdLine1 = l1; lcdLine2 = l2;
        repaint (lcdPanelBounds.expanded (6));
    }
}

void D70Editor::renderOpenGL()
{
    juce::OpenGLHelpers::clear (juce::Colour (0xff1a1a1c));
}

namespace
{
    // Corpo fosco quase monocromatico (preto/cinza-chumbo), como na foto real do D-70 —
    // nada de brilho/metal escovado colorido.
    void paintBody (juce::Graphics& g, juce::Rectangle<int> area)
    {
        juce::ColourGradient grad (juce::Colour (0xff262729), area.getX(), area.getY(),
                                   juce::Colour (0xff131415), area.getX(), area.getBottom(), false);
        grad.addColour (0.5, juce::Colour (0xff1c1d1f));
        g.setGradientFill (grad);
        g.fillRect (area);
        // bisel 3D: luz no topo/esquerda, sombra embaixo/direita
        g.setColour (juce::Colours::white.withAlpha (0.16f));
        g.drawLine ((float) area.getX(), area.getY() + 0.5f, (float) area.getRight(), area.getY() + 0.5f, 1.5f);
        g.setColour (juce::Colours::white.withAlpha (0.06f));
        g.drawLine (area.getX() + 0.5f, (float) area.getY(), area.getX() + 0.5f, (float) area.getBottom(), 1.0f);
        g.setColour (juce::Colours::black.withAlpha (0.7f));
        g.drawLine ((float) area.getX(), area.getBottom() - 0.5f, (float) area.getRight(), area.getBottom() - 0.5f, 2.0f);
        // faixa inclinada na frente do painel (face frontal do chassi)
        auto lip = area.removeFromBottom (6).toFloat();
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff2b2c2f), 0, lip.getY(),
                                                 juce::Colour (0xff09090a), 0, lip.getBottom(), false));
        g.fillRect (lip);
    }

    // Painel "encaixado" (recuado), como a moldura dos faders/LCD no hardware.
    void paintRecessedPanel (juce::Graphics& g, juce::Rectangle<float> r)
    {
        g.setColour (juce::Colour (0xff101112));
        g.fillRoundedRectangle (r, 5.0f);
        g.setColour (juce::Colours::black);
        g.drawRoundedRectangle (r, 5.0f, 1.5f);
        // sombra interna (parte de cima mais escura = profundidade)
        g.setGradientFill (juce::ColourGradient (juce::Colours::black.withAlpha (0.65f), 0, r.getY(),
                                                 juce::Colours::transparentBlack, 0, r.getY() + 12.0f, false));
        g.fillRoundedRectangle (r.reduced (1.5f), 4.0f);
        // aresta clara embaixo (luz batendo na borda do recorte)
        g.setColour (juce::Colours::white.withAlpha (0.14f));
        g.drawLine (r.getX() + 4, r.getBottom() + 0.5f, r.getRight() - 4, r.getBottom() + 0.5f, 1.0f);
    }

    // Dial grande decorativo (estetico, como o Value Dial preto do D-70 real).
    void paintValueDial (juce::Graphics& g, juce::Rectangle<float> r)
    {
        // sombra projetada
        g.setColour (juce::Colours::black.withAlpha (0.55f));
        g.fillEllipse (r.translated (3.0f, 5.0f).expanded (1.0f));
        // base (lateral do cilindro)
        g.setColour (juce::Colour (0xff060607));
        g.fillEllipse (r);
        // topo do dial, ligeiramente menor e deslocado para cima (altura)
        auto top = r.reduced (3.0f).translated (0.0f, -2.0f);
        juce::ColourGradient grad (juce::Colour (0xff4a4b4f), top.getX(), top.getY(),
                                   juce::Colour (0xff0e0e10), top.getRight(), top.getBottom(), false);
        g.setGradientFill (grad);
        g.fillEllipse (top);
        // serrilhado na borda
        g.setColour (juce::Colours::white.withAlpha (0.07f));
        for (int i = 0; i < 48; ++i)
        {
            const float a = juce::MathConstants<float>::twoPi * (float) i / 48.0f;
            const auto c = top.getCentre();
            const float rr = top.getWidth() * 0.5f;
            g.drawLine (c.x + std::cos (a) * rr * 0.88f, c.y + std::sin (a) * rr * 0.88f,
                        c.x + std::cos (a) * rr,         c.y + std::sin (a) * rr, 1.0f);
        }
        // brilho especular
        g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.22f), top.getX() + top.getWidth() * 0.3f, top.getY() + top.getHeight() * 0.2f,
                                                 juce::Colours::transparentWhite, top.getCentreX(), top.getCentreY(), true));
        g.fillEllipse (top.reduced (6.0f));
        g.setColour (juce::Colours::black);
        g.drawEllipse (r, 1.5f);

        const auto centre = r.getCentre();
        const float radius = r.getWidth() * 0.5f;
        g.setColour (juce::Colour (0xffcfcac0));
        juce::Path notch;
        notch.addRoundedRectangle (centre.x - 2.0f, r.getY() + radius * 0.22f, 4.0f, radius * 0.4f, 2.0f);
        g.fillPath (notch);
    }
}

void D70Editor::paint (juce::Graphics& g)
{
    // Fundo geral escuro (a "caixa" do teclado) e faixa do painel superior.
    g.fillAll (juce::Colour (0xff0d0d0e));
    paintBody (g, panelBounds);
    g.setColour (juce::Colours::black);
    g.drawRect (panelBounds, 1);

    // Logo no canto superior esquerdo, como no painel real.
    g.setColour (juce::Colour (0xffb9b6ae));
    g.setFont (juce::FontOptions (13.0f, juce::Font::bold));
    g.drawText ("Roland", 16, 8, 90, 16, juce::Justification::left);
    g.setColour (juce::Colour (0xfff0eee8));
    g.setFont (juce::FontOptions (26.0f, juce::Font::bold));
    g.drawText ("D-70", 16, 24, 100, 30, juce::Justification::left);
    g.setColour (juce::Colour (0xff9b9890));
    g.setFont (juce::FontOptions (9.0f, juce::Font::bold));
    g.drawText ("SUPER LA", 16, 56, 90, 12, juce::Justification::left);
    g.drawText ("SYNTHESIZER", 16, 67, 100, 12, juce::Justification::left);

    // Secao "TONE PALETTE" (4 sliders) e "EFFECT/LEVEL" (3 sliders extras).
    paintRecessedPanel (g, palettePanelBounds.toFloat());
    paintRecessedPanel (g, fxPanelBounds.toFloat());
    g.setColour (juce::Colour (0xff8f8c84));
    g.setFont (juce::FontOptions (9.0f, juce::Font::bold));
    g.drawText ("TONE PALETTE", palettePanelBounds.getX(), palettePanelBounds.getY() - 12,
                palettePanelBounds.getWidth(), 11, juce::Justification::centred);
    g.drawText ("LEVEL / EFFECT", fxPanelBounds.getX(), fxPanelBounds.getY() - 12,
                fxPanelBounds.getWidth(), 11, juce::Justification::centred);

    // LCD verde-amarelado palido com moldura preta (como o visor da foto real).
    {
        auto lcd = lcdPanelBounds.toFloat();
        g.setColour (juce::Colours::black);
        g.fillRoundedRectangle (lcd.expanded (4.0f), 3.0f);
        juce::ColourGradient lg (juce::Colour (0xffc4d37e), lcd.getX(), lcd.getY(),
                                 juce::Colour (0xffa7ba5f), lcd.getX(), lcd.getBottom(), false);
        g.setGradientFill (lg);
        g.fillRect (lcd);
        // sombra interna do visor (vidro afundado na moldura)
        g.setGradientFill (juce::ColourGradient (juce::Colours::black.withAlpha (0.45f), 0, lcd.getY(),
                                                 juce::Colours::transparentBlack, 0, lcd.getY() + 14.0f, false));
        g.fillRect (lcd);
        // reflexo diagonal do vidro
        juce::Path glare;
        glare.addTriangle (lcd.getX(), lcd.getY(), lcd.getX() + lcd.getWidth() * 0.55f, lcd.getY(),
                           lcd.getX(), lcd.getY() + lcd.getHeight() * 0.7f);
        g.setColour (juce::Colours::white.withAlpha (0.08f));
        g.fillPath (glare);
        // bisel externo com aresta clara embaixo
        g.setColour (juce::Colours::white.withAlpha (0.18f));
        g.drawLine (lcd.getX() - 3, lcd.getBottom() + 4.5f, lcd.getRight() + 3, lcd.getBottom() + 4.5f, 1.0f);

        // texto 40x2 do visor + etiqueta de versao (sempre visivel, para conferir qual build esta rodando)
        D70Lcd::paintLines (g, lcd.reduced (3.0f, 2.0f), lcdLine1, lcdLine2);
        g.setColour (juce::Colour (0xff1d2410).withAlpha (0.55f));
        g.setFont (juce::FontOptions (8.0f, juce::Font::bold));
        g.drawText ("v1.5.2", lcdPanelBounds.getRight() - 44, lcdPanelBounds.getY() + 1, 42, 9, juce::Justification::centredRight);
    }

    // Grade de botoes (categorias) com moldura recuada.
    paintRecessedPanel (g, buttonPanelBounds.toFloat());
    paintValueDial (g, valueDialBounds.toFloat());

    // Faixa esquerda do teclado: slider de volume (master) + alavanca de bend (decorativa).
    paintRecessedPanel (g, leftStripBounds.toFloat());
    {
        g.setColour (juce::Colour (0xff8f8c84));
        g.setFont (juce::FontOptions (8.0f, juce::Font::bold));
        g.drawText ("BENDER", benderBounds.getX() - 6, benderBounds.getBottom() + 1,
                    benderBounds.getWidth() + 12, 10, juce::Justification::centred);
        g.drawText ("MOD", benderBounds.getX() + 32, benderBounds.getBottom() + 1,
                    benderBounds.getWidth() + 12, 10, juce::Justification::centred);
    }
}

void D70Editor::resized()
{
    const int W = getWidth();
    panelBounds = { 0, 0, W, 214 };

    // Faders: indice 0 = volume (faixa esquerda), 1-4 = Tone Palette (Cutoff/Reso/Attack/Release),
    // 5-7 = Tone Level / Chorus / Reverb.
    palettePanelBounds = { 130, 28, 4 * 52 + 8, 172 };
    fxPanelBounds      = { palettePanelBounds.getRight() + 16, 28, 3 * 52 + 8, 172 };

    auto place = [this] (int idx, juce::Rectangle<int> r)
    {
        faders[idx]->setBounds (r.removeFromTop (r.getHeight() - 16));
        faderLabels[idx]->setBounds (r.getX() - 4, r.getY() + 1, r.getWidth() + 8, 14);
    };
    for (int i = 0; i < 4; ++i)
        place (1 + i, { palettePanelBounds.getX() + 6 + i * 52, palettePanelBounds.getY() + 6, 48, palettePanelBounds.getHeight() - 10 });
    for (int i = 0; i < 3; ++i)
        place (5 + i, { fxPanelBounds.getX() + 6 + i * 52, fxPanelBounds.getY() + 6, 48, fxPanelBounds.getHeight() - 10 });

    // LCD + botoes de carregar abaixo dele.
    lcdPanelBounds = { fxPanelBounds.getRight() + 28, 36, 250, 74 };
    currentToneLabel.setBounds (lcdPanelBounds.getX() + 6, lcdPanelBounds.getY() + 4, lcdPanelBounds.getWidth() - 12, 34);
    sf2StatusLabel.setBounds (lcdPanelBounds.getX() + 6, lcdPanelBounds.getBottom() - 32, lcdPanelBounds.getWidth() - 12, 28);
    sf2StatusLabel.setMinimumHorizontalScale (0.7f);
    currentToneLabel.setMinimumHorizontalScale (0.6f);

    // 2x2 abaixo do LCD (cabe entre o LCD e a grade de categorias).
    const int bx0 = lcdPanelBounds.getX() - 4, by0 = lcdPanelBounds.getBottom() + 14, bw0 = 125, bh0 = 24, gap0 = 4;
    loadSyxButton.setBounds    (bx0,              by0,              bw0, bh0);
    loadSf2Button.setBounds    (bx0 + bw0 + gap0, by0,              bw0, bh0);
    {
        const int tw = (2 * bw0 + gap0 - 2 * gap0) / 3, ty = by0 + bh0 + gap0;
        syxTonesButton.setBounds   (bx0,                    ty, tw, bh0);
        syxPatchesButton.setBounds (bx0 + tw + gap0,        ty, tw, bh0);
        syxPerfButton.setBounds    (bx0 + 2 * (tw + gap0),  ty, tw, bh0);
    }
    {
        const int rw = (2 * bw0 + gap0 - 3 * gap0) / 4, ry = by0 + 2 * (bh0 + gap0), rh = 20;
        prevButton.setBounds  (bx0 + 0 * (rw + gap0), ry, rw, rh);
        nextButton.setBounds  (bx0 + 1 * (rw + gap0), ry, rw, rh);
        holdButton.setBounds  (bx0 + 2 * (rw + gap0), ry, rw, rh);
        panicButton.setBounds (bx0 + 3 * (rw + gap0), ry, rw, rh);
    }
    loadSyxButton.setButtonText ("Outro .syx");
    loadSf2Button.setButtonText ("Abrir .sf2");
    syxTonesButton.setButtonText ("Tones");
    syxPatchesButton.setButtonText ("Patches");

    // Grade de botoes de categoria (2 colunas) + Value Dial no extremo direito.
    valueDialBounds = { W - 92, 70, 72, 72 };
    buttonPanelBounds = { lcdPanelBounds.getRight() + 20, 28, W - 92 - 12 - (lcdPanelBounds.getRight() + 20), 172 };
    const int cols = 2, cgap = 4;
    const int cw = (buttonPanelBounds.getWidth() - 12 - (cols - 1) * cgap) / cols, ch = 24;
    int idx = 0;
    for (auto* b : categoryButtons)
    {
        const int col = idx % cols, row = idx / cols;
        b->setBounds (buttonPanelBounds.getX() + 6 + col * (cw + cgap), buttonPanelBounds.getY() + 6 + row * (ch + cgap), cw, ch);
        ++idx;
    }

    // Faixa esquerda do teclado: volume + bender, e as 76 teclas ao lado.
    const int kbTop = panelBounds.getBottom() + 8;
    const int kbH = getHeight() - kbTop - 8;
    leftStripBounds = { 8, kbTop, 124, kbH };
    place (0, { leftStripBounds.getX() + 8, leftStripBounds.getY() + 6, 36, kbH - 12 });
    benderBounds = { leftStripBounds.getX() + 50, leftStripBounds.getY() + 14, 28, kbH - 40 };
    bender.setBounds (benderBounds);
    modWheel.setBounds (benderBounds.withX (benderBounds.getX() + 38));
    keyboard.setBounds (leftStripBounds.getRight() + 6, kbTop, W - leftStripBounds.getRight() - 14, kbH);
    keyboard.setKeyWidth ((float) keyboard.getWidth() / 44.0f); // 44 teclas brancas em 76 teclas (E1-G7)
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

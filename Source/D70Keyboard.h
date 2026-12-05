#pragma once
#include <juce_audio_utils/juce_audio_utils.h>

// Teclado com teclas "em 3D": cada tecla tem topo, face frontal e laterais, com
// luz vinda de cima/esquerda, sombra projetada das teclas pretas sobre as brancas
// e efeito de tecla afundando ao tocar. (Renderizacao por Graphics, sem GL.)
class D70Keyboard : public juce::MidiKeyboardComponent
{
public:
    using juce::MidiKeyboardComponent::MidiKeyboardComponent;

    void drawWhiteNote (int midiNoteNumber, juce::Graphics& g, juce::Rectangle<float> area,
                        bool isDown, bool isOver, juce::Colour lineColour, juce::Colour textColour) override
    {
        using juce::Colour;
        const float frontH = isDown ? 5.0f : juce::jmin (16.0f, area.getHeight() * 0.075f);
        auto full = area;
        auto front = full.removeFromBottom (frontH);
        auto top = full;

        // topo da tecla: marfim, um pouco mais escuro quando pressionada
        const Colour topA = isDown ? Colour (0xffd6d0b6) : Colour (0xfff0e9cc);
        const Colour topB = isDown ? Colour (0xffbfb99f) : Colour (0xffdcd4b0);
        g.setGradientFill (juce::ColourGradient (topA, top.getX(), top.getY(),
                                                 topB, top.getX(), top.getBottom(), false));
        g.fillRect (top);

        // face frontal: mais escura, com aresta clara no topo (bisel)
        g.setGradientFill (juce::ColourGradient (Colour (0xffc9c3a9), front.getX(), front.getY(),
                                                 Colour (0xff8f8a74), front.getX(), front.getBottom(), false));
        g.fillRect (front);
        g.setColour (juce::Colours::white.withAlpha (isDown ? 0.10f : 0.45f));
        g.drawLine (front.getX() + 1.0f, front.getY() + 0.5f, front.getRight() - 1.0f, front.getY() + 0.5f, 1.0f);

        // laterais: luz da esquerda -> borda esquerda clara, direita sombreada
        g.setColour (juce::Colours::white.withAlpha (0.35f));
        g.drawLine (area.getX() + 0.5f, area.getY(), area.getX() + 0.5f, area.getBottom() - 1.0f, 1.0f);
        g.setColour (lineColour.withAlpha (0.9f));
        g.drawLine (area.getRight() - 0.5f, area.getY(), area.getRight() - 0.5f, area.getBottom(), 1.0f);
        g.setColour (juce::Colours::black.withAlpha (0.55f));
        g.drawLine (area.getX(), area.getBottom() - 0.5f, area.getRight(), area.getBottom() - 0.5f, 1.0f);

        if (isOver && ! isDown)
        {
            g.setColour (juce::Colours::white.withAlpha (0.10f));
            g.fillRect (top);
        }

        if (midiNoteNumber % 12 == 0) // rotulo so nos Dos, discreto
        {
            g.setColour (textColour.withAlpha (0.55f));
            g.setFont (juce::FontOptions (9.0f));
            g.drawText (getWhiteNoteText (midiNoteNumber), top.withTrimmedBottom (4.0f),
                        juce::Justification::centredBottom, false);
        }
    }

    void drawBlackNote (int, juce::Graphics& g, juce::Rectangle<float> area,
                        bool isDown, bool isOver, juce::Colour noteFillColour) override
    {
        using juce::Colour;
        const float w = area.getWidth(), h = area.getHeight();

        // sombra projetada sobre as teclas brancas (luz vem de cima/esquerda)
        g.setColour (juce::Colours::black.withAlpha (isDown ? 0.18f : 0.38f));
        g.fillRect (area.translated (w * 0.18f, 3.0f).withTrimmedTop (3.0f));

        // corpo (laterais): preto mais escuro, visivel como "espessura" da tecla
        g.setColour (noteFillColour.darker (0.6f));
        g.fillRect (area);

        // face frontal (parte de baixo, inclinada para o jogador)
        const float frontH = isDown ? h * 0.06f : h * 0.16f;
        auto body = area;
        auto front = body.removeFromBottom (frontH);
        g.setGradientFill (juce::ColourGradient (Colour (0xff2a2b2e), front.getX(), front.getY(),
                                                 Colour (0xff070708), front.getX(), front.getBottom(), false));
        g.fillRect (front);

        // topo: mais estreito que o corpo (efeito de afunilamento/perspectiva)
        const float inset = w * 0.14f;
        auto topFace = body.reduced (inset, 0.0f).withTrimmedBottom (1.0f);
        const Colour t1 = isDown ? Colour (0xff1f2022) : Colour (0xff3a3b3f);
        const Colour t2 = isDown ? Colour (0xff0d0d0e) : Colour (0xff17171a);
        g.setGradientFill (juce::ColourGradient (t1, topFace.getX(), topFace.getY(),
                                                 t2, topFace.getX(), topFace.getBottom(), false));
        g.fillRect (topFace);

        // brilho especular fino na aresta esquerda/superior do topo
        g.setColour (juce::Colours::white.withAlpha (isDown ? 0.05f : 0.20f));
        g.drawLine (topFace.getX() + 1.0f, topFace.getY() + 1.0f, topFace.getX() + 1.0f, topFace.getBottom() - 2.0f, 1.0f);
        g.drawLine (topFace.getX() + 1.0f, topFace.getY() + 0.5f, topFace.getRight() - 1.0f, topFace.getY() + 0.5f, 1.0f);

        if (isOver && ! isDown)
        {
            g.setColour (juce::Colours::white.withAlpha (0.07f));
            g.fillRect (topFace);
        }
    }
};

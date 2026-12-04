#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

// Visual baseado em foto real de um D-70 (corpo preto/cinza-chumbo fosco,
// quase sem cor — nao e o "metal escovado laranja" de uma tentativa anterior).
// Ainda e uma aproximacao 2D feita a mao, nao um escaneamento do painel.
class D70LookAndFeel : public juce::LookAndFeel_V4
{
public:
    D70LookAndFeel()
    {
        setColour (juce::Slider::trackColourId, juce::Colour (0xff2a2b2d));
        setColour (juce::Slider::backgroundColourId, juce::Colour (0xff151617));
        setColour (juce::TextButton::buttonColourId, juce::Colour (0xff2e2f32));
        setColour (juce::TextButton::textColourOffId, juce::Colour (0xffd8d6d0));
        setColour (juce::ComboBox::backgroundColourId, juce::Colour (0xff151617));
        setColour (juce::PopupMenu::backgroundColourId, juce::Colour (0xff222325));
        setColour (juce::PopupMenu::textColourId, juce::Colour (0xffd8d6d0));
        setColour (juce::PopupMenu::highlightedBackgroundColourId, juce::Colour (0xff4a6f5a));
    }

    void drawLinearSlider (juce::Graphics& g, int x, int y, int width, int height,
                           float sliderPos, float, float, const juce::Slider::SliderStyle, juce::Slider&) override
    {
        const auto trackX = x + width * 0.5f;
        const juce::Rectangle<float> groove (trackX - 2.5f, (float) y + 6.0f, 5.0f, (float) height - 12.0f);

        // sulco recuado (bisel escuro em cima, claro embaixo) — igual ao sulco fosco do fader real
        g.setColour (juce::Colour (0xff060607));
        g.fillRoundedRectangle (groove, 2.0f);
        g.setColour (juce::Colour (0xff343537));
        g.drawRoundedRectangle (groove, 2.0f, 1.0f);

        // marcas de escala a cada 25%
        g.setColour (juce::Colour (0xff46474a));
        for (int i = 0; i <= 4; ++i)
        {
            const float ty = (float) y + 6.0f + (float) i * ((float) height - 12.0f) / 4.0f;
            g.drawLine (trackX - 10.0f, ty, trackX - 5.0f, ty, 1.0f);
            g.drawLine (trackX + 5.0f, ty, trackX + 10.0f, ty, 1.0f);
        }

        // capa do fader: plastico cinza-escuro fosco, sem cor viva (como no painel real)
        const juce::Rectangle<float> cap (trackX - 13.0f, sliderPos - 7.0f, 26.0f, 14.0f);
        juce::ColourGradient capGrad (juce::Colour (0xff4c4d50), cap.getX(), cap.getY(),
                                      juce::Colour (0xff2a2b2d), cap.getX(), cap.getBottom(), false);
        g.setGradientFill (capGrad);
        g.fillRoundedRectangle (cap, 2.5f);
        g.setColour (juce::Colour (0xff0a0a0b));
        g.drawRoundedRectangle (cap, 2.5f, 1.0f);
        g.setColour (juce::Colour (0xffe8e6e0));
        g.drawLine (cap.getX() + 3, sliderPos, cap.getRight() - 3, sliderPos, 1.5f);
    }

    void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour& baseColour,
                               bool isOver, bool isDown) override
    {
        auto full = b.getLocalBounds().toFloat().reduced (0.5f);
        auto colour = baseColour;
        if (isOver && ! isDown) colour = colour.brighter (0.15f);

        // botao "em relevo": sombra embaixo, tampa elevada; ao pressionar a tampa desce.
        const float depth = isDown ? 1.0f : 3.0f;
        auto base = full;
        g.setColour (juce::Colours::black.withAlpha (0.75f));
        g.fillRoundedRectangle (base.translated (0.0f, 1.0f), 3.0f);
        auto cap = base.withTrimmedBottom (depth).translated (0.0f, isDown ? depth - 1.0f : 0.0f);
        // lateral da tampa (espessura)
        g.setColour (colour.darker (0.7f));
        g.fillRoundedRectangle (cap.translated (0.0f, depth * 0.8f), 3.0f);
        juce::ColourGradient grad (colour.brighter (isDown ? 0.0f : 0.18f), cap.getX(), cap.getY(),
                                   colour.darker (isDown ? 0.4f : 0.2f), cap.getX(), cap.getBottom(), false);
        g.setGradientFill (grad);
        g.fillRoundedRectangle (cap, 3.0f);
        g.setColour (juce::Colour (0xff0b0c0d));
        g.drawRoundedRectangle (cap, 3.0f, 1.0f);
        g.setColour (juce::Colours::white.withAlpha (isDown ? 0.10f : 0.35f));
        g.drawLine (cap.getX() + 3, cap.getY() + 1.2f, cap.getRight() - 3, cap.getY() + 1.2f, 1.0f);
    }

    juce::Font getTextButtonFont (juce::TextButton&, int height) override
    {
        return juce::Font (juce::FontOptions ((float) juce::jmin (12, height - 10), juce::Font::bold));
    }
};

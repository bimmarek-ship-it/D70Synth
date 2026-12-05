#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

// Alavanca horizontal do D-70: esquerda/direita = Pitch Bend (-1..1), empurrar para cima = Modulacao (0..1).
// Volta ao centro ao soltar (mola).
class D70Lever : public juce::Component
{
public:
    std::function<void (float bend, float mod)> onChange;

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        auto slot = r.reduced (4.0f, 8.0f);
        g.setColour (juce::Colours::black);
        g.fillRoundedRectangle (slot, 4.0f);
        g.setColour (juce::Colour (0xff4a4a4e));
        g.drawRoundedRectangle (slot, 4.0f, 1.0f);

        const float kw = 36.0f, kh = r.getHeight() - 6.0f;
        const float cx = r.getCentreX() + bend * (slot.getWidth() * 0.5f - kw * 0.5f - 2.0f);
        const float cy = r.getCentreY() - mod * 10.0f;
        juce::Rectangle<float> knob (cx - kw * 0.5f, cy - kh * 0.5f, kw, kh);
        g.setColour (juce::Colours::black.withAlpha (0.6f));
        g.fillRoundedRectangle (knob.translated (2.0f, 3.0f), 4.0f);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff3a3a3d), 0.0f, knob.getY(), juce::Colour (0xff0b0b0c), 0.0f, knob.getBottom(), false));
        g.fillRoundedRectangle (knob, 4.0f);
        g.setColour (juce::Colours::white.withAlpha (0.22f));
        g.drawLine (knob.getX() + 3, knob.getY() + 1.2f, knob.getRight() - 3, knob.getY() + 1.2f, 1.0f);
        for (int i = -1; i <= 1; ++i)
        {
            g.setColour (juce::Colours::black.withAlpha (0.8f));
            g.drawLine (knob.getCentreX() + i * 5.0f, knob.getY() + 5, knob.getCentreX() + i * 5.0f, knob.getBottom() - 5, 1.0f);
        }
    }

    void mouseDown (const juce::MouseEvent& e) override { update (e); }
    void mouseDrag (const juce::MouseEvent& e) override { update (e); }
    void mouseUp (const juce::MouseEvent&) override { bend = 0.0f; mod = 0.0f; repaint(); if (onChange) onChange (0.0f, 0.0f); }

private:
    void update (const juce::MouseEvent& e)
    {
        const float w = (float) juce::jmax (1, getWidth());
        bend = juce::jlimit (-1.0f, 1.0f, ((float) e.x / w - 0.5f) * 2.0f * 1.15f);
        if (std::abs (bend) < 0.06f) bend = 0.0f;
        mod = juce::jlimit (0.0f, 1.0f, (getHeight() * 0.5f - (float) e.y) / (getHeight() * 0.5f + 6.0f));
        if (mod < 0.12f) mod = 0.0f;
        repaint();
        if (onChange) onChange (bend, mod);
    }
    float bend = 0.0f, mod = 0.0f;
};

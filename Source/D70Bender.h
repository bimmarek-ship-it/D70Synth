#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

// Alavanca vertical (Bender: volta ao centro ao soltar) ou roda de Mod (fica onde parar).
// Desenhada em pseudo-3D (fenda, cilindro com sombra e brilho).
class D70Bender : public juce::Component
{
public:
    std::function<void (float)> onChange; // bender: -1..1 ; mod: 0..1
    bool springs = true;

    float getValue() const { return value; }
    void setValue (float v) { value = v; repaint(); }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        auto slot = r.reduced (r.getWidth() * 0.32f, 2.0f);
        g.setColour (juce::Colours::black);
        g.fillRoundedRectangle (slot, 3.0f);
        g.setColour (juce::Colours::white.withAlpha (0.12f));
        g.drawLine (slot.getRight() + 0.5f, slot.getY() + 3, slot.getRight() + 0.5f, slot.getBottom() - 3, 1.0f);

        const float knobH = 22.0f, travel = r.getHeight() - knobH - 4.0f;
        const float t = springs ? (1.0f - (value * 0.5f + 0.5f)) : (1.0f - value);
        auto knob = juce::Rectangle<float> (r.getX() + 1.0f, r.getY() + 2.0f + t * travel, r.getWidth() - 2.0f, knobH);
        g.setColour (juce::Colours::black.withAlpha (0.6f));
        g.fillRoundedRectangle (knob.translated (2.0f, 3.0f), 4.0f);
        g.setColour (juce::Colour (0xff050506));
        g.fillRoundedRectangle (knob, 4.0f);
        auto top = knob.reduced (1.5f).withTrimmedBottom (3.0f);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff55565a), top.getX(), top.getY(),
                                                 juce::Colour (0xff111113), top.getX(), top.getBottom(), false));
        g.fillRoundedRectangle (top, 3.0f);
        g.setColour (juce::Colours::white.withAlpha (0.25f));
        g.drawLine (top.getX() + 3, top.getY() + 1.0f, top.getRight() - 3, top.getY() + 1.0f, 1.0f);
        for (int i = 0; i < 3; ++i) // ranhuras
        {
            const float y = top.getCentreY() - 4.0f + (float) i * 4.0f;
            g.setColour (juce::Colours::black.withAlpha (0.7f));
            g.drawLine (top.getX() + 3, y, top.getRight() - 3, y, 1.0f);
        }
    }

    void mouseDown (const juce::MouseEvent& e) override { update (e); }
    void mouseDrag (const juce::MouseEvent& e) override { update (e); }
    void mouseUp (const juce::MouseEvent&) override
    {
        if (springs) { value = 0.0f; repaint(); if (onChange) onChange (0.0f); }
    }

private:
    void update (const juce::MouseEvent& e)
    {
        const float t = juce::jlimit (0.0f, 1.0f, 1.0f - (float) e.y / (float) juce::jmax (1, getHeight()));
        value = springs ? (t * 2.0f - 1.0f) : t;
        if (springs && std::abs (value) < 0.06f) value = 0.0f; // zona morta central
        repaint();
        if (onChange) onChange (value);
    }
    float value = 0.0f;
};

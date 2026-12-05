#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include "D70Panel.h"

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

    int getSliderThumbRadius (juce::Slider&) override { return 12; }

    void drawLinearSlider (juce::Graphics& g, int x, int y, int width, int height,
                           float sliderPos, float, float, const juce::Slider::SliderStyle, juce::Slider&) override
    {
        d70ui::paintFader (g, x, y, width, height, sliderPos);
    }

    void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&,
                               bool isOver, bool isDown) override
    {
        if (! b.isEnabled()) g.beginTransparencyLayer (0.45f);
        d70ui::paintCap (g, b.getLocalBounds().toFloat(), isDown, b.getToggleState(), isOver);
        const auto id = b.getComponentID();
        if (id.isNotEmpty()) d70ui::paintArrow (g, b.getLocalBounds().toFloat(), id[0]);
        if (! b.isEnabled()) g.endTransparencyLayer();
    }

    juce::Font getTextButtonFont (juce::TextButton&, int height) override
    {
        return juce::Font (juce::FontOptions ((float) juce::jmin (12, height - 10), juce::Font::bold));
    }
};

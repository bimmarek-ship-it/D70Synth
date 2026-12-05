#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

// Visor LCD de 40 colunas x 2 linhas, em grade de caracteres (como o D-70 real,
// cujas mensagens/paginas sao strings de 40 colunas). Texto escuro sobre o verde palido
// desenhado pelo editor; cada celula tem um fundo levemente mais escuro (efeito LCD).
class D70Lcd : public juce::Component
{
public:
    static constexpr int kCols = 40, kRows = 2;

    void setLines (const juce::String& l1, const juce::String& l2)
    {
        const auto a = fit (l1), b = fit (l2);
        if (a != line1 || b != line2) { line1 = a; line2 = b; repaint(); }
    }

    void paint (juce::Graphics& g) override
    {
        const float cw = (float) getWidth() / (float) kCols;
        const float rowH = (float) getHeight() / (float) kRows;
        const float fs = juce::jmin (cw * 1.75f, rowH * 0.62f);
        g.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), fs, juce::Font::bold));
        const juce::String lines[kRows] = { line1, line2 };
        for (int r = 0; r < kRows; ++r)
        {
            const float y = (float) r * rowH + rowH * 0.12f, h = rowH * 0.76f;
            for (int c = 0; c < kCols; ++c)
            {
                juce::Rectangle<float> cell ((float) c * cw + 0.5f, y, cw - 1.0f, h);
                g.setColour (juce::Colour (0xff1d2410).withAlpha (0.05f));
                g.fillRect (cell);
                g.setColour (juce::Colour (0xff1d2410));
                g.drawText (juce::String::charToString (lines[r][c]), cell, juce::Justification::centred, false);
            }
        }
    }

    bool hitTest (int, int) override { return false; } // nao intercepta o mouse

private:
    static juce::String fit (juce::String s)
    {
        s = s.replaceCharacter ('\n', ' ').retainCharacters (
                " ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-/+*#.,!?:;()[]<>=_%'\"&@|~^");
        return s.substring (0, kCols).paddedRight (' ', kCols);
    }
    juce::String line1 = juce::String().paddedRight (' ', kCols), line2 = line1;
};

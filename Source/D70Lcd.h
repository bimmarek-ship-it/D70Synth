#pragma once
#include <juce_graphics/juce_graphics.h>

// Visor LCD de 40 colunas x 2 linhas (como o D-70 real). Nao e um Component: o editor
// guarda as duas linhas e as desenha no proprio paint(), junto com o fundo verde do LCD
// (mesmo caminho de desenho que ja funciona para o resto do painel).
struct D70Lcd
{
    static constexpr int kCols = 40, kRows = 2;

    // Mantem so caracteres ASCII seguros, corta/preenche em 40 colunas.
    static juce::String fit (juce::String s)
    {
        s = s.replaceCharacter ('\n', ' ').retainCharacters (
                " ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-/+*#.,!?:;()[]<>=_%'\"&@|~^");
        return s.substring (0, kCols).paddedRight (' ', kCols);
    }

    static void paintLines (juce::Graphics& g, juce::Rectangle<float> area,
                            const juce::String& line1, const juce::String& line2)
    {
        const float W = area.getWidth(), cw = W / (float) kCols, rowH = area.getHeight() / (float) kRows;
        // largura de caractere monoespacado ~0.6 em; 0.92 de folga para nunca passar das 40 colunas
        const float fs = juce::jmin (cw / 0.6f * 0.92f, rowH * 0.62f);
        juce::Font font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), fs, juce::Font::bold));
        const juce::String lines[kRows] = { line1, line2 };

        for (int r = 0; r < kRows; ++r)
        {
            const float y = area.getY() + (float) r * rowH + rowH * 0.12f, h = rowH * 0.76f;
            for (int c = 0; c < kCols; ++c) // fundo das celulas (efeito LCD)
            {
                g.setColour (juce::Colour (0xff1d2410).withAlpha (0.05f));
                g.fillRect (juce::Rectangle<float> (area.getX() + (float) c * cw + 0.5f, y, cw - 1.0f, h));
            }
            g.setColour (juce::Colour (0xff1d2410));
            g.setFont (font);
            g.drawText (lines[r], juce::Rectangle<float> (area.getX(), y, W + 40.0f, h),
                        juce::Justification::centredLeft, false);
        }
    }
};

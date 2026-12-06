#pragma once
#include <juce_graphics/juce_graphics.h>
#include "D70Lcd.h"

// Geometria e desenho do painel, baseados em fotos do D-70 real (legendas laranja da Tone
// Palette, 4 sliders numerados, visor grande com moldura preta, F1-F5, cruz de cursor,
// botoes de modo, BANK/NUMBER 1-8 e Value Dial). So depende de juce_graphics, para poder
// ser renderizado fora do plugin (preview em PNG) e usado pelo editor e pelo LookAndFeel.
namespace d70ui
{
    using juce::Rectangle;
    using juce::Colour;

    inline const Colour kOrange (0xffd2823c), kLegend (0xffe9e9ea), kLegendDim (0xff9a9ea8), kLine (0xffb9bcc4);

    struct Layout
    {
        int W = 1480, H = 470;
        Rectangle<int> panel, dial, lcdBezel, lcdGlass, leftStrip, volume, c1, brightness, lever, keyboard, categoryStrip;
        Rectangle<int> palBtn[12], palSlider[4], fxSlider[3], softBtn[7], cursorBtn[4], decBtn, incBtn,
                       modeBtn[3], topBtn[5], sfBtn, syxBtn, bankBtn[8], numBtn[8];

        static constexpr const char* palNames[12] = { "LEVEL", "PAN", "TUNING", "CUTOFF", "RESONANCE", "ATTACK",
                                                      "SOLO", "PORTAMENTO", "RELEASE", "PLAY", "MODE EDIT", "PCM CARD" };
        static constexpr const char* softNames[7] = { "USER", "F1", "F2", "F3", "F4", "F5", "EXIT" };
        static constexpr const char* modeNames[3] = { "PERF.", "PATCH", "TONE" };
        static constexpr const char* topNames[5]  = { "A/B", "CARD", "CMD", "WRITE", "ENTER" };

        static Layout make (int w, int h)
        {
            Layout L; L.W = w; L.H = h;
            L.panel = { 0, 0, w, 214 };

            for (int r = 0; r < 4; ++r)
                for (int c = 0; c < 3; ++c)
                    L.palBtn[r * 3 + c] = { 200 + c * 40, 61 + r * 32, 34, 12 };

            for (int i = 0; i < 4; ++i) L.palSlider[i] = { 330 + i * 56, 46, 44, 112 };
            for (int i = 0; i < 3; ++i) L.fxSlider[i]  = { 566 + i * 56, 46, 44, 112 };

            L.lcdBezel = { 750, 18, 400, 114 };
            L.lcdGlass = L.lcdBezel.reduced (9, 11);
            for (int i = 0; i < 7; ++i) L.softBtn[i] = { 758 + i * 56, 152, 42, 12 };

            L.cursorBtn[0] = { 1226, 48, 24, 13 };  // cima
            L.cursorBtn[1] = { 1198, 66, 24, 13 };  // esquerda
            L.cursorBtn[2] = { 1254, 66, 24, 13 };  // direita
            L.cursorBtn[3] = { 1226, 84, 24, 13 };  // baixo
            L.decBtn = { 1198, 112, 36, 13 };
            L.incBtn = { 1242, 112, 36, 13 };

            // linha superior: PERFORMANCE PATCH TONE A/B INT/CARD COMMAND WRITE ENTER (como no original)
            for (int i = 0; i < 3; ++i) L.modeBtn[i] = { 1290 + i * 22, 52, 18, 12 };
            for (int i = 0; i < 5; ++i) L.topBtn[i]  = { 1290 + (3 + i) * 22, 52, 18, 12 };
            L.sfBtn  = { 1290, 88, 38, 12 };
            L.syxBtn = { 1334, 88, 38, 12 };
            for (int i = 0; i < 8; ++i) L.bankBtn[i] = { 1290 + i * 17, 124, 14, 12 };
            for (int i = 0; i < 8; ++i) L.numBtn[i]  = { 1290 + i * 17, 158, 14, 12 };

            L.dial = { w - 48, 76, 40, 40 };

            L.categoryStrip = { 140, 218, w - 148, 22 };
            L.leftStrip = { 8, 244, 190, h - 250 };
            L.volume     = { L.leftStrip.getX() + 4,  L.leftStrip.getY() + 20, 44, 112 };
            L.c1         = { L.leftStrip.getX() + 52, L.leftStrip.getY() + 20, 44, 112 };
            L.brightness = { L.leftStrip.getX() + 100, L.leftStrip.getY() + 20, 44, 112 };
            L.lever      = { L.leftStrip.getX() + 20, L.leftStrip.getY() + 170, 150, 34 };
            L.keyboard = { L.leftStrip.getRight() + 6, 244, w - L.leftStrip.getRight() - 14, h - 250 };
            return L;
        }
    };

    struct State
    {
        int mode = 1;            // 0 Performance, 1 Patch, 2 Tone
        bool hold = false, ab = false;
        juce::String line1, line2;
    };

    // ---------- pecas ----------

    inline void paintCap (juce::Graphics& g, Rectangle<float> r, bool down, bool lit, bool over)
    {
        auto cap = r.reduced (0.5f);
        g.setColour (juce::Colours::black.withAlpha (0.8f));
        g.fillRoundedRectangle (cap.translated (0.0f, 1.2f), 2.0f);
        Colour top = down ? Colour (0xff0e0e0f) : Colour (0xff232325);
        if (over && ! down) top = top.brighter (0.12f);
        if (lit) top = top.interpolatedWith (Colour (0xff6dbb7b), 0.35f);
        g.setGradientFill (juce::ColourGradient (top, 0.0f, cap.getY(), top.darker (0.45f), 0.0f, cap.getBottom(), false));
        g.fillRoundedRectangle (cap.withTrimmedBottom (down ? 0.5f : 1.0f), 2.0f);
        g.setColour (Colour (0xff5a5a5e));
        g.drawRoundedRectangle (cap.withTrimmedBottom (down ? 0.5f : 1.0f), 2.0f, 1.0f);
        g.setColour (juce::Colours::white.withAlpha (down ? 0.05f : 0.20f));
        g.drawLine (cap.getX() + 2.5f, cap.getY() + 1.2f, cap.getRight() - 2.5f, cap.getY() + 1.2f, 1.0f);
    }

    // glifo de seta ('^', 'v', '<', '>') desenhado dentro de uma tampa
    inline void paintArrow (juce::Graphics& g, Rectangle<float> r, char dir)
    {
        const auto c = r.getCentre(); const float s = 3.4f;
        juce::Path p;
        if (dir == '^') p.addTriangle (c.x - s, c.y + s * 0.6f, c.x + s, c.y + s * 0.6f, c.x, c.y - s * 0.7f);
        if (dir == 'v') p.addTriangle (c.x - s, c.y - s * 0.6f, c.x + s, c.y - s * 0.6f, c.x, c.y + s * 0.7f);
        if (dir == '<') p.addTriangle (c.x + s * 0.6f, c.y - s, c.x + s * 0.6f, c.y + s, c.x - s * 0.7f, c.y);
        if (dir == '>') p.addTriangle (c.x - s * 0.6f, c.y - s, c.x - s * 0.6f, c.y + s, c.x + s * 0.7f, c.y);
        g.setColour (Colour (0xffcfd2d9));
        g.fillPath (p);
    }

    // fader vertical largo (como o D-70 real): fenda preta com nervuras + capa preta larga com risco branco
    inline void paintFader (juce::Graphics& g, int x, int y, int width, int height, float sliderPos)
    {
        const float cx = (float) x + (float) width * 0.5f;
        Rectangle<float> slot (cx - 11.0f, (float) y + 1.0f, 22.0f, (float) height - 2.0f);
        g.setColour (Colour (0xff030303));
        g.fillRoundedRectangle (slot, 1.5f);
        g.setColour (Colour (0xff4a4a4e));
        g.drawRoundedRectangle (slot, 1.5f, 1.0f);
        g.setColour (Colour (0xff202022));
        for (float yy = slot.getY() + 4.0f; yy < slot.getBottom() - 3.0f; yy += 5.0f)
            g.drawLine (slot.getX() + 3, yy, slot.getRight() - 3, yy, 1.0f);

        Rectangle<float> cap (cx - 21.0f, sliderPos - 12.0f, 42.0f, 24.0f);
        g.setColour (juce::Colours::black.withAlpha (0.65f));
        g.fillRoundedRectangle (cap.translated (1.5f, 3.0f), 2.0f);
        g.setGradientFill (juce::ColourGradient (Colour (0xff2c2c2f), 0.0f, cap.getY(), Colour (0xff0d0d0e), 0.0f, cap.getBottom(), false));
        g.fillRoundedRectangle (cap, 2.0f);
        g.setColour (Colour (0xff000000));
        g.drawRoundedRectangle (cap, 2.0f, 1.0f);
        g.setColour (juce::Colours::white.withAlpha (0.18f));
        g.drawLine (cap.getX() + 2, cap.getY() + 1.2f, cap.getRight() - 2, cap.getY() + 1.2f, 1.0f);
        g.setColour (juce::Colours::white.withAlpha (0.07f));
        for (int i = -2; i <= 2; ++i)
            if (i != 0) g.drawLine (cap.getX() + 4, cap.getCentreY() + i * 4.0f, cap.getRight() - 4, cap.getCentreY() + i * 4.0f, 1.0f);
        g.setColour (Colour (0xfff0f0f0));
        g.drawLine (cap.getX() + 3, cap.getCentreY(), cap.getRight() - 3, cap.getCentreY(), 2.0f);
    }

    inline void paintDial (juce::Graphics& g, Rectangle<float> r)
    {
        g.setColour (juce::Colours::black.withAlpha (0.55f));
        g.fillEllipse (r.translated (2.0f, 4.0f).expanded (1.0f));
        g.setColour (Colour (0xff060607));
        g.fillEllipse (r);
        auto top = r.reduced (2.5f).translated (0.0f, -1.5f);
        g.setGradientFill (juce::ColourGradient (Colour (0xff484a50), top.getX(), top.getY(), Colour (0xff0c0c0e), top.getRight(), top.getBottom(), false));
        g.fillEllipse (top);
        g.setColour (juce::Colours::white.withAlpha (0.07f));
        for (int i = 0; i < 40; ++i)
        {
            const float a = juce::MathConstants<float>::twoPi * (float) i / 40.0f;
            const auto c = top.getCentre(); const float rr = top.getWidth() * 0.5f;
            g.drawLine (c.x + std::cos (a) * rr * 0.86f, c.y + std::sin (a) * rr * 0.86f, c.x + std::cos (a) * rr, c.y + std::sin (a) * rr, 1.0f);
        }
        g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.20f), top.getX() + top.getWidth() * 0.3f, top.getY() + top.getHeight() * 0.2f,
                                                 juce::Colours::transparentWhite, top.getCentreX(), top.getCentreY(), true));
        g.fillEllipse (top.reduced (5.0f));
        g.setColour (juce::Colours::black);
        g.drawEllipse (r, 1.2f);
        g.setColour (Colour (0xffcfcac0));
        g.fillRoundedRectangle (r.getCentreX() - 1.5f, r.getY() + r.getHeight() * 0.12f, 3.0f, r.getHeight() * 0.22f, 1.5f);
    }

    inline void drawLegend (juce::Graphics& g, const juce::String& text, Rectangle<int> r, Colour c, float size = 7.5f,
                            juce::Justification j = juce::Justification::centred)
    {
        g.setColour (c);
        g.setFont (juce::FontOptions (size, juce::Font::bold));
        g.drawText (text, r, j, false);
    }

    inline void drawLed (juce::Graphics& g, float cx, float cy, bool lit)
    {
        g.setColour (lit ? Colour (0xffff3b30) : Colour (0xff3a1210));
        g.fillEllipse (cx - 2.5f, cy - 2.5f, 5.0f, 5.0f);
        if (lit) { g.setColour (Colour (0x55ff3b30)); g.fillEllipse (cx - 5.0f, cy - 5.0f, 10.0f, 10.0f); }
    }

    // ---------- fundo/arte estatica ----------

    inline void paintBackground (juce::Graphics& g, const Layout& L, const State& s)
    {
        g.fillAll (Colour (0xff0b0b0d));

        // corpo: preto azulado fosco com textura fina
        auto area = L.panel;
        juce::ColourGradient grad (Colour (0xff1d1d1f), 0.0f, 0.0f, Colour (0xff101011), 0.0f, (float) area.getBottom(), false);
        grad.addColour (0.5, Colour (0xff151516));
        g.setGradientFill (grad);
        g.fillRect (area);
        g.setColour (juce::Colours::white.withAlpha (0.016f));
        for (int y = 0; y < area.getBottom(); y += 3) g.drawHorizontalLine (y, 0.0f, (float) area.getRight());
        g.setColour (juce::Colours::white.withAlpha (0.14f));
        g.drawLine (0.0f, 0.5f, (float) L.W, 0.5f, 1.5f);
        auto lip = Rectangle<float> (0.0f, (float) area.getBottom() - 6.0f, (float) L.W, 6.0f);
        g.setGradientFill (juce::ColourGradient (Colour (0xff2b2d33), 0.0f, lip.getY(), Colour (0xff09090a), 0.0f, lip.getBottom(), false));
        g.fillRect (lip);

        // logo: "Roland" + "D-70" vazado + "SUPER LA SYNTHESIZER"
        drawLegend (g, "Roland", { 18, 8, 100, 18 }, Colour (0xffd0d2d8), 15.0f, juce::Justification::left);
        {
            juce::GlyphArrangement ga;
            ga.addLineOfText (juce::Font (juce::FontOptions (46.0f, juce::Font::bold)), "D-70", 16.0f, 68.0f);
            juce::Path p; ga.createPath (p);
            g.setColour (Colour (0xff16181d)); g.fillPath (p);
            g.setColour (Colour (0xffe2e4ea)); g.strokePath (p, juce::PathStrokeType (1.7f));
        }
        drawLegend (g, "SUPER LA", { 124, 42, 80, 11 }, Colour (0xffd0d2d8), 9.0f, juce::Justification::left);
        drawLegend (g, "SYNTHESIZER", { 124, 53, 90, 11 }, Colour (0xffd0d2d8), 9.0f, juce::Justification::left);

        // Tone Palette: grade de botoes com legendas (laranja = funcoes de palette)
        for (int i = 0; i < 12; ++i)
        {
            const bool orange = i != 6 && i != 7 && i != 9 && i != 10 && i != 11;
            auto b = L.palBtn[i];
            drawLegend (g, Layout::palNames[i], { b.getX() - 6, b.getY() - 11, b.getWidth() + 12, 9 }, orange ? kOrange : kLegend, 6.5f);
            paintCap (g, b.toFloat(), false, false, false);
        }

        // cabecalho "TONE PALETTE" com colchetes LOWER/UPPER
        const int palX = L.palSlider[0].getX() - 4, palR = L.palSlider[3].getRight() + 8;
        drawLegend (g, "TONE PALETTE", { palX, 12, palR - palX, 11 }, kOrange, 8.5f);
        g.setColour (kOrange.withAlpha (0.9f));
        const int mid = (L.palSlider[1].getRight() + L.palSlider[2].getX()) / 2;
        g.drawLine ((float) palX, 40.0f, (float) mid - 3.0f, 40.0f, 1.0f);
        g.drawLine ((float) mid + 3.0f, 40.0f, (float) palR, 40.0f, 1.0f);
        drawLegend (g, "LOWER", { palX, 28, mid - palX, 10 }, kOrange, 7.5f);
        drawLegend (g, "UPPER", { mid, 28, palR - mid, 10 }, kOrange, 7.5f);
        // numeros 1-4 + LEDs (zona selecionada)
        for (int i = 0; i < 4; ++i)
        {
            const auto sl = L.palSlider[i];
            drawLed (g, (float) sl.getCentreX(), 165.0f, i == 0);
            drawLegend (g, juce::String (i + 1), { sl.getX(), 169, sl.getWidth(), 11 }, kLegend, 9.0f);
        }

        // LEVEL / EFFECT (sliders extras do plugin)
        const int fxX = L.fxSlider[0].getX() - 4, fxR = L.fxSlider[2].getRight() + 8;
        drawLegend (g, "LEVEL / EFFECT", { fxX, 12, fxR - fxX, 11 }, kLegend, 8.5f);
        g.setColour (kLine.withAlpha (0.6f));
        g.drawLine ((float) fxX, 40.0f, (float) fxR, 40.0f, 1.0f);

        // visor: moldura preta brilhante + vidro verde palido com texto 40x2
        {
            auto bz = L.lcdBezel.toFloat();
            g.setColour (juce::Colours::black);
            g.fillRoundedRectangle (bz.expanded (3.0f), 7.0f);
            g.setGradientFill (juce::ColourGradient (Colour (0xff2a2c31), 0.0f, bz.getY(), Colour (0xff050506), 0.0f, bz.getBottom(), false));
            g.fillRoundedRectangle (bz, 6.0f);
            g.setColour (juce::Colours::white.withAlpha (0.10f));
            g.drawRoundedRectangle (bz.reduced (1.0f), 6.0f, 1.0f);

            auto lcd = L.lcdGlass.toFloat();
            g.setGradientFill (juce::ColourGradient (Colour (0xffb9bd9c), lcd.getX(), lcd.getY(), Colour (0xffa5a98b), lcd.getX(), lcd.getBottom(), false));
            g.fillRect (lcd);
            g.setGradientFill (juce::ColourGradient (juce::Colours::black.withAlpha (0.42f), 0.0f, lcd.getY(), juce::Colours::transparentBlack, 0.0f, lcd.getY() + 14.0f, false));
            g.fillRect (lcd);
            juce::Path glare;
            glare.addTriangle (lcd.getX(), lcd.getY(), lcd.getX() + lcd.getWidth() * 0.5f, lcd.getY(), lcd.getX(), lcd.getY() + lcd.getHeight() * 0.65f);
            g.setColour (juce::Colours::white.withAlpha (0.07f));
            g.fillPath (glare);
            D70Lcd::paintLines (g, lcd.reduced (3.0f, 2.0f), s.line1, s.line2);
            drawLegend (g, "v1.7", { L.lcdBezel.getRight() - 40, L.lcdBezel.getBottom() - 11, 36, 9 }, Colour (0xff6a6d75), 7.0f, juce::Justification::centredRight);
        }

        // botoes soft F1-F5 sob o visor
        for (int i = 0; i < 7; ++i)
        {
            auto b = L.softBtn[i];
            drawLegend (g, Layout::softNames[i], { b.getX() - 4, b.getY() - 11, b.getWidth() + 8, 9 }, kLegend, 6.5f);
        }

        // cursor
        drawLegend (g, "DEC", { L.decBtn.getX(), L.decBtn.getY() - 11, L.decBtn.getWidth(), 9 }, kLegend, 6.5f);
        drawLegend (g, "INC", { L.incBtn.getX(), L.incBtn.getY() - 11, L.incBtn.getWidth(), 9 }, kLegend, 6.5f);

        // linha superior de botoes (LED de modo acima dos 3 primeiros)
        for (int i = 0; i < 3; ++i)
        {
            auto b = L.modeBtn[i];
            drawLed (g, (float) b.getCentreX(), (float) b.getY() - 21.0f, s.mode == i);
            drawLegend (g, Layout::modeNames[i], { b.getX() - 10, b.getY() - 12, b.getWidth() + 20, 9 }, kLegend, 5.5f);
        }
        for (int i = 0; i < 5; ++i)
        {
            auto b = L.topBtn[i];
            if (i == 0) drawLed (g, (float) b.getCentreX(), (float) b.getY() - 21.0f, s.ab);
            drawLegend (g, Layout::topNames[i], { b.getX() - 10, b.getY() - 12, b.getWidth() + 20, 9 }, i == 3 ? Colour (0xffe0554a) : kLegend, 5.5f);
        }
        drawLegend (g, "SF2", { L.sfBtn.getX() - 6, L.sfBtn.getY() - 12, L.sfBtn.getWidth() + 12, 9 }, kLegend, 6.5f);
        drawLegend (g, "SYX", { L.syxBtn.getX() - 6, L.syxBtn.getY() - 12, L.syxBtn.getWidth() + 12, 9 }, kLegend, 6.5f);

        // BANK / NUMBER
        drawLegend (g, "BANK", { L.bankBtn[0].getX(), L.bankBtn[0].getY() - 20, 60, 9 }, kLegend, 6.5f, juce::Justification::left);
        drawLegend (g, "NUMBER", { L.numBtn[0].getX(), L.numBtn[0].getY() - 20, 60, 9 }, kLegend, 6.5f, juce::Justification::left);
        for (int i = 0; i < 8; ++i)
        {
            drawLegend (g, juce::String (i + 1), { L.bankBtn[i].getX(), L.bankBtn[i].getY() - 10, L.bankBtn[i].getWidth(), 9 }, kLegend, 7.5f);
            drawLegend (g, juce::String (i + 1), { L.numBtn[i].getX(), L.numBtn[i].getY() - 10, L.numBtn[i].getWidth(), 9 }, kLegend, 7.5f);
        }
        drawLegend (g, "VALUE (PORTA TIME)", { L.dial.getX() - 20, L.dial.getBottom() + 4, L.dial.getWidth() + 40, 9 }, kLegend, 5.5f);
        paintDial (g, L.dial.toFloat());

        // faixa esquerda do teclado
        g.setColour (juce::Colours::black.withAlpha (0.25f));
        g.fillRoundedRectangle (L.leftStrip.toFloat(), 3.0f);
        g.setColour (kLine.withAlpha (0.25f));
        g.drawRoundedRectangle (L.leftStrip.toFloat().reduced (0.5f), 3.0f, 1.0f);
        drawLegend (g, "VOLUME", { L.volume.getX() - 4, L.leftStrip.getY() + 5, L.volume.getWidth() + 8, 9 }, kLegend, 6.5f);
        drawLegend (g, "C1", { L.c1.getX() - 4, L.leftStrip.getY() + 5, L.c1.getWidth() + 8, 9 }, kLegend, 6.5f);
        drawLegend (g, "BRIGHTNESS", { L.brightness.getX() - 8, L.leftStrip.getY() + 5, L.brightness.getWidth() + 16, 9 }, kLegend, 6.5f);
        drawLegend (g, "MODULATION", { L.lever.getX(), L.lever.getY() - 22, L.lever.getWidth(), 9 }, kLegend, 6.5f);
        drawLegend (g, "^", { L.lever.getX(), L.lever.getY() - 13, L.lever.getWidth(), 9 }, kLegend, 6.5f);
        drawLegend (g, "BENDER", { L.lever.getX(), L.lever.getBottom() + 3, L.lever.getWidth(), 9 }, kLegend, 6.5f);
        drawLegend (g, "<", { L.lever.getX() - 12, L.lever.getBottom() + 3, 10, 9 }, kLegend, 7.0f);
        drawLegend (g, ">", { L.lever.getRight() + 2, L.lever.getBottom() + 3, 10, 9 }, kLegend, 7.0f);
    }

}

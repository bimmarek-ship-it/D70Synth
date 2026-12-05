#pragma once
#include <juce_gui_extra/juce_gui_extra.h>
#include <juce_opengl/juce_opengl.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include <map>
#include <vector>
#include "PluginProcessor.h"
#include "ToneCategories.h"
#include "D70LookAndFeel.h"
#include "D70Keyboard.h"
#include "D70Bender.h"
#include "D70Lcd.h"

// Editor com painel 3D (OpenGL). O corpo do teclado, botoes e knobs serao
// modelados a partir das fotos/medidas do D-70 original; por ora e um
// painel base com os controles ligados aos parametros.
class D70Editor : public juce::AudioProcessorEditor, private juce::OpenGLRenderer, private juce::Timer
{
public:
    explicit D70Editor (D70Processor&);
    ~D70Editor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void newOpenGLContextCreated() override {}
    void renderOpenGL() override;
    void timerCallback() override;      // atualiza o visor LCD 40x2 (nome, valores dos faders, mensagens)
    void openGLContextClosing() override {}

    D70Processor& processor;
    D70LookAndFeel lookAndFeel;
    juce::OpenGLContext glContext;
    juce::OwnedArray<juce::Slider> faders; // faders deslizantes (um por controle do painel)
    juce::OwnedArray<juce::Label> faderLabels;
    juce::OwnedArray<juce::AudioProcessorValueTreeState::SliderAttachment> attachments;
    juce::TextButton loadSyxButton { "Carregar .syx" };
    juce::TextButton loadSf2Button { "Carregar .sf2" };
    juce::TextButton syxTonesButton { "Tones do .syx" };   // abre os Tones reais decodificados do .syx (DT1)
    juce::TextButton prevButton { "< Tone" }, nextButton { "Tone >" }, holdButton { "Hold" }, panicButton { "Panic" };
    juce::TextButton syxPerfButton { "Perfs" }; // Performances (Table 4/41): Patch + bender/mod
    std::vector<sysexmap::SysexPerformance> syxPerfs;
    void showSysexPerfList();
    juce::TextButton syxPatchesButton { "Patches do .syx" }; // idem, mas Patches completos (Table 5 + 52)
    std::vector<sysexmap::SysexTone> syxTones;
    std::vector<sysexmap::SysexPatch> syxPatches;
    void refreshSysexLists();   // decodifica o banco .syx atual e habilita os botoes
    void showSysexToneList();
    void showSysexPatchList();
    juce::OwnedArray<juce::TextButton> categoryButtons; // um botao por categoria de instrumento (Piano, Cordas, ...)
    juce::String lcdLine1, lcdLine2;     // visor 40x2 (desenhado em paint()); usa os labels abaixo como fonte (ocultos)
    std::vector<float> lastFaderValues;
    int lastTouchedFader = -1;
    juce::uint32 touchedAtMs = 0, bootUntilMs = 0;
    juce::Label currentToneLabel;
    juce::Label sf2StatusLabel;
    std::unique_ptr<juce::FileChooser> chooser;

    // indice dos presets agrupados por categoria (na ordem de toneCategoryOrder())
    std::map<juce::String, std::vector<int>> categoryIndex;

    // bounds calculados em resized(), usados em paint() para desenhar as molduras recuadas
    juce::Rectangle<int> panelBounds, palettePanelBounds, fxPanelBounds, lcdPanelBounds,
                         buttonPanelBounds, valueDialBounds, leftStripBounds, benderBounds;

    // Teclado de 76 teclas (E1-G7, como o D-70 real) tocavel com o mouse.
    D70Keyboard keyboard;
    D70Bender bender, modWheel; // Pitch Bender (mola) e Mod Wheel, ligados ao processador

    void refreshPresetList();                       // reconstroi botoes de categoria + atualiza labels
    void showToneListForCategory (const juce::String& category, juce::Component* anchor);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (D70Editor)
};

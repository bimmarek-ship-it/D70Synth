#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_dsp/juce_dsp.h>
#include "SysexBank.h"
#include "SF2Sound.h"
#include "SysexPatchParser.h"
#include "ToneShape.h"
#include "FxEngine.h"

// Lista central de controles do painel: id do parametro, nome e CC MIDI padrao.
// Todo botao/knob do editor 3D usa esses mesmos parametros, entao qualquer
// controlador MIDI via USB (ou automacao do DAW) move o painel.
//
// Numeros de CC alinhados ao capitulo "MIDI Implementation" do manual oficial
// do D-70 (Docs/D-70_OM.pdf, p.202-211), e nao mais inventados:
//
//   CC real do D-70 (Recognized Receive Data, p.203 + MIDI Implementation
//   Chart, p.211):
//     1  = Modulation            64 = Hold Pedal (Hold1/Sostenuto)
//     2  = Breath                65 = Portamento switch
//     6  = Data Entry            80 = Pedal switch     (General Purpose 5)
//     7  = Volume                81 = Tone palette btn  (General Purpose 6)
//     10 = Pan                   82 = Play button       (General Purpose 7)
//     16 = Tone Palette Slider-1 (General Purpose 1)    83 = Tone/Zone select (GP 8)
//     17 = Tone Palette Slider-2 (General Purpose 2)
//     18 = Tone Palette Slider-3 (General Purpose 3)
//     19 = Tone Palette Slider-4 (General Purpose 4)
//
//   No hardware real, os 4 sliders fisicos da Tone Palette (CC16-19) sao
//   REATRIBUIVEIS: o botao Tone Palette selecionado decide se eles editam
//   Level/Pan/Key Shift/Fine Tune ou Cutoff/Resonance/Attack Time/Release
//   Time da secao (L-1/L-2/U-3/U-4) ativa (manual p.39-43). Este plugin nao
//   tem esse conceito de "secao ativa" reatribuivel — em vez disso, fixamos
//   CC16-19 (as mesmas 4 CCs fisicas) sempre em Cutoff/Resonance/Attack/
//   Release, que e exatamente a combinacao de parametros que essas mesmas
//   teclas fisicas controlam quando a pagina de edicao de Tone esta selecionada
//   (ver Table-6 Tone / Table-52 Patch Section no MIDI Implementation, p.208).
//
//   Volume usa a CC7 real (igual ao hardware). "Tone" (ganho extra deste
//   plugin) e Chorus/Reverb (efeitos globais pos-sintese que o D-70 so
//   expoe via SysEx de Patch, nao por CC em tempo real) nao correspondem a
//   nenhuma funcao fixa do D-70: usamos CCs dentro da faixa que o D-70
//   aceita como atribuivel pelo usuario (0-95, ver p.203 "*1: Can be set to
//   O or x manually and memorized"), mas deixamos isso documentado aqui
//   como convencao do plugin, nao do hardware original.
struct PanelControl { const char* id; const char* name; int defaultCC; };

inline constexpr PanelControl kPanelControls[] =
{
    { "volume",   "Volume",      7  }, // CC7  Volume            — real, igual ao D-70
    { "cutoff",   "Cutoff",      16 }, // CC16 Tone Palette Sl.1 — real (General Purpose 1)
    { "resonance","Resonance",   17 }, // CC17 Tone Palette Sl.2 — real (General Purpose 2)
    { "attack",   "Attack",      18 }, // CC18 Tone Palette Sl.3 — real (General Purpose 3)
    { "release",  "Release",     19 }, // CC19 Tone Palette Sl.4 — real (General Purpose 4)
    { "tone",     "Tone Level",  12 }, // CC12 — sem funcao fixa no D-70; convencao do plugin
    { "chorus",   "Chorus",      93 }, // CC93 — sem CC em tempo real no D-70 (so via SysEx); convencao GM
    { "reverb",   "Reverb",      91 }, // CC91 — sem CC em tempo real no D-70 (so via SysEx); convencao GM
    { "brightness","Brightness", 74 }, // CC74 (Brightness GM) — slider BRIGHTNESS do painel: +-2 oitavas no filtro de todas as vozes
};

class D70Processor : public juce::AudioProcessor
{
public:
    D70Processor();
    ~D70Processor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "D-70 Synth"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 2.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    juce::AudioProcessorValueTreeState apvts;
    SysexBank sysexBank;
    juce::MidiKeyboardState keyboardState; // teclado virtual do editor -> notas MIDI
    sf2::SF2File soundFont;

    // Carrega um .sf2 (chamado pelo botao do editor ou automaticamente no construtor,
    // procurando nas pastas padrao de instalacao). Reconstroi a lista de presets/sons.
    bool loadSoundFont (const juce::File& file);
    juce::StringArray getPresetNames() const { return presetNames; }
    void setCurrentPresetByIndex (int index);
    int getCurrentPresetIndex() const { return currentPresetIndex; }
    juce::String getLoadedSoundFontPath() const { return loadedSfPath; }

    // Toca varias camadas (Tones/Sections de um Patch) simultaneas na mesma
    // nota — o "LA" (Linear Arithmetic) do D-70, onde um Patch soa com ate 4
    // Tones empilhados de uma vez, nao so um por vez como no modo normal de
    // selecao de preset (setCurrentPresetByIndex). Sai do modo "preset unico"
    // (currentPresetIndex fica -1 ate a proxima chamada de
    // setCurrentPresetByIndex).
    struct PatchSection
    {
        int sf2PresetIndex; float gain; float pan;
        // modelagem propria da camada (0-1): Tone + deltas da Secao
        float cutoff, resonance, attack, release, level;
        // zona de teclado, Key Shift (semitons) e Fine Tune (cents) da Secao
        int keyLo, keyHi, keyShift; float fineCents;
        // velocity do Patch (vale para todas as secoes): curva 0-3 e sens 0-127
        int velCurve = 0, velSens = 127;
        // Lower/Upper (Table 51): Velocity Mode, Threshold, papel (1o/2o Tone), Portamento
        int velMode = 0, velThreshold = 0, velRole = 0;
        bool portaOn = false; int portaTime = 0;
        bool portaAuto = false; int half = 0; // metade (0 Lower, 1 Upper) p/ o flag de legato
        int partChannel = 0; float partGain = 1.0f; // multitimbral: canal MIDI e nivel da Part (0 = omni)
        int outputAssign = -1;                // 0 Dry, 1 Reverb, 2 Chorus, 3 Direct (Table 52)
        ToneShape tone;                       // envelopes TVF/TVA, modo do filtro e LFO do Tone
    };
    void setCurrentPatchSections (const std::vector<PatchSection>& sections);

    // Decodifica os Tones reais contidos no .syx carregado (enderecos DT1,
    // Table 6 do MIDI Implementation — ver SysexPatchParser.h), e aplica os
    // parametros de um deles (Cutoff/Resonance/Attack/Release/Level) direto
    // nos faders do painel (apvts), em vez de depender so de CC.
    std::vector<sysexmap::SysexTone> parseSysexTones() const;
    void applySysexTone (const sysexmap::SysexTone& tone);

    // Idem, mas para Patches completos (Table 5 + Table 52): resolve o Tone
    // da Secao 1 do Patch e soma os offsets de Cutoff/Resonance/Attack/
    // Release do Patch sobre os valores crus do Tone (como o D-70 real
    // combina Tone + Patch Section), aplicando o resultado nos faders.
    std::vector<sysexmap::SysexPatch> parseSysexPatches() const;
    void applySysexPatch (const sysexmap::SysexPatch& patch);
    struct PatchPlan { std::vector<PatchSection> layers; juce::StringArray names; int halfZone[2][2] = { { 127, 0 }, { 127, 0 } }; };
    PatchPlan planPatch (const sysexmap::SysexPatch& patch, bool setFaders);
    void setupSolo (const sysexmap::SysexPatch& patch, const PatchPlan& plan, int channel);

    // Performance: Pitch Bender (-1..1) e Mod Wheel (0..1). MIDI (pitch wheel, CC1)
    // ou os controles do editor escrevem aqui; as vozes leem em tempo real.
    std::atomic<float> bendNorm { 0.0f }, modNorm { 0.0f };
    // Profundidades (Table 41): bender up/down em semitons; vibrato maximo da Mod Wheel em cents.
    // Mod Wheel nao-pitch (Table 41): funcao 0 TVF,1 TVA,3 LFO TVF,4 LFO TVA e profundidade 0-1.
    // Destino por metade (Table 41: 0 Off, 1 Lower, 2 Upper, 3 Both) como mascara de bits: bit0 Lower, bit1 Upper.
    std::atomic<int> bendMask { 3 }, modMask { 3 };
    std::atomic<int> modFunction { 2 };
    std::atomic<float> modDepthNorm { 0.0f };
    std::atomic<float> bendUpSemis { 2.0f }, bendDownSemis { 2.0f }, modVibCents { 60.0f };

    // Performance (Table 4/41): aplica o Patch da Parte do teclado + bender/mod dessa Parte.
    std::vector<sysexmap::SysexPerformance> parseSysexPerformances() const;
    void applySysexPerformance (const sysexmap::SysexPerformance& perf);

    // Botoes do painel (CC80-83, ver handleCC): Hold, Next, Play(panic), Prev.
    void stepPreset (int delta);   // proximo/anterior Tone do SoundFont (circular)
    void panic();                  // desliga todas as notas e recentra bender/mod
    void setHold (bool on);        // pedal de sustain (mesmo efeito do CC64)
    bool isHoldOn() const { return holdOn.load(); }

    // Tone Palette (edicao ao vivo das Secoes do Patch atual): funcoes e acesso por secao.
    static constexpr float kTuningRangeCents = 78.125f; // Fine Tune +-50 (64 = 1 semitom)
    enum PaletteFn { fnLevel = 0, fnPan, fnTuning, fnCutoff, fnResonance, fnAttack, fnRelease, fnCount };
    static const char* paletteFnName (int fn)
    { static const char* n[] = { "Level", "Pan", "Tuning", "Cutoff", "Reson", "Attack", "Release" }; return n[juce::jlimit (0, (int) fnCount - 1, fn)]; }
    int  getNumEditableSections() const;            // Secoes do Patch atual (0 = preset avulso)
    float getSectionParam (int section, int fn) const;      // 0..1
    void  setSectionParam (int section, int fn, float norm); // 0..1
    std::atomic<int>  keyboardChannel { 1 };  // canal do teclado virtual (= RX da Part do teclado na Performance)
    std::atomic<bool> toneEngine { true };    // motor de Tone (TVF/TVA/LFO reais do Tone) - botao MODE EDIT
    std::atomic<int>  paletteFnSel { fnCutoff }; // funcao da Tone Palette selecionada (sliders 1-4)
    std::atomic<bool> portaManual { false };  // Portamento manual (painel / CC65)
    std::atomic<int>  portaManualTime { 40 }; // 0-127 (painel / CC5)

    // MIDI Learn: clique direito num fader -> proximo CC recebido passa a controla-lo (-1 = usa o CC padrao)
    std::atomic<int> learnTarget { -1 };
    int learnedCC[9] = { -1, -1, -1, -1, -1, -1, -1, -1, -1 };
    int ccFor (int i) const { return learnedCC[i] >= 0 ? learnedCC[i] : kPanelControls[i].defaultCC; }
    int lastSyxKind = -1, lastSyxSlot = -1;   // ultimo item do .syx aplicado (0 Perf, 1 Patch, 2 Tone) - salvo no projeto
    juce::String lastSyxBank;
    juce::String lastAppliedSysexToneName; // para mostrar no LCD

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    void handleCC (int cc, int value);
    void tryLoadDefaultSoundFont();

    // Acha, no SoundFont carregado, o preset cuja (banco, numero) bate com o
    // media/numero real do Tone do D-70 (ver SysexPatchParser.h). -1 se nao
    // achar (SoundFont diferente, ou Tone usa media U/D que nao temos).
    int findSf2PresetForTone (const sysexmap::SysexTone& tone) const;
    int findSf2Preset (int mediaBank, int number1Based) const;
    int rhythmChannel = 0;                 // canal MIDI da Rhythm Part (0 = sem Rhythm)
    int rhythmMute[76] = {};               // por tecla (nota-28): indice da tecla que ela corta, -1 = nenhuma
    void addRhythmSounds (const sysexmap::SysexPerformance& perf);
    void applyRhythmMute (juce::MidiBuffer& midi);

    std::atomic<bool> holdOn { false };
    // Key Assign Solo por metade (Lower/Upper): monofonico dentro da zona da metade.
    struct SoloHalf
    {
        bool on = false; int lo = 0, hi = 127;
        int lastNote = -1;  // tecla "dona" da voz (usada no note-off)
        int sounding = -1;  // nota que a voz esta tocando agora (muda no legato)
        bool legato = false; // Solo Legato (Table 51)
        int n = 0; int stack[16] {}; // teclas fisicas seguradas, na ordem
    };
    SoloHalf soloHalf[2];
    int soloChannel = 0;                 // canal MIDI ao qual o Solo se aplica (0 = qualquer)
    std::atomic<bool> legatoHint[2] { false, false }; // tecla anterior da metade ainda pressionada (portamento Auto)
    void retuneSoloVoices (int half, int voiceKey, int newNote); // legato: muda o tom sem retrigar
    int buttonState[4] { 0, 0, 0, 0 }; // CC80-83: ultimo estado (deteccao de borda)
    juce::CriticalSection sfLock; // protege troca de SoundFont (UI) x processBlock (audio)
    juce::Synthesiser synth;
    FxEngine fx;
    juce::AudioBuffer<float> fxBuf { 6, 512 };
public:
    std::atomic<int> fxParam[11] = {};   // Reverb Type/Time/Level/Fb, Chorus Type/Mode/Level/Delay/Rate/Depth/Fb (ver FxParams)
private:
    juce::StringArray presetNames;
    juce::String loadedSfPath;
    int currentPresetIndex = -1;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (D70Processor)
};

#pragma once
#include "ToneShape.h"
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_audio_processors/juce_audio_processors.h>
#include <atomic>
#include <cmath>
#include "SF2Sound.h"

class SF2PresetSound : public juce::SynthesiserSound
{
public:
    SF2PresetSound (const sf2::SF2File& f, const sf2::Preset& p,
                    float sectionGainIn = 1.0f, float sectionPanIn = 0.0f)
        : file (f), preset (p) { sectionGain.store (sectionGainIn); sectionPan.store (sectionPanIn); }
    bool appliesToNote (int note) override { return note >= keyLo && note <= keyHi; }
    bool appliesToChannel (int ch) override { return partChannel == 0 || ch == partChannel; }
    bool  fixedPitch = false;    // Rhythm: toca a onda na altura original (ignora a nota), so coarse/fine
    bool  oneShot = false;       // Rhythm "No sustain": ignora o note-off
    int   partChannel = 0;       // canal MIDI da Part (1-16); 0 = omni (preset/patch avulso)
    float partGain = 1.0f;       // Output Level da Part (0-1)

    const sf2::SF2File& file;
    const sf2::Preset& preset;

    // Quando este preset representa uma Secao de um Patch do D-70 (ver
    // D70Processor::setCurrentPatchSections), o Level/Pan daquela Secao
    // (Table 52, p.208) entram aqui: varios SF2PresetSound podem estar
    // ativos ao mesmo tempo, um por Secao, e o JUCE Synthesiser dispara uma
    // SF2Voice por som que "appliesToNote" — e assim que a mesma nota toca
    // varias camadas simultaneas (o "LA" do Linear Arithmetic do D-70).
    // (atomicos: editados ao vivo pela Tone Palette enquanto o audio le)
    std::atomic<float> sectionGain { 1.0f }; // 0-1, da Secao (Table 52 "Level" / 127)
    std::atomic<float> sectionPan  { 0.0f }; // -1..+1, da Secao (Table 52 "Pan", raw-7 / 7)

    // Modelagem propria desta camada (Tone + deltas da Secao), 0-1. Quando
    // ownShaping e true, a voz usa isto no lugar dos faders globais do painel.
    bool  ownShaping = false;
    std::atomic<float> ownCutoff { 1.0f }, ownResonance { 0.0f }, ownAttack { 0.0f }, ownRelease { 0.0f }, ownLevel { 0.5f };

    // Zona de teclado, Key Shift e Fine Tune da Secao (Table 52): a camada so
    // soa dentro de [keyLo, keyHi], transposta keyShift semitons + fineCents.
    int   keyLo = 0, keyHi = 127;
    int   keyShift = 0;
    std::atomic<float> fineCents { 0.0f };
    int outputAssign = -1; // Secao do Patch: 0 Dry, 1 Reverb, 2 Chorus, 3 Direct; -1 = preset avulso (envia para os dois efeitos)
    ToneShape tone;   // envelopes TVF/TVA, modo do filtro e LFO do Tone (motor de Tone)

    // Velocity do Patch (Table 5): curva 0-3 (Velo Curve 1-4) e sensibilidade 0-127.
    // Sens 127 = curva completa; 0 = volume independente da velocity.
    // Padrao (preset avulso): curva 0 (linear), sens 127 => comportamento antigo.
    int velCurve = 0, velSens = 127;

    // Velocity Mode do Lower/Upper (Table 51): 0 Normal (1o e 2o Tone sempre soam),
    // 1 Switch (1o Tone abaixo do Threshold, 2o a partir dele), 2 Mix (crossfade
    // em torno do Threshold). velRole: 0 = sem par, 1 = 1o Tone, 2 = 2o Tone.
    int velMode = 0, velThreshold = 0, velRole = 0;
    float velocityWeight (int midiVel) const
    {
        if (velMode == 0 || velRole == 0) return 1.0f;
        float w2;
        if (velMode == 1) w2 = midiVel >= velThreshold ? 1.0f : 0.0f;
        else              w2 = juce::jlimit (0.0f, 1.0f, ((float) (midiVel - velThreshold) + 32.0f) / 64.0f);
        return velRole == 2 ? w2 : 1.0f - w2;
    }

    // Portamento (so com Key Assign Solo): desliza do ultimo tom tocado nesta camada.
    // O tempo e uma aproximacao (constante de tempo de ~20 ms a ~2 s).
    bool  portaOn = false;
    int   portaTime = 0;
    mutable int lastNote = -1;
    int half = 0;                // 0 Lower, 1 Upper (Solo Legato)
    bool portaAuto = false;                          // modo Auto: so desliza em legato
    const std::atomic<bool>* legatoFlag = nullptr;   // do processador: ha tecla anterior ainda pressionada?

    // Formato das curvas e APROXIMADO (diagramas do manual p.102/105 nao legiveis
    // por OCR): 0 linear, 1 convexa (x^0.6, notas fracas mais altas),
    // 2 concava (x^1.6, exige tocar mais forte), 3 S (suave nas pontas).
    float shapeVelocity (float v) const
    {
        v = juce::jlimit (0.0f, 1.0f, v);
        float c = v;
        switch (velCurve)
        {
            case 1: c = std::pow (v, 0.6f); break;
            case 2: c = std::pow (v, 1.6f); break;
            case 3: c = v * v * (3.0f - 2.0f * v); break;
            default: break;
        }
        const float sens = juce::jlimit (0, 127, velSens) / 127.0f;
        return 1.0f - sens * (1.0f - c);
    }
};

// Filtro passa-baixa resonante simples (state variable, metodo Chamberlin),
// usado para aplicar o fader "Cutoff"/"Resonance" do painel a cada voz.
struct SimpleSVF
{
    // SVF TPT (Zavalishin): estavel em qualquer frequencia de corte (o Chamberlin
    // anterior explodia/NaN perto de fs/2, p.ex. com o fader Cutoff no maximo).
    void setSampleRate (double sr) { sampleRate = sr; }
    void update (float cutoffHz, float q)
    {
        const float fc = juce::jlimit (20.0f, (float) (sampleRate * 0.45), cutoffHz);
        g = std::tan (juce::MathConstants<float>::pi * fc / (float) sampleRate);
        k = 1.0f / juce::jlimit (0.5f, 20.0f, q);
        a1 = 1.0f / (1.0f + g * (g + k));
        a2 = g * a1;
        a3 = g * a2;
    }
    float processLowpass (float in)
    {
        const float v3 = in - ic2eq;
        const float v1 = a1 * ic1eq + a2 * v3;
        const float v2 = ic2eq + a2 * ic1eq + a3 * v3;
        ic1eq = 2.0f * v1 - ic1eq;
        ic2eq = 2.0f * v2 - ic2eq;
        return v2;
    }
    // modo: 0 LPF, 1 BPF, 2 HPF, 3 Bypass (mesmo estado do TPT)
    float process (float in, int mode)
    {
        if (mode >= 3) return in;
        const float v3 = in - ic2eq;
        const float v1 = a1 * ic1eq + a2 * v3;
        const float v2 = ic2eq + a2 * ic1eq + a3 * v3;
        ic1eq = 2.0f * v1 - ic1eq;
        ic2eq = 2.0f * v2 - ic2eq;
        return mode == 0 ? v2 : mode == 1 ? v1 * k : in - k * v1 - v2;
    }
    void reset() { ic1eq = ic2eq = 0.0f; }

    double sampleRate = 44100.0;
    float g = 0.3f, k = 1.4f, a1 = 0.6f, a2 = 0.2f, a3 = 0.06f, ic1eq = 0.0f, ic2eq = 0.0f;
};

// Toca uma ou mais amostras PCM do SoundFont simultaneamente (camadas: pares
// L/R, ou zonas sobrepostas), com interpolacao linear, loop, envelope ADSR e
// um filtro passa-baixa por canal controlado pelos faders do painel.
class SF2Voice : public juce::SynthesiserVoice
{
public:
    bool canPlaySound (juce::SynthesiserSound* s) override { return dynamic_cast<SF2PresetSound*> (s) != nullptr; }

    void startNote (int midiNoteNumber, float velocity, juce::SynthesiserSound* sound, int) override;
    void stopNote (float, bool allowTailOff) override;
    void pitchWheelMoved (int) override {} // usamos bendNorm compartilhado (ver setPerformancePointers)
    void controllerMoved (int, int) override {}
    void renderNextBlock (juce::AudioBuffer<float>&, int startSample, int numSamples) override;

    // Ponteiros para os parametros do painel (lidos em tempo real, sem alocar).
    // attackAmt/releaseAmt somam tempo extra (segundos) ao envelope do .sf2;
    // toneLevel e um ganho extra; cutoff/resonance alimentam o SimpleSVF.
    void setControlPointers (const std::atomic<float>* cutoff, const std::atomic<float>* resonance,
                              const std::atomic<float>* attackAmt, const std::atomic<float>* releaseAmt,
                              const std::atomic<float>* toneLevel)
    {
        cutoffParam = cutoff; resonanceParam = resonance;
        attackParam = attackAmt; releaseParam = releaseAmt; toneLevelParam = toneLevel;
    }

    // Bender (-1..1 => +-2 semitons) e Mod (0..1 => vibrato de ate ~60 cents, 5.5 Hz),
    // compartilhados por todas as vozes (atomics do processador).
    void setPerformancePointers (const std::atomic<float>* bend, const std::atomic<float>* mod,
                                 const std::atomic<float>* up, const std::atomic<float>* down,
                                 const std::atomic<float>* vibCents,
                                 const std::atomic<int>* modFn, const std::atomic<float>* modDepth,
                                 const std::atomic<int>* bendMask, const std::atomic<int>* modMask)
    {
        bendParam = bend; modParam = mod; bendUpParam = up; bendDownParam = down; vibParam = vibCents; modFnParam = modFn; modDepthParam = modDepth; bendMaskParam = bendMask; modMaskParam = modMask;
    }

    // Portamento manual (botao PORTAMENTO do painel / CC65 on-off / CC5 tempo): sobrepoe o do Patch.
    void setPortaManualPointers (const std::atomic<bool>* on, const std::atomic<int>* time) { portaManualOn = on; portaManualTime = time; }

    void setToneEnginePointer (const std::atomic<bool>* on) { toneEngineOn = on; }
    void setBrightnessPointer (const std::atomic<float>* b) { brightnessParam = b; }

    // Solo Legato: troca a nota sem retrigar envelope/amostra (muda so a velocidade
    // de leitura; com portamento ligado, desliza ate o novo tom).
    int getHalf() const { return voiceHalf; }
    int getSoundNote() const { return soundNote; }
    void legatoRetune (int newNote)
    {
        const double ratio = std::pow (2.0, (newNote - soundNote) / 12.0);
        for (auto& l : layers) l.posDelta *= ratio;
        if (voicePortaOn) { glideCents += (soundNote - newNote) * 100.0; glideCoef = portaCoef; }
        soundNote = newNote;
    }

private:
    const std::atomic<bool>* portaManualOn = nullptr;
    const std::atomic<int>* portaManualTime = nullptr;
    const std::atomic<float>* brightnessParam = nullptr;
    const std::atomic<bool>* toneEngineOn = nullptr;
    bool oneShot = false;
    float cutKFMul = 1.0f;   // Cutoff Key Follow do Tone (fixo na nota)
    float pEnvCents = 0.0f, pEnvTarget = 0.0f, pEnvInc = 0.0f;   // envelope de pitch do Tone (cents)
    void pitchEnvGo (float targetCents, int timeRaw)
    {
        pEnvTarget = targetCents;
        const double secs = timeRaw <= 0 ? 0.0 : 0.01 * std::pow (200.0, juce::jmin (127, timeRaw) / 127.0);  // 10 ms .. 2 s (aprox.)
        if (secs <= 0.0) { pEnvCents = targetCents; pEnvInc = 0.0f; }
        else pEnvInc = (float) ((targetCents - pEnvCents) / (secs * getSampleRate()));
    }
    bool toneActive = false; ToneShape shape; ToneEnv tvaEnv, tvfEnv;
    bool sendRev = true, sendCho = true;
    float toneVel = 1.0f, lfoTime = 0.0f, lfoPh = 0.0f, lfoSH = 0.0f;
    float startFine = 0.0f;
    int voiceHalf = 0, soundNote = -1;
    bool voicePortaOn = false;
    double portaCoef = 1.0;
    const std::atomic<float>* bendParam = nullptr;
    const std::atomic<float>* modParam = nullptr;
    const std::atomic<float>* bendUpParam = nullptr;
    const std::atomic<float>* bendDownParam = nullptr;
    const std::atomic<float>* vibParam = nullptr;
    const std::atomic<int>*   modFnParam = nullptr;
    const std::atomic<float>* modDepthParam = nullptr;
    const std::atomic<int>*   bendMaskParam = nullptr;
    const std::atomic<int>*   modMaskParam = nullptr;
    float lfoPhase = 0.0f;
    double glideCents = 0.0, glideCoef = 1.0; // portamento

    struct Layer
    {
        const sf2::SampleHeader* sample = nullptr;
        double pos = 0.0, posDelta = 1.0;
        uint32_t loopStart = 0, loopEnd = 0;
        bool looping = false;
        float gain = 1.0f, pan = 0.0f;
        juce::ADSR env;
    };

    std::vector<Layer> layers;
    const std::vector<float>* sampleDataPtr = nullptr;
    float filterCapHz = 20000.0f; // menor initialFilterFc (gen do .sf2) entre as camadas da nota atual
    SimpleSVF filterL, filterR;
    const std::atomic<float>* cutoffParam = nullptr;
    const std::atomic<float>* resonanceParam = nullptr;
    const std::atomic<float>* attackParam = nullptr;
    const std::atomic<float>* releaseParam = nullptr;
    const std::atomic<float>* toneLevelParam = nullptr;

    // Copiados do SF2PresetSound em startNote (modo Patch em camadas).
    bool  ownShaping = false;
    float ownCutoff = 1.0f, ownResonance = 0.0f, ownLevel = 0.5f;
    double tuneOffsetCents = 0.0; // Key Shift + Fine Tune da Secao
};

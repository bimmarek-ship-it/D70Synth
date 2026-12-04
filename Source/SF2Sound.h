#pragma once
#include <juce_core/juce_core.h>
#include <juce_audio_basics/juce_audio_basics.h>
#include <unordered_map>
#include <vector>
#include <map>

// Leitor de SoundFont 2 (.sf2) auto-contido, sem bibliotecas externas.
// Suporta o que o D-70 Tones/Waveforms usa: presets (tones) -> instrumentos
// -> zonas (faixas de nota/velocidade) -> amostras PCM 16-bit com loop.
//
// Simplificacoes assumidas (documentadas em Docs/ANALISE_ARQUIVOS.md):
//  - modulators (pmod/imod) nao sao interpretados;
//  - o generator initialFilterFc do .sf2 e combinado com o fader "Cutoff" do
//    painel, mas initialFilterQ ainda nao e lido (so o "Resonance" do painel).
namespace sf2
{
    struct Generators
    {
        std::unordered_map<uint16_t, int16_t> values;

        int16_t get (uint16_t gen, int16_t fallback) const
        {
            auto it = values.find (gen);
            return it != values.end() ? it->second : fallback;
        }
        void mergeFrom (const Generators& base) // base primeiro, depois sobrescreve com this
        {
            auto merged = base.values;
            for (auto& kv : values) merged[kv.first] = kv.second;
            values = std::move (merged);
        }
    };

    struct SampleHeader
    {
        juce::String name;
        uint32_t start = 0, end = 0, startLoop = 0, endLoop = 0;
        uint32_t sampleRate = 44100;
        int originalPitch = 60;
        int pitchCorrectionCents = 0;
    };

    struct Zone
    {
        int keyLo = 0, keyHi = 127;
        int velLo = 0, velHi = 127;
        Generators gens;
        int sampleIndex = -1; // valido para zonas de instrumento
        int instrumentIndex = -1; // valido para zonas de preset
    };

    struct Instrument
    {
        juce::String name;
        std::vector<Zone> zones; // zona global (se existir) fica em globalGen
        Generators globalGen;
    };

    struct Preset
    {
        juce::String name;
        int presetNumber = 0, bank = 0;
        std::vector<Zone> zones;
        Generators globalGen;
    };

    class SF2File
    {
    public:
        bool loadFromFile (const juce::File& file);

        const std::vector<Preset>& getPresets() const noexcept { return presets; }
        const Preset* findPreset (int bank, int presetNumber) const;

        // Encontra a zona de instrumento (e a amostra) que atende nota+velocidade.
        const Zone* findInstrumentZone (const Preset& preset, int midiNote, int velocity,
                                         Generators& outMergedGens, int& outPresetIndex) const;

        // Igual acima, mas devolve TODAS as zonas que combinam (camadas simultaneas,
        // tipico de pares de amostra L/R ou samples empilhadas no mesmo keyrange/velrange).
        struct Match { const Zone* zone; Generators gens; };
        std::vector<Match> findAllInstrumentZones (const Preset& preset, int midiNote, int velocity) const;

        const SampleHeader* getSampleHeader (int index) const
        {
            return (index >= 0 && index < (int) samples.size()) ? &samples[(size_t) index] : nullptr;
        }
        const std::vector<float>& getSampleData() const noexcept { return sampleData; }
        bool isLoaded() const noexcept { return loaded; }
        juce::String getLastError() const { return lastError; }

    private:
        std::vector<Preset> presets;
        std::vector<Instrument> instruments;
        std::vector<SampleHeader> samples;
        std::vector<float> sampleData; // mono, normalizado [-1, 1], todas as amostras concatenadas
        bool loaded = false;
        juce::String lastError;
    };
}

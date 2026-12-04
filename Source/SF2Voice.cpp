#include "SF2Voice.h"
#include <cmath>

namespace
{
    double timecentsToSeconds (int16_t tc)
    {
        if (tc <= -32768) return 0.0;
        return std::pow (2.0, tc / 1200.0);
    }
    float centibelsToGain (int16_t cb) { return std::pow (10.0f, -(float) cb / 200.0f); }

    // Generator initialFilterFc do .sf2: cents relativos a 8.176 Hz. Default (13500) = ~20 kHz (filtro aberto).
    float filterFcCentsToHz (int16_t cents) { return 8.176f * std::pow (2.0f, cents / 1200.0f); }
}

void SF2Voice::startNote (int midiNoteNumber, float velocity, juce::SynthesiserSound* s, int)
{
    layers.clear();
    auto* ps = dynamic_cast<SF2PresetSound*> (s);
    if (ps == nullptr) { clearCurrentNote(); return; }

    const int midiVel = juce::jlimit (1, 127, (int) juce::roundToInt (velocity * 127.0f));
    const auto matches = ps->file.findAllInstrumentZones (ps->preset, midiNoteNumber, midiVel);
    if (matches.empty()) { clearCurrentNote(); return; }
    sampleDataPtr = &ps->file.getSampleData();

    voiceHalf = ps->half; soundNote = midiNoteNumber; voicePortaOn = ps->portaOn;
    portaCoef = std::exp (-1.0 / ((0.02 + std::pow (ps->portaTime / 127.0, 2.0) * 2.0) * getSampleRate()));
    glideCents = 0.0; glideCoef = 1.0;
    const bool legatoOk = ! ps->portaAuto || (ps->legatoFlag != nullptr && ps->legatoFlag->load());
    if (ps->portaOn && legatoOk && ps->lastNote >= 0 && ps->lastNote != midiNoteNumber)
    {
        const double t = 0.02 + std::pow (ps->portaTime / 127.0, 2.0) * 2.0;
        glideCents = (ps->lastNote - midiNoteNumber) * 100.0;
        glideCoef = std::exp (-1.0 / (t * getSampleRate()));
    }
    ps->lastNote = midiNoteNumber;

    ownShaping = ps->ownShaping;
    tuneOffsetCents = ps->keyShift * 100.0 + (double) ps->fineCents;
    ownCutoff = ps->ownCutoff; ownResonance = ps->ownResonance; ownLevel = ps->ownLevel;
    const float attackSrc  = ownShaping ? ps->ownAttack  : (attackParam  != nullptr ? attackParam->load()  : 0.0f);
    const float releaseSrc = ownShaping ? ps->ownRelease : (releaseParam != nullptr ? releaseParam->load() : 0.0f);
    const float attackAdd  = attackSrc  * 2.0f; // ate +2s
    const float releaseAdd = releaseSrc * 3.0f; // ate +3s
    filterCapHz = 20000.0f;

    for (auto& m : matches)
    {
        const auto* zone = m.zone;
        const auto& g = m.gens;
        const auto* sample = ps->file.getSampleHeader (zone->sampleIndex);
        if (sample == nullptr) continue;

        Layer layer;
        layer.sample = sample;
        layer.pos = (double) sample->start;

        auto offs = [&] (uint16_t gId, uint16_t coarseId) -> int64_t
        {
            int64_t v = g.get (gId, 0);
            v += (int64_t) g.get (coarseId, 0) * 32768;
            return v;
        };
        layer.pos += (double) offs (0 /*startAddrsOffset*/, 4 /*coarse*/);
        layer.loopStart = (uint32_t) ((int64_t) sample->startLoop + offs (2, 45));
        layer.loopEnd   = (uint32_t) ((int64_t) sample->endLoop   + offs (3, 50));

        const int rootKey = g.get (58 /*overridingRootKey*/, -1) >= 0 ? g.get (58, -1) : sample->originalPitch;
        const double coarse = g.get (51 /*coarseTune*/, 0);
        const double fine   = g.get (52 /*fineTune*/, 0) + sample->pitchCorrectionCents;
        const double noteDiffCents = (midiNoteNumber - rootKey) * 100.0 + coarse * 100.0 + fine + tuneOffsetCents;
        const double ratioPitch = std::pow (2.0, noteDiffCents / 1200.0);
        layer.posDelta = ratioPitch * (sample->sampleRate / getSampleRate());

        const int sampleModes = g.get (54 /*sampleModes*/, 0);
        layer.looping = (sampleModes == 1 || sampleModes == 3) && layer.loopEnd > layer.loopStart;

        layer.gain = centibelsToGain ((int16_t) g.get (48 /*initialAttenuation*/, 0)) * ps->shapeVelocity (velocity) * ps->velocityWeight (midiVel) * ps->sectionGain;
        layer.pan = juce::jlimit (-1.0f, 1.0f, g.get (17 /*pan*/, 0) / 500.0f + ps->sectionPan);

        filterCapHz = juce::jmin (filterCapHz, filterFcCentsToHz ((int16_t) g.get (8 /*initialFilterFc*/, 13500)));

        juce::ADSR::Parameters p;
        p.attack  = (float) juce::jmax (0.001, timecentsToSeconds ((int16_t) g.get (34, -12000))) + attackAdd;
        p.decay   = (float) juce::jmax (0.001, timecentsToSeconds ((int16_t) g.get (36, -12000)));
        p.sustain = centibelsToGain ((int16_t) g.get (37, 0));
        p.release = (float) juce::jmax (0.005, timecentsToSeconds ((int16_t) g.get (38, -12000))) + releaseAdd;
        layer.env.setSampleRate (getSampleRate());
        layer.env.setParameters (p);
        layer.env.noteOn();

        layers.push_back (std::move (layer));
    }

    filterL.setSampleRate (getSampleRate()); filterL.reset();
    filterR.setSampleRate (getSampleRate()); filterR.reset();

    if (layers.empty()) clearCurrentNote();
}

void SF2Voice::stopNote (float, bool allowTailOff)
{
    if (allowTailOff) { for (auto& l : layers) l.env.noteOff(); }
    else { layers.clear(); clearCurrentNote(); }
}

void SF2Voice::renderNextBlock (juce::AudioBuffer<float>& out, int startSample, int numSamples)
{
    if (layers.empty()) return;

    // Fader "Cutoff": 0..1 mapeado em 20 Hz..20 kHz (log). Fader "Resonance": Q de 0.7 a 8.
    const float cutoffSlider = ownShaping ? ownCutoff : (cutoffParam != nullptr ? cutoffParam->load() : 1.0f);
    const float resonanceSlider = ownShaping ? ownResonance : (resonanceParam != nullptr ? resonanceParam->load() : 0.0f);
    const float sliderCutoffHz = 20.0f * std::pow (1000.0f, cutoffSlider);
    const float finalCutoffHz = juce::jmin (sliderCutoffHz, filterCapHz);
    const float q = 0.7f + resonanceSlider * 7.3f;
    const float toneGain = ownShaping ? (0.3f + ownLevel * 1.4f)
                                      : (toneLevelParam != nullptr ? (0.3f + toneLevelParam->load() * 1.4f) : 1.0f);

    // Pitch bend + vibrato (Mod wheel), atualizado por bloco.
    const int halfBit = 1 << (voiceHalf & 1); // bit0 Lower, bit1 Upper
    const bool bendOn = bendMaskParam == nullptr || (bendMaskParam->load() & halfBit) != 0;
    const bool modOn  = modMaskParam  == nullptr || (modMaskParam->load()  & halfBit) != 0;
    const float bend = (bendOn && bendParam != nullptr) ? bendParam->load() : 0.0f;
    const float mod  = (modOn  && modParam  != nullptr) ? modParam->load()  : 0.0f;
    const float upSemis   = bendUpParam   != nullptr ? bendUpParam->load()   : 2.0f;
    const float downSemis = bendDownParam != nullptr ? bendDownParam->load() : 2.0f;
    const float vibDepth  = vibParam      != nullptr ? vibParam->load()      : 60.0f;
    const float bendCents = bend * (bend >= 0.0f ? upSemis : downSemis) * 100.0f;
    const int   modFn    = modFnParam    != nullptr ? modFnParam->load()    : 2;
    const float modDepth = modDepthParam != nullptr ? modDepthParam->load() : 0.0f;
    const float modAmt   = mod * modDepth;
    const bool  cutoffMod = modAmt > 0.0f && (modFn == 0 || modFn == 3);
    const bool  gainMod   = modAmt > 0.0f && (modFn == 1 || modFn == 4);
    const float lfoInc = juce::MathConstants<float>::twoPi * 5.5f / (float) getSampleRate();

    for (int i = 0; i < numSamples; ++i)
    {
        lfoPhase += lfoInc;
        if (lfoPhase > juce::MathConstants<float>::twoPi) lfoPhase -= juce::MathConstants<float>::twoPi;
        glideCents *= glideCoef;
        const float cents = (float) glideCents + bendCents + mod * vibDepth * std::sin (lfoPhase);
        const double pitchMul = (cents == 0.0f) ? 1.0 : std::pow (2.0, (double) cents / 1200.0);

        float left = 0.0f, right = 0.0f;
        bool anyActive = false;

        // Mod Wheel em TVF/TVA (Table 41): 0 abre o filtro, 1 aumenta o volume,
        // 3 "wah" por LFO no filtro, 4 tremolo por LFO. Formas aproximadas.
        float voiceCutoffHz = finalCutoffHz, modGain = 1.0f;
        const float lfoNow = std::sin (lfoPhase);
        if (cutoffMod)
            voiceCutoffHz = juce::jlimit (20.0f, 20000.0f, finalCutoffHz * std::exp2 (modFn == 0 ? modAmt * 3.0f : modAmt * 1.5f * lfoNow));
        if (gainMod)
            modGain = modFn == 1 ? 1.0f + modAmt * 0.5f : 1.0f - modAmt * 0.5f * (0.5f + 0.5f * lfoNow);

        for (auto& layer : layers)
        {
            if (layer.sample == nullptr) continue; // camada ja esgotada (amostra ou envelope terminou)

            const auto& data = *sampleDataPtr;
            const auto dataSize = data.size();

            if (layer.looping && layer.pos >= layer.loopEnd) layer.pos = layer.loopStart + (layer.pos - layer.loopEnd);
            if (! layer.looping && layer.pos >= layer.sample->end) { layer.sample = nullptr; continue; }
            if ((size_t) layer.pos + 1 >= dataSize) { layer.sample = nullptr; continue; }

            const auto i0 = (size_t) layer.pos;
            const float frac = (float) (layer.pos - (double) i0);
            const float s = data[i0] + frac * (data[i0 + 1] - data[i0]);

            const float e = layer.env.getNextSample();
            const float sig = s * layer.gain * e * toneGain;
            left  += sig * (layer.pan <= 0.0f ? 1.0f : 1.0f - layer.pan);
            right += sig * (layer.pan >= 0.0f ? 1.0f : 1.0f + layer.pan);

            layer.pos += layer.posDelta * pitchMul;
            if (layer.env.isActive()) anyActive = true;
            else layer.sample = nullptr; // envelope (release) terminou: esta camada para de soar
        }

        filterL.update (voiceCutoffHz, q);
        filterR.update (voiceCutoffHz, q);
        left  = filterL.processLowpass (left) * modGain;
        right = filterR.processLowpass (right) * modGain;

        if (out.getNumChannels() > 0) out.addSample (0, startSample + i, left);
        if (out.getNumChannels() > 1) out.addSample (1, startSample + i, right);

        if (! anyActive) { layers.clear(); clearCurrentNote(); return; }
    }
}

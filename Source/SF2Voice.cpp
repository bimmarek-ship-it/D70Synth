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

    bool pOn = ps->portaOn, pAuto = ps->portaAuto; int pTime = ps->portaTime;
    if (portaManualOn != nullptr && portaManualOn->load())
    {   // botao PORTAMENTO do painel: glide em toda nota, tempo manual
        pOn = true; pAuto = false;
        pTime = portaManualTime != nullptr ? portaManualTime->load() : 40;
    }
    voiceHalf = ps->half; soundNote = midiNoteNumber; voicePortaOn = pOn;
    const double portaT = 0.02 + std::pow (pTime / 127.0, 2.0) * 2.0;
    portaCoef = std::exp (-1.0 / (portaT * getSampleRate()));
    glideCents = 0.0; glideCoef = 1.0;
    const bool legatoOk = ! pAuto || (ps->legatoFlag != nullptr && ps->legatoFlag->load());
    if (pOn && legatoOk && ps->lastNote >= 0 && ps->lastNote != midiNoteNumber)
    {
        glideCents = (ps->lastNote - midiNoteNumber) * 100.0;
        glideCoef = portaCoef;
    }
    ps->lastNote = midiNoteNumber;

    ownShaping = ps->ownShaping;
    startFine = ps->fineCents.load();
    tuneOffsetCents = ps->keyShift * 100.0 + (double) startFine
                    + ((ps->ownShaping && ps->tone.valid && (toneEngineOn == nullptr || toneEngineOn->load())) ? (double) ps->tone.pitchCents : 0.0);
    ownCutoff = ps->ownCutoff; ownResonance = ps->ownResonance; ownLevel = ps->ownLevel;
    oneShot = ps->oneShot;
    sendRev = ps->outputAssign < 0 || ps->outputAssign == 1;
    sendCho = ps->outputAssign < 0 || ps->outputAssign == 2;
    toneActive = ownShaping && ps->tone.valid && (toneEngineOn == nullptr || toneEngineOn->load());
    if (toneActive)
    {
        shape = ps->tone; toneVel = midiVel / 127.0f; lfoTime = 0.0f; lfoPh = 0.0f; lfoSH = 0.0f;
        // Env Time on Velocity: velocity alta encurta ataque/decays (ate ~40 passos do valor 0-127; escala aproximada)
        int tvaP[7], tvfP[7];
        for (int i = 0; i < 7; ++i) { tvaP[i] = shape.tva[i]; tvfP[i] = shape.tvf[i]; }
        const int dA = (int) std::lround (toneVel * shape.tvaTimeVel / 127.0f * 40.0f), dF = (int) std::lround (toneVel * shape.tvfTimeVel / 127.0f * 40.0f);
        for (int i : { 0, 2, 4 }) { tvaP[i] = juce::jmax (0, tvaP[i] - dA); tvfP[i] = juce::jmax (0, tvfP[i] - dF); }
        tvaEnv.start (tvaP, getSampleRate(), (int) std::lround (ps->ownAttack.load() * 127.0f));
        tvfEnv.start (tvfP, getSampleRate());
        cutKFMul = ps->fixedPitch ? 1.0f : std::exp2 (juce::jlimit (-4.0f, 4.0f, (midiNoteNumber - 60) / 12.0f * pitchKeyFollowFactor (shape.cutoffKF)));
        pEnvCents = (shape.pEnvAD - 12) * 100.0f; pEnvTarget = 0.0f; pEnvInc = 0.0f;
        if (shape.pEnvAD != 12) pitchEnvGo (0.0f, shape.pEnvA); else pEnvCents = 0.0f;
        if (! ps->fixedPitch)
            tuneOffsetCents += (double) (pitchKeyFollowFactor (shape.pitchKF) - 1.0f) * (midiNoteNumber - 60) * 100.0;
    }
    const float attackSrc  = ownShaping ? ps->ownAttack.load()  : (attackParam  != nullptr ? attackParam->load()  : 0.0f);
    const float releaseSrc = ownShaping ? ps->ownRelease.load() : (releaseParam != nullptr ? releaseParam->load() : 0.0f);
    const float attackAdd  = toneActive ? 0.0f : attackSrc  * 2.0f; // ate +2s (o motor de Tone usa o TVA do Tone)
    const float releaseAdd = toneActive ? 0.0f : releaseSrc * 3.0f; // ate +3s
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
        const double noteDiffCents = (ps->fixedPitch ? 0 : (midiNoteNumber - rootKey)) * 100.0 + coarse * 100.0 + fine + tuneOffsetCents;
        const double ratioPitch = std::pow (2.0, noteDiffCents / 1200.0);
        layer.posDelta = ratioPitch * (sample->sampleRate / getSampleRate());

        const int sampleModes = g.get (54 /*sampleModes*/, 0);
        layer.looping = (sampleModes == 1 || sampleModes == 3) && layer.loopEnd > layer.loopStart;

        layer.gain = centibelsToGain ((int16_t) g.get (48 /*initialAttenuation*/, 0)) * ps->shapeVelocity (velocity) * ps->velocityWeight (midiVel) * ps->partGain;  // Level da Secao e aplicado ao vivo em renderNextBlock
        layer.pan = juce::jlimit (-1.0f, 1.0f, g.get (17 /*pan*/, 0) / 500.0f); // Pan da Secao: ao vivo em renderNextBlock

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
    if (allowTailOff && oneShot) return;   // Rhythm sem sustain: o note-off nao corta
    if (allowTailOff && toneActive)
    {   // motor de Tone: o TVA/TVF do Tone fazem o release; o fim da voz e quando o TVA zera
        const auto* lps = dynamic_cast<SF2PresetSound*> (getCurrentlyPlayingSound().get());
        tvaEnv.release (lps != nullptr ? (int) std::lround (lps->ownRelease.load() * 127.0f) : shape.tva[6]);
        tvfEnv.release (shape.tvf[6]);
        if (shape.pEnvRD != 12) pitchEnvGo ((shape.pEnvRD - 12) * 100.0f, shape.pEnvR);
    }
    else if (allowTailOff) { for (auto& l : layers) l.env.noteOff(); }
    else { layers.clear(); clearCurrentNote(); }
}

void SF2Voice::renderNextBlock (juce::AudioBuffer<float>& out, int startSample, int numSamples)
{
    if (layers.empty()) return;

    // Valores ao vivo da Secao (Tone Palette): Level, Pan, Tuning, Cutoff, Resonance
    const auto* lps = dynamic_cast<SF2PresetSound*> (getCurrentlyPlayingSound().get());
    const float secGain = lps != nullptr ? lps->sectionGain.load() : 1.0f;
    const float secPan  = lps != nullptr ? lps->sectionPan.load()  : 0.0f;
    const float liveTune = lps != nullptr ? lps->fineCents.load() - startFine : 0.0f;
    if (ownShaping && lps != nullptr)
    { ownCutoff = lps->ownCutoff.load(); ownResonance = lps->ownResonance.load(); ownLevel = lps->ownLevel.load(); }

    // Fader "Cutoff": 0..1 mapeado em 20 Hz..20 kHz (log). Fader "Resonance": Q de 0.7 a 8.
    const float cutoffSlider = ownShaping ? ownCutoff : (cutoffParam != nullptr ? cutoffParam->load() : 1.0f);
    const float resonanceSlider = ownShaping ? ownResonance : (resonanceParam != nullptr ? resonanceParam->load() : 0.0f);
    const float sliderCutoffHz = 20.0f * std::pow (1000.0f, cutoffSlider);
    const float brightness = brightnessParam != nullptr ? brightnessParam->load() : 0.5f; // BRIGHTNESS: +-2 oitavas
    const float finalCutoffHz = juce::jlimit (20.0f, 20000.0f, juce::jmin (sliderCutoffHz, filterCapHz) * std::exp2 ((brightness - 0.5f) * 4.0f));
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
        float toneGainNow = 1.0f, toneCents = 0.0f, toneCutMul = 1.0f;
        if (toneActive)
        {
            const float tva = tvaEnv.next(), tvf = tvfEnv.next();
            if (pEnvInc != 0.0f) { pEnvCents += pEnvInc; if ((pEnvInc > 0.0f) == (pEnvCents >= pEnvTarget)) { pEnvCents = pEnvTarget; pEnvInc = 0.0f; } }
            lfoTime += 1.0f / (float) getSampleRate();
            const float delayS = shape.lfoDelay * 0.15f, riseS = shape.lfoRise * 0.2f;
            const float fade = lfoTime < delayS ? 0.0f : (riseS <= 0.0f ? 1.0f : juce::jmin (1.0f, (lfoTime - delayS) / riseS));
            const float rateHz = 0.1f * std::pow (300.0f, shape.lfoRate / 127.0f);
            lfoPh += rateHz / (float) getSampleRate();
            if (lfoPh >= 1.0f) { lfoPh -= 1.0f; lfoSH = (float) (std::rand() % 2001 - 1000) * 0.001f; }
            float w = 0.0f;
            switch (shape.lfoWave)
            {
                case 0: w = lfoPh < 0.5f ? 4.0f * lfoPh - 1.0f : 3.0f - 4.0f * lfoPh; break;            // triangulo
                case 1: w = std::sin (juce::MathConstants<float>::twoPi * lfoPh); break;                // seno
                case 2: w = lfoPh < 0.5f ? 1.0f : -1.0f; break;                                         // quadrada
                case 3: w = 2.0f * lfoPh - 1.0f; break;                                                 // dente de serra
                default: w = lfoSH; break;                                                              // aleatoria
            }
            const float lfo = w * fade;
            const float velFactor = 1.0f - (shape.tvfDepthVelo / 127.0f) * (1.0f - toneVel);
            const float depth = (shape.tvfDepth - 64) / 63.0f * velFactor;
            toneCutMul = cutKFMul * std::exp2 (tvf * depth * 4.0f + lfo * ((shape.tvfMod - 64) / 63.0f) * 2.0f);
            toneCents = lfo * ((shape.pitchMod - 64) / 63.0f) * 200.0f + pEnvCents;
            toneGainNow = tva * juce::jmax (0.0f, 1.0f + lfo * ((shape.tvaMod - 64) / 63.0f) * 0.5f);
        }
        const float cents = (float) glideCents + toneCents + liveTune + bendCents + mod * vibDepth * std::sin (lfoPhase);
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
            const float lp = juce::jlimit (-1.0f, 1.0f, layer.pan + secPan);
            const float sig = s * layer.gain * e * toneGain * secGain * toneGainNow;
            left  += sig * (lp <= 0.0f ? 1.0f : 1.0f - lp);
            right += sig * (lp >= 0.0f ? 1.0f : 1.0f + lp);

            layer.pos += layer.posDelta * pitchMul;
            if (layer.env.isActive()) anyActive = true;
            else layer.sample = nullptr; // envelope (release) terminou: esta camada para de soar
        }

        if (toneActive) voiceCutoffHz = juce::jlimit (20.0f, 20000.0f, voiceCutoffHz * toneCutMul);
        filterL.update (voiceCutoffHz, q);
        filterR.update (voiceCutoffHz, q);
        left  = (toneActive ? filterL.process (left, shape.tvfMode) : filterL.processLowpass (left)) * modGain;
        right = (toneActive ? filterR.process (right, shape.tvfMode) : filterR.processLowpass (right)) * modGain;

        if (out.getNumChannels() > 0) out.addSample (0, startSample + i, left);
        if (out.getNumChannels() > 1) out.addSample (1, startSample + i, right);
        if (out.getNumChannels() >= 6)   // barramentos de envio: 2/3 = Reverb, 4/5 = Chorus
        {
            if (sendRev) { out.addSample (2, startSample + i, left); out.addSample (3, startSample + i, right); }
            if (sendCho) { out.addSample (4, startSample + i, left); out.addSample (5, startSample + i, right); }
        }

        if (toneActive && (tvaEnv.finished() || tvaEnv.silentSustain())) { layers.clear(); clearCurrentNote(); return; }
        if (! anyActive) { layers.clear(); clearCurrentNote(); return; }
    }
}

#include "PluginProcessor.h"
#include "EmbeddedSyx.h"
#include "PluginEditor.h"
#include "SF2Voice.h"

D70Processor::D70Processor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "D70", createLayout())
{
    // Banco de fabrica embutido: Tones/Patches/Performances ja disponiveis sem carregar o .syx.
    sysexBank.loadFromMemory (kEmbeddedSyx, (size_t) kEmbeddedSyxSize, "d70_orig.syx (embutido)");

    auto* cutoff    = apvts.getRawParameterValue ("cutoff");
    auto* resonance = apvts.getRawParameterValue ("resonance");
    auto* attack    = apvts.getRawParameterValue ("attack");
    auto* release   = apvts.getRawParameterValue ("release");
    auto* tone      = apvts.getRawParameterValue ("tone");

    for (int i = 0; i < 64; ++i)
    {
        auto* v = new SF2Voice();
        v->setControlPointers (cutoff, resonance, attack, release, tone);
        v->setPerformancePointers (&bendNorm, &modNorm, &bendUpSemis, &bendDownSemis, &modVibCents, &modFunction, &modDepthNorm, &bendMask, &modMask);
        v->setPortaManualPointers (&portaManual, &portaManualTime);
        v->setToneEnginePointer (&toneEngine);
        v->setBrightnessPointer (apvts.getRawParameterValue ("brightness"));
        synth.addVoice (v);
    }
    { const int d[11] = { 2, 16, 16, 0, 0, 1, 20, 10, 5, 5, 0 }; for (int i = 0; i < 11; ++i) fxParam[i].store (d[i]); }
    tryLoadDefaultSoundFont();
}

void D70Processor::tryLoadDefaultSoundFont()
{
    using Dir = juce::File::SpecialLocationType;
    const juce::String rel = "D70Synth/Assets/SF2/D70 Tones.sf2";
    for (auto loc : { Dir::userApplicationDataDirectory, Dir::commonApplicationDataDirectory })
    {
        auto f = juce::File::getSpecialLocation (loc).getChildFile (rel);
        if (f.existsAsFile() && loadSoundFont (f))
            return;
    }
}

bool D70Processor::loadSoundFont (const juce::File& file)
{
    // O audio nao pode ler o SoundFont enquanto ele e recarregado (os Sounds guardam referencias
    // para os presets antigos): para as vozes, remove os Sounds e segura o lock durante a troca.
    const juce::ScopedLock sl (sfLock);
    synth.allNotesOff (0, false);
    synth.clearSounds();
    currentPresetIndex = -1;
    soloHalf[0] = soloHalf[1] = SoloHalf{};

    if (! soundFont.loadFromFile (file))
        return false;

    presetNames.clear();
    for (auto& p : soundFont.getPresets())
        presetNames.add (juce::String (p.bank) + " - " + p.name.trim());

    loadedSfPath = file.getFullPathName();
    setCurrentPresetByIndex (0);
    return true;
}

void D70Processor::retuneSoloVoices (int half, int voiceKey, int newNote)
{
    for (int i = 0; i < synth.getNumVoices(); ++i)
        if (auto* v = dynamic_cast<SF2Voice*> (synth.getVoice (i)))
            if (v->isKeyDown() && v->getCurrentlyPlayingNote() == voiceKey && v->getHalf() == half)
                if (soloChannel == 0 || v->getCurrentlyPlayingNote() >= 0)
                    if (auto* ps = dynamic_cast<SF2PresetSound*> (v->getCurrentlyPlayingSound().get()))
                        if (soloChannel == 0 || ps->partChannel == soloChannel)
                            v->legatoRetune (newNote);
}

void D70Processor::setHold (bool on)
{
    holdOn.store (on);
    synth.handleController (1, 64, on ? 127 : 0);
}

void D70Processor::stepPreset (int delta)
{
    const int n = (int) soundFont.getPresets().size();
    if (n <= 0) return;
    const int base = currentPresetIndex >= 0 ? currentPresetIndex : 0;
    setCurrentPresetByIndex (((base + delta) % n + n) % n);
}

void D70Processor::panic()
{
    synth.allNotesOff (0, false);
    bendNorm.store (0.0f);
    modNorm.store (0.0f);
    setHold (false);
}

void D70Processor::setCurrentPresetByIndex (int index)
{
    soloHalf[0] = soloHalf[1] = SoloHalf{}; // preset avulso = polifonico
    soloChannel = 0; rhythmChannel = 0;
    synth.clearSounds();
    const auto& presets = soundFont.getPresets();
    if (index < 0 || index >= (int) presets.size()) return;
    synth.addSound (new SF2PresetSound (soundFont, presets[(size_t) index]));
    currentPresetIndex = index;
}

int D70Processor::getNumEditableSections() const
{
    int n = 0;
    for (int i = 0; i < synth.getNumSounds(); ++i)
        if (auto* s = dynamic_cast<SF2PresetSound*> (synth.getSound (i).get()))
            if (s->ownShaping) ++n;
    return n;
}

float D70Processor::getSectionParam (int section, int fn) const
{
    int n = 0;
    for (int i = 0; i < synth.getNumSounds(); ++i)
        if (auto* s = dynamic_cast<SF2PresetSound*> (synth.getSound (i).get()))
            if (s->ownShaping && n++ == section)
                switch (fn)
                {
                    case fnLevel:     return s->sectionGain.load();
                    case fnPan:       return s->sectionPan.load() * 0.5f + 0.5f;
                    case fnTuning:    return s->fineCents.load() / (2.0f * kTuningRangeCents) + 0.5f;
                    case fnCutoff:    return s->ownCutoff.load();
                    case fnResonance: return s->ownResonance.load();
                    case fnAttack:    return s->ownAttack.load();
                    case fnRelease:   return s->ownRelease.load();
                }
    return 0.0f;
}

void D70Processor::setSectionParam (int section, int fn, float v)
{
    v = juce::jlimit (0.0f, 1.0f, v);
    int n = 0;
    for (int i = 0; i < synth.getNumSounds(); ++i)
        if (auto* s = dynamic_cast<SF2PresetSound*> (synth.getSound (i).get()))
            if (s->ownShaping && n++ == section)
            {
                switch (fn)
                {
                    case fnLevel:     s->sectionGain.store (v); break;
                    case fnPan:       s->sectionPan.store (v * 2.0f - 1.0f); break;
                    case fnTuning:    s->fineCents.store ((v - 0.5f) * 2.0f * kTuningRangeCents); break;
                    case fnCutoff:    s->ownCutoff.store (v); break;
                    case fnResonance: s->ownResonance.store (v); break;
                    case fnAttack:    s->ownAttack.store (v); break;
                    case fnRelease:   s->ownRelease.store (v); break;
                }
                return;
            }
}

void D70Processor::setCurrentPatchSections (const std::vector<PatchSection>& sections)
{
    synth.clearSounds();
    const auto& presets = soundFont.getPresets();
    int added = 0;
    for (const auto& sec : sections)
    {
        if (sec.sf2PresetIndex < 0 || sec.sf2PresetIndex >= (int) presets.size()) continue;
        auto* snd = new SF2PresetSound (soundFont, presets[(size_t) sec.sf2PresetIndex],
                                        sec.gain, sec.pan);
        snd->ownShaping = true;
        snd->ownCutoff = sec.cutoff; snd->ownResonance = sec.resonance;
        snd->ownAttack = sec.attack; snd->ownRelease = sec.release; snd->ownLevel = sec.level;
        snd->keyLo = sec.keyLo; snd->keyHi = sec.keyHi;
        snd->keyShift = sec.keyShift; snd->fineCents = sec.fineCents;
        snd->velCurve = sec.velCurve; snd->velSens = sec.velSens;
        snd->velMode = sec.velMode; snd->velThreshold = sec.velThreshold; snd->velRole = sec.velRole;
        snd->portaOn = sec.portaOn; snd->portaTime = sec.portaTime;
        snd->tone = sec.tone; snd->outputAssign = sec.outputAssign;
        snd->partChannel = sec.partChannel; snd->partGain = sec.partGain;
        snd->portaAuto = sec.portaAuto; snd->half = sec.half & 1; snd->legatoFlag = &legatoHint[sec.half & 1];
        synth.addSound (snd);
        ++added;
    }
    currentPresetIndex = -1; // modo multi-camada: nao ha "um" preset atual
    juce::ignoreUnused (added);
}

juce::AudioProcessorValueTreeState::ParameterLayout D70Processor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    for (const auto& c : kPanelControls)
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { c.id, 1 }, c.name, 0.0f, 1.0f, 0.5f));
    return layout;
}

void D70Processor::prepareToPlay (double sr, int blockSize)
{
    synth.setCurrentPlaybackSampleRate (sr);

    juce::dsp::ProcessSpec spec { sr, (juce::uint32) blockSize, 2 };
    fx.prepare (sr, juce::jmax (blockSize, 512) * 2);
    fxBuf.setSize (6, juce::jmax (blockSize, 512), false, false, true);
}

void D70Processor::handleCC (int cc, int value)
{
    const int lt = learnTarget.load();
    if (lt >= 0 && lt < 9 && cc != 0 && cc != 32 && cc < 120)
    {
        for (auto& l : learnedCC) if (l == cc) l = -1;   // um CC controla um so fader
        learnedCC[lt] = cc;
        learnTarget.store (-1);
    }
    for (int i = 0; i < 9; ++i)
        if (learnedCC[i] == cc)
        {
            if (i >= 1 && i <= 4 && getNumEditableSections() > 0) setSectionParam (i - 1, paletteFnSel.load(), value / 127.0f);
            else if (auto* p = apvts.getParameter (kPanelControls[i].id)) p->setValueNotifyingHost (value / 127.0f);
            return;
        }
    if (cc == 1) { modNorm.store (value / 127.0f); return; }
    if (cc >= 16 && cc <= 19 && getNumEditableSections() > 0)   // Tone Palette Slider 1-4: edita a Secao com a funcao atual
    {
        setSectionParam (cc - 16, paletteFnSel.load(), value / 127.0f);
        return;
    }
    if (cc == 65) { portaManual.store (value >= 64); return; }   // Portamento On/Off (padrao MIDI)
    if (cc == 5)  { portaManualTime.store (juce::jlimit (0, 127, value)); return; } // Portamento Time
    if (cc >= 80 && cc <= 83)
    {
        const int on = value >= 64 ? 1 : 0;
        const bool rising = on != 0 && buttonState[cc - 80] == 0;
        buttonState[cc - 80] = on;
        if (cc == 80) setHold (on != 0);   // pedal switch
        else if (rising && cc == 81) stepPreset (+1);
        else if (rising && cc == 82) panic();
        else if (rising && cc == 83) stepPreset (-1);
        return;
    }
    for (int i = 0; i < 9; ++i)
        if (learnedCC[i] < 0 && kPanelControls[i].defaultCC == cc)
            if (auto* p = apvts.getParameter (kPanelControls[i].id))
                p->setValueNotifyingHost (value / 127.0f);
}

void D70Processor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    buffer.clear();
    const juce::ScopedTryLock tryLock (sfLock);
    if (! tryLock.isLocked()) { midi.clear(); return; } // SoundFont sendo trocado

    // Notas tocadas no teclado virtual do editor entram junto com o MIDI do host/USB.
    keyboardState.processNextMidiBuffer (midi, 0, buffer.getNumSamples(), true);

    for (const auto meta : midi)
    {
        const auto m = meta.getMessage();
        if (m.isController()) handleCC (m.getControllerNumber(), m.getControllerValue());
        else if (m.isPitchWheel()) bendNorm.store (juce::jlimit (-1.0f, 1.0f, (m.getPitchWheelValue() - 8192) / 8192.0f));
    }

    applyRhythmMute (midi);

    // Key Assign Solo: cada nota nova numa metade em Solo corta a anterior dessa metade.
    // Com Solo Legato, nota nova com tecla ainda segurada NAO retrigera: a voz so troca de tom
    // (e ao soltar a ultima tecla, volta para a anterior ainda segurada).
    if (soloHalf[0].on || soloHalf[1].on)
    {
        juce::MidiBuffer out;
        for (const auto meta : midi)
        {
            auto m = meta.getMessage();
            bool drop = false;
            if ((m.isNoteOn() || m.isNoteOff()) && (soloChannel == 0 || m.getChannel() == soloChannel))
            {
                const int n = m.getNoteNumber();
                for (int hi = 0; hi < 2; ++hi)
                {
                    auto& h = soloHalf[hi];
                    if (! h.on || n < h.lo || n > h.hi) continue;

                    if (m.isNoteOn())
                    {
                        legatoHint[hi].store (h.n > 0);
                        const bool legato = h.legato && h.n > 0 && h.lastNote >= 0;
                        if (h.n < 16) h.stack[h.n++] = n;
                        if (legato)
                        {
                            retuneSoloVoices (hi, h.lastNote, n);
                            h.sounding = n;
                            drop = true;
                        }
                        else
                        {
                            if (h.lastNote >= 0 && h.lastNote != n)
                                out.addEvent (juce::MidiMessage::noteOff (m.getChannel(), h.lastNote), meta.samplePosition);
                            h.lastNote = n; h.sounding = n;
                        }
                    }
                    else
                    {
                        int idx = -1;
                        for (int k = 0; k < h.n; ++k) if (h.stack[k] == n) { idx = k; break; }
                        if (idx >= 0) { for (int k = idx; k + 1 < h.n; ++k) h.stack[k] = h.stack[k + 1]; --h.n; }
                        if (h.legato && h.lastNote >= 0)
                        {
                            if (h.n == 0)
                            {   // ultima tecla solta: solta a voz (pela tecla "dona" dela)
                                m = juce::MidiMessage::noteOff (m.getChannel(), h.lastNote);
                                h.lastNote = h.sounding = -1;
                            }
                            else
                            {
                                if (n == h.sounding) { h.sounding = h.stack[h.n - 1]; retuneSoloVoices (hi, h.lastNote, h.sounding); }
                                drop = true;
                            }
                        }
                        else if (h.n == 0) h.lastNote = h.sounding = -1;
                    }
                }
            }
            if (! drop) out.addEvent (m, meta.samplePosition);
        }
        midi.swapWith (out);
    }

    const int n = buffer.getNumSamples();
    if (fxBuf.getNumChannels() != 6 || fxBuf.getNumSamples() < n) fxBuf.setSize (6, n, false, false, true);
    fxBuf.clear();
    synth.renderNextBlock (fxBuf, midi, 0, n);

    // Efeitos do D-70 (Reverb + Chorus) com os parametros da Performance; envio por Secao (Output Assign).
    // Os faders Chorus/Reverb do painel escalam o nivel de envio (0,5 = nivel da Performance).
    if (buffer.getNumChannels() >= 2)
    {
        buffer.copyFrom (0, 0, fxBuf, 0, 0, n);
        buffer.copyFrom (1, 0, fxBuf, 1, 0, n);
        FxParams fp;
        fp.revType = fxParam[0].load(); fp.revTime = fxParam[1].load(); fp.revLevel = fxParam[2].load(); fp.revFb = fxParam[3].load();
        fp.choType = fxParam[4].load(); fp.choMode = fxParam[5].load(); fp.choLevel = fxParam[6].load(); fp.choDelay = fxParam[7].load();
        fp.choRate = fxParam[8].load(); fp.choDepth = fxParam[9].load(); fp.choFb = fxParam[10].load();
        const float revScale = *apvts.getRawParameterValue ("reverb") * 2.0f;
        const float choScale = *apvts.getRawParameterValue ("chorus") * 2.0f;
        fx.process (fp, buffer.getWritePointer (0), buffer.getWritePointer (1),
                    fxBuf.getReadPointer (2), fxBuf.getReadPointer (3), fxBuf.getReadPointer (4), fxBuf.getReadPointer (5),
                    n, revScale, choScale);
    }
    else if (buffer.getNumChannels() == 1)
    {
        buffer.copyFrom (0, 0, fxBuf, 0, 0, n);
        buffer.addFrom (0, 0, fxBuf, 1, 0, n);
        buffer.applyGain (0.5f);
    }

    buffer.applyGain (*apvts.getRawParameterValue ("volume"));
}

std::vector<sysexmap::SysexTone> D70Processor::parseSysexTones() const
{
    sysexmap::AddressSpace mem;
    for (const auto& m : sysexBank.getMessages())
        mem.addMessage (m);
    return sysexmap::extractTones (mem);
}

int D70Processor::findSf2Preset (int mediaBank, int number1Based) const
{
    if (mediaBank == 0) return -1; // U1-U32/D1-D32: nao presente no SF2 do usuario
    const auto& presets = soundFont.getPresets();
    for (int i = 0; i < (int) presets.size(); ++i)
        if (presets[(size_t) i].bank == mediaBank && presets[(size_t) i].presetNumber == number1Based)
            return i;
    return -1;
}

int D70Processor::findSf2PresetForTone (const sysexmap::SysexTone& tone) const
{
    return findSf2Preset (tone.mediaBank, tone.sf2Number);
}

// Rhythm Part (Rhythm Setup, Table 7): uma onda por tecla (E1-G7), altura original + Coarse/Fine,
// Pan/Output Assign/TVF/TVA proprios e "Mute" (hi-hat). Soma os Sounds aos ja adicionados.
void D70Processor::addRhythmSounds (const sysexmap::SysexPerformance& perf)
{
    rhythmChannel = 0;
    for (auto& m : rhythmMute) m = -1;
    if (perf.rhythmRx < 0 || perf.rhythmRx > 15) return;

    sysexmap::AddressSpace mem;
    for (const auto& m : sysexBank.getMessages()) mem.addMessage (m);
    const auto keys = sysexmap::extractRhythm (mem);
    const auto& presets = soundFont.getPresets();
    int added = 0;
    for (const auto& k : keys)
    {
        if (! k.valid) continue;
        const int media = k.b[0];
        const int idx = findSf2Preset ((media >= 64 && media <= 66) ? media - 63 : 0, k.b[1] + 1);
        if (idx < 0 || idx >= (int) presets.size()) continue;

        auto* snd = new SF2PresetSound (soundFont, presets[(size_t) idx], 1.0f, juce::jlimit (-1.0f, 1.0f, (k.b[5] - 7) / 7.0f));
        snd->keyLo = juce::jmax (k.note, perf.rhythmZoneLo); snd->keyHi = juce::jmin (k.note, perf.rhythmZoneHi);
        snd->fixedPitch = true; snd->oneShot = k.b[7] == 1;
        snd->keyShift = k.b[8] - 12; snd->fineCents = (k.b[9] - 64) * 50.0f / 63.0f;
        snd->ownShaping = true;
        snd->ownCutoff = k.b[13] / 127.0f; snd->ownResonance = k.b[14] / 127.0f;
        snd->ownAttack = k.b[28] / 127.0f; snd->ownRelease = k.b[34] / 127.0f; snd->ownLevel = k.b[25] / 127.0f;
        snd->velCurve = juce::jlimit (0, 3, k.b[26]); snd->velSens = juce::jlimit (0, 127, k.b[27]);
        snd->outputAssign = juce::jlimit (0, 3, k.b[6]);
        snd->partChannel = perf.rhythmRx + 1; snd->partGain = juce::jlimit (0.0f, 1.0f, perf.rhythmLevel / 127.0f);
        ToneShape t; t.valid = true; t.tvfMode = juce::jlimit (0, 3, k.b[12]); t.tvfDepth = k.b[16]; t.tvfDepthVelo = k.b[17];
        for (int i = 0; i < 7; ++i) { t.tvf[i] = k.b[18 + i]; t.tva[i] = k.b[28 + i]; }
        snd->tone = t;
        synth.addSound (snd); ++added;
        rhythmMute[k.note - 28] = (k.b[3] >= 0 && k.b[3] < 76) ? k.b[3] : -1;
    }
    if (added > 0) rhythmChannel = perf.rhythmRx + 1;
}

// Hi-hat: uma nota da Rhythm corta a tecla indicada em "Mute" (nota off imediato antes do note-on).
void D70Processor::applyRhythmMute (juce::MidiBuffer& midi)
{
    if (rhythmChannel == 0) return;
    juce::MidiBuffer out; bool any = false;
    for (const auto meta : midi)
    {
        const auto m = meta.getMessage();
        if (m.isNoteOn() && m.getChannel() == rhythmChannel)
        {
            const int idx = m.getNoteNumber() - 28;
            if (idx >= 0 && idx < 76 && rhythmMute[idx] >= 0 && rhythmMute[idx] != idx)
            {
                out.addEvent (juce::MidiMessage::noteOff (rhythmChannel, 28 + rhythmMute[idx]), meta.samplePosition);
                any = true;
            }
        }
        out.addEvent (m, meta.samplePosition);
    }
    if (any) midi.swapWith (out);
}

void D70Processor::applySysexTone (const sysexmap::SysexTone& tone)
{
    lastSyxKind = 2; lastSyxSlot = tone.slot; lastSyxBank = tone.bank;
    // Troca tambem o som de verdade: acha, no SoundFont carregado, a waveform
    // PCM original que este Tone usa (Original Tone Media + Number, Table 6)
    // e seleciona esse preset — assim escolher um Tone do .syx nao so move
    // os faders, mas toca a amostra certa (nao a que estava tocando antes).
    const int sfIdx = findSf2PresetForTone (tone);
    if (sfIdx >= 0) setCurrentPresetByIndex (sfIdx);

    // Tone avulso: o som passa a ser uma "Secao" editavel (Tone Palette) com os envelopes/LFO reais do Tone.
    if (sfIdx >= 0 && synth.getNumSounds() > 0)
        if (auto* snd = dynamic_cast<SF2PresetSound*> (synth.getSound (synth.getNumSounds() - 1).get()))
        {
            snd->ownShaping = true;
            snd->ownCutoff = tone.cutoffNorm(); snd->ownResonance = tone.resonanceNorm();
            snd->ownAttack = tone.attackNorm(); snd->ownRelease = tone.releaseNorm();
            snd->ownLevel = tone.levelNorm();
            snd->tone = ToneShape::fromRaw (tone.raw);
        }

    lastAppliedSysexToneName = tone.name
        + (sfIdx >= 0 ? (" (" + soundFont.getPresets()[(size_t) sfIdx].name.trim() + ")")
                      : " (waveform nao encontrada no SoundFont atual)");
}

std::vector<sysexmap::SysexPerformance> D70Processor::parseSysexPerformances() const
{
    sysexmap::AddressSpace mem;
    for (const auto& m : sysexBank.getMessages())
        mem.addMessage (m);
    return sysexmap::extractPerformances (mem);
}

void D70Processor::applySysexPerformance (const sysexmap::SysexPerformance& perf)
{
    lastSyxKind = 0; lastSyxSlot = perf.slot; lastSyxBank = {};
    // Parte do teclado: 0-4 = Part 1-5. Rhythm/Off (5,6) nao tem Patch tocavel aqui: usa a Part 1.
    const int kb = perf.keyboardPart >= 0 && perf.keyboardPart <= 4 ? perf.keyboardPart : 0;
    const auto& part = perf.parts[kb];

    for (int i = 0; i < 11; ++i) fxParam[i].store (perf.fx[i]);
    bendUpSemis.store ((float) part.bendUp);
    bendDownSemis.store ((float) part.bendDown);
    // Mod so vira vibrato quando a funcao e LFO Pitch (2) ou Pitch (5) e o destino nao e Off;
    // TVF/TVA/LFO TVF/LFO TVA nao foram modelados (a roda fica sem efeito nesses casos).
    const bool pitchMod = (part.modFunction == 2 || part.modFunction == 5) && part.modDest != 0;
    modVibCents.store (pitchMod ? 100.0f * part.modValue / 127.0f : 0.0f);
    bendMask.store (part.bendDest & 3);
    modMask.store (part.modDest & 3);
    modFunction.store (part.modFunction);
    modDepthNorm.store (part.modDest != 0 ? part.modValue / 127.0f : 0.0f);

    // Multitimbral: cada Part ativa (RX channel 1-16) toca o seu Patch no proprio canal MIDI, com o
    // Output Level e a zona da Part. O teclado virtual toca a Part do teclado. (Rhythm: nao implementado.)
    auto patches = parseSysexPatches();
    auto findPatch = [&] (int slot) -> const sysexmap::SysexPatch*
    {
        for (const auto& pt : patches) if (pt.bank == "Internal" && pt.slot == slot) return &pt;
        return nullptr;
    };

    std::vector<PatchSection> all;
    juce::StringArray partNames;
    bool kbDone = false;
    for (int k = 0; k < 5; ++k)
    {
        const auto& pp = perf.parts[k];
        if (pp.rxChannel < 0 || pp.rxChannel > 15) continue;           // Part desligada
        const auto* patch = findPatch (pp.patchSelect);
        if (patch == nullptr) continue;
        auto plan = planPatch (*patch, k == kb);
        if (plan.layers.empty()) continue;
        for (auto& l : plan.layers)
        {
            l.partChannel = pp.rxChannel + 1;
            l.partGain = juce::jlimit (0.0f, 1.0f, pp.level / 127.0f);
            l.keyLo = juce::jmax (l.keyLo, pp.zoneLo); l.keyHi = juce::jmin (l.keyHi, pp.zoneHi);
            if (k != kb) { l.portaOn = false; }                        // solo/portamento so na Part do teclado
        }
        if (k == kb)
        {
            kbDone = true;
            setupSolo (*patch, plan, pp.rxChannel + 1);
            keyboardChannel.store (pp.rxChannel + 1);
        }
        partNames.add ("P" + juce::String (k + 1) + ":" + patch->name.trim());
        all.insert (all.end(), plan.layers.begin(), plan.layers.end());
    }

    if (! all.empty())
    {
        if (! kbDone) { soloHalf[0] = soloHalf[1] = SoloHalf{}; soloChannel = 0; keyboardChannel.store (1); }
        setCurrentPatchSections (all);
        addRhythmSounds (perf);
        lastAppliedSysexToneName = perf.name + " [" + partNames.joinIntoString (" ") + (rhythmChannel != 0 ? " R" : "") + "]";
        return;
    }
    // Sem Part resolvivel: tenta so o Patch da Part do teclado (comportamento antigo)
    if (const auto* patch = findPatch (part.patchSelect))
    {
        applySysexPatch (*patch);
        lastSyxKind = 0; lastSyxSlot = perf.slot; lastSyxBank = {};
        lastAppliedSysexToneName = perf.name + " > " + lastAppliedSysexToneName;
        return;
    }
    lastAppliedSysexToneName = perf.name + " (Patch " + juce::String (part.patchSelect + 1) + " nao encontrado no .syx)";
}

std::vector<sysexmap::SysexPatch> D70Processor::parseSysexPatches() const
{
    sysexmap::AddressSpace mem;
    for (const auto& m : sysexBank.getMessages())
        mem.addMessage (m);
    return sysexmap::extractPatches (mem);
}

D70Processor::PatchPlan D70Processor::planPatch (const sysexmap::SysexPatch& patch, bool setFaders)
{
    // Patch real do D-70: ate 4 Secoes (L-1/L-2/U-3/U-4), cada uma escolhe um
    // dos 128 Tones (Table 6) e soma deltas de Cutoff/Resonance/Attack/Release
    // sobre os valores do Tone (Table 52, p.208). Aqui TODAS as Secoes ligadas
    // (toneOn) cuja waveform existe no SoundFont tocam juntas, em camadas, com o
    // Level/Pan de cada Secao. Os faders globais de Cutoff/Resonance/Attack/
    // Release/Tone mostram a primeira Secao resolvida (so exibicao); o som usa
    // os valores proprios de cada camada (Tone + deltas da Secao).
    const auto tones = parseSysexTones();
    auto clamp127 = [] (int v) { return juce::jlimit (0, 127, v); };

    // Key Mode do Patch (Table 5, p.208): 0=Layer (todas as Secoes no teclado
    // inteiro), 1=Split (L-1/L-2 abaixo do Split Point, U-3/U-4 dele para cima),
    // 2=Zone (cada Secao usa o proprio Zone Lower/Upper Limit, Table 52).
    const int splitPt = juce::jlimit (0, 127, patch.splitPoint);
    auto keyLoFor = [&] (int i)
    {
        if (patch.keyMode == 1) return i >= 2 ? splitPt : 0;
        if (patch.keyMode == 2) return juce::jlimit (0, 127, patch.sections[i].zoneLower);
        return 0;
    };
    auto keyHiFor = [&] (int i)
    {
        if (patch.keyMode == 1) return i >= 2 ? 127 : juce::jmax (0, splitPt - 1);
        if (patch.keyMode == 2) return juce::jlimit (0, 127, patch.sections[i].zoneUpper);
        return 127;
    };

    PatchPlan plan;
    auto& layers = plan.layers; auto& layerNames = plan.names; auto& halfZone = plan.halfZone; // [metade][lo,hi] da uniao das zonas das camadas
    bool fadersSet = ! setFaders;

    for (int i = 0; i < 4; ++i)
    {
        const auto& sec = patch.sections[i];
        if (! sec.toneOn) continue;

        for (const auto& t : tones)
        {
            if (t.bank != "Internal" || t.slot != sec.toneSelect) continue;

            const int sfIdx = findSf2PresetForTone (t);
            if (sfIdx < 0) break;

            const auto& lu = i < 2 ? patch.lower : patch.upper;
            layers.push_back ({ sfIdx,
                                juce::jlimit (0.0f, 1.0f, sec.level / 127.0f),
                                juce::jlimit (-1.0f, 1.0f, sec.panSigned() / 7.0f),
                                clamp127 (t.cutoff      + sec.cutoffOffset())    / 127.0f,
                                clamp127 (t.resonance   + sec.resonanceOffset()) / 127.0f,
                                clamp127 (t.attackTime  + sec.attackOffset())    / 127.0f,
                                clamp127 (t.releaseTime + sec.releaseOffset())   / 127.0f,
                                t.tvaLevel / 127.0f,
                                keyLoFor (i), keyHiFor (i),
                                sec.keyShiftSemitones(),
                                // Fine Tune: manual p.113 — "64 results in a change of a semi-tone"
                                sec.fineTuneSigned() * 100.0f / 64.0f });
            {
                auto& l = layers.back();
                l.velMode = lu.velMode; l.velThreshold = lu.threshold; l.velRole = (i % 2) + 1;
                l.portaOn = lu.solo && lu.portaOn; l.portaTime = lu.portaTime;
                l.portaAuto = lu.portaMode == 1; l.half = i < 2 ? 0 : 1;
                l.tone = ToneShape::fromRaw (t.raw); l.outputAssign = juce::jlimit (0, 3, sec.outputAssign);
                if (halfZone[i < 2 ? 0 : 1][0] > l.keyLo) halfZone[i < 2 ? 0 : 1][0] = l.keyLo;
                if (halfZone[i < 2 ? 0 : 1][1] < l.keyHi) halfZone[i < 2 ? 0 : 1][1] = l.keyHi;
            }
            layerNames.add (t.name);

            if (! fadersSet)
            {
                auto setP = [this] (const char* id, int v)
                {
                    if (auto* p = apvts.getParameter (id)) p->setValueNotifyingHost (v / 127.0f);
                };
                setP ("cutoff",    clamp127 (t.cutoff      + sec.cutoffOffset()));
                setP ("resonance", clamp127 (t.resonance   + sec.resonanceOffset()));
                setP ("attack",    clamp127 (t.attackTime  + sec.attackOffset()));
                setP ("release",   clamp127 (t.releaseTime + sec.releaseOffset()));
                setP ("tone",      sec.level);
                fadersSet = true;
            }
            break;
        }
    }

    for (auto& l : layers)
    {
        l.velCurve = juce::jlimit (0, 3, patch.velocityCurve);
        l.velSens  = juce::jlimit (0, 127, patch.velocitySens);
    }
    return plan;
}

void D70Processor::setupSolo (const sysexmap::SysexPatch& patch, const PatchPlan& plan, int channel)
{
    soloChannel = channel;
    // Key Assign Solo por metade. Em Layer as duas metades cobrem o mesmo teclado:
    // se so uma estiver em Solo, o solo e ignorado (nao da pra silenciar so uma metade).
    for (int h = 0; h < 2; ++h)
    {
        const auto& lu = h == 0 ? patch.lower : patch.upper;
        soloHalf[h] = SoloHalf{};
        soloHalf[h].on = lu.solo && plan.halfZone[h][0] <= plan.halfZone[h][1];
        soloHalf[h].lo = plan.halfZone[h][0]; soloHalf[h].hi = plan.halfZone[h][1];
        soloHalf[h].legato = lu.soloLegato;
    }
    if (soloHalf[0].on != soloHalf[1].on
        && soloHalf[0].lo <= soloHalf[1].hi && soloHalf[1].lo <= soloHalf[0].hi
        && plan.halfZone[0][0] <= plan.halfZone[0][1] && plan.halfZone[1][0] <= plan.halfZone[1][1])
        soloHalf[0].on = soloHalf[1].on = false;

}

void D70Processor::applySysexPatch (const sysexmap::SysexPatch& patch)
{
    lastSyxKind = 1; lastSyxSlot = patch.slot; lastSyxBank = patch.bank;
    auto plan = planPatch (patch, true);
    setupSolo (patch, plan, 0);
    keyboardChannel.store (1);
    const auto& layers = plan.layers; const auto& layerNames = plan.names;
    if (! layers.empty()) setCurrentPatchSections (layers);

    lastAppliedSysexToneName = patch.name
        + (layers.empty() ? " (nenhuma waveform encontrada no SoundFont atual)"
                          : " [" + juce::String ((int) layers.size()) + " camada(s): " + layerNames.joinIntoString (" + ") + "]");
}

juce::AudioProcessorEditor* D70Processor::createEditor() { return new D70Editor (*this); }

void D70Processor::getStateInformation (juce::MemoryBlock& dest)
{
    auto state = apvts.copyState();
    state.setProperty ("sfPath", loadedSfPath, nullptr);
    state.setProperty ("presetIndex", currentPresetIndex, nullptr);
    { juce::String s; for (int v : learnedCC) s << v << ","; state.setProperty ("learnedCC", s, nullptr); }
    state.setProperty ("syxKind", lastSyxKind, nullptr);
    state.setProperty ("syxSlot", lastSyxSlot, nullptr);
    state.setProperty ("syxBank", lastSyxBank, nullptr);
    state.setProperty ("toneEngine", toneEngine.load(), nullptr);
    state.setProperty ("portaManual", portaManual.load(), nullptr);
    state.setProperty ("portaManualTime", portaManualTime.load(), nullptr);
    if (auto xml = state.createXml()) copyXmlToBinary (*xml, dest);
}

void D70Processor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
    {
        auto state = juce::ValueTree::fromXml (*xml);
        apvts.replaceState (state);
        auto path = state.getProperty ("sfPath").toString();
        auto idx = (int) state.getProperty ("presetIndex", -1);
        if (path.isNotEmpty() && loadSoundFont (juce::File (path)) && idx >= 0)
            setCurrentPresetByIndex (idx);
        { auto t = juce::StringArray::fromTokens (state.getProperty ("learnedCC").toString(), ",", ""); for (int i = 0; i < 9; ++i) learnedCC[i] = i < t.size() && t[i].isNotEmpty() ? t[i].getIntValue() : -1; }
        toneEngine.store ((bool) state.getProperty ("toneEngine", true));
        portaManual.store ((bool) state.getProperty ("portaManual", false));
        portaManualTime.store ((int) state.getProperty ("portaManualTime", 40));

        // Reaplica o Tone/Patch/Performance do .syx que estava ativo (procura por banco+slot)
        const int kind = (int) state.getProperty ("syxKind", -1), slot = (int) state.getProperty ("syxSlot", -1);
        const auto bank = state.getProperty ("syxBank").toString();
        if (path.isNotEmpty() && slot >= 0)
        {
            if (kind == 0) { for (auto& e : parseSysexPerformances()) if (e.slot == slot) { applySysexPerformance (e); break; } }
            else if (kind == 1) { for (auto& e : parseSysexPatches()) if (e.slot == slot && e.bank == bank) { applySysexPatch (e); break; } }
            else if (kind == 2) { for (auto& e : parseSysexTones()) if (e.slot == slot && e.bank == bank) { applySysexTone (e); break; } }
        }
    }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new D70Processor(); }

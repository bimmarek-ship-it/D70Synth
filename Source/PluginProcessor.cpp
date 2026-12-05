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
        synth.addVoice (v);
    }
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
    synth.clearSounds();
    const auto& presets = soundFont.getPresets();
    if (index < 0 || index >= (int) presets.size()) return;
    synth.addSound (new SF2PresetSound (soundFont, presets[(size_t) index]));
    currentPresetIndex = index;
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
    chorus.prepare (spec);
    reverb.prepare (spec);
}

void D70Processor::handleCC (int cc, int value)
{
    if (cc == 1) { modNorm.store (value / 127.0f); return; }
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
    for (const auto& c : kPanelControls)
        if (c.defaultCC == cc)
            if (auto* p = apvts.getParameter (c.id))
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
            if (m.isNoteOn() || m.isNoteOff())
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

    synth.renderNextBlock (buffer, midi, 0, buffer.getNumSamples());

    // Chorus/Reverb pos-sintese, dosados pelos faders do painel (0 = bypass seco).
    const float chorusAmt = *apvts.getRawParameterValue ("chorus");
    const float reverbAmt = *apvts.getRawParameterValue ("reverb");

    if (chorusAmt > 0.001f)
    {
        chorus.setMix (chorusAmt);
        chorus.setDepth (0.25f);
        chorus.setRate (0.6f);
        chorus.setCentreDelay (7.0f);
        chorus.setFeedback (0.15f);
        juce::dsp::AudioBlock<float> block (buffer);
        juce::dsp::ProcessContextReplacing<float> ctx (block);
        chorus.process (ctx);
    }

    if (reverbAmt > 0.001f)
    {
        juce::dsp::Reverb::Parameters rp;
        rp.roomSize = 0.6f; rp.damping = 0.5f;
        rp.wetLevel = reverbAmt; rp.dryLevel = 1.0f - reverbAmt * 0.5f;
        reverb.setParameters (rp);
        juce::dsp::AudioBlock<float> block (buffer);
        juce::dsp::ProcessContextReplacing<float> ctx (block);
        reverb.process (ctx);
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

int D70Processor::findSf2PresetForTone (const sysexmap::SysexTone& tone) const
{
    if (tone.mediaBank == 0) return -1; // Tone usa U1-U32/D1-D32, nao presente no SF2 do usuario

    const auto& presets = soundFont.getPresets();
    for (int i = 0; i < (int) presets.size(); ++i)
        if (presets[(size_t) i].bank == tone.mediaBank && presets[(size_t) i].presetNumber == tone.sf2Number)
            return i;
    return -1;
}

void D70Processor::applySysexTone (const sysexmap::SysexTone& tone)
{
    // Troca tambem o som de verdade: acha, no SoundFont carregado, a waveform
    // PCM original que este Tone usa (Original Tone Media + Number, Table 6)
    // e seleciona esse preset — assim escolher um Tone do .syx nao so move
    // os faders, mas toca a amostra certa (nao a que estava tocando antes).
    const int sfIdx = findSf2PresetForTone (tone);
    if (sfIdx >= 0) setCurrentPresetByIndex (sfIdx);

    // Aplica os valores reais (0-127 do D-70, Table 6 Tone) direto nos faders
    // do painel, convertidos para 0-1 (mesma escala dos nossos parametros).
    if (auto* p = apvts.getParameter ("cutoff"))    p->setValueNotifyingHost (tone.cutoffNorm());
    if (auto* p = apvts.getParameter ("resonance")) p->setValueNotifyingHost (tone.resonanceNorm());
    if (auto* p = apvts.getParameter ("attack"))    p->setValueNotifyingHost (tone.attackNorm());
    if (auto* p = apvts.getParameter ("release"))   p->setValueNotifyingHost (tone.releaseNorm());
    if (auto* p = apvts.getParameter ("tone"))      p->setValueNotifyingHost (tone.levelNorm());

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
    // Parte do teclado: 0-4 = Part 1-5. Rhythm/Off (5,6) nao tem Patch tocavel aqui: usa a Part 1.
    const int kb = perf.keyboardPart >= 0 && perf.keyboardPart <= 4 ? perf.keyboardPart : 0;
    const auto& part = perf.parts[kb];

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

    auto patches = parseSysexPatches();
    for (const auto& p : patches)
        if (p.bank == "Internal" && p.slot == part.patchSelect)
        {
            applySysexPatch (p);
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

void D70Processor::applySysexPatch (const sysexmap::SysexPatch& patch)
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

    std::vector<PatchSection> layers;
    juce::StringArray layerNames;
    int halfZone[2][2] = { { 127, 0 }, { 127, 0 } }; // [metade][lo,hi] da uniao das zonas das camadas
    bool fadersSet = false;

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

    // Key Assign Solo por metade. Em Layer as duas metades cobrem o mesmo teclado:
    // se so uma estiver em Solo, o solo e ignorado (nao da pra silenciar so uma metade).
    for (int h = 0; h < 2; ++h)
    {
        const auto& lu = h == 0 ? patch.lower : patch.upper;
        soloHalf[h] = SoloHalf{};
        soloHalf[h].on = lu.solo && halfZone[h][0] <= halfZone[h][1];
        soloHalf[h].lo = halfZone[h][0]; soloHalf[h].hi = halfZone[h][1];
        soloHalf[h].legato = lu.soloLegato;
    }
    if (soloHalf[0].on != soloHalf[1].on
        && soloHalf[0].lo <= soloHalf[1].hi && soloHalf[1].lo <= soloHalf[0].hi
        && halfZone[0][0] <= halfZone[0][1] && halfZone[1][0] <= halfZone[1][1])
        soloHalf[0].on = soloHalf[1].on = false;

    for (auto& l : layers)
    {
        l.velCurve = juce::jlimit (0, 3, patch.velocityCurve);
        l.velSens  = juce::jlimit (0, 127, patch.velocitySens);
    }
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
    }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new D70Processor(); }

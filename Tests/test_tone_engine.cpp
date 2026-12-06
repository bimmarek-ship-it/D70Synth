#include <juce_core/juce_core.h>
#include <juce_audio_basics/juce_audio_basics.h>
#include "SF2Voice.h"
#include "SysexPatchParser.h"
#include <cstdio>
#include <fstream>
#include <iterator>
int main()
{
    std::ifstream f ("/home/claude/D70Synth/Assets/Syx/d70_orig.syx", std::ios::binary);
    std::vector<unsigned char> d ((std::istreambuf_iterator<char> (f)), {});
    sysexmap::AddressSpace mem;
    for (size_t i = 0; i < d.size();) { size_t j = i; while (j < d.size() && d[j] != 0xF7) ++j; std::vector<juce::uint8> m (d.begin() + (long) i, d.begin() + (long) j + 1); mem.addMessage (m); i = j + 1; }
    auto tones = sysexmap::extractTones (mem);
    sf2::SF2File sf; sf.loadFromFile (juce::File ("/home/claude/D70Synth/Assets/SF2/D70 Tones.sf2"));
    std::atomic<float> bend { 0.0f }, mod { 0.0f }, up { 2.0f }, dn { 2.0f }, vib { 60.0f }, dep { 0.0f }, bright { 0.5f }; std::atomic<int> fn { 2 }, bm { 3 }, mm { 3 };
    std::atomic<bool> eng { true };
    int tested = 0, nan = 0, silent = 0, stuck = 0; double sumTail = 0;
    for (auto& t : tones)
    {
        if (t.bank != "Internal" || ! t.mediaBank) continue;
        int idx = -1; for (int i = 0; i < (int) sf.getPresets().size(); ++i) if (sf.getPresets()[(size_t) i].bank == t.mediaBank && sf.getPresets()[(size_t) i].presetNumber == t.sf2Number) { idx = i; break; }
        if (idx < 0) continue;
        juce::Synthesiser synth;
        for (int i = 0; i < 2; ++i) { auto* v = new SF2Voice(); v->setPerformancePointers (&bend, &mod, &up, &dn, &vib, &fn, &dep, &bm, &mm); v->setBrightnessPointer (&bright); v->setToneEnginePointer (&eng); synth.addVoice (v); }
        synth.setCurrentPlaybackSampleRate (44100);
        auto* s = new SF2PresetSound (sf, sf.getPresets()[(size_t) idx]);
        s->ownShaping = true; s->ownCutoff = t.cutoffNorm(); s->ownResonance = t.resonanceNorm(); s->ownAttack = t.attackNorm(); s->ownRelease = t.releaseNorm(); s->ownLevel = t.levelNorm();
        s->tone = ToneShape::fromRaw (t.raw); synth.addSound (s);
        const int N = 44100 / 2; juce::AudioBuffer<float> b (2, N);
        auto rend = [&] (juce::MidiBuffer m) { b.clear(); synth.renderNextBlock (b, m, 0, N); return b.getRMSLevel (0, 0, N); };
        juce::MidiBuffer on, off; on.addEvent (juce::MidiMessage::noteOn (1, 60, 0.8f), 0); off.addEvent (juce::MidiMessage::noteOff (1, 60), 0);
        float peak = 0, r = rend (on); peak = r; bool bad = ! std::isfinite (r);
        for (int k = 0; k < 3; ++k) { r = rend ({}); peak = std::max (peak, r); bad |= ! std::isfinite (r); }
        rend (off); int blocks = 0; bool active = true;
        for (; blocks < 30; ++blocks) { r = rend ({}); bad |= ! std::isfinite (r); active = synth.getVoice (0)->isVoiceActive() || synth.getVoice (1)->isVoiceActive(); if (! active) break; }
        ++tested; if (bad) ++nan; if (peak < 1e-5f) { ++silent; printf ("silent: %s\n", t.name.toRawUTF8()); } if (active) ++stuck; else sumTail += blocks * 0.5;
    }
    printf ("tones tested %d, NaN %d, silent %d, voices still active after 15 s release: %d, mean tail %.2fs\n", tested, nan, silent, stuck, sumTail / std::max (1, tested - stuck));
}

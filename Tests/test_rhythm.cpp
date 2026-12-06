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
    auto keys = sysexmap::extractRhythm (mem);
    sf2::SF2File sf; sf.loadFromFile (juce::File ("/home/claude/D70Synth/Assets/SF2/D70 Tones.sf2"));
    int valid = 0, resolved = 0, played = 0, bad = 0, silent = 0, oneshot = 0;
    for (auto& k : keys)
    {
        if (! k.valid) continue; ++valid;
        int media = k.b[0], idx = -1;
        if (media >= 64 && media <= 66)
            for (int i = 0; i < (int) sf.getPresets().size(); ++i)
                if (sf.getPresets()[(size_t) i].bank == media - 63 && sf.getPresets()[(size_t) i].presetNumber == k.b[1] + 1) { idx = i; break; }
        if (idx < 0) continue; ++resolved;
        juce::Synthesiser synth; for (int i = 0; i < 4; ++i) synth.addVoice (new SF2Voice()); synth.setCurrentPlaybackSampleRate (44100);
        auto* s = new SF2PresetSound (sf, sf.getPresets()[(size_t) idx]); s->keyLo = s->keyHi = k.note; s->fixedPitch = true; s->oneShot = k.b[7] == 1; oneshot += s->oneShot;
        synth.addSound (s);
        juce::AudioBuffer<float> b (2, 6000); b.clear(); juce::MidiBuffer m;
        m.addEvent (juce::MidiMessage::noteOn (10, k.note, 0.8f), 0); m.addEvent (juce::MidiMessage::noteOff (10, k.note), 100);
        synth.renderNextBlock (b, m, 0, 6000);
        float r = b.getRMSLevel (0, 2000, 4000); ++played;
        if (! std::isfinite (r)) ++bad; else if (r < 1e-6f) ++silent;
    }
    printf ("rhythm keys valid %d resolved %d played %d oneShot %d NaN %d silent-after-noteoff %d\n", valid, resolved, played, oneshot, bad, silent);
    return bad ? 1 : 0;
}

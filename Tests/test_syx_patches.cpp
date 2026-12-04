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
    sysexmap::AddressSpace mem; int msgs = 0;
    for (size_t i = 0; i < d.size();) { size_t j = i; while (j < d.size() && d[j] != 0xF7) ++j; std::vector<juce::uint8> m (d.begin() + (long) i, d.begin() + (long) j + 1); mem.addMessage (m); ++msgs; i = j + 1; }
    auto tones = sysexmap::extractTones (mem); auto patches = sysexmap::extractPatches (mem); auto perfs = sysexmap::extractPerformances (mem);
    printf ("msgs %d tones %zu patches %zu perfs %zu\n", msgs, tones.size(), patches.size(), perfs.size());
    sf2::SF2File sf; sf.loadFromFile (juce::File ("/home/claude/D70Synth/Assets/SF2/D70 Tones.sf2"));
    auto findSf = [&] (const sysexmap::SysexTone& t) { if (! t.mediaBank) return -1; for (int i = 0; i < (int) sf.getPresets().size(); ++i) if (sf.getPresets()[(size_t) i].bank == t.mediaBank && sf.getPresets()[(size_t) i].presetNumber == t.sf2Number) return i; return -1; };
    int resolvedTones = 0; for (auto& t : tones) if (findSf (t) >= 0) ++resolvedTones;
    printf ("tones resolved to SF2 preset: %d / %zu\n", resolvedTones, tones.size());
    int bad = 0, silent = 0, played = 0, noSec = 0;
    for (size_t pi = 0; pi < patches.size(); ++pi)
    {
        auto& p = patches[pi];
        juce::Synthesiser synth; for (int i = 0; i < 16; ++i) synth.addVoice (new SF2Voice()); synth.setCurrentPlaybackSampleRate (44100);
        int secs = 0;
        for (int s = 0; s < 4; ++s)
        {
            auto& sec = p.sections[s]; if (! sec.toneOn) continue;
            if (sec.toneSelect < 0 || sec.toneSelect >= (int) tones.size()) continue;
            int idx = findSf (tones[(size_t) sec.toneSelect]); if (idx < 0) continue;
            auto* snd = new SF2PresetSound (sf, sf.getPresets()[(size_t) idx]); snd->keyLo = 0; snd->keyHi = 127; synth.addSound (snd); ++secs;
        }
        if (! secs) { ++noSec; continue; }
        juce::AudioBuffer<float> b (2, 8000); b.clear(); juce::MidiBuffer m; m.addEvent (juce::MidiMessage::noteOn (1, 60, 0.8f), 0);
        synth.renderNextBlock (b, m, 0, 8000);
        float r = b.getRMSLevel (0, 0, 8000); ++played;
        if (! std::isfinite (r)) ++bad; else if (r < 1e-5f) ++silent;
    }
    printf ("patches played %d, no resolvable section %d, NaN %d, silent %d\n", played, noSec, bad, silent);
    printf ("first patches: "); for (int i = 0; i < 3 && i < (int) patches.size(); ++i) printf ("'%s' ", patches[(size_t) i].name.toRawUTF8()); puts ("");
    printf ("first perfs: "); for (int i = 0; i < 3 && i < (int) perfs.size(); ++i) printf ("'%s' bend %d/%d ", perfs[(size_t) i].name.toRawUTF8(), perfs[(size_t) i].parts[0].bendUp, perfs[(size_t) i].parts[0].bendDown); puts ("");
}

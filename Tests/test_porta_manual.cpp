#include <juce_core/juce_core.h>
#include <juce_audio_basics/juce_audio_basics.h>
#include "SF2Voice.h"
#include <cstdio>
static int zc (const float* d, int n) { int c = 0; for (int i = 1; i < n; ++i) if ((d[i-1] < 0) != (d[i] < 0)) ++c; return c; }
int main()
{
    sf2::SF2File sf; sf.loadFromFile (juce::File ("/home/claude/D70Synth/Assets/SF2/D70 Tones.sf2"));
    std::atomic<float> bend { 0.0f }, mod { 0.0f }, up { 2.0f }, dn { 2.0f }, vib { 60.0f }, dep { 0.0f }; std::atomic<int> fn { 2 }, bm { 3 }, mm { 3 };
    std::atomic<bool> pon { false }; std::atomic<int> pt { 80 };
    for (int mode = 0; mode < 2; ++mode)
    {
        pon = mode == 1;
        juce::Synthesiser synth; 
        for (int i = 0; i < 4; ++i) { auto* v = new SF2Voice(); v->setPerformancePointers (&bend, &mod, &up, &dn, &vib, &fn, &dep, &bm, &mm); v->setPortaManualPointers (&pon, &pt); synth.addVoice (v); }
        synth.setCurrentPlaybackSampleRate (44100);
        synth.addSound (new SF2PresetSound (sf, sf.getPresets()[0]));
        const int N = 2205; juce::AudioBuffer<float> b (2, N);
        auto rend = [&] (juce::MidiBuffer m) { b.clear(); synth.renderNextBlock (b, m, 0, N); return zc (b.getReadPointer (0), N); };
        juce::MidiBuffer on1; on1.addEvent (juce::MidiMessage::noteOn (1, 48, 0.8f), 0);
        rend (on1); rend ({}); 
        juce::MidiBuffer off, on2; off.addEvent (juce::MidiMessage::noteOff (1, 48), 0); on2.addEvent (juce::MidiMessage::noteOn (1, 60, 0.8f), 0);
        int z0 = rend (off), z1 = 0;  z1 = rend (on2); int z2 = 0; for (int i = 0; i < 20; ++i) z2 = rend ({});
        printf ("porta %s: first block after note 60 zc=%d, ~0.9s later zc=%d\n", mode ? "ON" : "OFF", z1, z2);
    }
}

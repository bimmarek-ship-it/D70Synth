#include <juce_core/juce_core.h>
#include <juce_audio_basics/juce_audio_basics.h>
#include "SF2Voice.h"
#include <cstdio>
static int zc (const float* d, int n) { int c = 0; for (int i = 1; i < n; ++i) if ((d[i-1] < 0) != (d[i] < 0)) ++c; return c; }
int main()
{
    sf2::SF2File sf; sf.loadFromFile (juce::File ("/home/claude/D70Synth/Assets/SF2/D70 Tones.sf2"));
    int idx = 0; for (int i = 0; i < (int) sf.getPresets().size(); ++i) if (sf.getPresets()[(size_t) i].name.containsIgnoreCase ("ORGAN")) { idx = i; break; }
    printf ("preset %s\n", sf.getPresets()[(size_t) idx].name.toRawUTF8());
    juce::Synthesiser synth; std::vector<SF2Voice*> vs;
    std::atomic<float> bend { 0.0f }, mod { 0.0f }, up { 2.0f }, dn { 2.0f }, vib { 60.0f }; std::atomic<int> fn { 2 }, bm { 3 }, mm { 3 }; std::atomic<float> dep { 0.0f };
    for (int i = 0; i < 4; ++i) { auto* v = new SF2Voice(); v->setPerformancePointers (&bend, &mod, &up, &dn, &vib, &fn, &dep, &bm, &mm); synth.addVoice (v); vs.push_back (v); }
    synth.setCurrentPlaybackSampleRate (44100);
    synth.addSound (new SF2PresetSound (sf, sf.getPresets()[(size_t) idx]));
    const int N = 22050;
    auto rend = [&] (juce::MidiBuffer m) { juce::AudioBuffer<float> b (2, N); b.clear(); synth.renderNextBlock (b, m, 0, N); return zc (b.getReadPointer (0), N); };
    juce::MidiBuffer on; on.addEvent (juce::MidiMessage::noteOn (1, 60, 0.8f), 0);
    int a = rend (on); int a2 = rend ({});
    printf ("note60 zc %d then %d\n", a, a2);
    for (auto* v : vs) if (v->isKeyDown()) v->legatoRetune (72);
    int b = rend ({});
    printf ("after legato retune to 72 zc %d (ratio %.2f, expect ~2)\n", b, (double) b / a2);
    bend = 1.0f; int c = rend ({});
    printf ("bend +1 (2 st) zc %d (ratio vs retuned %.3f, expect ~1.122)\n", c, (double) c / b);
    return 0;
}

#include <juce_core/juce_core.h>
#include <juce_audio_basics/juce_audio_basics.h>
#include "SF2Voice.h"
#include <cstdio>
static int zc (const float* d, int n) { int c = 0; for (int i = 1; i < n; ++i) if ((d[i-1] < 0) != (d[i] < 0)) ++c; return c; }
static float rms (const float* d, int n) { double s = 0; for (int i = 0; i < n; ++i) s += d[i]*d[i]; return (float) std::sqrt (s / n); }
int main()
{
    sf2::SF2File sf; sf.loadFromFile (juce::File ("/home/claude/D70Synth/Assets/SF2/D70 Tones.sf2"));
    std::atomic<float> bend { 0.0f }, mod { 0.0f }, up { 2.0f }, dn { 2.0f }, vib { 60.0f }, dep { 0.0f }, bright { 0.5f }; std::atomic<int> fn { 2 }, bm { 3 }, mm { 3 };
    juce::Synthesiser synth;
    for (int i = 0; i < 4; ++i) { auto* v = new SF2Voice(); v->setPerformancePointers (&bend, &mod, &up, &dn, &vib, &fn, &dep, &bm, &mm); v->setBrightnessPointer (&bright); synth.addVoice (v); }
    synth.setCurrentPlaybackSampleRate (44100);
    auto* snd = new SF2PresetSound (sf, sf.getPresets()[0]); snd->ownShaping = true; snd->ownCutoff = 1.0f; synth.addSound (snd);
    const int N = 8820; juce::AudioBuffer<float> b (2, N);
    auto rend = [&] (juce::MidiBuffer m) { b.clear(); synth.renderNextBlock (b, m, 0, N); };
    juce::MidiBuffer on; on.addEvent (juce::MidiMessage::noteOn (1, 60, 0.8f), 0);
    rend (on); rend ({});
    float r0 = rms (b.getReadPointer (0), N), z0 = (float) zc (b.getReadPointer (0), N);
    snd->sectionGain.store (0.25f); rend ({}); float r1 = rms (b.getReadPointer (0), N);
    printf ("level 1.0 -> 0.25: rms %.4f -> %.4f (ratio %.2f, expect ~0.25)\n", r0, r1, r1 / r0);
    snd->fineCents.store (78.125f); rend ({}); float z1 = (float) zc (b.getReadPointer (0), N);
    printf ("tuning +78c: zc ratio %.3f (expect ~1.046)\n", z1 / z0);
    snd->fineCents.store (0.0f); snd->sectionPan.store (1.0f); rend ({});
    printf ("pan +1: L rms %.5f R rms %.5f (L should be ~0)\n", rms (b.getReadPointer (0), N), rms (b.getReadPointer (1), N));
    snd->sectionPan.store (0.0f); snd->sectionGain.store (1.0f); snd->ownCutoff.store (0.05f); rend ({}); float r2 = rms (b.getReadPointer (0), N);
    printf ("cutoff 1.0 -> 0.05: rms %.4f -> %.4f (should drop)\n", r0, r2);
    snd->ownCutoff.store (1.0f); bright.store (0.0f); rend ({}); printf ("brightness 0: rms %.4f (should drop vs %.4f)\n", rms (b.getReadPointer (0), N), r0);
}

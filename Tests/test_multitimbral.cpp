#include <juce_core/juce_core.h>
#include <juce_audio_basics/juce_audio_basics.h>
#include "SF2Voice.h"
#include <cstdio>
int main()
{
    sf2::SF2File sf; sf.loadFromFile (juce::File ("/home/claude/D70Synth/Assets/SF2/D70 Tones.sf2"));
    juce::Synthesiser synth; for (int i = 0; i < 16; ++i) synth.addVoice (new SF2Voice()); synth.setCurrentPlaybackSampleRate (44100);
    auto* a = new SF2PresetSound (sf, sf.getPresets()[0]); a->partChannel = 1; a->partGain = 1.0f;
    auto* b = new SF2PresetSound (sf, sf.getPresets()[5]); b->partChannel = 2; b->partGain = 0.5f;
    synth.addSound (a); synth.addSound (b);
    auto active = [&] { int n = 0; for (int i = 0; i < synth.getNumVoices(); ++i) if (synth.getVoice (i)->isVoiceActive()) ++n; return n; };
    const int N = 2048; juce::AudioBuffer<float> buf (2, N);
    auto render = [&] (juce::MidiBuffer m) { buf.clear(); synth.renderNextBlock (buf, m, 0, N); return buf.getRMSLevel (0, 0, N); };
    juce::MidiBuffer m1; m1.addEvent (juce::MidiMessage::noteOn (1, 60, 0.8f), 0);
    float r1 = render (m1); printf ("ch1 note: voices %d rms %.4f\n", active(), r1);
    juce::MidiBuffer m2; m2.addEvent (juce::MidiMessage::noteOn (2, 64, 0.8f), 0);
    render (m2); printf ("+ch2 note: voices %d\n", active());
    juce::MidiBuffer m3; m3.addEvent (juce::MidiMessage::noteOn (3, 67, 0.8f), 0);
    render (m3); printf ("+ch3 note (no part): voices %d (expect unchanged)\n", active());
    synth.allNotesOff (0, false);
    juce::MidiBuffer m4; m4.addEvent (juce::MidiMessage::noteOn (2, 60, 0.8f), 0);
    float r2 = render (m4); printf ("ch2 only: voices %d rms %.4f\n", active(), r2);
}

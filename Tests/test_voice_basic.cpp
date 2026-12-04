#include <juce_core/juce_core.h>
#include <juce_audio_basics/juce_audio_basics.h>
#include "SF2Voice.h"
#include "SysexPatchParser.h"
#include <cstdio>
int main()
{
    sf2::SF2File sf;
    if (! sf.loadFromFile (juce::File ("/home/claude/D70Synth/Assets/SF2/D70 Tones.sf2"))) { puts ("load fail"); return 1; }
    printf ("presets %d\n", (int) sf.getPresets().size());
    juce::Synthesiser synth;
    for (int i = 0; i < 8; ++i) synth.addVoice (new SF2Voice());
    synth.setCurrentPlaybackSampleRate (44100);
    synth.addSound (new SF2PresetSound (sf, sf.getPresets()[0]));
    auto render = [&] (juce::MidiBuffer m, int n = 22050)
    {
        juce::AudioBuffer<float> b (2, n); b.clear();
        synth.renderNextBlock (b, m, 0, n);
        return b.getRMSLevel (0, 0, n);
    };
    juce::MidiBuffer on; on.addEvent (juce::MidiMessage::noteOn (1, 60, 0.8f), 0);
    printf ("rms note on: %f\n", render (on));
    printf ("rms later: %f\n", render ({}, 22050));
    // velocity
    for (float v : { 0.2f, 0.5f, 1.0f }) { synth.allNotesOff (1, false); juce::MidiBuffer m; m.addEvent (juce::MidiMessage::noteOn (1, 64, v), 0); printf ("vel %.1f rms %f\n", v, render (m, 8000)); }
    return 0;
}

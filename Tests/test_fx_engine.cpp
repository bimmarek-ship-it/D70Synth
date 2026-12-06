#include <juce_core/juce_core.h>
#include <juce_audio_basics/juce_audio_basics.h>
#include "FxEngine.h"
#include <cstdio>
static double energy (const std::vector<float>& v, int a, int b) { double s = 0; for (int i = a; i < b; ++i) s += v[(size_t) i] * v[(size_t) i]; return s; }
int main()
{
    const int sr = 44100, B = 512, N = B * 172;
    const char* rn[] = { "Room1", "Room2", "Hall1", "Hall2", "Plate", "Gate", "Delay", "CrossDelay" };
    for (int t = 0; t < 8; ++t)
    {
        FxEngine fx; fx.prepare (sr, B); FxParams p; p.revType = t; p.revLevel = 31; p.revTime = 20; p.revFb = 10;
        std::vector<float> oL ((size_t) N, 0), oR ((size_t) N, 0), in ((size_t) N, 0), z ((size_t) N, 0); in[0] = 1.0f; bool bad = false;
        for (int s = 0; s < N; s += B)
        {
            std::vector<float> l (B, 0), r (B, 0); fx.process (p, l.data(), r.data(), in.data() + s, in.data() + s, z.data(), z.data(), B, 1.0f, 1.0f);
            for (int i = 0; i < B; ++i) { oL[(size_t) (s + i)] = l[(size_t) i]; oR[(size_t) (s + i)] = r[(size_t) i]; if (! std::isfinite (l[(size_t) i])) bad = true; }
        }
        printf ("reverb %-10s energy 0-0.1s %.4f | 0.3-0.6s %.4f | 1.2-2s %.5f %s\n", rn[t], energy (oL, 0, sr / 10), energy (oL, sr * 3 / 10, sr * 6 / 10), energy (oL, sr * 12 / 10, N), bad ? "NaN!" : "");
    }
    const char* cn[] = { "Chorus1", "Chorus2", "FBChorus", "Flanger", "ShortDelay" };
    for (int t = 0; t < 5; ++t)
    {
        FxEngine fx; fx.prepare (sr, B); FxParams p; p.choType = t; p.choLevel = 20; p.choFb = 30; p.choMode = 1;
        std::vector<float> in ((size_t) N), z ((size_t) N, 0); for (int i = 0; i < N; ++i) in[(size_t) i] = 0.5f * std::sin (2 * 3.14159f * 220 * i / sr);
        double e = 0; bool bad = false;
        for (int s = 0; s < N; s += B)
        {
            std::vector<float> l (B, 0), r (B, 0); fx.process (p, l.data(), r.data(), z.data(), z.data(), in.data() + s, in.data() + s, B, 1.0f, 1.0f);
            for (int i = 0; i < B; ++i) { e += l[(size_t) i] * l[(size_t) i]; if (! std::isfinite (l[(size_t) i])) bad = true; }
        }
        printf ("chorus %-10s output energy %.2f %s\n", cn[t], e, bad ? "NaN!" : "");
    }
}

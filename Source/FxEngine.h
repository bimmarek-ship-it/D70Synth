#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_dsp/juce_dsp.h>
#include <vector>
#include <cmath>

// Efeitos do D-70: Reverb (Room1/2, Hall1/2, Plate, Gate, Delay, Cross Delay) e Chorus
// (Chorus1/2, FB-Chorus, Flanger, Short Delay), com os parametros da Performance (Table 4).
// Os algoritmos sao aproximacoes (o manual so da os nomes/faixas); nao e o DSP original.
struct FxParams
{
    int revType = 2, revTime = 16, revLevel = 16, revFb = 0;                       // 0xAD..0xB0
    int choType = 0, choMode = 1, choLevel = 20, choDelay = 10, choRate = 5, choDepth = 5, choFb = 0; // 0xB1..0xB7
};

class FxEngine
{
public:
    void prepare (double sr, int maxBlock)
    {
        sampleRate = sr;
        reverb.prepare ({ sr, (juce::uint32) maxBlock, 2 });
        reverb.reset();
        const int len = (int) (sr * 2.5);
        for (auto& d : delay) d.assign ((size_t) len, 0.0f);
        for (auto& d : chor) d.assign ((size_t) (sr * 0.12), 0.0f);
        dpos = cpos = 0; lfo = 0.0f;
        tmpRev.setSize (2, maxBlock); tmpCho.setSize (2, maxBlock);
    }

    // dryL/R: somados no resultado. rev*/cho*: sends (ja multiplicados pela quantidade desejada).
    void process (const FxParams& p, float* outL, float* outR, const float* revL, const float* revR,
                  const float* choL, const float* choR, int n, float revScale, float choScale)
    {
        if (tmpRev.getNumSamples() < n) { tmpRev.setSize (2, n); tmpCho.setSize (2, n); }
        float* rl = tmpRev.getWritePointer (0); float* rr = tmpRev.getWritePointer (1);
        float* cl = tmpCho.getWritePointer (0); float* cr = tmpCho.getWritePointer (1);
        const bool pre = p.choMode == 0;   // Chorus antes do Reverb

        // --- Chorus ---
        for (int i = 0; i < n; ++i) { cl[i] = choL[i]; cr[i] = choR[i]; }

        // chorus pre: processa ja
        if (pre) { runChorus (p, cl, cr, n); }

        // --- Reverb (entrada = send + chorus quando pre) ---
        for (int i = 0; i < n; ++i) { rl[i] = revL[i] + (pre ? cl[i] * 0.5f : 0.0f); rr[i] = revR[i] + (pre ? cr[i] * 0.5f : 0.0f); }
        runReverb (p, rl, rr, n);
        for (int i = 0; i < n; ++i) { rl[i] *= revScale; rr[i] *= revScale; }

        if (! pre)
        {
            for (int i = 0; i < n; ++i) { cl[i] += rl[i] * 0.5f; cr[i] += rr[i] * 0.5f; }
            runChorus (p, cl, cr, n);
        }
        const float cl2 = choScale;
        for (int i = 0; i < n; ++i)
        {
            outL[i] += rl[i] + cl[i] * cl2; outR[i] += rr[i] + cr[i] * cl2;
        }
    }

private:
    static float lvl (int raw) { return juce::jlimit (0.0f, 1.0f, raw / 31.0f); }

    void runChorus (const FxParams& p, float* l, float* r, int n)
    {
        const float level = lvl (p.choLevel);
        const double sr = sampleRate;
        const int len = (int) chor[0].size();
        // parametros por tipo
        float centreMs = 6.0f + p.choDelay * 0.6f, depthMs = p.choDepth / 31.0f * 4.0f, rateHz = 0.1f * std::pow (80.0f, p.choRate / 31.0f);
        float fb = juce::jlimit (0.0f, 0.85f, p.choFb / 64.0f * 0.9f);
        bool mod = true;
        switch (p.choType)
        {
            case 0: break;                                                       // Chorus 1
            case 1: centreMs += 6.0f; depthMs *= 1.4f; rateHz *= 0.7f; break;    // Chorus 2
            case 2: break;                                                       // FB-Chorus (usa o feedback)
            case 3: centreMs = 1.0f + p.choDelay * 0.15f; depthMs = juce::jmin (depthMs, centreMs * 0.8f); fb = juce::jmax (fb, 0.45f); break; // Flanger
            default: mod = false; centreMs = 10.0f + p.choDelay * 3.0f; fb = 0.0f; break; // Short Delay
        }
        if (p.choType < 2) fb = 0.0f;
        for (int i = 0; i < n; ++i)
        {
            lfo += (float) (rateHz / sr); if (lfo >= 1.0f) lfo -= 1.0f;
            float outs[2];
            float* in[2] = { l, r };
            for (int c = 0; c < 2; ++c)
            {
                const float ph = lfo + (c == 0 ? 0.0f : 0.25f);
                const float m = mod ? std::sin (juce::MathConstants<float>::twoPi * ph) : 0.0f;
                const float dMs = juce::jmax (0.5f, centreMs + m * depthMs);
                float rp = (float) cpos - dMs * 0.001f * (float) sr; while (rp < 0) rp += (float) len;
                const int i0 = (int) rp % len, i1 = (i0 + 1) % len; const float fr = rp - std::floor (rp);
                const float d = chor[(size_t) c][(size_t) i0] * (1.0f - fr) + chor[(size_t) c][(size_t) i1] * fr;
                chor[(size_t) c][(size_t) cpos] = in[c][i] + d * fb;
                outs[c] = d;
            }
            l[i] = outs[0] * level; r[i] = outs[1] * level;
            cpos = (cpos + 1) % len;
        }
    }

    void runReverb (const FxParams& p, float* l, float* r, int n)
    {
        const float level = lvl (p.revLevel);
        if (p.revType >= 6)   // Delay / Cross Delay
        {
            const int len = (int) delay[0].size();
            const int dtime = juce::jlimit (1, len - 1, (int) ((0.03 + p.revTime * 0.02) * sampleRate));
            const float fb = juce::jlimit (0.0f, 0.85f, p.revFb / 31.0f * 0.85f);
            for (int i = 0; i < n; ++i)
            {
                const int rp = (dpos - dtime + len) % len;
                const float dl = delay[0][(size_t) rp], dr = delay[1][(size_t) rp];
                if (p.revType == 6) { delay[0][(size_t) dpos] = l[i] + dl * fb; delay[1][(size_t) dpos] = r[i] + dr * fb; }
                else                { delay[0][(size_t) dpos] = l[i] + dr * fb; delay[1][(size_t) dpos] = r[i] + dl * fb; } // cruzado (ping-pong)
                l[i] = dl * level; r[i] = dr * level;
                dpos = (dpos + 1) % len;
            }
            return;
        }
        static const float room[6] = { 0.35f, 0.5f, 0.75f, 0.88f, 0.65f, 0.4f }, damp[6] = { 0.6f, 0.5f, 0.45f, 0.35f, 0.2f, 0.3f };
        juce::dsp::Reverb::Parameters rp;
        rp.roomSize = juce::jlimit (0.1f, 0.98f, room[juce::jlimit (0, 5, p.revType)] + (p.revTime / 31.0f - 0.5f) * 0.2f);
        rp.damping = damp[juce::jlimit (0, 5, p.revType)];
        rp.wetLevel = 1.0f; rp.dryLevel = 0.0f; rp.width = 1.0f;
        reverb.setParameters (rp);
        float* ch[2] = { l, r };
        juce::dsp::AudioBlock<float> blk (ch, 2, (size_t) n);
        reverb.process (juce::dsp::ProcessContextReplacing<float> (blk));
        const float g = level * 0.45f;
        for (int i = 0; i < n; ++i) { l[i] *= g; r[i] *= g; }
        if (p.revType == 5)  // Gate: corta a cauda de forma abrupta (envelope simples)
            for (int i = 0; i < n; ++i)
            {
                const float e = std::max (std::abs (l[i]), std::abs (r[i]));
                gateEnv = e > gateEnv ? e : gateEnv * 0.9995f;
                const float gt = gateEnv > 0.02f ? 1.0f : 0.0f; gateG += (gt - gateG) * 0.01f;
                l[i] *= gateG; r[i] *= gateG;
            }
    }

    double sampleRate = 44100.0;
    juce::dsp::Reverb reverb;
    std::vector<float> delay[2], chor[2];
    juce::AudioBuffer<float> tmpRev, tmpCho;
    int dpos = 0, cpos = 0; float lfo = 0.0f, gateEnv = 0.0f, gateG = 1.0f;
};

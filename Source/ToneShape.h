#pragma once
#include <cmath>
#include <algorithm>

// Parametros de sintese de um Tone do D-70 (Table 6, 0x3E bytes), usados pelo motor de Tone
// (envelopes TVF/TVA de 5 estagios, modo do filtro e LFO). Header puro C++ (sem JUCE).
// Offsets validados contra o d70_orig.syx (valores centrais: 0x10=48, 0x11=64, 0x3B-0x3D=64).
// Escalas de tempo/profundidade sao APROXIMADAS (o manual so da a faixa 0-127).
struct ToneShape
{
    bool valid = false;
    int tvfMode = 0;                 // 0 LPF, 1 BPF, 2 HPF, 3 Bypass
    int tvfDepth = 64;               // 0x1D: 64 = sem envelope, 127 = +63
    int tvfDepthVelo = 0;            // 0x1E
    int tvf[7] = { 0, 127, 0, 127, 0, 127, 0 };   // 0x22..0x28: AtkTime, AtkLevel, D1Time, BPLevel, D2Time, Sustain, RelTime
    int tva[7] = { 0, 127, 0, 127, 0, 127, 0 };   // 0x2F..0x35
    int lfoWave = 0, lfoRate = 64, lfoDelay = 0, lfoRise = 0;   // 0x36..0x39
    int pitchKF = 12, pEnvA = 0, pEnvAD = 12, pEnvR = 0, pEnvRD = 12;   // 0x12 key follow (12=100%), 0x14-0x17 envelope de pitch (depth 12 = 0)
    int tvfTimeVel = 0, tvaTimeVel = 0;   // 0x20 / 0x2D: Env Time on Velocity (0 = sem efeito)
    int cutoffKF = 4;                // 0x1C Cutoff Key Follow (mesma tabela do pitch; 4 = 0%)
    float pitchCents = 0.0f;         // 0x10 Coarse (centro 48, semitons) + 0x11 Fine (centro 64, +-50 cents)
    int pitchMod = 64, tvfMod = 64, tvaMod = 64;               // 0x3B..0x3D (64 = 0)

    static ToneShape fromRaw (const int* r)
    {
        ToneShape t; t.valid = true;
        t.tvfMode = std::min (3, std::max (0, r[0x18]));
        t.tvfDepth = r[0x1D]; t.tvfDepthVelo = r[0x1E];
        for (int i = 0; i < 7; ++i) { t.tvf[i] = r[0x22 + i]; t.tva[i] = r[0x2F + i]; }
        t.lfoWave = std::min (4, std::max (0, r[0x36])); t.lfoRate = r[0x37]; t.lfoDelay = r[0x38]; t.lfoRise = r[0x39];
        t.pitchCents = (r[0x10] - 48) * 100.0f + (r[0x11] - 64) * 50.0f / 64.0f;
        t.tvfTimeVel = r[0x20]; t.tvaTimeVel = r[0x2D];
        t.cutoffKF = std::min (15, std::max (0, r[0x1C]));
        t.pitchKF = std::min (15, std::max (0, r[0x12]));
        t.pEnvA = r[0x14]; t.pEnvAD = std::min (24, std::max (0, r[0x15])); t.pEnvR = r[0x16]; t.pEnvRD = std::min (24, std::max (0, r[0x17]));
        t.pitchMod = r[0x3B]; t.tvfMod = r[0x3C]; t.tvaMod = r[0x3D];
        return t;
    }
};

// Key Follow de pitch (indice 0-15 -> fator). 12 = 100% (valor dos Tones de fabrica); demais valores aproximados.
inline float pitchKeyFollowFactor (int idx)
{
    static const float f[16] = { -1.0f, -0.5f, -0.2f, -0.1f, 0.0f, 0.1f, 0.2f, 0.3f, 0.4f, 0.5f, 0.7f, 0.85f, 1.0f, 1.2f, 1.5f, 2.0f };
    return f[std::min (15, std::max (0, idx))];
}

// Envelope de 5 estagios: 0 -> Attack(L1) -> Decay1 (BP) -> Decay2 (Sustain) -> [segura] -> Release -> 0.
struct ToneEnv
{
    static double timeSeconds (int raw) { return 0.001 * std::pow (10000.0, std::min (127, std::max (0, raw)) / 127.0); } // 1 ms .. 10 s

    void start (const int* p, double sr, int attackTimeOverride = -1)
    {
        sampleRate = sr; level = 0.0f; stage = 1;
        t1 = attackTimeOverride >= 0 ? attackTimeOverride : p[0];
        l1 = p[1] / 127.0f; t2 = p[2]; l2 = p[3] / 127.0f; t3 = p[4]; l3 = p[5] / 127.0f;
        retarget();
    }
    void release (int relTimeRaw)
    {
        if (stage == 0 || stage == 5) return;
        stage = 5; target = 0.0f;
        const double secs = std::max (0.005, timeSeconds (relTimeRaw));
        inc = (float) (-level / (secs * sampleRate));
        if (level <= 0.0f) { inc = 0.0f; }
    }
    bool finished() const { return stage == 0 || (stage == 5 && level <= 1.0e-4f); }
    bool isReleasing() const { return stage == 5; }
    bool silentSustain() const { return stage == 4 && level <= 1.0e-4f; }   // sustain em 0: a voz ja esta muda

    float next()
    {
        if (stage == 0) return 0.0f;
        if (stage != 4)
        {
            level += inc;
            const bool reached = (inc >= 0.0f && level >= target) || (inc < 0.0f && level <= target) || inc == 0.0f;
            if (reached)
            {
                level = target;
                if (stage == 5) { stage = 0; return 0.0f; }
                ++stage; if (stage > 3) stage = 4; else retarget();
                if (stage == 4) { inc = 0.0f; }
            }
        }
        return level;
    }

private:
    void retarget()
    {
        const int tr = stage == 1 ? t1 : stage == 2 ? t2 : t3;
        target = stage == 1 ? l1 : stage == 2 ? l2 : l3;
        const double secs = timeSeconds (tr);
        // tempo 0 = salto imediato
        inc = tr <= 0 ? (target >= level ? 1.0e9f : -1.0e9f)
                      : (float) ((target - level) / (secs * sampleRate));
        if (inc == 0.0f) inc = 1.0e-9f;
    }
    double sampleRate = 44100.0;
    float level = 0.0f, target = 0.0f, inc = 0.0f;
    int stage = 0, t1 = 0, t2 = 0, t3 = 0;
    float l1 = 1.0f, l2 = 1.0f, l3 = 1.0f;
};

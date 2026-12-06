#pragma once
#include <juce_core/juce_core.h>
#include <map>
#include <vector>

// Decodifica os enderecos "address-mapped" (DT1) do D-70 de verdade, usando
// o mapa de enderecos do manual oficial ("Parameter Address" / "General
// table" e "Table 6 Tone", p.206-208 do Owner's Manual). Isto NAO e mais uma
// suposicao de CC: sao os mesmos enderecos de 3 bytes (7 bits cada, 0-7F)
// que o D-70 usa para gravar/ler cada Tone na memoria.
//
// Formato de endereco Roland: aa:bb:cc, valor real = aa*128*128 + bb*128 + cc.
// Uma mensagem DT1 (F0 41 dev 39 12 aa bb cc <ate 256 bytes de dado> sum F7)
// grava <dado> a partir do endereco aa:bb:cc. Reconstruimos aqui um mapa
// esparso byte->valor (enderecoAbsoluto -> byte) a partir de todas as
// mensagens DT1 validas (checksum Roland: soma de endereco+dados+checksum
// == 0 mod 128), e depois lemos os campos de "Table 6 Tone" desse mapa.
namespace sysexmap
{
    inline juce::uint32 addr3 (int a, int b, int c) noexcept
    {
        return (juce::uint32) (a * 128 * 128 + b * 128 + c);
    }

    // Mapa esparso endereco-absoluto -> byte, reconstruido a partir de todas as
    // mensagens DT1 (12H) com checksum valido encontradas no arquivo .syx.
    class AddressSpace
    {
    public:
        void addMessage (const std::vector<juce::uint8>& m)
        {
            // F0 41 dev mdl cmd aa bb cc [data...] sum F7
            if (m.size() < 11) return;
            if (m[0] != 0xF0 || m[1] != 0x41) return;
            if (m[4] != 0x12) return; // so DT1 (Data set 1) carrega dados de parametro
            if (m[3] != 0x39) return; // Model ID do D-70 (p.204)

            const auto a = m[5], b = m[6], c = m[7];
            const auto base = addr3 (a, b, c);

            // dados = tudo entre o endereco (indice 8) e os 2 ultimos bytes (checksum, F7)
            const size_t dataStart = 8, dataEnd = m.size() - 2;
            if (dataEnd < dataStart) return;

            int sum = a + b + c;
            for (size_t i = dataStart; i < dataEnd; ++i) sum += m[i];
            sum += m[m.size() - 2]; // checksum
            if ((sum & 0x7F) != 0) { ++badChecksums; return; } // mensagem corrompida, ignora

            for (size_t i = dataStart; i < dataEnd; ++i)
                bytes[base + (juce::uint32) (i - dataStart)] = m[i];

            ++validMessages;
        }

        bool has (juce::uint32 addr) const noexcept { return bytes.find (addr) != bytes.end(); }
        juce::uint8 get (juce::uint32 addr, juce::uint8 fallback = 0) const
        {
            auto it = bytes.find (addr);
            return it != bytes.end() ? it->second : fallback;
        }
        bool hasRange (juce::uint32 addr, int count) const
        {
            for (int i = 0; i < count; ++i)
                if (! has (addr + (juce::uint32) i)) return false;
            return true;
        }
        juce::String readAscii (juce::uint32 addr, int count) const
        {
            juce::MemoryBlock mb;
            for (int i = 0; i < count; ++i)
                mb.append (&bytes.at (addr + (juce::uint32) i), 1);
            return juce::String::createStringFromData (mb.getData(), (int) mb.getSize()).trim();
        }

        int validMessages = 0, badChecksums = 0;

    private:
        std::map<juce::uint32, juce::uint8> bytes;
    };

    // Um "Tone" real extraido pelo endereco (Table 6, p.208): nome + os
    // parametros que batem com os faders deste plugin (Cutoff, Resonance,
    // ENV Attack Time, ENV Release Time, TVA Level), todos 0-127 crus,
    // como no D-70 real.
    struct SysexTone
    {
        int slot = -1;         // indice 0-127 dentro do banco (Internal ou Temporary)
        juce::String bank;     // "Internal" ou "Part N Sec M" (Temporary)
        juce::String name;
        int cutoff = 0, resonance = 0, attackTime = 0, releaseTime = 0, tvaLevel = 0;

        // "Original Tone Media" + "Number" (Table 6, p.208): qual onda PCM de
        // ROM este Tone usa. media=1/2/3 -> banco I1/I2/I3 do SoundFont do
        // usuario (confirmado batendo o nome do .syx com o nome do preset do
        // .sf2 para varios Tones; media=0 -> U1-U32/D1-D32, nao presentes
        // neste SoundFont). sf2Number ja e 1-based, direto comparavel ao
        // "presetNumber" dos presets do SF2File.
        int raw[62] = {};    // bloco cru completo do Tone (Table 6, 0x3E bytes): ver ToneShape.h
        int mediaBank = 0;   // 1=I1, 2=I2, 3=I3, 0=outro (U/D, nao suportado)
        int sf2Number = 0;   // numero do preset dentro do banco acima (1-based)

        // Converte os valores crus (0-127) do D-70 para os faders 0-1 deste plugin.
        float cutoffNorm()    const { return cutoff    / 127.0f; }
        float resonanceNorm() const { return resonance / 127.0f; }
        float attackNorm()    const { return attackTime / 127.0f; }
        float releaseNorm()   const { return releaseTime/ 127.0f; }
        float levelNorm()     const { return tvaLevel   / 127.0f; }
    };

    // Table 6 Tone (p.208): offsets relativos ao inicio do bloco de 0x3E (62) bytes.
    inline constexpr int kToneNameOffset   = 0x00; // 10 chars ASCII
    inline constexpr int kToneNameLen      = 10;
    inline constexpr int kToneMediaOffset  = 0x0A; // Original Tone Media (64/65/66 = I1/I2/I3)
    inline constexpr int kToneNumberOffset = 0x0B; // Number, cru 0-127; real = cru+1 (1-128)
    // Cutoff/Resonance vem do envelope TVF (filtro); Attack/Release vem do
    // envelope TVA (amplitude) — e o TVA que corresponde ao ADSR de amplitude
    // que os faders Attack/Release deste plugin controlam (ver SF2Voice.cpp),
    // nao o envelope do filtro. Confirmado contra o .syx real: orgaos (TVA
    // Attack/Release = 0) e pads/cordas/coro ("Slow Str 1", "JP Pad 1",
    // "GhostChoir"...) com TVA Attack bem mais alto que pianos — exatamente
    // o esperado para cada tipo de instrumento.
    inline constexpr int kToneCutoffOffset = 0x19; // TVF Cutoff
    inline constexpr int kToneResoOffset   = 0x1A; // TVF Resonance
    inline constexpr int kToneAttackOffset = 0x2F; // TVA ENV Attack Time
    inline constexpr int kToneReleaseOffset= 0x35; // TVA ENV Release Time
    inline constexpr int kToneLevelOffset  = 0x29; // TVA Level
    inline constexpr int kToneBlockSize    = 0x3E;

    inline bool readToneAt (const AddressSpace& mem, juce::uint32 base, SysexTone& out)
    {
        if (! mem.hasRange (base + kToneNameOffset, kToneNameLen)) return false;
        auto name = mem.readAscii (base + kToneNameOffset, kToneNameLen);
        if (name.isEmpty()) return false;

        out.name        = name;
        out.cutoff      = mem.get (base + kToneCutoffOffset);
        out.resonance   = mem.get (base + kToneResoOffset);
        out.attackTime  = mem.get (base + kToneAttackOffset);
        out.releaseTime = mem.get (base + kToneReleaseOffset);
        out.tvaLevel    = mem.get (base + kToneLevelOffset, 127);

        for (int i = 0; i < 62; ++i) out.raw[i] = mem.get (base + (juce::uint32) i, 0);
        const int media = mem.get (base + kToneMediaOffset);
        out.mediaBank = (media >= 64 && media <= 66) ? (media - 63) : 0; // 64/65/66 -> I1/I2/I3
        out.sf2Number = mem.get (base + kToneNumberOffset) + 1;          // cru 0-based -> 1-based
        return true;
    }

    // Table 52 "Patch Section parameters" (p.208): 13 bytes por secao (uma das
    // 4 secoes L-1/L-2/U-3/U-4 de um Patch, ver manual p.39-43).
    struct SysexPatchSection
    {
        int toneSelect = 0;   // 0-127 (a11-b88): qual dos 128 Tones esta secao usa
        int level = 0;        // 0-127
        int keyShift = 24;    // raw 0-48, real = raw-24 (-24..+24 semitons)
        int fineTune = 64;    // raw 0-127, real = raw-64 (-64..+63)
        int cutoff = 64;      // raw 0-127, real = raw-64 (-64..+63, offset sobre o Cutoff do Tone)
        int resonance = 64;   // raw 0-127, real = raw-64 (-64..+63)
        int attackTime = 64;  // raw 0-127, real = raw-64 (-64..+63)
        int releaseTime = 64; // raw 0-127, real = raw-64 (-64..+63)
        int outputAssign = 0; // 0=Dry,1=Reverb,2=Chorus,3=Direct
        int pan = 7;          // raw 0-14, real = raw-7 (-7..+7)
        bool toneOn = true;
        int zoneLower = 0, zoneUpper = 127; // C-1 - G9

        int keyShiftSemitones() const noexcept { return keyShift - 24; }
        int fineTuneSigned()    const noexcept { return fineTune  - 64; }
        int cutoffOffset()      const noexcept { return cutoff    - 64; }
        int resonanceOffset()   const noexcept { return resonance - 64; }
        int attackOffset()      const noexcept { return attackTime  - 64; }
        int releaseOffset()     const noexcept { return releaseTime - 64; }
        int panSigned()         const noexcept { return pan - 7; }
    };

    // Table 5 "Patch" (p.208): nome + 4 secoes (Table 52), 87 bytes no total.
    // Table 4 (Performance, 241 bytes) + Table 41 (Part setting, 29 bytes a partir de 0x15).
    struct SysexPerfPart
    {
        int rxChannel = 0;     // 0x00: 0-15 = canal 1-16, 16 = Off
        int patchSelect = 0;   // Table 41 0x01: Patch Internal (0-127)
        int level = 127;       // 0x02: Output Level
        int zoneLo = 0, zoneHi = 127; // 0x03/0x04: limites de zona
        int bendDest = 3;      // 0x0A: 0 Off, 1 Lower, 2 Upper, 3 Both
        int bendUp = 2;        // 0x0B: 0-12 semitons
        int bendDown = 2;      // 0x0C: 0-48 => -48..0 (raw-48)
        int modFunction = 2;   // 0x16: 0 TVF,1 TVA,2 LFO pitch,3 LFO TVF,4 LFO TVA,5 Pitch
        int modDest = 3;       // 0x17: 0 Off,1 Low,2 Up,3 Both
        int modValue = 70;     // 0x18: 0-127
    };
    struct SysexPerformance
    {
        int slot = -1;
        juce::String name;
        int keyboardPart = 0;  // 0x0A: 0-4 = Part 1-5, 5 = Rhythm, 6 = Off
        SysexPerfPart parts[5];
        int rhythmRx = 16, rhythmLevel = 127, rhythmZoneLo = 0, rhythmZoneHi = 127; // 0xA6..0xA9
        int fx[11] = { 2, 16, 16, 0, 0, 1, 20, 10, 5, 5, 0 }; // 0xAD..0xB7: Reverb Type/Time/Level/Fb, Chorus Type/Mode/Level/Delay/Rate/Depth/Fb
    };
    inline constexpr int kPerfSize = 241, kPerfPartOff = 0x15, kPerfPartSize = 0x1D;

    inline std::vector<SysexPerformance> extractPerformances (const AddressSpace& mem)
    {
        std::vector<SysexPerformance> out;
        const auto start = addr3 (0, 0x25, 0x41); // Performance Internal (p.206): 64 conjuntos
        for (int i = 0; i < 64; ++i)
        {
            const auto base = start + (juce::uint32) (i * kPerfSize);
            if (! mem.hasRange (base, 10)) continue;
            auto name = mem.readAscii (base, 10);
            if (name.isEmpty()) continue;
            SysexPerformance p;
            p.slot = i; p.name = name;
            p.keyboardPart = mem.get (base + 0x0A);
            p.rhythmRx = mem.get (base + 0xA6, 16); p.rhythmLevel = mem.get (base + 0xA7, 127);
            p.rhythmZoneLo = mem.get (base + 0xA8, 0); p.rhythmZoneHi = mem.get (base + 0xA9, 127);
            for (int k = 0; k < 11; ++k) p.fx[k] = mem.get (base + 0xAD + (juce::uint32) k, p.fx[k]);
            for (int k = 0; k < 5; ++k)
            {
                const auto pb = base + (juce::uint32) (kPerfPartOff + k * kPerfPartSize);
                if (! mem.hasRange (pb, kPerfPartSize)) continue;
                auto& q = p.parts[k];
                q.rxChannel   = mem.get (pb + 0x00, k);
                q.patchSelect = mem.get (pb + 0x01);
                q.level       = mem.get (pb + 0x02, 127);
                q.zoneLo      = mem.get (pb + 0x03, 0);
                q.zoneHi      = mem.get (pb + 0x04, 127);
                q.bendDest    = juce::jlimit (0, 3, (int) mem.get (pb + 0x0A, 3));
                q.bendUp      = juce::jlimit (0, 12, (int) mem.get (pb + 0x0B));
                q.bendDown    = juce::jlimit (0, 48, 48 - mem.get (pb + 0x0C, 46)); // profundidade positiva
                q.modFunction = mem.get (pb + 0x16);
                q.modDest     = mem.get (pb + 0x17);
                q.modValue    = mem.get (pb + 0x18);
            }
            out.push_back (p);
        }
        return out;
    }

    // Table 51 (Patch Lower/Upper parameters, 10 bytes): Lower em 0x0F, Upper em 0x19.
    struct SysexPatchLU
    {
        int velMode = 0;        // 0 Normal, 1 SW (switch), 2 Mix
        int threshold = 0;      // 0-127
        bool solo = false;      // Key Assign: false Poly, true Solo
        bool soloLegato = false;
        bool portaOn = false;
        int portaMode = 0;      // 0 Normal, 1 Auto
        int portaTime = 0;      // 0-127
    };

    struct SysexPatch
    {
        SysexPatchLU lower, upper;
        int slot = -1;
        juce::String bank; // "Internal" ou "Part N" (Temporary)
        juce::String name;
        int level = 0, velocityCurve = 1, velocitySens = 0, keyMode = 0, splitPoint = 0;
        SysexPatchSection sections[4];
    };

    inline constexpr int kPatchNameOffset   = 0x00;
    inline constexpr int kPatchNameLen      = 10;
    inline constexpr int kPatchLevelOffset  = 0x0A;
    inline constexpr int kPatchVelCurveOff  = 0x0B;
    inline constexpr int kPatchVelSensOff   = 0x0C;
    inline constexpr int kPatchKeyModeOff   = 0x0D;
    inline constexpr int kPatchSplitPtOff   = 0x0E;
    inline constexpr int kPatchSection1Off  = 0x23; // 4 secoes de 13 bytes a partir daqui
    inline constexpr int kPatchSectionSize  = 0x0D; // 13 bytes (Table 52)
    inline constexpr int kPatchBlockSize    = 0x57; // 87 bytes (Table 5 inteira)

    inline bool readPatchSectionAt (const AddressSpace& mem, juce::uint32 base, SysexPatchSection& s)
    {
        if (! mem.hasRange (base, kPatchSectionSize)) return false;
        s.toneSelect    = mem.get (base + 0x00);
        s.level         = mem.get (base + 0x01);
        s.keyShift      = mem.get (base + 0x02, 24);
        s.fineTune      = mem.get (base + 0x03, 64);
        s.cutoff        = mem.get (base + 0x04, 64);
        s.resonance     = mem.get (base + 0x05, 64);
        s.attackTime    = mem.get (base + 0x06, 64);
        s.releaseTime   = mem.get (base + 0x07, 64);
        s.outputAssign  = mem.get (base + 0x08);
        s.pan           = mem.get (base + 0x09, 7);
        s.toneOn        = mem.get (base + 0x0A, 1) != 0;
        s.zoneLower     = mem.get (base + 0x0B);
        s.zoneUpper     = mem.get (base + 0x0C, 127);
        return true;
    }

    inline constexpr int kPatchLowerOff = 0x0F, kPatchUpperOff = 0x19, kPatchLUSize = 0x0A;

    inline SysexPatchLU readPatchLU (const AddressSpace& mem, juce::uint32 base)
    {
        SysexPatchLU r;
        r.velMode    = juce::jlimit (0, 2, (int) mem.get (base + 0x00));
        r.threshold  = mem.get (base + 0x01);
        r.solo       = mem.get (base + 0x02) != 0;
        r.soloLegato = mem.get (base + 0x03) != 0;
        r.portaOn    = mem.get (base + 0x04) != 0;
        r.portaMode  = mem.get (base + 0x05) != 0 ? 1 : 0;
        r.portaTime  = mem.get (base + 0x06);
        return r;
    }

    inline bool readPatchAt (const AddressSpace& mem, juce::uint32 base, SysexPatch& out)
    {
        if (! mem.hasRange (base + kPatchNameOffset, kPatchNameLen)) return false;
        auto name = mem.readAscii (base + kPatchNameOffset, kPatchNameLen);
        if (name.isEmpty()) return false;

        out.name          = name;
        out.level         = mem.get (base + kPatchLevelOffset);
        out.velocityCurve = mem.get (base + kPatchVelCurveOff, 1);
        out.velocitySens  = mem.get (base + kPatchVelSensOff);
        out.keyMode       = mem.get (base + kPatchKeyModeOff);
        out.splitPoint    = mem.get (base + kPatchSplitPtOff);
        out.lower = readPatchLU (mem, base + kPatchLowerOff);
        out.upper = readPatchLU (mem, base + kPatchUpperOff);

        for (int sec = 0; sec < 4; ++sec)
            readPatchSectionAt (mem, base + (juce::uint32) (kPatchSection1Off + sec * kPatchSectionSize), out.sections[sec]);

        return true;
    }

    // Varre as duas areas onde Patches podem estar gravadas num dump do D-70:
    //  - Internal Patch table: endereco 01:1E:01, 128 patches, passo 0x57 (p.206)
    //  - Temporary (Part 1..5): comeca em 00:03:1E, passo 0x57 (p.206)
    inline std::vector<SysexPatch> extractPatches (const AddressSpace& mem)
    {
        std::vector<SysexPatch> out;

        const auto internalStart = addr3 (1, 0x1E, 1);
        for (int i = 0; i < 128; ++i)
        {
            SysexPatch p;
            if (readPatchAt (mem, internalStart + (juce::uint32) (i * kPatchBlockSize), p))
            {
                p.slot = i;
                p.bank = "Internal";
                out.push_back (p);
            }
        }

        const auto temporaryStart = addr3 (0, 0x03, 0x1E);
        for (int part = 0; part < 5; ++part)
        {
            SysexPatch p;
            if (readPatchAt (mem, temporaryStart + (juce::uint32) (part * kPatchBlockSize), p))
            {
                p.slot = part;
                p.bank = "Part " + juce::String (part + 1);
                out.push_back (p);
            }
        }

        return out;
    }

    // Varre as duas areas onde Tones podem estar gravadas num dump do D-70:
    //  - Internal Tone table: endereco 01:75:01, 128 tones, passo 0x3E (p.206)
    //  - Temporary (Part 1..5 / Section 1..4): comeca em 00:06:51, 20 blocos,
    //    mesmo passo 0x3E (p.206) — usado quando o dump e so da edicao atual,
    //    nao um bulk dump completo da memoria Internal.
    inline std::vector<SysexTone> extractTones (const AddressSpace& mem)
    {
        std::vector<SysexTone> out;

        const auto internalStart = addr3 (1, 0x75, 1);
        for (int i = 0; i < 128; ++i)
        {
            SysexTone t;
            if (readToneAt (mem, internalStart + (juce::uint32) (i * kToneBlockSize), t))
            {
                t.slot = i;
                t.bank = "Internal";
                out.push_back (t);
            }
        }

        const auto temporaryStart = addr3 (0, 0x06, 0x51);
        for (int part = 0; part < 5; ++part)
        {
            for (int sect = 0; sect < 4; ++sect)
            {
                const int idx = part * 4 + sect;
                SysexTone t;
                if (readToneAt (mem, temporaryStart + (juce::uint32) (idx * kToneBlockSize), t))
                {
                    t.slot = idx;
                    t.bank = "Part " + juce::String (part + 1) + " Sec " + juce::String (sect + 1);
                    out.push_back (t);
                }
            }
        }

        return out;
    }

    // Rhythm Setup Internal (Table 7/71): endereco 00:10:29, 2 bytes de cabecalho + 76 teclas x 35 bytes
    // (tecla 0 = E1 = nota MIDI 28). Offsets validados no d70_orig.syx: 0 Media(64-66=I1-I3), 1 Number,
    // 2 Source Key, 3 Mute (indice da tecla que corta, 76 = off), 5 Pan(0-14), 6 Output Assign, 7 Env Mode
    // (1 = sem sustain), 8 Coarse(12=0), 9 Fine(64=0), 12 TVF Mode, 13 Cutoff, 14 Reso, 16 TVF Depth,
    // 17 Depth Velo, 18-24 TVF Env, 25 TVA Level, 26 Vel Curve, 27 Vel Sens, 28-34 TVA Env.
    struct SysexRhythmKey { int note = 0; int b[35] = {}; bool valid = false; };
    inline constexpr int kRhythmKeys = 76, kRhythmKeySize = 35;
    inline std::vector<SysexRhythmKey> extractRhythm (const AddressSpace& mem)
    {
        std::vector<SysexRhythmKey> out;
        const auto start = addr3 (0, 0x10, 0x29) + 2;
        for (int k = 0; k < kRhythmKeys; ++k)
        {
            SysexRhythmKey r; r.note = 28 + k;
            const auto base = start + (juce::uint32) (k * kRhythmKeySize);
            if (mem.hasRange (base, kRhythmKeySize))
            {
                r.valid = true;
                for (int o = 0; o < kRhythmKeySize; ++o) r.b[o] = mem.get (base + (juce::uint32) o, 0);
            }
            out.push_back (r);
        }
        return out;
    }
}

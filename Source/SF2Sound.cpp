#include "SF2Sound.h"
#include <cstring>

namespace sf2
{
namespace gen
{
    constexpr uint16_t startAddrsOffset = 0, endAddrsOffset = 1,
                        startloopAddrsOffset = 2, endloopAddrsOffset = 3,
                        startAddrsCoarseOffset = 4, endAddrsCoarseOffset = 12,
                        pan = 17,
                        delayVolEnv = 33, attackVolEnv = 34, holdVolEnv = 35,
                        decayVolEnv = 36, sustainVolEnv = 37, releaseVolEnv = 38,
                        instrument = 41, keyRange = 43, velRange = 44,
                        startloopAddrsCoarseOffset = 45,
                        initialAttenuation = 48,
                        endloopAddrsCoarseOffset = 50,
                        coarseTune = 51, fineTune = 52, sampleID = 53, sampleModes = 54,
                        overridingRootKey = 58;
}

namespace
{
    struct Reader
    {
        const juce::uint8* d; size_t size;

        bool fourCC (size_t p, const char* cc) const
        {
            return p + 4 <= size && std::memcmp (d + p, cc, 4) == 0;
        }
        uint32_t u32 (size_t p) const { return (uint32_t) d[p] | ((uint32_t) d[p+1] << 8) | ((uint32_t) d[p+2] << 16) | ((uint32_t) d[p+3] << 24); }
        uint16_t u16 (size_t p) const { return (uint16_t) (d[p] | (d[p+1] << 8)); }
        int16_t  s16 (size_t p) const { return (int16_t) u16 (p); }
    };

    // Varre uma lista de sub-chunks RIFF entre [from, to) e chama fn(fourcc, chunkDataStart, chunkSize)
    template <typename Fn>
    void forEachChunk (const Reader& r, size_t from, size_t to, Fn&& fn)
    {
        size_t p = from;
        while (p + 8 <= to)
        {
            juce::String id (juce::CharPointer_UTF8 ((const char*) r.d + p), 4);
            uint32_t sz = r.u32 (p + 4);
            size_t dataStart = p + 8;
            if (dataStart + sz > to) break;
            fn (id, dataStart, (size_t) sz);
            p = dataStart + sz + (sz & 1);
        }
    }

}

bool SF2File::loadFromFile (const juce::File& file)
{
    presets.clear(); instruments.clear(); samples.clear(); sampleData.clear();
    loaded = false; lastError = {};

    juce::MemoryBlock mb;
    if (! file.loadFileAsData (mb)) { lastError = "Nao foi possivel ler " + file.getFullPathName(); return false; }

    Reader r { (const juce::uint8*) mb.getData(), mb.getSize() };
    if (! r.fourCC (0, "RIFF") || ! r.fourCC (8, "sfbk"))
    { lastError = "Arquivo nao e um SoundFont (RIFF/sfbk) valido"; return false; }

    size_t pdtaStart = 0, pdtaEnd = 0, smplStart = 0, smplSize = 0;

    forEachChunk (r, 12, r.size, [&] (const juce::String& id, size_t start, size_t sz)
    {
        if (id != "LIST") return;
        juce::String listType (juce::CharPointer_UTF8 ((const char*) r.d + start), 4);
        if (listType == "sdta")
        {
            forEachChunk (r, start + 4, start + sz, [&] (const juce::String& cid, size_t cs, size_t csz)
            { if (cid == "smpl") { smplStart = cs; smplSize = csz; } });
        }
        else if (listType == "pdta")
        {
            pdtaStart = start + 4;
            pdtaEnd = start + sz;
        }
    });

    if (pdtaStart == 0) { lastError = "SoundFont sem bloco pdta"; return false; }

    // Mapa fourcc -> (start, size) dos sub-chunks de pdta
    std::map<juce::String, std::pair<size_t, size_t>> pdta;
    forEachChunk (r, pdtaStart, pdtaEnd, [&] (const juce::String& id, size_t s, size_t sz)
    { pdta[id] = { s, sz }; });

    auto need = [&] (const char* name) -> std::pair<size_t, size_t>
    {
        auto it = pdta.find (name);
        return it != pdta.end() ? it->second : std::pair<size_t, size_t> { 0, 0 };
    };

    auto [phdrS, phdrSz] = need ("phdr"); auto [pbagS, pbagSz] = need ("pbag");
    auto [pgenS, pgenSz] = need ("pgen");
    auto [instS, instSz] = need ("inst"); auto [ibagS, ibagSz] = need ("ibag");
    auto [igenS, igenSz] = need ("igen");
    auto [shdrS, shdrSz] = need ("shdr");

    if (phdrSz == 0 || instSz == 0 || shdrSz == 0) { lastError = "pdta incompleto"; return false; }

    // ---- amostras ----
    const size_t numShdr = shdrSz / 46;
    samples.resize (numShdr);
    for (size_t i = 0; i < numShdr; ++i)
    {
        size_t off = shdrS + i * 46;
        samples[i].name = juce::String (juce::CharPointer_UTF8 ((const char*) r.d + off), 20);
        samples[i].start      = r.u32 (off + 20);
        samples[i].end        = r.u32 (off + 24);
        samples[i].startLoop  = r.u32 (off + 28);
        samples[i].endLoop    = r.u32 (off + 32);
        samples[i].sampleRate = r.u32 (off + 36);
        samples[i].originalPitch = r.d[off + 40];
        samples[i].pitchCorrectionCents = (int8_t) r.d[off + 41];
    }

    // Dados PCM 16-bit -> float, concatenados (indices de amostra == indices de sample no .sf2)
    const size_t numPcm = smplSize / 2;
    sampleData.resize (numPcm);
    for (size_t i = 0; i < numPcm; ++i)
        sampleData[i] = r.s16 (smplStart + i * 2) / 32768.0f;

    // ---- generators helper: le pgen/igen a partir de um indice ate outro (exclusive) ----
    auto readGens = [&] (size_t genBase, size_t genCount, size_t from, size_t to) -> Generators
    {
        Generators g;
        for (size_t i = from; i < to && i < genCount; ++i)
        {
            size_t off = genBase + i * 4;
            g.values[r.u16 (off)] = r.s16 (off + 2);
        }
        return g;
    };

    // ---- instrumentos ----
    const size_t numInst = instSz / 22; // inclui terminal
    const size_t numIbag = ibagSz / 4;
    const size_t numIgen = igenSz / 4;
    instruments.resize (numInst > 0 ? numInst - 1 : 0);

    std::vector<uint16_t> instBagIdx (numInst);
    std::vector<juce::String> instNames (numInst);
    for (size_t i = 0; i < numInst; ++i)
    {
        size_t off = instS + i * 22;
        instNames[i] = juce::String (juce::CharPointer_UTF8 ((const char*) r.d + off), 20);
        instBagIdx[i] = r.u16 (off + 20);
    }

    for (size_t i = 0; i + 1 < numInst; ++i)
    {
        Instrument& ins = instruments[i];
        ins.name = instNames[i];
        size_t bagFrom = instBagIdx[i], bagTo = instBagIdx[i + 1];
        for (size_t b = bagFrom; b < bagTo && b + 1 < numIbag; ++b)
        {
            size_t genFrom = r.u16 (ibagS + b * 4);
            size_t genTo   = r.u16 (ibagS + (b + 1) * 4);
            Generators g = readGens (igenS, numIgen, genFrom, genTo);

            const bool hasSample = g.values.count (gen::sampleID) != 0;
            if (! hasSample && b == bagFrom) { ins.globalGen = g; continue; } // zona global (primeira, sem sampleID)

            Zone z;
            z.keyLo = 0; z.keyHi = 127; z.velLo = 0; z.velHi = 127;
            if (auto it = g.values.find (gen::keyRange); it != g.values.end())
            { z.keyLo = it->second & 0xff; z.keyHi = (it->second >> 8) & 0xff; }
            if (auto it = g.values.find (gen::velRange); it != g.values.end())
            { z.velLo = it->second & 0xff; z.velHi = (it->second >> 8) & 0xff; }
            z.sampleIndex = hasSample ? (int) g.values[gen::sampleID] : -1;
            g.mergeFrom (ins.globalGen);
            z.gens = g;
            if (hasSample) ins.zones.push_back (z);
        }
    }

    // ---- presets ----
    const size_t numPhdr = phdrSz / 38;
    const size_t numPbag = pbagSz / 4;
    const size_t numPgen = pgenSz / 4;

    struct PH { juce::String name; int presetNum, bank; uint16_t bagIdx; };
    std::vector<PH> ph (numPhdr);
    for (size_t i = 0; i < numPhdr; ++i)
    {
        size_t off = phdrS + i * 38;
        ph[i].name = juce::String (juce::CharPointer_UTF8 ((const char*) r.d + off), 20);
        ph[i].presetNum = r.u16 (off + 20);
        ph[i].bank      = r.u16 (off + 22);
        ph[i].bagIdx    = r.u16 (off + 24);
    }

    presets.reserve (numPhdr > 0 ? numPhdr - 1 : 0);
    for (size_t i = 0; i + 1 < numPhdr; ++i)
    {
        Preset p;
        p.name = ph[i].name; p.presetNumber = ph[i].presetNum; p.bank = ph[i].bank;
        size_t bagFrom = ph[i].bagIdx, bagTo = ph[i + 1].bagIdx;
        for (size_t b = bagFrom; b < bagTo && b + 1 < numPbag; ++b)
        {
            size_t genFrom = r.u16 (pbagS + b * 4);
            size_t genTo   = r.u16 (pbagS + (b + 1) * 4);
            Generators g = readGens (pgenS, numPgen, genFrom, genTo);

            const bool hasInstrument = g.values.count (gen::instrument) != 0;
            if (! hasInstrument && b == bagFrom) { p.globalGen = g; continue; }

            Zone z;
            z.keyLo = 0; z.keyHi = 127; z.velLo = 0; z.velHi = 127;
            if (auto it = g.values.find (gen::keyRange); it != g.values.end())
            { z.keyLo = it->second & 0xff; z.keyHi = (it->second >> 8) & 0xff; }
            if (auto it = g.values.find (gen::velRange); it != g.values.end())
            { z.velLo = it->second & 0xff; z.velHi = (it->second >> 8) & 0xff; }
            z.instrumentIndex = hasInstrument ? (int) g.values[gen::instrument] : -1;
            g.mergeFrom (p.globalGen);
            z.gens = g;
            if (hasInstrument) p.zones.push_back (z);
        }
        presets.push_back (std::move (p));
    }

    loaded = ! presets.empty();
    if (! loaded) lastError = "Nenhum preset valido encontrado no SoundFont";
    return loaded;
}

const Preset* SF2File::findPreset (int bank, int presetNumber) const
{
    for (auto& p : presets)
        if (p.bank == bank && p.presetNumber == presetNumber)
            return &p;
    return nullptr;
}

namespace
{
    sf2::Generators mergePresetIntoInstrumentZone (const sf2::Zone& iz, const sf2::Zone& pz)
    {
        sf2::Generators merged = iz.gens;
        auto addIfPresent = [&] (uint16_t id)
        {
            if (auto it = pz.gens.values.find (id); it != pz.gens.values.end())
                merged.values[id] = (int16_t) (merged.get (id, 0) + it->second);
        };
        addIfPresent (gen::coarseTune);
        addIfPresent (gen::fineTune);
        addIfPresent (gen::pan);
        addIfPresent (gen::initialAttenuation);
        return merged;
    }
}

const Zone* SF2File::findInstrumentZone (const Preset& preset, int midiNote, int velocity,
                                          Generators& outMergedGens, int& outPresetIndex) const
{
    outPresetIndex = -1;
    for (auto& pz : preset.zones)
    {
        if (midiNote < pz.keyLo || midiNote > pz.keyHi) continue;
        if (velocity < pz.velLo || velocity > pz.velHi) continue;
        if (pz.instrumentIndex < 0 || pz.instrumentIndex >= (int) instruments.size()) continue;

        const Instrument& ins = instruments[(size_t) pz.instrumentIndex];
        for (auto& iz : ins.zones)
        {
            if (midiNote < iz.keyLo || midiNote > iz.keyHi) continue;
            if (velocity < iz.velLo || velocity > iz.velHi) continue;

            outMergedGens = mergePresetIntoInstrumentZone (iz, pz);
            return &iz;
        }
    }
    return nullptr;
}

std::vector<SF2File::Match> SF2File::findAllInstrumentZones (const Preset& preset, int midiNote, int velocity) const
{
    std::vector<Match> out;
    for (auto& pz : preset.zones)
    {
        if (midiNote < pz.keyLo || midiNote > pz.keyHi) continue;
        if (velocity < pz.velLo || velocity > pz.velHi) continue;
        if (pz.instrumentIndex < 0 || pz.instrumentIndex >= (int) instruments.size()) continue;

        const Instrument& ins = instruments[(size_t) pz.instrumentIndex];
        for (auto& iz : ins.zones)
        {
            if (midiNote < iz.keyLo || midiNote > iz.keyHi) continue;
            if (velocity < iz.velLo || velocity > iz.velHi) continue;
            out.push_back ({ &iz, mergePresetIntoInstrumentZone (iz, pz) });
        }
    }
    return out;
}

} // namespace sf2

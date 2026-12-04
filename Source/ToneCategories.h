#pragma once
#include <juce_core/juce_core.h>

// Agrupa os tones do SoundFont em categorias por instrumento, no estilo dos
// botoes de grupo dos teclados Roland (PIANO, GUITAR/BASS, STRINGS/VOCAL...).
// E uma classificacao por palavras-chave no nome do tone (os nomes do D-70
// Tones.sf2 seguem o padrao do manual original, ex. "A.PIANO 1", "E.GUITAR 2",
// "SNAREDRUM1"). Ajuste as listas de palavras-chave se o nome real do manual
// usar outra categoria.
inline juce::String categorizeToneName (const juce::String& rawName)
{
    const auto n = rawName.toUpperCase();

    auto has = [&] (std::initializer_list<const char*> words)
    {
        for (auto* w : words) if (n.contains (w)) return true;
        return false;
    };

    if (has ({ "PIANO", "HARPSICH", "CLAV" }))                         return "Piano";
    if (has ({ "ORGAN", "ACCORD" }))                                   return "Organo";
    if (has ({ "GUITAR", "BASS", "SLAP", "FINGERED", "PICK" }))        return "Guitarra/Baixo";
    if (has ({ "STRINGS", "VIOLIN", "CELLO", "ORCH", "PAD" }))         return "Cordas";
    if (has ({ "CHOIR", "VOX", "VOICE", "VOCAL" }))                    return "Vocal";
    if (has ({ "BRASS", "TRUMPET", " TP", "TROMBONE", "HORN" }))       return "Metais";
    if (has ({ "FLUTE", "SAX", "OBOE", "CLARINET", "SHAKU", "PAN PIPES", "CALLIOPE" }))
                                                                       return "Sopros";
    if (has ({ "MARIMBA", "XYLO", "VIBES", "BELL", "CYMBALON", "KALIMBA" }))
                                                                       return "Percussivos Melodicos";
    if (has ({ "SYNTH", "DIGITAL", "NOISE" }))                         return "Sintetico";
    if (has ({ "SNARE", "KICK", "TOM", "CYMBAL", "HIT", "STICK", "DRUM", "CONGA", "BONGO" }))
                                                                       return "Bateria/Percussao";

    return "Outros";
}

// Ordem de exibicao dos botoes de categoria no painel.
inline const juce::StringArray& toneCategoryOrder()
{
    static const juce::StringArray order {
        "Piano", "Organo", "Guitarra/Baixo", "Cordas", "Vocal", "Metais", "Sopros",
        "Percussivos Melodicos", "Sintetico", "Bateria/Percussao", "Outros"
    };
    return order;
}

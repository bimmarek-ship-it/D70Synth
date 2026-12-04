#include "SysexBank.h"

bool SysexBank::loadFromFile (const juce::File& file)
{
    messages.clear();
    lastError = {};

    juce::MemoryBlock data;
    if (! file.loadFileAsData (data))
    {
        lastError = "Nao foi possivel ler o arquivo: " + file.getFullPathName();
        return false;
    }

    return loadFromMemory (data.getData(), data.getSize(), file.getFileName());
}

bool SysexBank::loadFromMemory (const void* dataPtr, size_t size, const juce::String& sourceName)
{
    messages.clear();
    lastError = {};
    const auto* bytes = static_cast<const juce::uint8*> (dataPtr);

    std::vector<juce::uint8> current;
    bool inside = false;

    for (size_t i = 0; i < size; ++i)
    {
        const auto b = bytes[i];
        if (b == 0xF0) { current.clear(); inside = true; }
        if (inside) current.push_back (b);
        if (b == 0xF7 && inside)
        {
            // Aceita apenas mensagens Roland (ID 0x41)
            if (current.size() > 2 && current[1] == 0x41)
                messages.push_back (current);
            inside = false;
        }
    }

    if (messages.empty())
    {
        lastError = "Nenhuma mensagem SysEx Roland encontrada em " + sourceName;
        return false;
    }
    return true;
}

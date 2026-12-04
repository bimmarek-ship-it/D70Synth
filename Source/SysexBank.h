#pragma once
#include <juce_core/juce_core.h>
#include <vector>

// Leitura de arquivos .syx (Roland, fabricante 0x41): separa as mensagens F0..F7.
class SysexBank
{
public:
    bool loadFromFile (const juce::File& file);
    bool loadFromMemory (const void* data, size_t size, const juce::String& sourceName);
    int  numMessages() const noexcept { return (int) messages.size(); }
    const std::vector<std::vector<juce::uint8>>& getMessages() const noexcept { return messages; }
    juce::String getLastError() const { return lastError; }

private:
    std::vector<std::vector<juce::uint8>> messages;
    juce::String lastError;
};

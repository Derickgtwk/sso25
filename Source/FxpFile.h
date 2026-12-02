#pragma once
#include <juce_core/juce_core.h>
#include <cstring>
#include <vector>

// VST 2 program files (.fxp), the preset files that most plugins and hosts read and write.
// Every number is big-endian:
//   'CcnK'  byteSize (bytes after this field)
//   'FPCh' (opaque chunk) or 'FxCk' (one float per parameter, 0..1)
//   version (1)  fxID (the plugin's 4-letter code)  fxVersion  numParams  prgName[28]
//   FPCh: chunkSize, then the chunk      FxCk: numParams floats
// Banks ('FxBk', 'FBCh', usually .fxb) hold several programs and are not read here.
namespace fxp
{
constexpr int fourCC (const char* c) noexcept
{
    return (int) (((juce::uint32) (juce::uint8) c[0] << 24) | ((juce::uint32) (juce::uint8) c[1] << 16)
                | ((juce::uint32) (juce::uint8) c[2] << 8)  |  (juce::uint32) (juce::uint8) c[3]);
}

struct Program
{
    juce::String name;
    int fxId = 0, fxVersion = 0;
    bool isChunk = false;
    juce::MemoryBlock chunk;   // FPCh
    std::vector<float> params; // FxCk
};

inline juce::MemoryBlock writeChunkProgram (int fxId, int fxVersion, int numParams, const juce::String& name, const juce::MemoryBlock& chunk)
{
    juce::MemoryOutputStream os;
    auto i32 = [&os] (int v) { os.writeIntBigEndian (v); };
    i32 (fourCC ("CcnK"));
    i32 (5 * 4 + 28 + 4 + (int) chunk.getSize());
    i32 (fourCC ("FPCh"));
    i32 (1);
    i32 (fxId);
    i32 (fxVersion);
    i32 (numParams);
    char prgName[28] {};
    name.copyToUTF8 (prgName, sizeof (prgName)); // at most 27 bytes and a terminating zero
    os.write (prgName, sizeof (prgName));
    i32 ((int) chunk.getSize());
    os.write (chunk.getData(), chunk.getSize());
    return os.getMemoryBlock();
}

inline juce::MemoryBlock writeParamProgram (int fxId, int fxVersion, const juce::String& name, const std::vector<float>& params)
{
    juce::MemoryOutputStream os;
    auto i32 = [&os] (int v) { os.writeIntBigEndian (v); };
    i32 (fourCC ("CcnK"));
    i32 (5 * 4 + 28 + 4 * (int) params.size());
    i32 (fourCC ("FxCk"));
    i32 (1);
    i32 (fxId);
    i32 (fxVersion);
    i32 ((int) params.size());
    char prgName[28] {};
    name.copyToUTF8 (prgName, sizeof (prgName));
    os.write (prgName, sizeof (prgName));
    for (float f : params) { int raw; std::memcpy (&raw, &f, 4); i32 (raw); }
    return os.getMemoryBlock();
}

inline bool read (const juce::MemoryBlock& data, Program& out, juce::String& error)
{
    if (data.getSize() < 56) { error = "not an .fxp file"; return false; }
    juce::MemoryInputStream is (data, false);
    auto i32 = [&is] { return is.readIntBigEndian(); };

    if (i32() != fourCC ("CcnK")) { error = "not an .fxp file"; return false; }
    i32(); // byteSize: some writers get it wrong, so the sizes below are checked instead
    const int magic = i32();
    if (magic == fourCC ("FxBk") || magic == fourCC ("FBCh")) { error = "this is a bank (.fxb), not one preset"; return false; }
    if (magic != fourCC ("FPCh") && magic != fourCC ("FxCk")) { error = "unknown .fxp type"; return false; }
    i32(); // format version
    out.fxId = i32();
    out.fxVersion = i32();
    const int numParams = i32();
    char prgName[29] {};
    is.read (prgName, 28);
    out.name = juce::String::fromUTF8 (prgName);
    out.isChunk = magic == fourCC ("FPCh");

    if (out.isChunk)
    {
        const int size = i32();
        if (size < 0 || size > is.getNumBytesRemaining()) { error = "the file is damaged"; return false; }
        out.chunk.setSize ((size_t) size);
        is.read (out.chunk.getData(), size);
    }
    else
    {
        if (numParams < 0 || (juce::int64) numParams * 4 > is.getNumBytesRemaining()) { error = "the file is damaged"; return false; }
        out.params.resize ((size_t) numParams);
        for (auto& f : out.params) { const int raw = i32(); std::memcpy (&f, &raw, 4); }
    }
    return true;
}
} // namespace fxp

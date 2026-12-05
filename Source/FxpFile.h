#pragma once
#include <yup_core/yup_core.h>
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
    return (int) (((yup::uint32) (yup::uint8) c[0] << 24) | ((yup::uint32) (yup::uint8) c[1] << 16)
                | ((yup::uint32) (yup::uint8) c[2] << 8)  |  (yup::uint32) (yup::uint8) c[3]);
}

struct Program
{
    yup::String name;
    int fxId = 0, fxVersion = 0;
    bool isChunk = false;
    yup::MemoryBlock chunk;   // FPCh
    std::vector<float> params; // FxCk
};

inline yup::MemoryBlock writeChunkProgram (int fxId, int fxVersion, int numParams, const yup::String& name, const yup::MemoryBlock& chunk)
{
    yup::MemoryOutputStream os;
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

inline yup::MemoryBlock writeParamProgram (int fxId, int fxVersion, const yup::String& name, const std::vector<float>& params)
{
    yup::MemoryOutputStream os;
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

inline bool read (const yup::MemoryBlock& data, Program& out, yup::String& error)
{
    if (data.getSize() < 56) { error = "not an .fxp file"; return false; }
    yup::MemoryInputStream is (data, false);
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
    out.name = yup::String::fromUTF8 (prgName);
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
        if (numParams < 0 || (yup::int64) numParams * 4 > is.getNumBytesRemaining()) { error = "the file is damaged"; return false; }
        out.params.resize ((size_t) numParams);
        for (auto& f : out.params) { const int raw = i32(); std::memcpy (&f, &raw, 4); }
    }
    return true;
}
} // namespace fxp

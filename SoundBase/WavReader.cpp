// Copyright (c) 2003-2026, Roman Gaikov. All rights reserved.
#include "WavReader.h"

#include <cstring>
#include <limits>

#include "Core/Package.h"

namespace {
    std::uint32_t ReadLittleEndian(const unsigned char *bytes, unsigned count) {
        auto value = std::uint32_t{};
        for (auto i = 0u; i < count; ++i) {
            value |= std::uint32_t(bytes[i]) << (8 * i);
        }
        return value;
    }
}

nsWavReader::~nsWavReader() {
    Free();
}

bool nsWavReader::Read(const char *fileName) {
    Free();
    const auto file = g_pack.LoadFile(fileName);
    if (!file) return false;
    if (!Parse(*file)) {
        g_pack.ReleaseFile(file);
        return false;
    }
    _file = file;
    return true;
}

void nsWavReader::Free() {
    g_pack.ReleaseFile(_file);
    _file = nullptr;
    _samples = nullptr;
    _samplesSize = 0;
}

bool nsWavReader::Parse(nsFile &file) {
    const auto data = file.GetData();
    const auto size = file.GetSize();
    if (size < 12 || std::memcmp(data, "RIFF", 4) || std::memcmp(data + 8, "WAVE", 4)) return false;

    const auto riffSize = ReadLittleEndian(data + 4, 4);
    if (riffSize < 4 || riffSize > size - 8) return false;
    const auto end = std::size_t(riffSize) + 8;

    const unsigned char *samples = nullptr;
    auto samplesSize = 0u;
    auto format = WaveFormat_t{};
    for (auto offset = std::size_t(12); offset < end;) {
        if (end - offset < 8) return false;

        const auto chunk = data + offset;
        const auto chunkSize = ReadLittleEndian(chunk + 4, 4);
        const auto padding = chunkSize & 1;
        offset += 8;
        if (chunkSize > end - offset || padding > end - offset - chunkSize) return false;

        const auto content = data + offset;
        if (!std::memcmp(chunk, "fmt ", 4) && !format.wFormatTag) {
            if (chunkSize < 16) return false;
            format.wFormatTag = ReadLittleEndian(content, 2);
            format.nChannels = ReadLittleEndian(content + 2, 2);
            format.nSamplesPerSec = ReadLittleEndian(content + 4, 4);
            format.nAvgBytesPerSec = ReadLittleEndian(content + 8, 4);
            format.nBlockAlign = ReadLittleEndian(content + 12, 2);
            format.wBitsPerSample = ReadLittleEndian(content + 14, 2);
            if (chunkSize >= 18) format.cbSize = ReadLittleEndian(content + 16, 2);
        } else if (!std::memcmp(chunk, "data", 4) && !samples) {
            samples = content;
            samplesSize = chunkSize;
        }
        offset += std::size_t(chunkSize) + padding;
    }

    // The OpenAL PCM formats used by the sound device support mono/stereo 8-bit and 16-bit samples.
    if (format.wFormatTag != 1 || (format.nChannels != 1 && format.nChannels != 2)
        || (format.wBitsPerSample != 8 && format.wBitsPerSample != 16)
        || !format.nSamplesPerSec || format.nSamplesPerSec > std::numeric_limits<std::int32_t>::max()) return false;
    const auto frameSize = format.nChannels * (format.wBitsPerSample / 8);
    if (format.nBlockAlign != frameSize || !samplesSize
        || samplesSize > std::numeric_limits<std::int32_t>::max() || samplesSize % frameSize) return false;

    _format = format;
    _samples = samples;
    _samplesSize = samplesSize;
    return true;
}

// Copyright (c) 2003-2026, Roman Gaikov. All rights reserved.
#pragma once

#include <cstdint>

#include "nsLib/comm_types.h"

class nsFile;

class nsWavReader {
public:
    struct WaveFormat_t {
        std::uint16_t wFormatTag;
        std::uint16_t nChannels;
        std::uint32_t nSamplesPerSec;
        std::uint32_t nAvgBytesPerSec;
        std::uint16_t nBlockAlign;
        std::uint16_t wBitsPerSample;
        std::uint16_t cbSize;
    };

    nsWavReader() = default;
    nsWavReader(const nsWavReader &) = delete;
    nsWavReader &operator=(const nsWavReader &) = delete;
    virtual ~nsWavReader();

    bool Read(const char *fileName);
    void Free();

    const WaveFormat_t *GetFormat() const { return _file ? &_format : nullptr; }
    const void *GetSamples() const { return _samples; }
    uint GetSamplesSize() const { return _samplesSize; }

private:
    bool Parse(nsFile &file);

    nsFile *_file = nullptr;
    WaveFormat_t _format{};
    const void *_samples = nullptr;
    uint _samplesSize = 0;
};

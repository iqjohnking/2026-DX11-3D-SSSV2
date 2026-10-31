#include "Audio/SoundData.h"

#include <algorithm>
#include <array>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>

// ksmedia.h より先に xaudio2.h を読み込む。
#include <xaudio2.h>
#include <ks.h>
#include <ksmedia.h>

namespace
{
UINT32 ReadLittleEndian32(const BYTE* bytes)
{
    return static_cast<UINT32>(bytes[0]) | (static_cast<UINT32>(bytes[1]) << 8) |
           (static_cast<UINT32>(bytes[2]) << 16) | (static_cast<UINT32>(bytes[3]) << 24);
}

bool ReadBytes(std::ifstream& file, void* destination, size_t size)
{
    return static_cast<bool>(file.read(static_cast<char*>(destination), static_cast<std::streamsize>(size)));
}

bool IsSupportedFormat(const WAVEFORMATEXTENSIBLE& format, UINT32 chunkSize)
{
    const WAVEFORMATEX& wave = format.Format;
    WORD encoding = wave.wFormatTag;
    if (encoding == WAVE_FORMAT_EXTENSIBLE)
    {
        if (chunkSize < sizeof(WAVEFORMATEXTENSIBLE) || wave.cbSize != 22 ||
            format.Samples.wValidBitsPerSample == 0 || format.Samples.wValidBitsPerSample > wave.wBitsPerSample)
        {
            return false;
        }
        if (IsEqualGUID(format.SubFormat, KSDATAFORMAT_SUBTYPE_PCM))
        {
            encoding = WAVE_FORMAT_PCM;
        }
        else if (IsEqualGUID(format.SubFormat, KSDATAFORMAT_SUBTYPE_IEEE_FLOAT))
        {
            encoding = WAVE_FORMAT_IEEE_FLOAT;
        }
        else
            return false;
    }
    else if (wave.cbSize != 0)
    {
        return false;
    }
    // WAV は入れ物。圧縮 WAV は解読せず、対応する非圧縮形式だけ受け入れる。
    const bool isPcm = encoding == WAVE_FORMAT_PCM &&
        (wave.wBitsPerSample == 8 || wave.wBitsPerSample == 16 || wave.wBitsPerSample == 24 || wave.wBitsPerSample == 32);
    const bool isFloatingPoint = encoding == WAVE_FORMAT_IEEE_FLOAT && wave.wBitsPerSample == 32;
    if ((!isPcm && !isFloatingPoint) || wave.nChannels == 0 || wave.nChannels > XAUDIO2_MAX_AUDIO_CHANNELS ||
        wave.nSamplesPerSec < XAUDIO2_MIN_SAMPLE_RATE || wave.nSamplesPerSec > XAUDIO2_MAX_SAMPLE_RATE)
    {
        return false;
    }
    const UINT32 blockSize = static_cast<UINT32>(wave.nChannels) * wave.wBitsPerSample / 8;
    return wave.nBlockAlign == blockSize &&
        static_cast<UINT64>(wave.nSamplesPerSec) * blockSize == wave.nAvgBytesPerSec;
}
}

namespace
{
    // 失敗理由とファイル名を error に入れ、読み込み失敗として nullptr を返す。
    std::shared_ptr<SoundData> FailLoad(std::string& error, const char* reason, const std::string& filePath)
    {
        error = std::string(reason) + " " + filePath;
        return nullptr;
    }
}

std::shared_ptr<SoundData> SoundData::Load(const std::string& filePath, std::string& error)
{
    error.clear();
    const std::filesystem::path path = std::filesystem::path(std::u8string(filePath.begin(), filePath.end()));
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file)
    {
        return FailLoad(error, "Failed to open WAV:", filePath);
    }
    const std::streampos fileLength = file.tellg();
    if (fileLength < 12)
    {
        return FailLoad(error, "WAV header is missing:", filePath);
    }
    file.seekg(0);
    std::array<BYTE, 12> header{};
    if (!ReadBytes(file, header.data(), header.size()) || std::memcmp(header.data(), "RIFF", 4) != 0 ||
        std::memcmp(header.data() + 8, "WAVE", 4) != 0)
    {
        return FailLoad(error, "File is not RIFF/WAVE:", filePath);
    }
    const UINT64 riffEnd = static_cast<UINT64>(ReadLittleEndian32(header.data() + 4)) + 8;
    if (riffEnd < 12 || riffEnd > static_cast<UINT64>(fileLength))
    {
        return FailLoad(error, "WAV RIFF size is invalid:", filePath);
    }

    WAVEFORMATEXTENSIBLE format{};
    bool isFoundFormat = false, foundData = false;
    UINT64 dataPosition = 0;
    UINT32 dataSize = 0;
    for (UINT64 position = 12; position < riffEnd;)
    {
        std::array<BYTE, 8> chunk{};
        if (riffEnd - position < chunk.size())
        {
            return FailLoad(error, "WAV chunk header is truncated:", filePath);
        }
        file.seekg(static_cast<std::streamoff>(position));
        if (!ReadBytes(file, chunk.data(), chunk.size()))
        {
            return FailLoad(error, "Failed to read WAV chunk:", filePath);
        }
        const UINT32 size = ReadLittleEndian32(chunk.data() + 4);
        const UINT64 payload = position + chunk.size();
        const UINT64 next = payload + size + (size & 1u);
        // RIFF の奇数長チャンクは一バイトの詰め物を含む。
        if (next > riffEnd)
        {
            return FailLoad(error, "WAV chunk exceeds RIFF size:", filePath);
        }
        if (std::memcmp(chunk.data(), "fmt ", 4) == 0)
        {
            if (isFoundFormat || size < 16 || size == 17)
            {
                return FailLoad(error, "WAV fmt chunk is invalid:", filePath);
            }
            // ファイル側のサイズをそのまま固定構造体へ読み込まない。
            const size_t bytes = (std::min)(static_cast<size_t>(size), sizeof(format));
            if (!ReadBytes(file, &format, bytes) || !IsSupportedFormat(format, size))
            {
                return FailLoad(error, "Unsupported or invalid WAV format:", filePath);
            }
            isFoundFormat = true;
        }
        else if (std::memcmp(chunk.data(), "data", 4) == 0)
        {
            if (foundData || size == 0 || size > XAUDIO2_MAX_BUFFER_BYTES)
            {
                return FailLoad(error, "WAV data chunk is invalid:", filePath);
            }
            dataPosition = payload;
            dataSize = size;
            foundData = true;
        }
        position = next;
    }
    if (!isFoundFormat || !foundData || dataSize % format.Format.nBlockAlign != 0)
    {
        return FailLoad(error, "WAV fmt/data chunks are missing or incomplete:", filePath);
    }
    std::shared_ptr<SoundData> sound = std::shared_ptr<SoundData>(new SoundData());
    sound->m_Format = format;
    sound->m_Data.resize(dataSize);
    file.seekg(static_cast<std::streamoff>(dataPosition));
    if (!ReadBytes(file, sound->m_Data.data(), dataSize))
    {
        return FailLoad(error, "Failed to read WAV samples:", filePath);
    }
    return sound;
}

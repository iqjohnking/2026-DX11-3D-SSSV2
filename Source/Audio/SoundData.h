#pragma once

#include <Windows.h>
#include <mmreg.h>
#include <memory>
#include <string>
#include <vector>

/// WAV の書式と音声データを所有する読み取り専用リソース。再生状態は持たない。
/// ResourceManager が共有し、再生中は SoundManager も参照を保持する。
class SoundData final
{
public:
    /// WAV の書式とサンプルを読む。失敗時は nullptr と error を返す。
    static std::shared_ptr<SoundData> Load(const std::string& filePath, std::string& error);
    SoundData(const SoundData&) = delete;
    SoundData& operator=(const SoundData&) = delete;

    const WAVEFORMATEX& GetFormat() const { return m_Format.Format; }
    /// SoundData が所有するサンプル列を借用する。再生中はこのデータを保持する。
    const BYTE* GetData() const { return m_Data.data(); }
    UINT32 GetDataSize() const { return static_cast<UINT32>(m_Data.size()); }

private:
    SoundData() = default;
    WAVEFORMATEXTENSIBLE m_Format{};
    std::vector<BYTE> m_Data;
};

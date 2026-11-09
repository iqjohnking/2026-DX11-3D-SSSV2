#include "File/AssetPath.h"

#include <filesystem>
#include <stdexcept>

#include <Windows.h>

std::filesystem::path AssetPath::ResolveFilePath(const std::string& path)
{
    std::string resolved, error;
    if (!Resolve(path, resolved, error))
    {
        throw std::runtime_error(error);
    }
    return std::filesystem::path(std::u8string(resolved.begin(), resolved.end()));
}

bool AssetPath::Resolve(const std::string& path, std::string& normalized, std::string& error)
{
    error.clear();
    normalized.clear();
    if (path.empty())
    {
        error = "Resource path is empty.";
        return false;
    }
    try
    {
        std::filesystem::path resolved = std::filesystem::path(std::u8string(path.begin(), path.end()));
        if (resolved.is_relative())
        {
            std::wstring executable(32768, L'\0');
            const DWORD length = GetModuleFileNameW(nullptr, executable.data(), static_cast<DWORD>(executable.size()));
            if (length == 0 || length >= executable.size())
            {
                error = "Failed to resolve the executable directory.";
                return false;
            }
            executable.resize(length);
            std::filesystem::path baseDirectory = std::filesystem::path(executable).parent_path();
            if (*resolved.begin() == L"assets")
            {
                // VS が指定した開発用素材を使う。未指定なら配布用の EXE/assets を使う。
                std::wstring assetRoot(32768, L'\0');
                const DWORD rootLength = GetEnvironmentVariableW(
                    L"SSS_ASSET_ROOT",
                    assetRoot.data(),
                    static_cast<DWORD>(assetRoot.size()));
                if (rootLength >= assetRoot.size())
                {
                    error = "SSS_ASSET_ROOT is too long.";
                    return false;
                }
                if (rootLength > 0)
                {
                    assetRoot.resize(rootLength);
                    baseDirectory = std::filesystem::path(assetRoot);
                    if (!baseDirectory.is_absolute())
                    {
                        error = "SSS_ASSET_ROOT must be an absolute path.";
                        return false;
                    }
                    resolved = resolved.lexically_relative(L"assets");
                }
            }
            resolved = baseDirectory / resolved;
        }
        const std::u8string utf8 = std::filesystem::absolute(resolved).lexically_normal().generic_u8string();
        normalized.assign(utf8.begin(), utf8.end());
        return true;
    }
    catch (const std::filesystem::filesystem_error& exception)
    {
        error = "Invalid resource path: " + path + " — " + exception.what();
        return false;
    }
}

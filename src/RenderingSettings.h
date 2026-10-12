#pragma once

#include <string>
class ShadowMapPass;
class Renderer;

// ファイル操作だけを担当し、設定の実行中コピーは保持しない。
namespace RenderingSettings
{
    bool Load(ShadowMapPass& shadowPass, Renderer& renderer, std::string& message);
    bool Save(const ShadowMapPass& shadowPass, std::string& message);
}

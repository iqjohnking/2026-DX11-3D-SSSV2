#include "Object/Bullet/BulletLibrary.h"

#include <utility>
#include <vector>

#include "Graphics/Bullets/BulletStyleLoader.h"
#include "Graphics/Particles/ParticleEffectLoader.h"

// ===== 準備 =====

bool BulletLibrary::Initialize(std::string& error)
{
    std::vector<BulletStyleSettings> styles;
    std::vector<ParticleEffectData> hitEffects;
    if (!BulletStyleLoader::Load(styles, error))
    {
        return false;
    }
    hitEffects.resize(styles.size());
    for (std::size_t i = 0; i < styles.size(); ++i)
    {
        if (styles[i].HitEffect.empty())
        {
            continue;
        }
        if (!ParticleEffectLoader::Load(styles[i].HitEffect, hitEffects[i], error))
        {
            error = std::string(BulletStyleLoader::kPath) + ".styles." + styles[i].Name + ".hitEffect: " + error;
            return false;
        }
    }
    BulletRenderer renderer;
    if (!renderer.Initialize(styles, error)) return false;

    std::vector<BulletAppearance> appearances(styles.size());
    for (std::size_t i = 0; i < styles.size(); ++i)
    {
        BulletAppearance& appearance = appearances[i];
        appearance.OrbStyleIndex = static_cast<std::uint32_t>(i);
        appearance.BlendMode = styles[i].BlendMode;
        appearance.IsAvailable = true;
        if (styles[i].IsSphereModel && !BulletRenderer::CreateSphere(appearance, styles[i].CoreColor, styles[i].RimColor, error))
        {
            error = std::string(BulletStyleLoader::kPath) + ".styles." + styles[i].Name + ": " + error;
            return false;
        }
    }
    m_Renderer = std::move(renderer);
    // 編集で並びが変わっても、飛行中の弾は名前で同じ種類を参照し続ける。
    decltype(m_Types) types;
    for (std::size_t i = 0; i < styles.size(); ++i)
    {
        std::shared_ptr<BulletType> type = FindStyle(styles[i].Name);
        if (!type)
        {
            type = std::make_shared<BulletType>();
            type->Appearance = std::make_shared<BulletAppearance>();
        }
        *type->Appearance = std::move(appearances[i]);
        type->CanTriggerJustEvade = true;
        type->HitEffectData = std::move(hitEffects[i]);
        types.emplace(styles[i].Name, std::move(type));
    }
    for (const auto& [name, type] : m_Types)
    {
        if (!types.contains(name))
        {
            type->Appearance->IsAvailable = false;
        }
    }
    m_Types = std::move(types);
    ++m_Revision;
    return true;
}

// ===== 細部 =====

std::shared_ptr<BulletType> BulletLibrary::FindStyle(const std::string& name) const
{
    const auto found = m_Types.find(name);
    return found == m_Types.end() ? nullptr : found->second;
}

#if defined(_DEBUG)
void BulletLibrary::RenameStyles(const std::function<void(std::string& name)>& rename)
{
    decltype(m_Types) types;
    for (const auto& [name, type] : m_Types)
    {
        std::string newName = name;
        rename(newName);
        types.emplace(std::move(newName), type);
    }
    m_Types = std::move(types);
}
#endif

// ===== 終了 =====

void BulletLibrary::Shutdown()
{
    m_Types.clear();
    m_Renderer.Shutdown();
}

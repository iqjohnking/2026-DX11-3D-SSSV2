#include "Tools/Editor/Rendering/ImGui_ParticleEffects.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <map>
#include <memory>
#include <string>
#include <utility>

#include <imgui.h>

#include "Graphics/Particles/ParticleEffectPresets.h"
#include "Graphics/Particles/ParticleEmitter.h"
#include "Graphics/Particles/ParticleManager.h"
#include "Object/Character/PlayableCharacterBase.h"
#include "Tools/Editor/Scene/SceneEditor.h"
#include "Tools/ImGui_SettingsBar.h"

using namespace DirectX::SimpleMath;

namespace
{
    constexpr std::array<const char*, 7> kFacings = {"billboard", "cross", "velocity", "mesh", "axis", "axisY", "ground"};
    constexpr std::array<const char*, 4> kCurves = {"linear", "easeIn", "easeOut", "smoothStep"};
    constexpr std::array<const char*, 3> kVelocityModes = {"AxisRange", "Sphere", "Hemisphere"};
    constexpr ImVec4 kErrorColor{1.0f, 0.45f, 0.35f, 1.0f};

    // particles.json の編集稿。
    ParticleEffectPresets::Document s_Draft;
    bool s_IsLoadAttempted = false;
    bool s_IsLoaded = false;
    bool s_IsModified = false;
    std::string s_EffectName;
    Vector3 s_PreviewOffset{0.0f, 1.0f, 0.0f};
    // 最後に試し再生した発射元。作り直すと前の発射は止まり、出た粒子は寿命まで残る。
    std::unique_ptr<ParticleEmitter> s_PreviewEmitter;
    // 層ごとの確認エラー。エラーのある層は世界へ反映しない。
    std::map<std::string, std::string> s_LayerErrors;

    bool LoadDraft(std::string& message)
    {
        ParticleEffectPresets::Document document;
        if (!ParticleEffectPresets::LoadDocument(document, message)) return false;

        s_Draft = std::move(document);
        s_LayerErrors.clear();
        s_IsLoaded = true;
        s_IsModified = false;
        if (!s_Draft.Effects.contains(s_EffectName))
        {
            s_EffectName.clear();
        }
        return true;
    }

    // 変えた層を確認し、通れば同じ層で作った世界の発射元（試し再生も含む）へすぐ反映する。
    void ApplyLayer(const ParticleEffectLayerData& layer)
    {
        s_IsModified = true;
        std::string error;
        if (!ParticleEffectPresets::CheckLayer(layer, error) ||
            !ParticleManager::GetInstance()->ReloadLayers({{layer.Name, layer}}, false, error))
        {
            s_LayerErrors[layer.Name] = error;
            return;
        }
        s_LayerErrors.erase(layer.Name);
    }

    bool Tooltip(bool isChanged, const char* text)
    {
        ImGui::SetItemTooltip("%s", text);
        return isChanged;
    }

    // 粒子ごとに最小と最大の間から乱数で選ぶ値。最大は最小より小さくしない。
    bool FloatRange(const char* label, float& minValue, float& maxValue, float speed, float lower, float upper, const char* tooltip)
    {
        float values[2] = {minValue, maxValue};
        const bool isChanged = ImGui::DragFloat2(label, values, speed, lower, upper, "%.3f", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SetItemTooltip("%s\nLeft is the minimum, right the maximum; each particle picks a random value between them. "
            "Set both the same for a fixed value.", tooltip);
        if (isChanged)
        {
            minValue = values[0];
            maxValue = std::max(values[0], values[1]);
        }
        return isChanged;
    }

    bool IntRange(const char* label, int& minValue, int& maxValue, int lower, int upper, const char* tooltip)
    {
        int values[2] = {minValue, maxValue};
        const bool isChanged = ImGui::DragInt2(label, values, 0.2f, lower, upper, "%d", ImGuiSliderFlags_AlwaysClamp);
        ImGui::SetItemTooltip("%s\nLeft is the minimum, right the maximum; a random count between them is used each time.", tooltip);
        if (isChanged)
        {
            minValue = values[0];
            maxValue = std::max(values[0], values[1]);
        }
        return isChanged;
    }

    template <typename T, std::size_t N>
    bool EnumCombo(const char* label, T& value, const std::array<const char*, N>& names, const char* tooltip)
    {
        const int current = static_cast<int>(value);
        bool isChanged = false;
        if (ImGui::BeginCombo(label, names[current]))
        {
            for (int index = 0; index < static_cast<int>(N); ++index)
            {
                if (ImGui::Selectable(names[index], index == current) && index != current)
                {
                    value = static_cast<T>(index);
                    isChanged = true;
                }
            }
            ImGui::EndCombo();
        }
        ImGui::SetItemTooltip("%s", tooltip);
        return isChanged;
    }

    // 入力中は編集稿だけを変え、入力を終えたときに true を返す（途中の文字で素材を読みに行かない）。
    bool EditPath(const char* label, std::string& value, const char* tooltip)
    {
        std::array<char, 512> buffer{};
        std::snprintf(buffer.data(), buffer.size(), "%s", value.c_str());
        if (ImGui::InputText(label, buffer.data(), buffer.size()))
        {
            value = buffer.data();
        }
        const bool isCommitted = ImGui::IsItemDeactivatedAfterEdit();
        ImGui::SetItemTooltip("%s", tooltip);
        return isCommitted;
    }

    bool DrawSpawn(ParticleEffectLayerData& layer)
    {
        ParticleEmitterSettings& s = layer.Settings;
        bool isChanged = false;
        ImGui::SeparatorText("Spawn");
        int burstCount = static_cast<int>(layer.BurstCount);
        if (Tooltip(ImGui::DragInt("Burst count", &burstCount, 0.2f, 0, 10000, "%d", ImGuiSliderFlags_AlwaysClamp),
            "Particles emitted at once each time the effect plays."))
        {
            layer.BurstCount = static_cast<std::size_t>(burstCount);
            isChanged = true;
        }
        isChanged |= Tooltip(ImGui::DragFloat("Spawn interval (sec)", &s.SpawnInterval, 0.005f, 0.0f, 10.0f, "%.3f", ImGuiSliderFlags_AlwaysClamp),
            "While a looping effect plays, emit again every this many seconds. 0 = only the start burst.");
        isChanged |= IntRange("Spawn count", s.SpawnCountMin, s.SpawnCountMax, 0, 10000, "Particles per continuous emission (see Spawn interval).");
        int maxParticles = static_cast<int>(s.MaxParticles);
        if (Tooltip(ImGui::DragInt("Max particles", &maxParticles, 0.5f, 1, 100000, "%d", ImGuiSliderFlags_AlwaysClamp),
            "Most particles of this layer alive at once; emissions beyond it are skipped."))
        {
            s.MaxParticles = static_cast<std::size_t>(maxParticles);
            isChanged = true;
        }
        isChanged |= FloatRange("Spawn delay (sec)", s.SpawnDelayMin, s.SpawnDelayMax, 0.005f, 0.0f, 10.0f,
            "Seconds a particle waits after emission before it appears.");
        isChanged |= FloatRange("Spawn radius", s.SpawnRadiusMin, s.SpawnRadiusMax, 0.01f, 0.0f, 100.0f,
            "Distance from the emitter on its horizontal plane (local XZ) where particles appear.");
        isChanged |= FloatRange("Spawn height", s.SpawnHeightMin, s.SpawnHeightMax, 0.01f, -100.0f, 100.0f,
            "Height offset from the emitter (local Y) where particles appear.");
        return isChanged;
    }

    bool DrawLifetimeAndColor(ParticleEmitterSettings& s)
    {
        bool isChanged = false;
        ImGui::SeparatorText("Lifetime and fade");
        isChanged |= FloatRange("Lifetime (sec)", s.LifeTimeMin, s.LifeTimeMax, 0.005f, 0.001f, 60.0f,
            "How long each particle lives. Size, color and fade changes are spread over this time.");
        isChanged |= Tooltip(ImGui::SliderFloat("Fade in end", &s.FadeInEnd, 0.0f, 1.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp),
            "Part of the lifetime (0-1) over which a particle fades in from transparent. 0 = appears at full opacity.");
        isChanged |= Tooltip(ImGui::SliderFloat("Fade out start", &s.FadeOutStart, 0.0f, 1.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp),
            "Part of the lifetime (0-1) after which opacity moves from the start color's alpha to the end color's alpha. "
            "Cannot be earlier than Fade in end.");
        s.FadeOutStart = std::max(s.FadeOutStart, s.FadeInEnd);
        isChanged |= EnumCombo("Fade curve", s.AlphaCurve, kCurves,
            "Shape of the fade out. easeIn stays visible longer then drops; easeOut drops fast then lingers.");
        // 侵蝕はモデルの層では使えない。
        if (s.Facing != ParticleFacing::Mesh)
        {
            isChanged |= Tooltip(ImGui::Checkbox("Erosion", &s.IsErosionEnabled),
                "Cartoon hard-edged disappearance. The texture alpha is read as a gray mask and cut where it is below the threshold.");
            if (s.IsErosionEnabled)
            {
                isChanged |= Tooltip(ImGui::SliderFloat("Erosion start", &s.ErosionStart, 0.0f, 1.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp),
                    "Threshold when the particle appears. 0 = the whole mask is drawn.");
                isChanged |= Tooltip(ImGui::SliderFloat("Erosion end", &s.ErosionEnd, 0.0f, 1.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp),
                    "Threshold at the end of the lifetime. 1 = fully eaten away.");
            }
        }

        ImGui::SeparatorText("Color");
        isChanged |= Tooltip(ImGui::ColorEdit4("Start color", &s.StartColor.x, ImGuiColorEditFlags_Float),
            "Color and opacity when the particle appears.");
        isChanged |= Tooltip(ImGui::ColorEdit4("End color", &s.EndColor.x, ImGuiColorEditFlags_Float),
            "Color at the end of the lifetime; the color blends evenly over the lifetime. Opacity follows the fade settings.");
        return isChanged;
    }

    bool DrawSize(ParticleEmitterSettings& s)
    {
        bool isChanged = false;
        ImGui::SeparatorText("Size");
        isChanged |= FloatRange("Start scale", s.StartScaleMin, s.StartScaleMax, 0.01f, 0.0f, 100.0f,
            "Size when the particle appears: world units for boards, a multiplier on the model for meshes.");
        isChanged |= FloatRange("End scale", s.EndScaleMin, s.EndScaleMax, 0.01f, 0.0f, 100.0f, "Size at the end of the lifetime.");
        isChanged |= Tooltip(ImGui::DragFloat3("Start scale axes", &s.StartScaleAxes.x, 0.01f, 0.0f, 100.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp),
            "Per-axis multiplier on the start size. Boards: x width, y height. Meshes: x, y, z of the model.");
        isChanged |= Tooltip(ImGui::DragFloat3("End scale axes", &s.EndScaleAxes.x, 0.01f, 0.0f, 100.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp),
            "Per-axis multiplier at the end; blends from the start axes with the scale curve.");
        isChanged |= EnumCombo("Scale curve", s.ScaleCurve, kCurves,
            "How size moves from start to end. easeOut grows fast then settles; easeIn starts slow.");
        return isChanged;
    }

    bool DrawMotion(ParticleEmitterSettings& s)
    {
        bool isChanged = false;
        ImGui::SeparatorText("Motion");
        isChanged |= EnumCombo("Velocity mode", s.VelocityDistribution, kVelocityModes,
            "AxisRange: random velocity per axis between Velocity min and max. "
            "Sphere / Hemisphere: random direction (hemisphere = upward half) at Speed.");
        if (s.VelocityDistribution == ParticleVelocityMode::AxisRange)
        {
            isChanged |= Tooltip(ImGui::DragFloat3("Velocity min", &s.VelocityMin.x, 0.05f, -1000.0f, 1000.0f, "%.2f"),
                "Lowest starting velocity per axis (units/sec) in the emitter's local space; forward is -Z.");
            isChanged |= Tooltip(ImGui::DragFloat3("Velocity max", &s.VelocityMax.x, 0.05f, -1000.0f, 1000.0f, "%.2f"),
                "Highest starting velocity per axis (units/sec) in the emitter's local space; forward is -Z.");
        }
        else
        {
            isChanged |= FloatRange("Speed", s.SpeedMin, s.SpeedMax, 0.05f, 0.0f, 1000.0f, "Starting speed (units/sec) in the random direction.");
        }
        isChanged |= Tooltip(ImGui::DragFloat("Gravity", &s.Gravity, 0.05f, -100.0f, 100.0f, "%.2f"),
            "Downward acceleration (units/sec^2). Negative values float upward.");
        isChanged |= Tooltip(ImGui::DragFloat("Drag", &s.Drag, 0.05f, 0.0f, 100.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp),
            "How fast velocity dies out (per second). 0 keeps the speed; 7 loses about 99.9% within one second.");
        isChanged |= Tooltip(ImGui::DragFloat("Follow emitter (sec)", &s.FollowSeconds, 0.005f, 0.0f, 10.0f, "%.3f", ImGuiSliderFlags_AlwaysClamp),
            "For this many seconds after emission, particles move along with the emitter (for example with the player), "
            "then stay where they are. 0 = stay where emitted.");
        isChanged |= FloatRange("Rotation (rad)", s.RotationMin, s.RotationMax, 0.01f, -6.3f, 6.3f,
            "Starting spin. Boards turn in their own plane; meshes turn around their Y axis.");
        isChanged |= FloatRange("Rotation speed (rad/sec)", s.RotationSpeedMin, s.RotationSpeedMax, 0.05f, -100.0f, 100.0f, "Spin speed.");
        return isChanged;
    }

    bool DrawShapeAndTexture(ParticleEffectLayerData& layer)
    {
        ParticleEmitterSettings& s = layer.Settings;
        bool isChanged = false;
        ImGui::SeparatorText("Shape and texture");
        if (EnumCombo("Facing", s.Facing, kFacings,
            "billboard: always faces the camera. cross: two crossed boards, visible from any side. "
            "velocity: a board stretched along its motion. mesh: draws the model below. "
            "axis: a board whose long side follows the emitter rotation (local +X), independent of speed. axisY: the same, along local +Y. "
            "ground: a board lying flat on the horizontal plane, long side along the horizontal motion."))
        {
            // 低モデルは mesh の層だけが持つ。
            if (s.Facing != ParticleFacing::Mesh)
            {
                layer.MeshPath.clear();
            }
            isChanged = true;
        }
        if (s.Facing == ParticleFacing::Mesh)
        {
            isChanged |= EditPath("Mesh", layer.MeshPath,
                "Model file (assets/...). Drawn with its own UVs, so the atlas must stay 1 x 1 with no padding.");
        }
        else if (s.Facing == ParticleFacing::Velocity || s.Facing == ParticleFacing::Ground)
        {
            isChanged |= Tooltip(ImGui::DragFloat("Velocity stretch", &s.VelocityStretch, 0.001f, 0.0f, 10.0f, "%.3f", ImGuiSliderFlags_AlwaysClamp),
                "Length added to the board per 1 unit/sec of speed.");
        }
        for (std::size_t index = 0; index < layer.TexturePaths.size(); ++index)
        {
            ImGui::PushID(static_cast<int>(index));
            isChanged |= EditPath("Texture", layer.TexturePaths[index],
                "Image file (assets/...). With several textures each particle picks one, or Texture sequence plays them in order.");
            ImGui::PopID();
        }
        if (ImGui::Button("Add texture"))
        {
            layer.TexturePaths.push_back(layer.TexturePaths.empty() ? std::string() : layer.TexturePaths.back());
            isChanged = true;
        }
        ImGui::SameLine();
        ImGui::BeginDisabled(layer.TexturePaths.size() <= 1);
        if (ImGui::Button("Remove last texture"))
        {
            layer.TexturePaths.pop_back();
            isChanged = true;
        }
        ImGui::EndDisabled();
        isChanged |= Tooltip(ImGui::DragInt("Atlas columns", &s.AtlasColumns, 0.1f, 1, 64, "%d", ImGuiSliderFlags_AlwaysClamp),
            "The texture is split into a grid of frames: this many columns.");
        isChanged |= Tooltip(ImGui::DragInt("Atlas rows", &s.AtlasRows, 0.1f, 1, 64, "%d", ImGuiSliderFlags_AlwaysClamp),
            "Rows of the frame grid.");
        isChanged |= Tooltip(ImGui::DragInt("Atlas first frame", &s.AtlasFrameStart, 0.1f, 0, 4095, "%d", ImGuiSliderFlags_AlwaysClamp),
            "First frame used (counted left to right, top to bottom, from 0).");
        isChanged |= Tooltip(ImGui::DragInt("Frame count", &s.FrameCount, 0.1f, 1, 4096, "%d", ImGuiSliderFlags_AlwaysClamp),
            "How many frames from the first frame are used.");
        isChanged |= Tooltip(ImGui::DragInt("Atlas padding (px)", &s.AtlasPaddingPixels, 0.1f, 0, 256, "%d", ImGuiSliderFlags_AlwaysClamp),
            "Pixels trimmed from each frame's edge so neighbouring frames do not bleed in.");
        isChanged |= Tooltip(ImGui::Checkbox("Random frame", &s.IsAtlasFrameRandom),
            "Each particle keeps one random frame instead of animating.");
        isChanged |= FloatRange("Frame offset", s.FrameOffsetMin, s.FrameOffsetMax, 0.05f, 0.0f, 4096.0f,
            "Frames each particle skips ahead so particles do not animate in sync.");
        isChanged |= Tooltip(ImGui::Checkbox("Texture sequence", &s.IsTextureSequenceEnabled),
            "Play every frame (and every texture) for the same length over the lifetime.");
        isChanged |= Tooltip(ImGui::DragFloat("Animation loop (sec)", &s.AnimationLoopSeconds, 0.005f, 0.0f, 60.0f, "%.3f", ImGuiSliderFlags_AlwaysClamp),
            "Loop the frames every this many seconds instead of once per lifetime. 0 = once per lifetime.");
        isChanged |= Tooltip(ImGui::Checkbox("Keep frame aspect", &s.IsFrameAspectRatioUsed),
            "Board height follows the frame's width-to-height ratio.");
        isChanged |= Tooltip(ImGui::DragFloat2("UV scroll", &s.UvScroll.x, 0.01f, -100.0f, 100.0f, "%.3f"),
            "Texture scroll speed (UV per second); the texture repeats. Needs a 1 x 1 atlas with no padding. "
            "On the dash dome, -1 / lifetime moves the ring from the tip to the middle exactly once.");
        return isChanged;
    }

    bool DrawRendering(ParticleEmitterSettings& s)
    {
        bool isChanged = false;
        ImGui::SeparatorText("Rendering");
        isChanged |= Tooltip(ImGui::Checkbox("Additive", &s.IsAdditive),
            "Adds light (fire, sparks, glows). Off = normal transparency (smoke, debris).");
        isChanged |= Tooltip(ImGui::DragFloat("Soft distance", &s.SoftDistance, 0.01f, 0.0f, 10.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp),
            "Fades the particle where it is closer than this (world units) to walls and floors, hiding hard cut lines. 0 = off.");
        return isChanged;
    }

    bool DrawLayer(ParticleEffectLayerData& layer)
    {
        bool isChanged = DrawSpawn(layer);
        isChanged |= DrawLifetimeAndColor(layer.Settings);
        isChanged |= DrawSize(layer.Settings);
        isChanged |= DrawMotion(layer.Settings);
        isChanged |= DrawShapeAndTexture(layer);
        isChanged |= DrawRendering(layer.Settings);
        return isChanged;
    }

    void Play(SceneEditor& editor, const PlayableCharacterBase& player)
    {
        ParticleEffectData data;
        std::string error;
        std::unique_ptr<ParticleEmitter> emitter = std::make_unique<ParticleEmitter>(ParticleManager::GetInstance());
        if (!ParticleEffectPresets::BuildEffect(s_Draft, s_EffectName, data, error) || !emitter->Initialize(data, error))
        {
            editor.SetMessage(error);
            return;
        }
        // 主役の Effect イベントと同じく、向きは主役の向き、位置は主役のローカル座標。
        const Transform& transform = player.GetTransform();
        const Vector3& angles = transform.GetRotation();
        emitter->SetRotation(Quaternion::CreateFromYawPitchRoll(angles.y, angles.x, angles.z));
        emitter->Play(Vector3::Transform(s_PreviewOffset, transform.GetWorldMatrix()));
        s_PreviewEmitter = std::move(emitter);
        editor.SetMessage(data.IsLooping ? "Playing " + s_EffectName + " (looping). Press Stop to end it." : "Played " + s_EffectName + ".");
    }

    void DrawPreview(SceneEditor& editor, const PlayableCharacterBase* player)
    {
        if (ImGui::BeginCombo("Effect", s_EffectName.empty() ? "(choose)" : s_EffectName.c_str()))
        {
            for (const auto& [name, effect] : s_Draft.Effects)
            {
                (void)effect;
                if (ImGui::Selectable(name.c_str(), name == s_EffectName))
                {
                    s_EffectName = name;
                }
            }
            ImGui::EndCombo();
        }
        ImGui::SetItemTooltip("The effect to edit and preview. Effects are the names listed under \"effects\" in %s.", ParticleEffectPresets::kPath);
        // 試し再生だけの位置。ゲーム中の発生位置は各 Effect イベントの Local offset（Lucian Editor → Actions → Events）が決める。
        ImGui::DragFloat3("Preview offset (Play only)", &s_PreviewOffset.x, 0.05f, -10.0f, 10.0f, "%.2f");
        ImGui::SetItemTooltip("Where Play starts the effect, in the player's local space (forward is -Z, up is +Y). "
            "The effect faces the player's direction.\nThis only moves the preview. In game, the position comes from each "
            "Effect event's Local offset: Player (Lucian) > Lucian Editor > Actions > (action) > Events.");
        ImGui::BeginDisabled(!player || s_EffectName.empty());
        if (ImGui::Button("Play on player") && player)
        {
            Play(editor, *player);
        }
        ImGui::EndDisabled();
        ImGui::SetItemTooltip("Plays the chosen effect once with the current edits (saved or not), including Loop.");
        if (s_PreviewEmitter && s_PreviewEmitter->IsEmissionEnabled())
        {
            ImGui::SameLine();
            if (ImGui::Button("Stop"))
            {
                s_PreviewEmitter.reset();
            }
            ImGui::SetItemTooltip("Stops the looping preview. Particles already out fade out normally.");
        }
        if (editor.IsEnabled() && !editor.IsSimulationEnabled())
        {
            ImGui::TextDisabled("The world is paused in editor mode (F1), so particles will not move. Turn on Simulate world or leave F1.");
        }
    }
}

bool ImGui_ParticleEffects::IsModified()
{
    return s_IsModified;
}

void ImGui_ParticleEffects::Draw(SceneEditor& editor, const PlayableCharacterBase* player)
{
    std::string message;
    const ImGui_SettingsBar::Action action = ImGui_SettingsBar::Draw("Particles", "all effects", ParticleEffectPresets::kPath, s_IsModified);
    if (action == ImGui_SettingsBar::Action::Save && ParticleEffectPresets::SaveDocument(s_Draft, message))
    {
        s_IsModified = false;
        message = "Saved particle effects.";
    }
    // 読み直しは編集稿を捨ててファイルの内容に戻し、世界の発射元にも当てる（文字で直した分も入る）。
    if (action == ImGui_SettingsBar::Action::Reload || !s_IsLoadAttempted)
    {
        s_IsLoadAttempted = true;
        if (LoadDraft(message) && action == ImGui_SettingsBar::Action::Reload)
        {
            ParticleManager::GetInstance()->ReloadLayers(s_Draft.Layers, true, message);
        }
    }
    if (!message.empty())
    {
        editor.SetMessage(message);
    }
    ImGui::TextWrapped("Changes apply right away to effects already in the world that use the same layer. "
        "Save writes the file; Reload discards edits and re-reads it. The layer list of an effect, and new layers, are edited as text.");
    if (!s_IsLoaded)
    {
        ImGui::TextDisabled("The file could not be read. Fix it and press Reload.");
        return;
    }

    ImGui::SeparatorText("Effect and preview");
    DrawPreview(editor, player);
    const auto effect = s_Draft.Effects.find(s_EffectName);
    if (effect == s_Draft.Effects.end()) return;

    if (Tooltip(ImGui::Checkbox("Loop", &effect->second.IsLooping),
        "Keep emitting until the owner stops it (needs a layer with Spawn interval and Spawn count). "
        "Play uses it right away; effects already in the world keep their mode until the stage restarts."))
    {
        s_IsModified = true;
    }
    ImGui::TextDisabled("A layer shared by several effects changes all of them.");
    for (const std::string& layerName : effect->second.Layers)
    {
        const auto layer = s_Draft.Layers.find(layerName);
        if (layer == s_Draft.Layers.end())
        {
            ImGui::TextColored(kErrorColor, "Layer \"%s\" is missing from the file.", layerName.c_str());
            continue;
        }
        std::string sharedWith;
        for (const auto& [otherName, other] : s_Draft.Effects)
        {
            if (otherName != s_EffectName && std::find(other.Layers.begin(), other.Layers.end(), layerName) != other.Layers.end())
            {
                sharedWith += (sharedWith.empty() ? "" : ", ") + otherName;
            }
        }
        const std::string header = "Layer: " + layerName + (sharedWith.empty() ? "" : "  (also in " + sharedWith + ")") + "###" + layerName;
        ImGui::PushID(layerName.c_str());
        if (ImGui::CollapsingHeader(header.c_str()))
        {
            if (DrawLayer(layer->second))
            {
                ApplyLayer(layer->second);
            }
            if (const auto error = s_LayerErrors.find(layerName); error != s_LayerErrors.end())
            {
                ImGui::TextColored(kErrorColor, "Not applied: %s", error->second.c_str());
            }
        }
        ImGui::PopID();
    }
}

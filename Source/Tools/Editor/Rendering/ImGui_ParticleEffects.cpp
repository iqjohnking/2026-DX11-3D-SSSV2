#include "Tools/Editor/Rendering/ImGui_ParticleEffects.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <map>
#include <memory>
#include <string>
#include <utility>

#include <imgui.h>

#include "Graphics/Particles/ParticleEffectLoader.h"
#include "Graphics/Particles/ParticleEffect.h"
#include "Graphics/Particles/ParticleManager.h"
#include "Object/Character/PlayableCharacterBase.h"
#include "Tools/Editor/Scene/SceneEditor.h"
#include "Tools/ImGui_SettingsBar.h"
#include "Tools/ImGui_Tooltip.h"

using namespace DirectX::SimpleMath;

namespace
{
    constexpr std::array<const char*, 8> kFacings = {"cameraPlane", "cross", "velocity", "mesh", "axis", "axisY", "ground", "triPlane"};
    constexpr std::array<const char*, 4> kCurves = {"linear", "easeIn", "easeOut", "smoothStep"};
    constexpr std::array<const char*, 3> kVelocityModes = {"AxisRange", "Sphere", "Hemisphere"};
    constexpr ImVec4 kErrorColor{1.0f, 0.45f, 0.35f, 1.0f};

    // particles.json の編集稿。
    ParticleEffectLoader::Document s_Draft;
    bool s_IsLoadAttempted = false;
    bool s_IsLoaded = false;
    bool s_IsModified = false;
    std::string s_EffectName;
    Vector3 s_PreviewOffset{0.0f, 1.0f, 0.0f};
    // 最後に試し再生した発射元。作り直すと前の発射は止まり、出た粒子は寿命まで残る。
    std::unique_ptr<ParticleEffect> s_PreviewEffect;
    // 発射元ごとの確認エラー。エラーのある発射元は世界へ反映しない。
    std::map<std::string, std::string> s_EmitterErrors;

    // ----- 編集稿とファイル -----
    bool LoadDraft(std::string& message)
    {
        ParticleEffectLoader::Document document;
        if (!ParticleEffectLoader::LoadDocument(document, message)) return false;

        s_Draft = std::move(document);
        s_EmitterErrors.clear();
        s_IsLoaded = true;
        s_IsModified = false;
        if (!s_Draft.Effects.contains(s_EffectName))
        {
            s_EffectName.clear();
        }
        return true;
    }

    // 変えた発射元の設定を確認し、通れば同じ定義で作った世界の発射元（試し再生も含む）へすぐ反映する。
    void ApplyEmitterSettings(const ParticleEmitterData& emitter)
    {
        s_IsModified = true;
        std::string error;
        if (!ParticleEffectLoader::CheckEmitterData(emitter, error) ||
            !ParticleManager::GetInstance()->ReloadEmitterDefinitions({{emitter.Name, emitter}}, false, error))
        {
            s_EmitterErrors[emitter.Name] = error;
            return;
        }
        s_EmitterErrors.erase(emitter.Name);
    }

    // ----- 入力部品 -----
    bool Tooltip(bool isChanged, const char* description)
    {
        ImGui_Tooltip::Show(description);
        return isChanged;
    }

    bool OpenSection(const char* label, const char* description, ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_None)
    {
        const bool isOpen = ImGui::TreeNodeEx(label, flags);
        ImGui_Tooltip::Show(description);
        return isOpen;
    }

    // 最小値と最大値を同じ行に表示する。
    template <typename T>
    bool DrawRange(const char* label, T& minValue, T& maxValue, float speed, T lower, T upper,
        ImGuiDataType type, const char* minFormat, const char* maxFormat, const char* description)
    {
        const float gap = ImGui::GetStyle().ItemInnerSpacing.x;
        const float width = (ImGui::CalcItemWidth() - gap) * 0.5f;
        T minimum = minValue;
        T maximum = maxValue;
        ImGui::PushID(label);
        ImGui::SetNextItemWidth(width);
        bool isChanged = Tooltip(ImGui::DragScalar("##Min", type, &minimum, speed, &lower, &upper, minFormat, ImGuiSliderFlags_AlwaysClamp), description);
        ImGui::SameLine(0.0f, gap);
        ImGui::SetNextItemWidth(width);
        isChanged |= Tooltip(ImGui::DragScalar("##Max", type, &maximum, speed, &lower, &upper, maxFormat, ImGuiSliderFlags_AlwaysClamp), description);
        ImGui::SameLine(0.0f, gap);
        ImGui::TextUnformatted(label);
        ImGui_Tooltip::Show(description);
        ImGui::PopID();
        if (isChanged)
        {
            minValue = minimum;
            maxValue = std::max(minimum, maximum);
        }
        return isChanged;
    }

    bool FloatRange(const char* label, float& minValue, float& maxValue, float speed, float lower, float upper, const char* description)
    {
        return DrawRange(label, minValue, maxValue, speed, lower, upper, ImGuiDataType_Float, "Min %.3f", "Max %.3f", description);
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
        ImGui_Tooltip::Show(tooltip);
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
        ImGui_Tooltip::Show(tooltip);
        return isCommitted;
    }

    // ----- 試し再生（頁の上部） -----
    void Play(SceneEditor& editor, const PlayableCharacterBase& player)
    {
        ParticleEffectData data;
        std::string error;
        std::unique_ptr<ParticleEffect> effect = std::make_unique<ParticleEffect>();
        if (!ParticleEffectLoader::BuildEffect(s_Draft, s_EffectName, data, error) || !effect->Initialize(data, error))
        {
            editor.SetMessage(error);
            return;
        }
        // 主役の Effect イベントと同じく、向きは主役の向き、位置は主役のローカル座標。
        const Transform& transform = player.GetWorldTransform();
        const Vector3& angles = transform.GetRotation();
        effect->SetRotation(Quaternion::CreateFromYawPitchRoll(angles.y, angles.x, angles.z));
        effect->Play(Vector3::Transform(s_PreviewOffset, transform.GetMatrix()));
        s_PreviewEffect = std::move(effect);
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
        ImGui_Tooltip::Show("編集・試し再生するエフェクトを選びます。下に、そのエフェクトを構成する発射元が並びます。");
        // オフセットは試し再生にだけ使う。
        ImGui::DragFloat3("Preview offset", &s_PreviewOffset.x, 0.05f, -10.0f, 10.0f, "%.2f");
        ImGui_Tooltip::Show("試し再生の位置を Lucian を基準に指定します。前が -Z、上が +Y です。",
            "実際の発生位置は呼び出し元が決めます。たとえば無人機の発射光は砲口から出ます。");
        ImGui::BeginDisabled(!player || s_EffectName.empty());
        if (ImGui::Button("Play on player") && player)
        {
            Play(editor, *player);
        }
        ImGui_Tooltip::Show("編集中の値で、選んだエフェクトを Lucian の位置で試し再生します。保存前でも確認できます。");
        ImGui::EndDisabled();
        if (s_PreviewEffect && s_PreviewEffect->IsEmissionEnabled())
        {
            ImGui::SameLine();
            if (ImGui::Button("Stop"))
            {
                ImGui_ParticleEffects::StopPreview();
            }
            ImGui_Tooltip::Show("試し再生で粒子を追加するのを止めます。すでに出た粒子は寿命まで残ります。");
        }
        if (editor.IsEnabled() && !editor.IsSimulationEnabled())
        {
            ImGui::TextWrapped("Paused in Edit mode. Press F5 to preview.");
        }
    }

    // ----- 発射元の各項目（DrawEmitterSettings の順） -----
    bool DrawEmission(ParticleEmitterData& emitter, const std::string& repeatingEffects)
    {
        if (!OpenSection("Emission & lifetime", "粒子を出す個数、発生する位置、表示される時間を調整します。", ImGuiTreeNodeFlags_DefaultOpen))
        {
            return false;
        }

        ParticleEmitterSettings& s = emitter.Settings;
        bool isChanged = false;
        ImGui::SeparatorText("On trigger");
        int burstCount = static_cast<int>(emitter.BurstCount);
        if (Tooltip(ImGui::DragInt("Particles per trigger", &burstCount, 0.2f, 0, 10000, "%d", ImGuiSliderFlags_AlwaysClamp),
            "呼び出しを受けたときや、試し再生を始めたときに一度に出す粒子の数です。繰り返す効果でも最初にこの個数を使います。"))
        {
            emitter.BurstCount = static_cast<std::size_t>(burstCount);
            isChanged = true;
        }
        ImGui::SeparatorText("While running");
        const bool hasRepeatingEffect = !repeatingEffects.empty();
        if (hasRepeatingEffect)
        {
            ImGui::TextWrapped("Used by: %s", repeatingEffects.c_str());
        }
        else
        {
            ImGui::TextDisabled("No effect using this emitter repeats.");
        }
        ImGui::BeginDisabled(!hasRepeatingEffect);
        isChanged |= Tooltip(ImGui::DragFloat("Repeat every (s)", &s.SpawnInterval, 0.005f, 0.0f, 10.0f, "%.3f", ImGuiSliderFlags_AlwaysClamp),
            "繰り返し再生中に粒子を追加する間隔です。この発射元を使う効果で Repeat emission が有効なときに使います。0 なら追加しません。");
        isChanged |= DrawRange("Particles per repeat", s.SpawnCountMin, s.SpawnCountMax, 0.2f, 0, 10000,
            ImGuiDataType_S32, "Min %d", "Max %d", "繰り返し再生中は、追加の発生ごとにこの範囲から粒子の数を選びます。");
        ImGui::EndDisabled();

        ImGui::SeparatorText("Lifetime, spawn position & limit");
        isChanged |= FloatRange("Lifetime (s)", s.LifeTimeMin, s.LifeTimeMax, 0.005f, 0.001f, 60.0f,
            "粒子が現れてから消えるまでの秒数です。この間に色や大きさが変化します。");
        isChanged |= FloatRange("Start delay (s)", s.SpawnDelayMin, s.SpawnDelayMax, 0.005f, 0.0f, 10.0f,
            "発生の指示を受けてから粒子が現れるまでの待ち時間です。寿命には含みません。");
        isChanged |= FloatRange("Spawn radius", s.SpawnRadiusMin, s.SpawnRadiusMax, 0.01f, 0.0f, 100.0f,
            "発生元を中心に、ローカル XZ 平面で粒子を散らす半径です。");
        isChanged |= FloatRange("Spawn height", s.SpawnHeightMin, s.SpawnHeightMax, 0.01f, -100.0f, 100.0f,
            "発生元のローカル Y 方向にずらす距離です。");
        int maxParticles = static_cast<int>(s.MaxParticles);
        if (Tooltip(ImGui::DragInt("Particle limit", &maxParticles, 0.5f, 1, 100000, "%d", ImGuiSliderFlags_AlwaysClamp),
            "同じ発生元から同時に出せる粒子の上限です。表示を待っている粒子も含みます。空きがなければ新しい粒子は出ません。"))
        {
            s.MaxParticles = static_cast<std::size_t>(maxParticles);
            isChanged = true;
        }
        if (emitter.BurstCount > s.MaxParticles ||
            (hasRepeatingEffect && s.SpawnInterval > 0.0f && s.SpawnCountMax > maxParticles))
        {
            ImGui::TextWrapped("One emission can exceed the particle limit.");
            ImGui_Tooltip::Show("一度に出す数が上限を超える設定です。実際の発生数は、上限までの空きに収まる数になります。");
        }
        ImGui::TreePop();
        return isChanged;
    }

    bool DrawColorAndFade(ParticleEmitterSettings& s)
    {
        if (!OpenSection("Color & fading", "色の変化と、透明度が変わるタイミングを調整します。"))
        {
            return false;
        }

        ImGui::SeparatorText("Color (RGB)");
        ImGui_Tooltip::Show("色は粒子の寿命全体で変わります。色と透明度の開始値・終了値は、次に出る粒子から反映されます。試すときは再生し直します。");
        constexpr ImGuiColorEditFlags kColorFlags = ImGuiColorEditFlags_Float | ImGuiColorEditFlags_NoTooltip | ImGuiColorEditFlags_HDR;
        bool isChanged = Tooltip(ImGui::ColorEdit3("Start color", &s.StartColor.x, kColorFlags),
            "現れたときの色です。RGB は 1 を超える値も入力できます。");
        isChanged |= Tooltip(ImGui::ColorEdit3("End color", &s.EndColor.x, kColorFlags),
            "寿命の終わりの色です。開始時の色から寿命全体を通して変わります。");

        ImGui::SeparatorText("Opacity (Alpha)");
        ImGui_Tooltip::Show("0 は透明、1 は不透明です。開始値と終了値は次に出る粒子から反映されます。");
        isChanged |= Tooltip(ImGui::SliderFloat("Start alpha", &s.StartColor.w, 0.0f, 1.0f, "%.3f", ImGuiSliderFlags_AlwaysClamp),
            "フェードインが終わったときの不透明度です。Fade-in end が 0% なら、現れたときからこの値になります。");
        isChanged |= Tooltip(ImGui::SliderFloat("End alpha", &s.EndColor.w, 0.0f, 1.0f, "%.3f", ImGuiSliderFlags_AlwaysClamp),
            "フェードアウトで向かう不透明度です。Fade-out start が 100% のときは、この値へは変化しません。");

        float fadeInPercent = s.FadeInEnd * 100.0f;
        float fadeOutPercent = s.FadeOutStart * 100.0f;
        if (Tooltip(ImGui::SliderFloat("Fade-in end", &fadeInPercent, 0.0f, fadeOutPercent, "%.1f%%", ImGuiSliderFlags_AlwaysClamp),
            "寿命の何パーセントで開始時の不透明度に達するかを指定します。調整できる上限は Fade-out start です。"))
        {
            s.FadeInEnd = std::min(fadeInPercent / 100.0f, s.FadeOutStart);
            isChanged = true;
        }
        if (Tooltip(ImGui::SliderFloat("Fade-out start", &fadeOutPercent, fadeInPercent, 100.0f, "%.1f%%", ImGuiSliderFlags_AlwaysClamp),
            "寿命の何パーセントから終了時の不透明度へ変わり始めるかを指定します。調整できる下限は Fade-in end です。"))
        {
            s.FadeOutStart = std::max(fadeOutPercent / 100.0f, s.FadeInEnd);
            isChanged = true;
        }

        const bool canFadeOut = s.FadeOutStart < 1.0f && s.StartColor.w != s.EndColor.w;
        ImGui::BeginDisabled(!canFadeOut);
        isChanged |= EnumCombo("Fade-out curve", s.AlphaCurve, kCurves,
            "フェードアウトの進み方です。開始と終了の Alpha が同じ場合や、Fade-out start が 100% の場合は効果がありません。\n"
            "linear：一定の速さ\neaseIn：変化がゆっくり始まる\neaseOut：初めに大きく変わる\n"
            "smoothStep：始めと終わりがゆるやか");
        ImGui::EndDisabled();
        ImGui::TreePop();
        return isChanged;
    }

    bool DrawSizeEndpoint(const char* title, Vector3& baseScale, float& minScale, float& maxScale, ParticleFacing facing)
    {
        ImGui::PushID(title);
        ImGui::SeparatorText(title);
        const float rowWidth = ImGui::CalcItemWidth();
        const float gap = ImGui::GetStyle().ItemInnerSpacing.x;
        const bool hasThreeAxes = facing == ParticleFacing::Mesh || facing == ParticleFacing::TriPlane;
        const int axisCount = hasThreeAxes ? 3 : 2;
        const float axisWidth = (rowWidth - gap * (axisCount - 1)) / axisCount;
        const std::array<const char*, 3> labels = {"##X", "##Y", "##Z"};
        const std::array<const char*, 3> formats = hasThreeAxes
            ? std::array<const char*, 3>{"X %.2f", "Y %.2f", "Z %.2f"}
            : std::array<const char*, 3>{"Width %.2f", "Height %.2f", ""};
        const std::array<float*, 3> axes = {&baseScale.x, &baseScale.y, &baseScale.z};
        const char* baseHelp = "板ポリゴンの基準の幅と高さです。抽選した倍率を、幅と高さの両方に掛けます。";
        if (facing == ParticleFacing::Mesh)
        {
            baseHelp = "モデルのローカル X・Y・Z ごとの基準倍率です。抽選した倍率を、すべての軸に同じように掛けます。";
        }
        else if (facing == ParticleFacing::TriPlane)
        {
            baseHelp = "3 枚の板に共通するローカル X・Y・Z ごとの基準の長さです。抽選した倍率を、すべての軸に掛けます。";
        }
        bool isChanged = false;
        for (int axis = 0; axis < axisCount; ++axis)
        {
            ImGui::SetNextItemWidth(axisWidth);
            isChanged |= Tooltip(ImGui::DragFloat(labels[axis], axes[axis], 0.01f, 0.0f, 100.0f, formats[axis], ImGuiSliderFlags_AlwaysClamp), baseHelp);
            ImGui::SameLine(0.0f, gap);
        }
        ImGui::TextUnformatted("Base scale");
        ImGui_Tooltip::Show(baseHelp);

        isChanged |= FloatRange("Random multiplier", minScale, maxScale, 0.01f, 0.0f, 100.0f,
            "最小値と最大値の間から、粒子ごとに倍率を 1 つ選び、基準の大きさに掛けます。"
            "両方を 1.0 にすると、基準の大きさをそのまま使います。");
        ImGui::PopID();
        return isChanged;
    }

    bool DrawSize(ParticleEmitterSettings& s)
    {
        if (!OpenSection("Size", "粒子が現れたときと消えるときの大きさを調整します。各時点の大きさは、基準の大きさに抽選した倍率を掛けて決まります。"))
        {
            return false;
        }

        const bool isMesh = s.Facing == ParticleFacing::Mesh;
        bool isChanged = DrawSizeEndpoint("At spawn", s.StartScaleAxes, s.StartScaleMin, s.StartScaleMax, s.Facing);
        isChanged |= DrawSizeEndpoint("At end of life", s.EndScaleAxes, s.EndScaleMin, s.EndScaleMax, s.Facing);
        ImGui::Spacing();
        isChanged |= EnumCombo("Size change curve", s.ScaleCurve, kCurves,
            "発生してから消えるまで、大きさが変化する速さを調整します。\nlinear：一定の速さ\n"
            "easeIn：変化がゆっくり始まる\neaseOut：初めに大きく変わる\nsmoothStep：始めと終わりがゆるやか");
        if (!isMesh)
        {
            ImGui::SeparatorText("Size modifiers");
            isChanged |= Tooltip(ImGui::Checkbox("Height x image ratio", &s.IsFrameAspectRatioUsed),
                "各板の画像の縦方向に、表示中のコマの高さ ÷ 幅を掛けます。横方向の長さはそのままです。");
            if (s.Facing == ParticleFacing::Velocity || s.Facing == ParticleFacing::Ground)
            {
                isChanged |= Tooltip(ImGui::DragFloat("Extra length from speed", &s.VelocityStretch, 0.001f, 0.0f, 10.0f, "%.3f", ImGuiSliderFlags_AlwaysClamp),
                    "速さ 1 ワールド単位／秒あたり、板の長さに加える量です。ground では水平の速さを使います。");
            }
        }
        ImGui::TreePop();
        return isChanged;
    }

    bool DrawMotion(ParticleEmitterSettings& s)
    {
        if (!OpenSection("Movement & rotation", "飛ぶ方向や速度、重力、発生元への追従、回転を調整します。"))
        {
            return false;
        }

        bool isChanged = false;
        isChanged |= EnumCombo("Velocity mode", s.VelocityDistribution, kVelocityModes,
            "初速の決め方です。\nAxisRange：X・Y・Z ごとに範囲から選ぶ\n"
            "Sphere：全方向から選ぶ\nHemisphere：ローカル +Y 側の半球から選ぶ");
        if (s.VelocityDistribution == ParticleVelocityMode::AxisRange)
        {
            ImGui::SeparatorText("Initial velocity (units/s)");
            ImGui_Tooltip::Show("発生元のローカル X・Y・Z について、それぞれの範囲から独立して初速を選びます。");
            isChanged |= FloatRange("Local X", s.VelocityMin.x, s.VelocityMax.x, 0.05f, -1000.0f, 1000.0f,
                "発生元のローカル X 方向の初速の範囲です。");
            isChanged |= FloatRange("Local Y", s.VelocityMin.y, s.VelocityMax.y, 0.05f, -1000.0f, 1000.0f,
                "発生元のローカル Y 方向の初速の範囲です。");
            isChanged |= FloatRange("Local Z", s.VelocityMin.z, s.VelocityMax.z, 0.05f, -1000.0f, 1000.0f,
                "発生元のローカル Z 方向の初速の範囲です。");
        }
        else
        {
            isChanged |= FloatRange("Initial speed", s.SpeedMin, s.SpeedMax, 0.05f, 0.0f, 1000.0f,
                "選ばれた方向に飛ぶときの初速です。単位はワールド単位／秒です。");
        }
        isChanged |= Tooltip(ImGui::DragFloat("Gravity", &s.Gravity, 0.05f, -100.0f, 100.0f, "%.2f"),
            "下向きの加速度です。負の値にすると上向きに加速します。単位はワールド単位／秒²です。");
        isChanged |= Tooltip(ImGui::DragFloat("Drag", &s.Drag, 0.05f, 0.0f, 100.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp),
            "速度の減り方です。0 ならこの設定による減速がなく、値が大きいほど早く減速します。");
        isChanged |= Tooltip(ImGui::DragFloat("Follow source (s)", &s.FollowSeconds, 0.005f, 0.0f, 10.0f, "%.3f", ImGuiSliderFlags_AlwaysClamp),
            "粒子が発生元の位置の変化についていく秒数です。0 なら発生元が移動しても、出た粒子にはその移動を足しません。");
        isChanged |= FloatRange("Start angle (rad)", s.RotationMin, s.RotationMax, 0.01f, -6.3f, 6.3f,
            "現れたときの角度です。板ポリゴンは面の中で、モデルは Y 軸回りに回転します。");
        isChanged |= FloatRange("Spin rate (rad/s)", s.RotationSpeedMin, s.RotationSpeedMax, 0.05f, -100.0f, 100.0f,
            "1 秒あたりに回転する角度です。負の値にすると逆向きに回転します。");
        ImGui::TreePop();
        return isChanged;
    }

    bool DrawShapeAndTexture(ParticleEmitterData& emitter)
    {
        if (!OpenSection("Shape & textures", "板ポリゴンやモデルの向きと、使う画像を選びます。"))
        {
            return false;
        }

        ParticleEmitterSettings& s = emitter.Settings;
        bool isChanged = false;
        if (EnumCombo("Particle shape", s.Facing, kFacings,
            "cameraPlane：カメラの平面と平行な板\ncross：直角に交差する 2 枚の板\nvelocity：移動方向に長い、カメラを向く板\n"
            "mesh：指定した 3D モデル\naxis／axisY：発生時のローカル +X／+Y に長さをそろえた板\n"
            "ground：水平に寝かせ、移動方向に長さをそろえた板\ntriPlane：XY・XZ・YZ 平面に置いた、直角に交差する 3 枚の板"))
        {
            if (s.Facing != ParticleFacing::Mesh)
            {
                emitter.MeshPath.clear();
            }
            isChanged = true;
        }
        if (s.Facing == ParticleFacing::Mesh)
        {
            isChanged |= EditPath("Model file", emitter.MeshPath,
                "使う 3D モデルのパスです。モデルの UV を使うため、アトラスは 1×1、余白は 0 にします。");
        }
        if (s.Facing == ParticleFacing::Cross)
        {
            isChanged |= Tooltip(ImGui::DragFloat("Cross roll (deg)", &s.CrossRollDegrees, 0.5f, -180.0f, 180.0f, "%.1f", ImGuiSliderFlags_AlwaysClamp),
                "2 枚の板が交わる線を軸に、板をまとめて回します。板は互いに直角のままです。");
        }
        else if (s.Facing == ParticleFacing::TriPlane)
        {
            isChanged |= Tooltip(ImGui::DragFloat3("XYZ rotation (deg)", &s.TriPlaneRotationDegrees.x, 0.5f, -180.0f, 180.0f, "%.1f", ImGuiSliderFlags_AlwaysClamp),
                "発生時の向きを基準に、ローカル X・Y・Z 軸まわりの角度を左から指定します。3 枚の板は直角のまま一緒に回ります。");
        }
        ImGui::SeparatorText("Image list");
        ImGui_Tooltip::Show("粒子に使う画像を並べます。Sequential playback を有効にすると、寿命に合わせて順番に切り替わります。");
        for (std::size_t index = 0; index < emitter.TexturePaths.size(); ++index)
        {
            ImGui::PushID(static_cast<int>(index));
            isChanged |= EditPath("Image file", emitter.TexturePaths[index],
                "使う画像のパスです。複数ある場合、通常は粒子ごとに 1 枚を選びます。Sequential playback を有効にすると順番に切り替わります。");
            ImGui::PopID();
        }
        if (ImGui::Button("Add image"))
        {
            emitter.TexturePaths.push_back(emitter.TexturePaths.empty() ? std::string() : emitter.TexturePaths.back());
            isChanged = true;
        }
        ImGui_Tooltip::Show("画像欄を 1 行増やします。追加した行は最後の画像と同じパスから編集できます。");
        ImGui::SameLine();
        ImGui::BeginDisabled(emitter.TexturePaths.size() <= 1);
        if (ImGui::Button("Remove last image"))
        {
            emitter.TexturePaths.pop_back();
            isChanged = true;
        }
        ImGui_Tooltip::Show("最後の画像をリストから外します。画像は最低 1 枚必要です。");
        ImGui::EndDisabled();
        const bool canSwitchImages = emitter.TexturePaths.size() > 1;
        const bool canSequenceCells = s.Facing != ParticleFacing::Mesh && s.FrameCount > 1 && !s.IsAtlasFrameRandom;
        ImGui::BeginDisabled(!canSwitchImages && !canSequenceCells);
        isChanged |= Tooltip(ImGui::Checkbox("Sequential playback", &s.IsTextureSequenceEnabled),
            "複数の画像を粒子の寿命に合わせて順番に切り替えます。複数のコマを再生する場合は、各コマの表示時間も均等にします。"
            "設定できるのは、複数の画像を使うか、アトラスのコマを再生するときです。");
        ImGui::EndDisabled();
        ImGui::TreePop();
        return isChanged;
    }

    bool DrawTextureAnimation(ParticleEmitterSettings& s)
    {
        if (!OpenSection("Texture animation", "画像を分けたコマの再生と、画像のスクロールを調整します。"))
        {
            return false;
        }

        bool isChanged = false;
        const bool isMesh = s.Facing == ParticleFacing::Mesh;
        const bool hasAtlasGrid = s.AtlasColumns != 1 || s.AtlasRows != 1 || s.AtlasPaddingPixels != 0;
        ImGui::SeparatorText("Atlas cells");
        ImGui_Tooltip::Show("1 枚の画像を格子状に分けて使います。画像リストの切り替えとは別に、各画像の中でコマが変わります。");
        if (isMesh)
        {
            ImGui::TextWrapped("Mesh uses its own UV. Atlas requires 1 x 1 with no inset.");
            ImGui_Tooltip::Show("モデルは自身の UV を使います。アトラスを使っていた発射元は 1×1、余白なしに戻してください。");
        }
        // モデルに切り替えた直後も、残ったアトラスの値を画面で直せるようにする。
        if (!isMesh || hasAtlasGrid || s.AtlasFrameStart != 0 || s.FrameCount != 1)
        {
            isChanged |= Tooltip(ImGui::DragInt("Atlas columns", &s.AtlasColumns, 0.1f, 1, 64, "%d", ImGuiSliderFlags_AlwaysClamp),
                "画像をコマに分けるとき、横に並んでいるコマの数です。");
            isChanged |= Tooltip(ImGui::DragInt("Atlas rows", &s.AtlasRows, 0.1f, 1, 64, "%d", ImGuiSliderFlags_AlwaysClamp),
                "画像をコマに分けるとき、縦に並んでいるコマの数です。");
            isChanged |= Tooltip(ImGui::DragInt("First frame", &s.AtlasFrameStart, 0.1f, 0, 4095, "%d", ImGuiSliderFlags_AlwaysClamp),
                "使い始めるコマの番号です。左上を 0 とし、左から右、上の行から下の行へ数えます。");
            isChanged |= Tooltip(ImGui::DragInt("Frames to use", &s.FrameCount, 0.1f, 1, 4096, "%d", ImGuiSliderFlags_AlwaysClamp),
                "最初のコマから連続して使うコマ数です。");
            isChanged |= Tooltip(ImGui::DragInt("Frame inset (px)", &s.AtlasPaddingPixels, 0.1f, 0, 256, "%d", ImGuiSliderFlags_AlwaysClamp),
                "隣のコマの色がにじまないように、各コマの端から内側へ避けるピクセル数です。");
        }
        if (!isMesh)
        {
            ImGui::BeginDisabled(s.FrameCount <= 1);
            isChanged |= Tooltip(ImGui::Checkbox("Pick one random frame", &s.IsAtlasFrameRandom),
                "使うコマが複数あるとき、各粒子が 1 コマを選びます。選んだコマは寿命の間は変わりません。");
            ImGui::BeginDisabled(s.IsAtlasFrameRandom);
            isChanged |= FloatRange("Frame offset", s.FrameOffsetMin, s.FrameOffsetMax, 0.05f, 0.0f, 4096.0f,
                "再生を何コマ先から始めるかを指定します。コマが 1 枚だけの場合や、ランダムに選んだ 1 枚を表示する場合は使いません。");
            isChanged |= Tooltip(ImGui::DragFloat("Atlas loop (s)", &s.AnimationLoopSeconds, 0.005f, 0.0f, 60.0f, "%.3f", ImGuiSliderFlags_AlwaysClamp),
                "格子のコマが一周する秒数です。0 なら寿命全体で一度再生します。画像リストの切り替え間隔には影響しません。");
            ImGui::EndDisabled();
            ImGui::EndDisabled();
        }

        ImGui::SeparatorText("UV scroll");
        const bool canScroll = s.AtlasColumns == 1 && s.AtlasRows == 1 && s.AtlasPaddingPixels == 0;
        const bool hasScroll = s.UvScroll != Vector2::Zero;
        if (!canScroll)
        {
            ImGui::TextWrapped("UV scroll requires a 1 x 1 atlas with no inset.");
        }
        // アトラスの設定を変えたときも、残っているスクロール値は 0 に戻せるようにする。
        ImGui::BeginDisabled(!canScroll && !hasScroll);
        isChanged |= Tooltip(ImGui::DragFloat2("UV per second", &s.UvScroll.x, 0.01f, -100.0f, 100.0f, "%.3f"),
            "1 秒あたりに画像をずらす UV の量です。端まで進むと画像は繰り返します。"
            "アトラスを分割する場合は、U と V の両方を 0 にしてください。");
        ImGui::EndDisabled();
        ImGui::TreePop();
        return isChanged;
    }

    bool DrawRendering(ParticleEmitterSettings& s)
    {
        if (!OpenSection("Blending & edges", "背景との重ね方や、壁や床と重なる部分、粒子が消えるときの輪郭を調整します。"))
        {
            return false;
        }

        bool isChanged = false;
        isChanged |= Tooltip(ImGui::Checkbox("Additive blend", &s.IsAdditive),
            "背景に明るさを足します。炎や火花などの発光に向いています。オフにすると通常の半透明合成になります。");
        isChanged |= Tooltip(ImGui::DragFloat("Soft edge distance", &s.SoftDistance, 0.01f, 0.0f, 10.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp),
            "壁や床との距離がこの値より近い部分を薄くして、交差線を目立ちにくくします。ワールド単位で、0 で無効です。");
        // モデルの発射元では輪郭の切り抜きを使えない。
        if (s.Facing != ParticleFacing::Mesh)
        {
            isChanged |= Tooltip(ImGui::Checkbox("Cut away texture", &s.IsErosionEnabled),
                "画像の透明度を基準に、薄い部分から切り抜きます。消えるときに輪郭をはっきり残したい場合に使います。");
            if (s.IsErosionEnabled)
            {
                isChanged |= Tooltip(ImGui::SliderFloat("Start cutoff", &s.ErosionStart, 0.0f, 1.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp),
                    "現れたときの切り抜きのしきい値です。0 なら元の輪郭を使います。");
                isChanged |= Tooltip(ImGui::SliderFloat("End cutoff", &s.ErosionEnd, 0.0f, 1.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp),
                    "寿命の終わりの切り抜きのしきい値です。1 に近づくほど残る部分が減ります。");
            }
        }
        ImGui::TreePop();
        return isChanged;
    }

    bool DrawEmitterSettings(ParticleEmitterData& emitter, const std::string& repeatingEffects)
    {
        ImGui::Indent();
        ImGui::PushItemWidth(ImGui::GetContentRegionAvail().x * 0.55f);
        bool isChanged = DrawEmission(emitter, repeatingEffects);
        isChanged |= DrawColorAndFade(emitter.Settings);
        isChanged |= DrawSize(emitter.Settings);
        isChanged |= DrawMotion(emitter.Settings);
        isChanged |= DrawShapeAndTexture(emitter);
        isChanged |= DrawTextureAnimation(emitter.Settings);
        isChanged |= DrawRendering(emitter.Settings);
        ImGui::PopItemWidth();
        ImGui::Unindent();
        return isChanged;
    }
}

void ImGui_ParticleEffects::Draw(SceneEditor& editor, const PlayableCharacterBase* player)
{
    std::string message;
    const ImGui_SettingsBar::Action action = ImGui_SettingsBar::Draw("Particles", "all effects", ParticleEffectLoader::kPath, s_IsModified);
    if (action == ImGui_SettingsBar::Action::Save && ParticleEffectLoader::SaveDocument(s_Draft, message))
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
            ParticleManager::GetInstance()->ReloadEmitterDefinitions(s_Draft.Emitters, true, message);
        }
    }
    if (!message.empty())
    {
        editor.SetMessage(message);
    }
    ImGui::TextDisabled("Emitter edits apply immediately.");
    ImGui_Tooltip::Show("変更は同じ設定で作った世界の発射元にすぐ反映されます。Save でファイルに保存し、Reload で保存済みの値に戻します。",
        "発射元の追加やエフェクトに含める発射元の変更は、particles.json を編集します。");
    if (!s_IsLoaded)
    {
        ImGui::TextDisabled("The file could not be read. Fix it and press Reload.");
        return;
    }

    ImGui::SeparatorText("Effect and preview");
    DrawPreview(editor, player);
    const auto effect = s_Draft.Effects.find(s_EffectName);
    if (effect == s_Draft.Effects.end()) return;

    const std::shared_ptr<ParticleManager> particles = ParticleManager::GetInstance();
    bool isDebugGreen = particles->IsEffectDebugGreen(s_EffectName);
    if (Tooltip(ImGui::Checkbox("Fluorescent green (debug)", &isDebugGreen),
        "選んだエフェクトを蛍光緑で描きます。プレビューとゲーム中の粒子に反映され、設定ファイルには保存されません。"))
    {
        particles->SetEffectDebugGreen(s_EffectName, isDebugGreen);
    }
    if (Tooltip(ImGui::Checkbox("Repeat emission", &effect->second.IsLooping),
        "停止するまで粒子の発生を繰り返します。発射元に繰り返し間隔と個数の設定が必要です。\n"
        "試し再生にはすぐ反映され、ステージ内ですでに動いている発生元にはステージを入り直すと反映されます。"))
    {
        s_IsModified = true;
    }
    if (s_EffectName == "DroneMuzzle")
    {
        ImGui::TextDisabled("Weapon-triggered: count per shot");
        ImGui_Tooltip::Show("無人機が弾を発射するたびに呼び出す効果です。粒子数はこの画面で、射撃間隔は lucian.json の intervalSeconds で調整します。");
    }
    ImGui::SeparatorText("Emitters");
    for (const std::string& emitterName : effect->second.EmitterNames)
    {
        const auto emitter = s_Draft.Emitters.find(emitterName);
        if (emitter == s_Draft.Emitters.end())
        {
            ImGui::TextColored(kErrorColor, "Emitter \"%s\" is missing from the file.", emitterName.c_str());
            continue;
        }
        std::string sharedWith;
        std::string repeatingEffects;
        for (const auto& [ownerName, owner] : s_Draft.Effects)
        {
            if (std::find(owner.EmitterNames.begin(), owner.EmitterNames.end(), emitterName) == owner.EmitterNames.end())
            {
                continue;
            }
            if (ownerName != s_EffectName)
            {
                sharedWith += (sharedWith.empty() ? "" : ", ") + ownerName;
            }
            if (owner.IsLooping)
            {
                repeatingEffects += (repeatingEffects.empty() ? "" : ", ") + ownerName;
            }
        }
        const std::string header = emitterName + (sharedWith.empty() ? "" : "  [Shared]") + "###" + emitterName;
        const std::string emitterHelp = sharedWith.empty()
            ? "この発射元では、同じ画像と動きの設定を使う粒子をまとめて調整します。"
            : "この発射元の変更は次のエフェクトにも反映されます。\n" + sharedWith;
        ImGui::PushID(emitterName.c_str());
        const bool isEmitterOpen = ImGui::CollapsingHeader(header.c_str());
        ImGui_Tooltip::Show(emitterHelp.c_str());
        if (isEmitterOpen)
        {
            if (DrawEmitterSettings(emitter->second, repeatingEffects))
            {
                ApplyEmitterSettings(emitter->second);
            }
            if (const auto error = s_EmitterErrors.find(emitterName); error != s_EmitterErrors.end())
            {
                ImGui::TextColored(kErrorColor, "Not applied: %s", error->second.c_str());
            }
        }
        ImGui::PopID();
    }
}

void ImGui_ParticleEffects::StopPreview()
{
    s_PreviewEffect.reset();
}

bool ImGui_ParticleEffects::IsModified()
{
    return s_IsModified;
}

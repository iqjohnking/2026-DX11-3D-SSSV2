#include "Tools/Editor/Rendering/ImGui_ParticleEffects.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include <imgui.h>
#include <imgui_internal.h>

#include "Core/Game.h"
#include "Graphics/Particles/ParticleEffectLoader.h"
#include "Graphics/Particles/ParticleEffect.h"
#include "Graphics/Particles/ParticleManager.h"
#include "Object/Character/PlayableCharacterBase.h"
#include "Tools/Editor/Rendering/ParticleEffectReferences.h"
#include "Tools/Editor/Scene/SceneEditor.h"
#include "Tools/ImGui_ConfirmDialog.h"
#include "Tools/ImGui_SettingsBar.h"
#include "Tools/ImGui_ToolLayout.h"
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
    // 右下で数値を編集する発射元。選んだエフェクトに含まれるものだけ。
    std::string s_EmitterName;
    // 保存時に設定ファイルの参照へ当てる改名（ファイル上の名前 -> 今の名前）。
    std::map<std::string, std::string> s_PendingRenames;
    // 参照を書き換えたあとの注意。読み直すまで出し続ける。
    std::string s_RenameNotice;
    bool s_IsFocusRequested = false;
    ImGuiTextFilter s_Filter;
    bool s_HasMatch = true;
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
        s_PendingRenames.clear();
        s_RenameNotice.clear();
        if (!s_Draft.Effects.contains(s_EffectName))
        {
            s_EffectName.clear();
        }
        if (!s_Draft.Emitters.contains(s_EmitterName))
        {
            s_EmitterName.clear();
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
        // オフセットは試し再生にだけ使う。
        ImGui::DragFloat3("Preview offset", &s_PreviewOffset.x, 0.05f, -10.0f, 10.0f, "%.2f");
        ImGui_Tooltip::Show("試し再生の位置を Lucian を基準に指定します。前が -Z、上が +Y です。",
            "実際の発生位置は呼び出し元が決めます。たとえば無人機の発射光は砲口から出ます。");
        ImGui::BeginDisabled(!player);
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
        isChanged |= Tooltip(ImGui::Checkbox("Night sand tint", &s.IsSandTintEnabled),
            "日没に合わせて砂粒に夜の色を掛けます。色は Sunset で調整します。");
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

    // ----- 構成の編集（エフェクトと発射元の追加・削除・改名） -----
    // 名前を入力させる操作。確定するまで編集稿は変えない。
    enum class NameAction { NewEffect, RenameEffect, CopyEmitter, BlankEmitter };
    struct NameRequest
    {
        NameAction Action = NameAction::NewEffect;
        // RenameEffect では元のエフェクト名、CopyEmitter では複製元の発射元名。
        std::string Source;
        std::array<char, 64> Buffer{};
        std::string Error;
        bool IsOpenRequested = false;
    };
    NameRequest s_NameRequest;
    // 削除の確認。開いた時点の参照先を見せる。
    std::vector<std::string> s_DeleteReferences;
    bool s_IsDeleteRequested = false;

    // 名前はファイルの鍵とイベント文字列に使うので、英数字と _ に限る。
    bool IsValidName(const std::string& name)
    {
        return !name.empty() && std::all_of(name.begin(), name.end(),
            [](char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_'; });
    }

    template <typename Map>
    std::string UniqueName(const Map& names, const std::string& base)
    {
        if (!names.contains(base)) return base;
        for (int number = 2;; ++number)
        {
            const std::string candidate = base + std::to_string(number);
            if (!names.contains(candidate)) return candidate;
        }
    }

    void RequestName(NameAction action, const std::string& source, const std::string& initialName)
    {
        s_NameRequest = NameRequest{};
        s_NameRequest.Action = action;
        s_NameRequest.Source = source;
        std::snprintf(s_NameRequest.Buffer.data(), s_NameRequest.Buffer.size(), "%s", initialName.c_str());
        s_NameRequest.IsOpenRequested = true;
    }

    // 保存前に改名を重ねても、ファイル上の名前から最後の名前への 1 組にまとめる。
    void RecordRename(const std::string& from, const std::string& to)
    {
        const auto chained = std::find_if(s_PendingRenames.begin(), s_PendingRenames.end(),
            [&](const auto& rename) { return rename.second == from; });
        if (chained == s_PendingRenames.end())
        {
            s_PendingRenames[from] = to;
        }
        else if (chained->first == to)
        {
            s_PendingRenames.erase(chained);
        }
        else
        {
            chained->second = to;
        }
    }

    // 未保存の改名があれば、設定ファイルに書かれている方の名前を返す。
    std::string FileNameOf(const std::string& effectName)
    {
        for (const auto& [fileName, currentName] : s_PendingRenames)
        {
            if (currentName == effectName) return fileName;
        }
        return effectName;
    }

    bool ApplyNameRequest()
    {
        const std::string name = s_NameRequest.Buffer.data();
        const bool isEffect = s_NameRequest.Action == NameAction::NewEffect || s_NameRequest.Action == NameAction::RenameEffect;
        if (!IsValidName(name))
        {
            s_NameRequest.Error = "Use letters, digits and _ only.";
            return false;
        }
        if (isEffect ? s_Draft.Effects.contains(name) : s_Draft.Emitters.contains(name))
        {
            s_NameRequest.Error = "That name is already used.";
            return false;
        }
        switch (s_NameRequest.Action)
        {
        case NameAction::NewEffect:
            s_Draft.Effects.emplace(name, ParticleEffectLoader::EffectDefinition{});
            s_EffectName = name;
            s_EmitterName.clear();
            break;
        case NameAction::RenameEffect:
        {
            auto node = s_Draft.Effects.extract(s_NameRequest.Source);
            node.key() = name;
            s_Draft.Effects.insert(std::move(node));
            RecordRename(s_NameRequest.Source, name);
            s_EffectName = name;
            break;
        }
        case NameAction::CopyEmitter:
        case NameAction::BlankEmitter:
        {
            ParticleEmitterData emitter = s_Draft.EmitterDefaults;
            if (s_NameRequest.Action == NameAction::CopyEmitter)
            {
                emitter = s_Draft.Emitters.at(s_NameRequest.Source);
            }
            else
            {
                // 白紙でも、すぐ試し再生で見えるよう画像と個数だけ入れる。
                emitter.TexturePaths = {"assets/texture/particle/soft_glow.png"};
                emitter.BurstCount = 8;
            }
            emitter.Name = name;
            s_Draft.Emitters.emplace(name, std::move(emitter));
            s_Draft.Effects.at(s_EffectName).EmitterNames.push_back(name);
            s_EmitterName = name;
            break;
        }
        }
        s_IsModified = true;
        return true;
    }

    void DrawNamePopup()
    {
        constexpr std::array<const char*, 4> kTitles = {"New effect###ParticleName", "Rename effect###ParticleName",
            "Copy emitter###ParticleName", "New blank emitter###ParticleName"};
        constexpr std::array<const char*, 4> kConfirmLabels = {"Create", "Rename", "Copy", "Create"};
        const std::size_t actionIndex = static_cast<std::size_t>(s_NameRequest.Action);
        if (std::exchange(s_NameRequest.IsOpenRequested, false))
        {
            ImGui::OpenPopup(kTitles[actionIndex]);
        }
        if (!ImGui_ConfirmDialog::Begin(kTitles[actionIndex])) return;

        if (s_NameRequest.Action == NameAction::RenameEffect)
        {
            ImGui::TextDisabled("References in lucian.json and stage files are updated when you Save.");
        }
        if (ImGui::IsWindowAppearing())
        {
            ImGui::SetKeyboardFocusHere();
        }
        ImGui::InputText("Name", s_NameRequest.Buffer.data(), s_NameRequest.Buffer.size());
        if (!s_NameRequest.Error.empty())
        {
            ImGui::TextColored(kErrorColor, "%s", s_NameRequest.Error.c_str());
        }
        if (ImGui_ConfirmDialog::DrawButtons(kConfirmLabels[actionIndex]) == ImGui_ConfirmDialog::Result::Confirmed && ApplyNameRequest())
        {
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }

    void DrawDeletePopup()
    {
        constexpr const char* kPopup = "Delete effect?###ParticleDelete";
        if (std::exchange(s_IsDeleteRequested, false))
        {
            ImGui::OpenPopup(kPopup);
        }
        if (!ImGui_ConfirmDialog::Begin(kPopup)) return;

        ImGui::Text("Delete \"%s\"?", s_EffectName.c_str());
        if (s_DeleteReferences.empty())
        {
            ImGui::TextDisabled("No settings file uses this effect.");
        }
        else
        {
            ImGui::TextColored(kErrorColor, "These settings still use it and will fail to load until changed:");
            for (const std::string& reference : s_DeleteReferences)
            {
                ImGui::BulletText("%s", reference.c_str());
            }
        }
        ImGui::TextDisabled("Its emitters stay in the file and show under Unused emitters.");
        if (ImGui_ConfirmDialog::DrawButtons("Delete") == ImGui_ConfirmDialog::Result::Confirmed)
        {
            s_Draft.Effects.erase(s_EffectName);
            // 未保存の改名は取り消す。参照はファイル上の名前のまま残る。
            std::erase_if(s_PendingRenames, [](const auto& rename) { return rename.second == s_EffectName; });
            s_EffectName.clear();
            s_EmitterName.clear();
            s_IsModified = true;
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }

    // ----- 左：エフェクト一覧 -----
    void DrawEffectList()
    {
        if (ImGui::Button("+ New effect"))
        {
            RequestName(NameAction::NewEffect, "", UniqueName(s_Draft.Effects, "NewEffect"));
        }
        ImGui_Tooltip::Show("空のエフェクトを作ります。右の Add emitter で発射元を加えます。",
            "保存後は lucian.json の Effect:名前 や hitEffect などに名前を書けば使えます。");
        ImGui::Separator();
        for (const auto& [name, effect] : s_Draft.Effects)
        {
            (void)effect;
            if (!s_Filter.PassFilter(name.c_str())) continue;
            s_HasMatch = true;

            const char* codeUser = ParticleEffectReferences::FindCodeUser(name);
            const std::string label = name + (codeUser ? "  [code]" : "");
            if (ImGui::Selectable(label.c_str(), name == s_EffectName) && name != s_EffectName)
            {
                s_EffectName = name;
                s_EmitterName.clear();
            }
            if (codeUser)
            {
                ImGui::SetItemTooltip("Called by name from %s. It cannot be renamed or deleted.", codeUser);
            }
        }


        // どのエフェクトにも入っていない発射元。自動では消さない。
        std::vector<std::string> unused;
        for (const auto& [name, emitter] : s_Draft.Emitters)
        {
            (void)emitter;
            const bool isUsed = std::any_of(s_Draft.Effects.begin(), s_Draft.Effects.end(), [&](const auto& effect)
            {
                const std::vector<std::string>& names = effect.second.EmitterNames;
                return std::find(names.begin(), names.end(), name) != names.end();
            });
            if (!isUsed) unused.push_back(name);
        }
        if (unused.empty()) return;

        ImGui::SeparatorText("Unused emitters");
        ImGui_Tooltip::Show("どのエフェクトにも入っていない発射元です。Add emitter の Share existing で再び使えます。");
        for (const std::string& name : unused)
        {
            ImGui::PushID(name.c_str());
            if (ImGui::SmallButton("Delete"))
            {
                s_Draft.Emitters.erase(name);
                s_EmitterErrors.erase(name);
                s_IsModified = true;
            }
            ImGui::SameLine();
            ImGui::TextUnformatted(name.c_str());
            ImGui::PopID();
        }
    }

    // ----- 右：選んだエフェクトの構成 -----
    // emitterName を含む、選択中以外のエフェクト名。
    std::string OtherOwners(const std::string& emitterName)
    {
        std::string owners;
        for (const auto& [ownerName, owner] : s_Draft.Effects)
        {
            if (ownerName == s_EffectName) continue;
            if (std::find(owner.EmitterNames.begin(), owner.EmitterNames.end(), emitterName) == owner.EmitterNames.end()) continue;
            owners += (owners.empty() ? "" : ", ") + ownerName;
        }
        return owners;
    }

    void DrawAddEmitterMenu(ParticleEffectLoader::EffectDefinition& effect)
    {
        if (ImGui::Button("+ Add emitter"))
        {
            ImGui::OpenPopup("AddEmitter");
        }
        ImGui_Tooltip::Show("Copy：既存の発射元を複製して加えます。ほかのエフェクトには影響しません。\n"
            "Share existing：既存の発射元をそのまま加えます。数値を変えると、それを使う全エフェクトが変わります。\n"
            "Blank：初期値の発射元を作って加えます。");
        if (!ImGui::BeginPopup("AddEmitter")) return;

        if (ImGui::BeginMenu("Copy of"))
        {
            for (const auto& [name, emitter] : s_Draft.Emitters)
            {
                (void)emitter;
                if (ImGui::MenuItem(name.c_str()))
                {
                    RequestName(NameAction::CopyEmitter, name, UniqueName(s_Draft.Emitters, name + "Copy"));
                }
            }
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu("Share existing"))
        {
            for (const auto& [name, emitter] : s_Draft.Emitters)
            {
                (void)emitter;
                if (std::find(effect.EmitterNames.begin(), effect.EmitterNames.end(), name) != effect.EmitterNames.end()) continue;
                if (ImGui::MenuItem(name.c_str()))
                {
                    effect.EmitterNames.push_back(name);
                    s_EmitterName = name;
                    s_IsModified = true;
                }
                const std::string owners = OtherOwners(name);
                ImGui::SetItemTooltip("Used by: %s", owners.empty() ? "(none)" : owners.c_str());
            }
            ImGui::EndMenu();
        }
        if (ImGui::MenuItem("Blank"))
        {
            RequestName(NameAction::BlankEmitter, "", UniqueName(s_Draft.Emitters, s_EffectName + "Emitter"));
        }
        ImGui::EndPopup();
    }

    void DrawComposition(ParticleEffectLoader::EffectDefinition& effect)
    {
        ImGui::SeparatorText("Emitters");
        ImGui_Tooltip::Show("上から順に同じ位置で同時に出ます。時間差は各発射元の Start delay で付けます。");
        if (effect.EmitterNames.empty())
        {
            ImGui::TextColored(kErrorColor, "Add at least one emitter before saving.");
        }
        const float buttonsWidth = ImGui::GetFrameHeight() * 3.0f + ImGui::GetStyle().ItemSpacing.x * 3.0f;
        int moveFrom = -1;
        int moveTo = -1;
        int removeIndex = -1;
        const int count = static_cast<int>(effect.EmitterNames.size());
        for (int index = 0; index < count; ++index)
        {
            const std::string& name = effect.EmitterNames[index];
            ImGui::PushID(index);
            const std::string owners = OtherOwners(name);
            const bool isMissing = !s_Draft.Emitters.contains(name);
            if (isMissing) ImGui::PushStyleColor(ImGuiCol_Text, kErrorColor);
            const std::string label = name + (owners.empty() ? "" : "  [Shared]") + (s_EmitterErrors.contains(name) ? "  (error)" : "");
            if (ImGui::Selectable(label.c_str(), name == s_EmitterName, ImGuiSelectableFlags_None,
                ImVec2(std::max(1.0f, ImGui::GetContentRegionAvail().x - buttonsWidth), 0.0f)) && !isMissing)
            {
                s_EmitterName = name;
            }
            if (isMissing) ImGui::PopStyleColor();
            if (isMissing)
            {
                ImGui::SetItemTooltip("This emitter is missing from the file.");
            }
            else if (!owners.empty())
            {
                ImGui::SetItemTooltip("Shared: changing its values also changes %s.", owners.c_str());
            }
            ImGui::SameLine();
            ImGui::BeginDisabled(index == 0);
            if (ImGui::ArrowButton("Up", ImGuiDir_Up)) { moveFrom = index; moveTo = index - 1; }
            ImGui::EndDisabled();
            ImGui::SameLine();
            ImGui::BeginDisabled(index == count - 1);
            if (ImGui::ArrowButton("Down", ImGuiDir_Down)) { moveFrom = index; moveTo = index + 1; }
            ImGui::EndDisabled();
            ImGui::SameLine();
            if (ImGui::Button("X", ImVec2(ImGui::GetFrameHeight(), 0.0f))) removeIndex = index;
            ImGui::SetItemTooltip("Remove from this effect. The emitter itself stays in the file.");
            ImGui::PopID();
        }
        if (moveFrom >= 0)
        {
            std::swap(effect.EmitterNames[moveFrom], effect.EmitterNames[moveTo]);
            s_IsModified = true;
        }
        if (removeIndex >= 0)
        {
            effect.EmitterNames.erase(effect.EmitterNames.begin() + removeIndex);
            s_IsModified = true;
        }
        DrawAddEmitterMenu(effect);
    }

    void DrawEffect(SceneEditor& editor, const PlayableCharacterBase* player)
    {
        const auto effect = s_Draft.Effects.find(s_EffectName);
        if (effect == s_Draft.Effects.end())
        {
            ImGui::TextDisabled("Choose an effect on the left, or create one.");
            return;
        }

        ImGui::TextUnformatted(s_EffectName.c_str());
        const char* codeUser = ParticleEffectReferences::FindCodeUser(s_EffectName);
        ImGui::SameLine();
        ImGui::BeginDisabled(codeUser != nullptr);
        if (ImGui::SmallButton("Rename"))
        {
            RequestName(NameAction::RenameEffect, s_EffectName, s_EffectName);
        }
        ImGui::SameLine();
        if (ImGui::SmallButton("Delete"))
        {
            s_DeleteReferences = ParticleEffectReferences::FindFileReferences(FileNameOf(s_EffectName));
            s_IsDeleteRequested = true;
        }
        ImGui::EndDisabled();
        if (codeUser)
        {
            ImGui::SameLine();
            ImGui::TextDisabled("(called by %s)", codeUser);
        }

        ImGui::SeparatorText("Preview");
        DrawPreview(editor, player);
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

        DrawComposition(effect->second);

        const std::vector<std::string>& names = effect->second.EmitterNames;
        const auto emitter = s_Draft.Emitters.find(s_EmitterName);
        if (std::find(names.begin(), names.end(), s_EmitterName) == names.end() || emitter == s_Draft.Emitters.end())
        {
            ImGui::TextDisabled("Choose an emitter above to edit its values.");
            return;
        }
        ImGui::SeparatorText(("Emitter: " + s_EmitterName).c_str());
        if (const std::string owners = OtherOwners(s_EmitterName); !owners.empty())
        {
            ImGui::TextWrapped("Shared with: %s", owners.c_str());
        }
        std::string repeatingEffects;
        for (const auto& [ownerName, owner] : s_Draft.Effects)
        {
            if (owner.IsLooping && std::find(owner.EmitterNames.begin(), owner.EmitterNames.end(), s_EmitterName) != owner.EmitterNames.end())
            {
                repeatingEffects += (repeatingEffects.empty() ? "" : ", ") + ownerName;
            }
        }
        if (DrawEmitterSettings(emitter->second, repeatingEffects))
        {
            ApplyEmitterSettings(emitter->second);
        }
        if (const auto error = s_EmitterErrors.find(s_EmitterName); error != s_EmitterErrors.end())
        {
            ImGui::TextColored(kErrorColor, "Not applied: %s", error->second.c_str());
        }
    }

    // 保存と、保存後の参照の書き換え。
    // 保存できたら true。参照の書き換えの失敗は message に書くだけで、保存そのものは済んでいる。
    bool SaveDraft(std::string& message)
    {
        if (!ParticleEffectLoader::SaveDocument(s_Draft, message)) return false;

        s_IsModified = false;
        message = "Saved particle effects.";
        if (s_PendingRenames.empty()) return true;

        std::vector<std::string> changedFiles;
        std::string error;
        const bool isRenamed = ParticleEffectReferences::RenameInFiles(s_PendingRenames, changedFiles, error);
        s_PendingRenames.clear();
        if (!isRenamed)
        {
            message += " Updating references failed: " + error;
            return true;
        }
        if (changedFiles.empty()) return true;

        std::string files;
        for (const std::string& file : changedFiles)
        {
            files += (files.empty() ? "" : ", ") + file;
        }
        // 読み込み済みの Lucian・敵・ステージの値は旧名のまま。そこから保存すると旧名に戻る。
        s_RenameNotice = "Renamed references in " + files +
            ". Restart the game before saving Lucian, enemy or stage settings, or they will write the old name back.";
        return true;
    }
}

// ===== 外部からの要求 =====

void ImGui_ParticleEffects::Open()
{
    ImGui_ToolLayout::GetOpenState(ImGui_ToolLayout::Panel::ParticleEffects) = true;
    s_IsFocusRequested = true;
}

// ===== 毎フレーム =====

void ImGui_ParticleEffects::Draw(SceneEditor& editor, Game& game)
{
    bool& isOpen = ImGui_ToolLayout::GetOpenState(ImGui_ToolLayout::Panel::ParticleEffects);
    if (!isOpen) return;

    if (std::exchange(s_IsFocusRequested, false))
    {
        ImGui::SetNextWindowFocus();
    }
    // 保存済みの配置にこの窓がまだないときは、Game Settings と同じ場所の分頁にする。
    if (const ImGuiWindow* settings = ImGui::FindWindowByName(ImGui_ToolLayout::GetName(ImGui_ToolLayout::Panel::GameSettings));
        settings && settings->DockId != 0)
    {
        ImGui::SetNextWindowDockID(settings->DockId, ImGuiCond_FirstUseEver);
    }
    if (!ImGui::Begin(ImGui_ToolLayout::GetName(ImGui_ToolLayout::Panel::ParticleEffects), &isOpen, ImGuiWindowFlags_HorizontalScrollbar))
    {
        ImGui::End();
        return;
    }

    std::string message;
    const ImGui_SettingsBar::Action action = ImGui_SettingsBar::Draw("Particles", "All particle effects", ParticleEffectLoader::kPath, ImGui_SettingsBar::kLive, s_IsModified);
    if (action == ImGui_SettingsBar::Action::Save)
    {
        SaveDraft(message);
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
    ImGui::TextWrapped("Emitter values apply immediately. Effect changes apply after Save.");
    ImGui_Tooltip::Show("発射元の数値は、同じ発射元で作った世界の発射元にすぐ反映されます。",
        "エフェクトの追加・改名・削除と発射元の増減は、Save で particles.json に書いたあと、作り直した発生元から使われます。");
    if (!s_RenameNotice.empty())
    {
        ImGui::TextColored(kErrorColor, "%s", s_RenameNotice.c_str());
    }
    if (!editor.GetMessage().empty())
    {
        ImGui::TextWrapped("%s", editor.GetMessage().c_str());
    }
    if (!s_IsLoaded)
    {
        ImGui::TextDisabled("The file could not be read. Fix it and press Reload.");
        ImGui::End();
        return;
    }

    ImGui_SettingsBar::Search(s_Filter, "Search effects...", s_HasMatch, "No matching effects.");
    const bool isStacked = ImGui::GetContentRegionAvail().x < 540.0f;
    const float listHeight = std::clamp(ImGui::GetContentRegionAvail().y * 0.36f, 80.0f, 180.0f);
    if (!isStacked)
    {
        ImGui::SetNextWindowSizeConstraints(ImVec2(150.0f, 0.0f), ImVec2(ImGui::GetContentRegionAvail().x - 280.0f, FLT_MAX));
    }
    const bool isListVisible = isStacked
        ? ImGui::BeginChild("EffectsCompact", ImVec2(0.0f, listHeight), ImGuiChildFlags_Border, ImGuiWindowFlags_HorizontalScrollbar)
        : ImGui::BeginChild("Effects", ImVec2(230.0f, 0.0f), ImGuiChildFlags_Border | ImGuiChildFlags_ResizeX, ImGuiWindowFlags_HorizontalScrollbar);
    if (isListVisible)
    {
        s_HasMatch = false;
        DrawEffectList();
    }
    ImGui::EndChild();
    if (!isStacked)
    {
        ImGui::SameLine();
    }
    if (ImGui::BeginChild("Effect", ImVec2(), ImGuiChildFlags_None, ImGuiWindowFlags_HorizontalScrollbar))
    {
        const std::shared_ptr<PlayableCharacterBase> player = game.GetSceneDefinitionApplier().GetPlayer();
        ImGui_SettingsBar::PushFieldWidth();
        DrawEffect(editor, player.get());
        ImGui::PopItemWidth();
    }
    ImGui::EndChild();
    DrawNamePopup();
    DrawDeletePopup();
    ImGui::End();
}

void ImGui_ParticleEffects::StopPreview()
{
    s_PreviewEffect.reset();
}

bool ImGui_ParticleEffects::IsModified()
{
    return s_IsModified;
}

#include "Cutscene/CutsceneLoader.h"

#include "Scene/Definition/SceneDefinition.h"
#include <algorithm>
#include <filesystem>
#include "Object/Character/EnemyRobot/Data/EnemyRobotDataLoader.h"
#include "Object/Character/EnemyRobot/EnemyRobotBoss.h"
#include "Object/Character/EnemyRobot/EnemyRobotMelee.h"
#include "Object/Character/EnemyRobot/EnemyRobotRanged.h"
#include "Object/Character/EnemyRobot/EnemyRobotFlying.h"

#include <cmath>
#include <optional>
#include <set>
#include <utility>
#include <vector>

#include "Audio/SoundDefinitionsLoader.h"
#include "Graphics/Particles/ParticleEffectLoader.h"
#include "Object/Character/EnemyRobot/Action/EnemyRobotStates.h"
#include "Object/Character/Lucian/Action/LucianActionTable.h"
#include "Object/Character/Lucian/Action/LucianActionSettingsLoader.h"
#include "Object/Character/Lucian/Data/LucianDataLoader.h"
#include "UI/HUD/GameUISettingsLoader.h"

#include "File/AssetPath.h"
#include "File/JsonData.h"
#include "File/JsonFile.h"

using DirectX::SimpleMath::Vector3;

namespace
{
    std::string Indexed(const std::string& context, std::size_t index)
    {
        return context + "[" + std::to_string(index) + "]";
    }

    bool IsFinite(const Vector3& value)
    {
        return std::isfinite(value.x) && std::isfinite(value.y) && std::isfinite(value.z);
    }

    bool IsValidView(const Vector3& position, const Vector3& target)
    {
        const Vector3 view = target - position;
        return view.LengthSquared() > 1.0e-6f && view.Cross(Vector3::Up).LengthSquared() > 1.0e-6f;
    }

    std::string ReadId(const nlohmann::json& value, const std::string& context)
    {
        if (!value.is_number_unsigned() || value == 0)
        {
            JsonData::Fail(context, "expected a positive object ID.");
        }
        return std::to_string(value.get<std::uint64_t>());
    }

    std::vector<std::string> ReadEnemyIds(const nlohmann::json& value, const std::string& context)
    {
        const auto& enemies = value.at("enemyIds");
        if (!enemies.is_array())
        {
            JsonData::Fail(context + ".enemyIds", "expected an array.");
        }
        std::vector<std::string> ids;
        for (const auto& enemy : enemies)
        {
            ids.push_back(ReadId(enemy, context + ".enemyIds"));
        }
        return ids;
    }

    CutsceneDefinition::Pose ReadPose(const nlohmann::json& value, const std::string& context)
    {
        CutsceneDefinition::Pose pose;
        if (value.contains("markerId"))
        {
            pose.MarkerId = ReadId(value.at("markerId"), context + ".markerId");
        }
        if (!value.contains("position") || !value.contains("yawDegrees"))
        {
            JsonData::Fail(context, "position and yawDegrees required.");
        }
        JsonData::Read(value, "position", pose.Position, context);
        JsonData::Read(value, "yawDegrees", pose.YawDegrees, context);
        return pose;
    }

#if defined(_DEBUG)
    nlohmann::ordered_json WritePose(const CutsceneDefinition::Pose& pose)
    {
        nlohmann::ordered_json value = {{"position", JsonData::Numbers(pose.Position)}, {"yawDegrees", JsonData::Number(pose.YawDegrees)}};
        if (!pose.MarkerId.empty())
        {
            value["markerId"] = std::stoull(pose.MarkerId);
        }
        return value;
    }

    void WriteTargets(nlohmann::ordered_json& value, const std::vector<std::string>& targets)
    {
        for (const std::string& id : targets)
        {
            value["enemyIds"].push_back(std::stoull(id));
        }
    }
#endif

    std::vector<LucianTransitionRule> LoadPlayerTransitions()
    {
        const auto document = JsonData::LoadAsset(LucianDataLoader::kCharacterPath);
        return LucianActionSettingsLoader::ReadFreeTransitions(document, LucianDataLoader::kCharacterPath);
    }

    // 読み込みと保存の両方が通す規則。並びは Start の順にそろえてから確かめる。
    // ここで読む設定ファイルを増やしたら、ListCheckedSettings にも加える。
    void Validate(CutsceneDefinition& definition, const std::string& path)
    {
        if (!std::isfinite(definition.DurationSeconds) || definition.DurationSeconds <= 0.0f)
        {
            JsonData::Fail(path + ".durationSeconds", "must be positive.");
        }
        for (const CutsceneEvent& event : definition.Events)
        {
            for (const auto& id : event.Targets)
            {
                if (id.empty() || std::ranges::count(event.Targets, id) > 1)
                {
                    JsonData::Fail(path + ".enemyIds", "invalid or duplicate target: " + id);
                }
            }
        }
        const auto checkPose = [&](const CutsceneDefinition::Pose& pose)
        {
            if (!IsFinite(pose.Position) || !std::isfinite(pose.YawDegrees))
            {
                JsonData::Fail(path, "invalid position or yawDegrees.");
            }
        };
        std::set<std::string> finalIds;
        for (const auto& pose : definition.FinalPoses)
        {
            if (!finalIds.insert(pose.EnemyId).second)
            {
                JsonData::Fail(path + ".finalPoses", "duplicate actor.");
            }
            checkPose(pose.Transform);
            for (const auto& event : definition.Events)
            {
                if (event.Type == CutsceneEvent::Kind::ExplodeEnemies && std::ranges::find(event.Targets, pose.EnemyId) != event.Targets.end())
                {
                    JsonData::Fail(path + ".finalPoses", "cannot place an exploded enemy.");
                }
            }
        }
        SortByStart(definition);
        const auto checkStart = [&definition](float start, const std::string& context)
        {
            if (!std::isfinite(start) || start < 0.0f || start > definition.DurationSeconds)
            {
                JsonData::Fail(context + ".start", "must be from 0 to durationSeconds.");
            }
        };

        if (definition.WaitForLanding)
        {
            const auto& wait = *definition.WaitForLanding;
            const std::string context = path + ".waitForLanding";
            if (wait.Fallback)
            {
                checkPose(*wait.Fallback);
            }
            if (!wait.Fallback && !finalIds.contains(wait.EnemyId))
            {
                JsonData::Fail(context, "set a final pose or fallback.");
            }
            checkStart(wait.Start, context);
            checkStart(wait.Resume, context);
            if (wait.Resume <= wait.Start || !std::isfinite(wait.TimeoutSeconds) || wait.TimeoutSeconds <= 0.0f)
            {
                JsonData::Fail(context, "resume must follow start and timeoutSeconds must be positive.");
            }
            if (!definition.Music.empty())
            {
                JsonData::Fail(context, "cannot pause a music clock.");
            }
            const auto inGap = [&](const auto& item) { return item.Start > wait.Start && item.Start < wait.Resume; };
            if (std::ranges::any_of(definition.Events, inGap) || std::ranges::any_of(definition.Shots, inGap) ||
                std::ranges::any_of(definition.Fades, inGap))
            {
                JsonData::Fail(context, "move cues inside the wait to start or resume.");
            }
        }
        std::vector<SoundDefinition> sounds;
        std::string error;
        if (!SoundDefinitionsLoader::Load(sounds, error)) JsonData::Fail(path, error);
        const auto findSound = [&sounds](const std::string& name)
        {
            const auto found = std::find_if(sounds.begin(), sounds.end(), [&name](const SoundDefinition& sound) { return sound.Name == name; });
            return found != sounds.end() ? &*found : nullptr;
        };
        if (!definition.Music.empty())
        {
            const SoundDefinition* music = findSound(definition.Music);
            if (!music || music->Settings.Category != SoundCategory::BGM)
            {
                JsonData::Fail(path + ".music", "must name a BGM in sounds.json.");
            }
        }

        for (std::size_t index = 0; index < definition.Shots.size(); ++index)
        {
            const std::string context = Indexed(path + ".shots", index);
            const CutsceneShot& shot = definition.Shots[index];
            checkStart(shot.Start, context);
            if (!std::isfinite(shot.BlendSeconds) || shot.BlendSeconds < 0.0f)
            {
                JsonData::Fail(context + ".blendSeconds", "must not be negative.");
            }
            if (shot.Type != CutsceneShot::Kind::Gameplay && !IsValidView(shot.Position, shot.Target))
            {
                JsonData::Fail(context, "position and target must form a valid camera view.");
            }
            if (shot.FovDegrees && !(*shot.FovDegrees >= 1.0f && *shot.FovDegrees <= 170.0f))
            {
                JsonData::Fail(context + ".fovDegrees", "must be 1 to 170.");
            }
            if (!(shot.RollDegrees >= -360.0f && shot.RollDegrees <= 360.0f))
            {
                JsonData::Fail(context + ".rollDegrees", "must be -360 to 360.");
            }
        }
        for (std::size_t index = 0; index < definition.Fades.size(); ++index)
        {
            const std::string context = Indexed(path + ".fades", index);
            const CutsceneFade& fade = definition.Fades[index];
            checkStart(fade.Start, context);
            if (!std::isfinite(fade.Seconds) || fade.Seconds < 0.0f) JsonData::Fail(context + ".seconds", "must not be negative.");
            if (!(fade.Alpha >= 0.0f && fade.Alpha <= 1.0f)) JsonData::Fail(context + ".alpha", "must be 0 to 1.");
        }
        // 字卡を使う演出だけが HUD の設定を読む。
        std::optional<GameUISettings> uiSettings;
        std::optional<std::vector<LucianTransitionRule>> freeTransitions;
        std::optional<EnemyRobotAnimationDefinitionSet> enemyAnimations;
        // 同じエフェクトは一度だけ読んで確かめる。
        std::set<std::string> checkedEffects;
        for (std::size_t index = 0; index < definition.Events.size(); ++index)
        {
            const std::string context = Indexed(path + ".events", index);
            const CutsceneEvent& event = definition.Events[index];
            checkStart(event.Start, context);
            switch (event.Type)
            {
            case CutsceneEvent::Kind::OpenDoor:
            case CutsceneEvent::Kind::CloseDoor:
                if (event.Name.empty()) JsonData::Fail(context + ".doorId", "must not be empty.");
                break;
            case CutsceneEvent::Kind::PlayerVictory:
                if (!std::ranges::any_of(LucianActionTable::kAnimations, [&](const auto& row) { return event.Name == row.Name; }))
                {
                    JsonData::Fail(context + ".animation", "unknown player animation " + event.Name);
                }
                if (!(event.Value >= 0.0f)) JsonData::Fail(context + ".blendSeconds", "must not be negative.");
                if (!(event.Speed > 0.0f)) JsonData::Fail(context + ".speed", "must be positive.");
                break;
            case CutsceneEvent::Kind::PlaySound:
            {
                const SoundDefinition* sound = findSound(event.Name);
                if (!sound || sound->Settings.IsLooping || sound->Settings.Category != SoundCategory::SE)
                {
                    JsonData::Fail(context + ".sound", "must name a non-looping SE in sounds.json.");
                }
                break;
            }
            case CutsceneEvent::Kind::BgmDucking:
                if (!(event.Value >= 0.0f && event.Value <= 1.0f)) JsonData::Fail(context + ".multiplier", "must be 0 to 1.");
                break;
            case CutsceneEvent::Kind::SummonEnemies:
                if (event.Targets.empty()) JsonData::Fail(context + ".enemyIds", "must not be empty.");
                break;
            case CutsceneEvent::Kind::ShowBanner:
                if (!uiSettings)
                {
                    if (!GameUISettingsLoader::Load(uiSettings.emplace(), error)) JsonData::Fail(path, error);
                }
                if (!uiSettings->Banners.contains(event.Name))
                {
                    JsonData::Fail(context + ".banner", std::string("must name a banner in ") + GameUISettingsLoader::kPath + ".banners.");
                }
                break;
            case CutsceneEvent::Kind::CameraShake:
                if (!(event.Value > 0.0f && event.Value <= 30.0f)) JsonData::Fail(context + ".amplitudeDegrees", "must be above 0 and at most 30.");
                if (!(event.Seconds > 0.0f && std::isfinite(event.Seconds))) JsonData::Fail(context + ".seconds", "must be positive.");
                if (!(event.Cycles >= 0.0f && std::isfinite(event.Cycles))) JsonData::Fail(context + ".cycles", "must not be negative.");
                break;
            case CutsceneEvent::Kind::EnemyAnimation:
            {
                if (event.Targets.empty()) JsonData::Fail(context + ".enemyIds", "must not be empty.");
                if (!enemyAnimations && !EnemyRobotDataLoader::LoadAnimations(enemyAnimations.emplace(), error)) JsonData::Fail(path, error);
                const auto state = FindEnemyRobotAnimationState(event.Name);
                const auto* clip = state ? enemyAnimations->Find(*state) : nullptr;
                if (!clip || clip->IsLooping)
                {
                    JsonData::Fail(context + ".animation", "must name a non-looping animation in enemy_robot_animations.json.");
                }
                break;
            }
            case CutsceneEvent::Kind::RadialBlur:
                if (!(event.Value > 0.0f && event.Value <= 1.0f)) JsonData::Fail(context + ".strength", "must be above 0 and at most 1.");
                if (!(event.Seconds > 0.0f && std::isfinite(event.Seconds))) JsonData::Fail(context + ".seconds", "must be positive.");
                break;
            case CutsceneEvent::Kind::ChangeBgm:
            {
                const SoundDefinition* music = findSound(event.Name);
                if (!music || music->Settings.Category != SoundCategory::BGM)
                {
                    JsonData::Fail(context + ".bgm", "must name a BGM in sounds.json.");
                }
                break;
            }
            case CutsceneEvent::Kind::WorldSpeed:
                if (!(event.Value > 0.0f && event.Value <= 1.0f)) JsonData::Fail(context + ".multiplier", "must be above 0 and at most 1.");
                break;
            case CutsceneEvent::Kind::PlaceCharacter:
                if (event.Targets.size() > 1 || (!event.Targets.empty() && event.Targets.front().empty()))
                {
                    JsonData::Fail(context + ".enemyId", "must name one enemy, or be omitted for the player.");
                }
                if (!IsFinite(event.Position)) JsonData::Fail(context + ".position", "must be finite.");
                if (!std::isfinite(event.YawDegrees)) JsonData::Fail(context + ".yawDegrees", "must be finite.");
                break;
            case CutsceneEvent::Kind::PlayerAction:
            {
                if (!freeTransitions)
                {
                    freeTransitions = LoadPlayerTransitions();
                }
                if (!LucianActionTable::CanPlayPresentationAction(*freeTransitions, event.Name))
                {
                    JsonData::Fail(context + ".action", "cannot start this action from a cutscene: " + event.Name + ".");
                }
                if (!(event.Seconds >= 0.0f && std::isfinite(event.Seconds))) JsonData::Fail(context + ".holdSeconds", "must not be negative.");
                break;
            }
            case CutsceneEvent::Kind::PlayEffect:
                if (checkedEffects.insert(event.Name).second)
                {
                    ParticleEffectData effect;
                    if (!ParticleEffectLoader::Load(event.Name, effect, error)) JsonData::Fail(context + ".effect", error);
                    if (effect.IsLooping) JsonData::Fail(context + ".effect", "must name a non-looping effect in particles.json.");
                }
                if (!IsFinite(event.Position)) JsonData::Fail(context + ".position", "must be finite.");
                break;
            case CutsceneEvent::Kind::ExplodeEnemies:
                if (event.Targets.empty()) JsonData::Fail(context + ".enemyIds", "must not be empty.");
                break;
            case CutsceneEvent::Kind::ShowVictory:
                break;
            }
        }
    }

    const EnemyRobotTraits* Traits(SceneObjectType type)
    {
        switch (type)
        {
        case SceneObjectType::EnemyRobot: return &EnemyRobotMelee::kTraits;
        case SceneObjectType::EnemyRobotRanged: return &EnemyRobotRanged::kTraits;
        case SceneObjectType::EnemyRobotFlying: return &EnemyRobotFlying::kTraits;
        case SceneObjectType::EnemyRobotBoss: return &EnemyRobotBoss::kTraits;
        default: return nullptr;
        }
    }
}

bool CutsceneLoader::IsVictory(const SceneDefinition& stage, const CutsceneDefinition& definition)
{
    if (definition.Id == "stage_intro" || definition.Id == "title") return false;
    bool isVictory = definition.Id == "victory";
    for (const auto& rule : stage.Mechanisms)
    {
        if (rule.TargetId != definition.Id) continue;
        if (rule.ActionType == StageMechanismDefinition::Action::PlayCutscene) return false;
        if (rule.ActionType == StageMechanismDefinition::Action::Victory)
        {
            isVictory = true;
        }
    }
    if (isVictory) return true;
    // 未配置の草稿でも勝利イベントを試せるようにする。
    for (const auto& event : definition.Events)
    {
        if (event.Type == CutsceneEvent::Kind::ShowVictory || event.Type == CutsceneEvent::Kind::PlayerVictory) return true;
    }
    return false;
}

bool CutsceneLoader::CanLand(const SceneObjectDefinition& object)
{
    const auto* traits = Traits(object.Type);
    return traits && !traits->IsFlying;
}

bool CutsceneLoader::SupportsAnimation(const SceneObjectDefinition& object, EnemyRobotAnimationState state)
{
    const auto* traits = Traits(object.Type);
    return traits && (state != EnemyRobotAnimationState::ElectricDischarge || traits->HasElectricDischarge);
}

std::string CutsceneLoader::Path(const SceneDefinition& stage, const std::string& id)
{
    if (stage.StagePath.empty()) return "assets/cutscene/cutscene_" + id + ".json";
    const auto separator = stage.StagePath.find_last_of("/\\");
    return stage.StagePath.substr(0, separator + 1) + "cutscene_" + id + ".json";
}

bool CutsceneLoader::Prepare(CutsceneDefinition& definition, const SceneDefinition& stage, bool isVictory, std::string& error)
{
    try
    {
        const std::string path = Path(stage, definition.Id);
        const auto enemy = [&](const std::string& id) -> const SceneObjectDefinition&
        {
            const auto* object = stage.FindObject(id);
            if (!object || !object->IsActive || !IsEnemyType(object->Type))
            {
                JsonData::Fail(path, "invalid enemy #" + id);
            }
            return *object;
        };
        const auto marker = [&](const std::string& id) -> const SceneDefinition::Marker&
        {
            const auto found = stage.Markers.find(id);
            if (found == stage.Markers.end())
            {
                JsonData::Fail(path, "invalid marker #" + id);
            }
            return found->second;
        };
        const auto resolvePose = [&](CutsceneDefinition::Pose& pose)
        {
            if (pose.MarkerId.empty()) return;
            const auto& origin = marker(pose.MarkerId);
            pose.Position = Vector3::Transform(pose.Position, origin.World());
            pose.YawDegrees += origin.YawDegrees;
            pose.MarkerId.clear();
        };
        for (auto& pose : definition.FinalPoses)
        {
            if (!pose.EnemyId.empty())
            {
                enemy(pose.EnemyId);
            }
            resolvePose(pose.Transform);
        }
        if (definition.WaitForLanding)
        {
            auto& wait = *definition.WaitForLanding;
            if (!wait.EnemyId.empty() && !CanLand(enemy(wait.EnemyId)))
            {
                JsonData::Fail(path, "cannot wait for flying enemy #" + wait.EnemyId);
            }
            if (wait.Fallback)
            {
                resolvePose(*wait.Fallback);
            }
            else
            {
                for (const auto& pose : definition.FinalPoses)
                {
                    if (pose.EnemyId == wait.EnemyId)
                    {
                        wait.Fallback = pose.Transform;
                    }
                }
            }
        }
        for (auto& shot : definition.Shots)
        {
            if (shot.Type == CutsceneShot::Kind::Enemy)
            {
                enemy(shot.EnemyId);
            }
            if (shot.MarkerId.empty()) continue;
            const auto world = marker(shot.MarkerId).World();
            shot.Position = Vector3::Transform(shot.Position, world);
            shot.Target = Vector3::Transform(shot.Target, world);
            shot.MarkerId.clear();
        }
        using Kind = CutsceneEvent::Kind;
        for (auto& event : definition.Events)
        {
            const std::string context = path + " at " + std::to_string(event.Start);
            if (!isVictory && (event.Type == Kind::ShowVictory || event.Type == Kind::PlayerVictory))
            {
                JsonData::Fail(context, "victory event in a normal cutscene.");
            }
            if (event.Type == Kind::OpenDoor || event.Type == Kind::CloseDoor)
            {
                const auto* door = stage.FindObject(event.Name);
                if (!door || !door->IsActive || door->Type != SceneObjectType::StageDoor)
                {
                    JsonData::Fail(context, "invalid door #" + event.Name);
                }
            }
            for (const auto& id : event.Targets)
            {
                const auto& actor = enemy(id);
                if (event.Type == Kind::SummonEnemies && !actor.IsSummoned)
                {
                    JsonData::Fail(context, "enemy not set to wait for summon #" + id);
                }
                if (event.Type != Kind::EnemyAnimation) continue;
                const auto state = FindEnemyRobotAnimationState(event.Name);
                if (!state || !SupportsAnimation(actor, *state))
                {
                    JsonData::Fail(context, "enemy #" + id + " cannot play " + event.Name);
                }
            }
            if (!event.MarkerId.empty())
            {
                const auto& origin = marker(event.MarkerId);
                event.Position = Vector3::Transform(event.Position, origin.World());
                event.YawDegrees += origin.YawDegrees;
                event.MarkerId.clear();
            }
        }
        error.clear();
        return true;
    }
    catch (const std::exception& exception)
    {
        error = exception.what();
        return false;
    }
}

bool CutsceneLoader::Load(const SceneDefinition& stage, const std::string& id, CutsceneDefinition& outDefinition, std::string& error)
{
    const std::string path = Path(stage, id);
    try
    {
        if (id.empty() || id.find_first_of("/\\.") != std::string::npos) JsonData::Fail(path, "cutscene id must be a plain file name.");
        const nlohmann::json document = JsonData::LoadAsset(path);
        JsonData::CheckKeys(document, {"formatVersion", "skippable", "durationSeconds", "music", "shots", "fades", "events", "waitForLanding", "finalPoses"}, false, path);
        for (const char* key : {"skippable", "durationSeconds"})
        {
            if (!document.contains(key)) JsonData::Fail(path + "." + key, "is required.");
        }
        JsonData::RequireFormatVersion(document, 3, path);
        CutsceneDefinition definition;
        definition.Id = id;
        JsonData::Read(document, "skippable", definition.IsSkippable, path);
        JsonData::Read(document, "durationSeconds", definition.DurationSeconds, path);
        JsonData::Read(document, "music", definition.Music, path);

        if (document.contains("finalPoses"))
        {
            const auto& poses = document.at("finalPoses");
            if (!poses.is_array())
            {
                JsonData::Fail(path + ".finalPoses", "expected an array.");
            }
            for (const auto& value : poses)
            {
                JsonData::CheckKeys(value, {"enemyId", "markerId", "position", "yawDegrees"}, false, path + ".finalPoses");
                auto& pose = definition.FinalPoses.emplace_back();
                if (value.contains("enemyId"))
                {
                    pose.EnemyId = ReadId(value.at("enemyId"), path + ".finalPoses.enemyId");
                }
                pose.Transform = ReadPose(value, path + ".finalPoses");
            }
        }
        if (document.contains("waitForLanding"))
        {
            auto& wait = definition.WaitForLanding.emplace();
            const auto& value = document.at("waitForLanding");
            const std::string context = path + ".waitForLanding";
            JsonData::CheckKeys(value, {"start", "resume", "timeoutSeconds", "enemyId", "fallback"}, false, context);
            for (const char* key : {"start", "resume", "timeoutSeconds"})
            {
                if (!value.contains(key))
                {
                    JsonData::Fail(context + "." + key, "is required.");
                }
            }
            JsonData::Read(value, "start", wait.Start, context);
            JsonData::Read(value, "resume", wait.Resume, context);
            JsonData::Read(value, "timeoutSeconds", wait.TimeoutSeconds, context);
            if (value.contains("enemyId"))
            {
                wait.EnemyId = ReadId(value.at("enemyId"), context + ".enemyId");
            }
            if (value.contains("fallback"))
            {
                const auto& fallback = value.at("fallback");
                JsonData::CheckKeys(fallback, {"markerId", "position", "yawDegrees"}, false, context + ".fallback");
                wait.Fallback = ReadPose(fallback, context + ".fallback");
            }
        }

        const auto readArray = [&document, &path](const char* key)
        {
            const nlohmann::json values = document.value(key, nlohmann::json::array());
            if (!values.is_array()) JsonData::Fail(path + "." + key, "must be an array.");
            return values;
        };
        const nlohmann::json shots = readArray("shots");
        for (std::size_t index = 0; index < shots.size(); ++index)
        {
            const std::string context = Indexed(path + ".shots", index);
            const nlohmann::json& value = shots[index];
            CutsceneShot shot;
            JsonData::ReadEnum(value, "type", shot.Type,
                {{"view", CutsceneShot::Kind::View}, {"player", CutsceneShot::Kind::Player}, {"gameplay", CutsceneShot::Kind::Gameplay},
                 {"enemy", CutsceneShot::Kind::Enemy}, {"followPlayer", CutsceneShot::Kind::FollowPlayer}}, context);
            if (shot.Type == CutsceneShot::Kind::Gameplay)
            {
                JsonData::CheckKeys(value, {"start", "blendSeconds", "type", "behindPlayer"}, false, context);
                for (const char* key : {"start", "blendSeconds"})
                {
                    if (!value.contains(key)) JsonData::Fail(context + "." + key, "is required.");
                }
                JsonData::Read(value, "behindPlayer", shot.IsBehindPlayer, context);
            }
            else
            {
                const bool isEnemy = shot.Type == CutsceneShot::Kind::Enemy;
                std::vector<const char*> keys{"start", "blendSeconds", "type", "position", "target", "fovDegrees", "rollDegrees"};
                if (shot.Type == CutsceneShot::Kind::View)
                {
                    keys.push_back("markerId");
                    if (value.contains("markerId"))
                    {
                        shot.MarkerId = ReadId(value.at("markerId"), context + ".markerId");
                    }
                }
                if (isEnemy) keys.push_back("enemyId");
                JsonData::CheckKeys(value, keys, false, context);
                for (const char* key : {"start", "blendSeconds", "position", "target"})
                {
                    if (!value.contains(key)) JsonData::Fail(context + "." + key, "is required.");
                }
                if (isEnemy)
                {
                    shot.EnemyId = ReadId(value.at("enemyId"), context + ".enemyId");
                    if (shot.EnemyId.empty()) JsonData::Fail(context + ".enemyId", "must not be empty.");
                }
                if (value.contains("fovDegrees")) JsonData::Read(value, "fovDegrees", shot.FovDegrees.emplace(), context);
                JsonData::Read(value, "rollDegrees", shot.RollDegrees, context);
                JsonData::Read(value, "position", shot.Position, context);
                JsonData::Read(value, "target", shot.Target, context);
            }
            JsonData::Read(value, "start", shot.Start, context);
            JsonData::Read(value, "blendSeconds", shot.BlendSeconds, context);
            definition.Shots.push_back(shot);
        }
        const nlohmann::json fades = readArray("fades");
        for (std::size_t index = 0; index < fades.size(); ++index)
        {
            const std::string context = Indexed(path + ".fades", index);
            const nlohmann::json& value = fades[index];
            JsonData::CheckKeys(value, {"start", "seconds", "alpha"}, true, context);
            CutsceneFade fade;
            JsonData::Read(value, "start", fade.Start, context);
            JsonData::Read(value, "seconds", fade.Seconds, context);
            JsonData::Read(value, "alpha", fade.Alpha, context);
            definition.Fades.push_back(fade);
        }
        const nlohmann::json events = readArray("events");
        for (std::size_t index = 0; index < events.size(); ++index)
        {
            const std::string context = Indexed(path + ".events", index);
            const nlohmann::json& value = events[index];
            CutsceneEvent event;
            std::string type;
            JsonData::Read(value, "type", type, context);
            if (type == "openDoor" || type == "closeDoor")
            {
                JsonData::CheckKeys(value, {"start", "type", "doorId"}, true, context);
                event.Type = (type == "openDoor") ? CutsceneEvent::Kind::OpenDoor : CutsceneEvent::Kind::CloseDoor;
                event.Name = ReadId(value.at("doorId"), context + ".doorId");
            }
            else if (type == "playerVictory")
            {
                JsonData::CheckKeys(value, {"start", "type", "animation", "blendSeconds", "speed"}, true, context);
                event.Type = CutsceneEvent::Kind::PlayerVictory;
                JsonData::Read(value, "animation", event.Name, context);
                JsonData::Read(value, "blendSeconds", event.Value, context);
                JsonData::Read(value, "speed", event.Speed, context);
            }
            else if (type == "playSound")
            {
                JsonData::CheckKeys(value, {"start", "type", "sound"}, true, context);
                event.Type = CutsceneEvent::Kind::PlaySound;
                JsonData::Read(value, "sound", event.Name, context);
            }
            else if (type == "summonEnemies" || type == "enemyAnimation")
            {
                if (type == "summonEnemies")
                {
                    JsonData::CheckKeys(value, {"start", "type", "enemyIds"}, true, context);
                    event.Type = CutsceneEvent::Kind::SummonEnemies;
                }
                else
                {
                    JsonData::CheckKeys(value, {"start", "type", "enemyIds", "animation"}, true, context);
                    event.Type = CutsceneEvent::Kind::EnemyAnimation;
                    JsonData::Read(value, "animation", event.Name, context);
                }
                event.Targets = ReadEnemyIds(value, context);
            }
            else if (type == "cameraShake")
            {
                JsonData::CheckKeys(value, {"start", "type", "amplitudeDegrees", "seconds", "cycles"}, true, context);
                event.Type = CutsceneEvent::Kind::CameraShake;
                JsonData::Read(value, "amplitudeDegrees", event.Value, context);
                JsonData::Read(value, "seconds", event.Seconds, context);
                JsonData::Read(value, "cycles", event.Cycles, context);
            }
            else if (type == "radialBlur")
            {
                JsonData::CheckKeys(value, {"start", "type", "strength", "seconds"}, true, context);
                event.Type = CutsceneEvent::Kind::RadialBlur;
                JsonData::Read(value, "strength", event.Value, context);
                JsonData::Read(value, "seconds", event.Seconds, context);
            }
            else if (type == "changeBgm")
            {
                JsonData::CheckKeys(value, {"start", "type", "bgm"}, true, context);
                event.Type = CutsceneEvent::Kind::ChangeBgm;
                JsonData::Read(value, "bgm", event.Name, context);
            }
            else if (type == "bgmDucking")
            {
                JsonData::CheckKeys(value, {"start", "type", "multiplier"}, true, context);
                event.Type = CutsceneEvent::Kind::BgmDucking;
                JsonData::Read(value, "multiplier", event.Value, context);
            }
            else if (type == "showBanner")
            {
                JsonData::CheckKeys(value, {"start", "type", "banner"}, true, context);
                event.Type = CutsceneEvent::Kind::ShowBanner;
                JsonData::Read(value, "banner", event.Name, context);
            }
            else if (type == "worldSpeed")
            {
                JsonData::CheckKeys(value, {"start", "type", "multiplier"}, true, context);
                event.Type = CutsceneEvent::Kind::WorldSpeed;
                JsonData::Read(value, "multiplier", event.Value, context);
            }
            else if (type == "placeCharacter")
            {
                JsonData::CheckKeys(value, {"start", "type", "enemyId", "position", "yawDegrees", "markerId"}, false, context);
                for (const char* key : {"position", "yawDegrees"})
                {
                    if (!value.contains(key)) JsonData::Fail(context + "." + key, "is required.");
                }
                event.Type = CutsceneEvent::Kind::PlaceCharacter;
                if (value.contains("enemyId"))
                {
                    event.Targets.emplace_back() = ReadId(value.at("enemyId"), context + ".enemyId");
                }
                if (value.contains("markerId"))
                {
                    event.MarkerId = ReadId(value.at("markerId"), context + ".markerId");
                }
                JsonData::Read(value, "position", event.Position, context);
                JsonData::Read(value, "yawDegrees", event.YawDegrees, context);
            }
            else if (type == "playerAction")
            {
                JsonData::CheckKeys(value, {"start", "type", "action", "holdSeconds"}, true, context);
                event.Type = CutsceneEvent::Kind::PlayerAction;
                JsonData::Read(value, "action", event.Name, context);
                JsonData::Read(value, "holdSeconds", event.Seconds, context);
            }
            else if (type == "playEffect")
            {
                JsonData::CheckKeys(value, {"start", "type", "effect", "position", "markerId"}, false, context);
                event.Type = CutsceneEvent::Kind::PlayEffect;
                if (!value.contains("effect"))
                {
                    JsonData::Fail(context + ".effect", "is required.");
                }
                JsonData::Read(value, "effect", event.Name, context);
                if (!value.contains("position"))
                {
                    JsonData::Fail(context + ".position", "is required.");
                }
                if (value.contains("markerId"))
                {
                    event.MarkerId = ReadId(value.at("markerId"), context + ".markerId");
                }
                JsonData::Read(value, "position", event.Position, context);
            }
            else if (type == "explodeEnemies")
            {
                JsonData::CheckKeys(value, {"start", "type", "enemyIds"}, true, context);
                event.Type = CutsceneEvent::Kind::ExplodeEnemies;
                event.Targets = ReadEnemyIds(value, context);
            }
            else if (type == "showVictory")
            {
                JsonData::CheckKeys(value, {"start", "type"}, true, context);
                event.Type = CutsceneEvent::Kind::ShowVictory;
            }
            else
            {
                JsonData::Fail(context + ".type", "unknown cutscene event.");
            }
            JsonData::Read(value, "start", event.Start, context);
            definition.Events.push_back(std::move(event));
        }
        Validate(definition, path);
        outDefinition = std::move(definition);
        error.clear();
        return true;
    }
    catch (const std::exception& exception)
    {
        error = exception.what();
        return false;
    }
}

// ===== 書き込み（Debug のみ） =====

#if defined(_DEBUG)
std::vector<std::string> CutsceneLoader::ListCheckedSettings()
{
    return {"assets/settings/sounds.json", ParticleEffectLoader::kPath, LucianDataLoader::kCharacterPath,
        GameUISettingsLoader::kPath, EnemyRobotDataLoader::kAnimationPath};
}

bool CutsceneLoader::ValidateDraft(CutsceneDefinition& definition, const SceneDefinition& stage, std::string& error)
{
    try
    {
        Validate(definition, Path(stage, definition.Id));
        error.clear();
        return true;
    }
    catch (const std::exception& exception)
    {
        error = exception.what();
        return false;
    }
}

std::vector<std::string> CutsceneLoader::ListPlayerActions(std::string& error)
{
    try
    {
        const auto rules = LoadPlayerTransitions();
        std::vector<std::string> actions;
        for (const auto& row : LucianActionTable::kActionStates)
        {
            if (LucianActionTable::CanPlayPresentationAction(rules, row.Name))
            {
                actions.emplace_back(row.Name);
            }
        }
        error.clear();
        return actions;
    }
    catch (const std::exception& exception)
    {
        error = exception.what();
        return {};
    }
}

bool CutsceneLoader::Save(const SceneDefinition& stage, const CutsceneDefinition& definition, std::string& error)
{
    const std::string path = Path(stage, definition.Id);
    try
    {
        if (stage.StagePath.empty() || definition.Id.empty() || definition.Id.find_first_of("/\\.:*?\"<>|") != std::string::npos)
        {
            JsonData::Fail(path, "save the stage first and use a plain cutscene name.");
        }
        CutsceneDefinition sorted = definition;
        Validate(sorted, path);
        nlohmann::ordered_json document = {{"formatVersion", 3}, {"skippable", sorted.IsSkippable},
            {"durationSeconds", JsonData::Number(sorted.DurationSeconds)}};
        for (const auto& pose : sorted.FinalPoses)
        {
            auto value = WritePose(pose.Transform);
            if (!pose.EnemyId.empty())
            {
                value["enemyId"] = std::stoull(pose.EnemyId);
            }
            document["finalPoses"].push_back(value);
        }
        if (sorted.WaitForLanding)
        {
            const auto& wait = *sorted.WaitForLanding;
            auto& value = document["waitForLanding"];
            value = {{"start", JsonData::Number(wait.Start)}, {"resume", JsonData::Number(wait.Resume)},
                {"timeoutSeconds", JsonData::Number(wait.TimeoutSeconds)}};
            if (!wait.EnemyId.empty())
            {
                value["enemyId"] = std::stoull(wait.EnemyId);
            }
            if (wait.Fallback)
            {
                value["fallback"] = WritePose(*wait.Fallback);
            }
        }
        if (!sorted.Music.empty()) document["music"] = sorted.Music;
        nlohmann::ordered_json shots = nlohmann::ordered_json::array();
        for (const CutsceneShot& shot : sorted.Shots)
        {
            constexpr const char* types[] = {"view", "player", "gameplay", "enemy", "followPlayer"};
            nlohmann::ordered_json value = {{"start", JsonData::Number(shot.Start)}, {"blendSeconds", JsonData::Number(shot.BlendSeconds)},
                {"type", types[static_cast<int>(shot.Type)]}};
            if (shot.Type != CutsceneShot::Kind::Gameplay)
            {
                if (shot.Type == CutsceneShot::Kind::Enemy)
                {
                    value["enemyId"] = std::stoull(shot.EnemyId);
                }
                if (!shot.MarkerId.empty())
                {
                    value["markerId"] = std::stoull(shot.MarkerId);
                }
                value["position"] = JsonData::Numbers(shot.Position);
                value["target"] = JsonData::Numbers(shot.Target);
                if (shot.FovDegrees) value["fovDegrees"] = JsonData::Number(*shot.FovDegrees);
                if (shot.RollDegrees != 0.0f) value["rollDegrees"] = JsonData::Number(shot.RollDegrees);
            }
            else if (shot.IsBehindPlayer)
            {
                value["behindPlayer"] = true;
            }
            shots.push_back(std::move(value));
        }
        nlohmann::ordered_json fades = nlohmann::ordered_json::array();
        for (const CutsceneFade& fade : sorted.Fades)
        {
            fades.push_back({{"start", JsonData::Number(fade.Start)}, {"seconds", JsonData::Number(fade.Seconds)}, {"alpha", JsonData::Number(fade.Alpha)}});
        }
        nlohmann::ordered_json events = nlohmann::ordered_json::array();
        for (const CutsceneEvent& event : sorted.Events)
        {
            nlohmann::ordered_json value = {{"start", JsonData::Number(event.Start)}};
            if (!event.MarkerId.empty())
            {
                value["markerId"] = std::stoull(event.MarkerId);
            }
            switch (event.Type)
            {
            case CutsceneEvent::Kind::OpenDoor:
            case CutsceneEvent::Kind::CloseDoor:
                value["type"] = (event.Type == CutsceneEvent::Kind::OpenDoor) ? "openDoor" : "closeDoor";
                value["doorId"] = std::stoull(event.Name);
                break;
            case CutsceneEvent::Kind::PlayerVictory:
                value["type"] = "playerVictory";
                value["animation"] = event.Name;
                value["blendSeconds"] = JsonData::Number(event.Value);
                value["speed"] = JsonData::Number(event.Speed);
                break;
            case CutsceneEvent::Kind::PlaySound:
                value["type"] = "playSound";
                value["sound"] = event.Name;
                break;
            case CutsceneEvent::Kind::BgmDucking:
                value["type"] = "bgmDucking";
                value["multiplier"] = JsonData::Number(event.Value);
                break;
            case CutsceneEvent::Kind::SummonEnemies:
                value["type"] = "summonEnemies";
                WriteTargets(value, event.Targets);
                break;
            case CutsceneEvent::Kind::ShowBanner:
                value["type"] = "showBanner";
                value["banner"] = event.Name;
                break;
            case CutsceneEvent::Kind::CameraShake:
                value["type"] = "cameraShake";
                value["amplitudeDegrees"] = JsonData::Number(event.Value);
                value["seconds"] = JsonData::Number(event.Seconds);
                value["cycles"] = JsonData::Number(event.Cycles);
                break;
            case CutsceneEvent::Kind::EnemyAnimation:
                value["type"] = "enemyAnimation";
                WriteTargets(value, event.Targets);
                value["animation"] = event.Name;
                break;
            case CutsceneEvent::Kind::RadialBlur:
                value["type"] = "radialBlur";
                value["strength"] = JsonData::Number(event.Value);
                value["seconds"] = JsonData::Number(event.Seconds);
                break;
            case CutsceneEvent::Kind::ChangeBgm:
                value["type"] = "changeBgm";
                value["bgm"] = event.Name;
                break;
            case CutsceneEvent::Kind::WorldSpeed:
                value["type"] = "worldSpeed";
                value["multiplier"] = JsonData::Number(event.Value);
                break;
            case CutsceneEvent::Kind::PlaceCharacter:
                value["type"] = "placeCharacter";
                if (!event.Targets.empty())
                {
                    value["enemyId"] = std::stoull(event.Targets.front());
                }
                value["position"] = JsonData::Numbers(event.Position);
                value["yawDegrees"] = JsonData::Number(event.YawDegrees);
                break;
            case CutsceneEvent::Kind::PlayerAction:
                value["type"] = "playerAction";
                value["action"] = event.Name;
                value["holdSeconds"] = JsonData::Number(event.Seconds);
                break;
            case CutsceneEvent::Kind::PlayEffect:
                value["type"] = "playEffect";
                value["effect"] = event.Name;
                value["position"] = JsonData::Numbers(event.Position);
                break;
            case CutsceneEvent::Kind::ExplodeEnemies:
                value["type"] = "explodeEnemies";
                WriteTargets(value, event.Targets);
                break;
            case CutsceneEvent::Kind::ShowVictory:
                value["type"] = "showVictory";
                break;
            }
            events.push_back(std::move(value));
        }
        document["shots"] = std::move(shots);
        document["fades"] = std::move(fades);
        document["events"] = std::move(events);
        JsonFile::Save(AssetPath::ResolveFilePath(path), document);
        error.clear();
        return true;
    }
    catch (const std::exception& exception)
    {
        error = exception.what();
        return false;
    }
}
#endif

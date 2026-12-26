#include "Cutscene/CutsceneLoader.h"

#include <algorithm>
#include <cmath>
#include <optional>
#include <set>
#include <utility>
#include <vector>

#include "Audio/SoundDefinitionsLoader.h"
#include "Graphics/Particles/ParticleEffectLoader.h"
#include "Object/Character/EnemyRobot/Action/EnemyRobotStates.h"
#include "Object/Character/Lucian/Action/LucianActionTable.h"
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

    std::vector<std::string> ReadEnemyIds(const nlohmann::json& value, const std::string& context)
    {
        const nlohmann::json& enemies = value.at("enemyIds");
        if (!enemies.is_array()) JsonData::Fail(context + ".enemyIds", "must be an array of enemy ids.");

        std::vector<std::string> ids;
        for (const nlohmann::json& enemy : enemies)
        {
            if (!enemy.is_string()) JsonData::Fail(context + ".enemyIds", "must be an array of enemy ids.");
            ids.push_back(enemy.get<std::string>());
        }
        return ids;
    }

    // 読み込みと保存の両方が通す規則。並びは Start の順にそろえてから確かめる。
    void Validate(CutsceneDefinition& definition, const std::string& path)
    {
        if (!std::isfinite(definition.DurationSeconds) || definition.DurationSeconds <= 0.0f)
        {
            JsonData::Fail(path + ".durationSeconds", "must be positive.");
        }
        SortByStart(definition);
        const auto checkStart = [&definition](float start, const std::string& context)
        {
            if (!std::isfinite(start) || start < 0.0f || start > definition.DurationSeconds)
            {
                JsonData::Fail(context + ".start", "must be from 0 to durationSeconds.");
            }
        };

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
                if (event.Name.empty()) JsonData::Fail(context + ".animation", "must not be empty.");
                if (!(event.Value >= 0.0f)) JsonData::Fail(context + ".blendSeconds", "must not be negative.");
                if (!(event.Speed > 0.0f)) JsonData::Fail(context + ".speed", "must be positive.");
                // 決めポーズは操作を止めたままにするので、演出前へ戻す演出では使えない。
                if (!definition.IsResultKept) JsonData::Fail(context, "playerVictory requires whenFinished \"keep\".");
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
                if (event.Targets.empty()) JsonData::Fail(context + ".enemyIds", "must not be empty.");
                if (!FindEnemyRobotAnimationState(event.Name))
                {
                    JsonData::Fail(context + ".animation", "must name an animation in enemy_robot_animations.json.");
                }
                break;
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
                const LucianActionState action = LucianActionTable::FindActionStateByName(event.Name);
                if (action == LucianActionState::Count || !LucianActionTable::GetActionStateEntry(action).IsTransitionTarget)
                {
                    JsonData::Fail(context + ".action", "must name an action that the player can start.");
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
                if (!definition.IsResultKept) JsonData::Fail(context, "showVictory requires whenFinished \"keep\".");
                break;
            }
        }
    }

    std::string MakePath(const std::string& id)
    {
        return "assets/cutscene/" + id + ".json";
    }
}

// ===== 読み込み =====

bool CutsceneLoader::Load(const std::string& id, CutsceneDefinition& outDefinition, std::string& error)
{
    const std::string path = MakePath(id);
    try
    {
        if (id.empty() || id.find_first_of("/\\.") != std::string::npos) JsonData::Fail(path, "cutscene id must be a plain file name.");
        const nlohmann::json document = JsonData::LoadAsset(path);
        JsonData::CheckKeys(document, {"formatVersion", "skippable", "durationSeconds", "music", "whenFinished", "shots", "fades", "events"}, false, path);
        for (const char* key : {"skippable", "durationSeconds", "whenFinished"})
        {
            if (!document.contains(key)) JsonData::Fail(path + "." + key, "is required.");
        }
        JsonData::RequireFormatVersion(document, 1, path);
        CutsceneDefinition definition;
        definition.Id = id;
        JsonData::Read(document, "skippable", definition.IsSkippable, path);
        JsonData::Read(document, "durationSeconds", definition.DurationSeconds, path);
        JsonData::Read(document, "music", definition.Music, path);
        JsonData::ReadEnum(document, "whenFinished", definition.IsResultKept, {{"restore", false}, {"keep", true}}, path);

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
                if (isEnemy) keys.push_back("enemyId");
                JsonData::CheckKeys(value, keys, false, context);
                for (const char* key : {"start", "blendSeconds", "position", "target"})
                {
                    if (!value.contains(key)) JsonData::Fail(context + "." + key, "is required.");
                }
                if (isEnemy)
                {
                    JsonData::Read(value, "enemyId", shot.EnemyId, context);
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
                JsonData::Read(value, "doorId", event.Name, context);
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
                JsonData::CheckKeys(value, {"start", "type", "enemyId", "position", "yawDegrees"}, false, context);
                for (const char* key : {"position", "yawDegrees"})
                {
                    if (!value.contains(key)) JsonData::Fail(context + "." + key, "is required.");
                }
                event.Type = CutsceneEvent::Kind::PlaceCharacter;
                if (value.contains("enemyId")) JsonData::Read(value, "enemyId", event.Targets.emplace_back(), context);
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
                JsonData::CheckKeys(value, {"start", "type", "effect", "position"}, true, context);
                event.Type = CutsceneEvent::Kind::PlayEffect;
                JsonData::Read(value, "effect", event.Name, context);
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
bool CutsceneLoader::Save(const CutsceneDefinition& definition, std::string& error)
{
    const std::string path = MakePath(definition.Id);
    try
    {
        CutsceneDefinition sorted = definition;
        Validate(sorted, path);
        nlohmann::ordered_json document = {{"formatVersion", 1}, {"skippable", sorted.IsSkippable},
            {"durationSeconds", JsonData::Number(sorted.DurationSeconds)}};
        if (!sorted.Music.empty()) document["music"] = sorted.Music;
        document["whenFinished"] = sorted.IsResultKept ? "keep" : "restore";
        nlohmann::ordered_json shots = nlohmann::ordered_json::array();
        for (const CutsceneShot& shot : sorted.Shots)
        {
            constexpr const char* types[] = {"view", "player", "gameplay", "enemy", "followPlayer"};
            nlohmann::ordered_json value = {{"start", JsonData::Number(shot.Start)}, {"blendSeconds", JsonData::Number(shot.BlendSeconds)},
                {"type", types[static_cast<int>(shot.Type)]}};
            if (shot.Type != CutsceneShot::Kind::Gameplay)
            {
                if (shot.Type == CutsceneShot::Kind::Enemy) value["enemyId"] = shot.EnemyId;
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
            switch (event.Type)
            {
            case CutsceneEvent::Kind::OpenDoor:
            case CutsceneEvent::Kind::CloseDoor:
                value["type"] = (event.Type == CutsceneEvent::Kind::OpenDoor) ? "openDoor" : "closeDoor";
                value["doorId"] = event.Name;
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
                value["enemyIds"] = event.Targets;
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
                value["enemyIds"] = event.Targets;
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
                if (!event.Targets.empty()) value["enemyId"] = event.Targets.front();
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
                value["enemyIds"] = event.Targets;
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

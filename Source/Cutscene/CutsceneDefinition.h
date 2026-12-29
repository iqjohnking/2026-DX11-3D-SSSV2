#pragma once

#include <SimpleMath.h>
#include <algorithm>
#include <optional>
#include <string>
#include <vector>

/// 時刻 Start から BlendSeconds かけて移る構図。0 秒は切り替え。
struct CutsceneShot
{
    /// FollowPlayer は毎フレームの主役の位置から、世界軸に沿った差分で追従する。
    enum class Kind { View, Player, Gameplay, Enemy, FollowPlayer };
    float Start = 0.0f;
    float BlendSeconds = 0.0f;
    /// View は世界座標、Player は開始時のプレイヤー、Enemy は開始時の EnemyId の敵から見た座標。
    /// Gameplay は演出前の視点へ戻すので使わない。
    Kind Type = Kind::View;
    /// Enemy の基準にする敵の id。
    std::string EnemyId;
    DirectX::SimpleMath::Vector3 Position{};
    DirectX::SimpleMath::Vector3 Target{};
    /// 縦の視野角（度）。無ければ演出前の視野角のまま。
    std::optional<float> FovDegrees;
    /// 視線を軸にした傾き（度）。正でカメラが左へ傾く。
    float RollDegrees = 0.0f;
    /// Gameplay だけが使う。true なら前の構図の向きを引き継がず、主役の周りを回って背後へ戻す。
    bool IsBehindPlayer = false;

    std::string MarkerId;

    bool operator==(const CutsceneShot&) const = default;
};

/// 時刻 Start から Seconds かけて画面の覆いを Alpha（0〜1）にする。
struct CutsceneFade
{
    float Start = 0.0f;
    float Seconds = 0.0f;
    float Alpha = 0.0f;

    bool operator==(const CutsceneFade&) const = default;
};

/// 時刻 Start に一度だけ起こす出来事。
struct CutsceneEvent
{
    enum class Kind
    {
        OpenDoor, CloseDoor, PlayerVictory, PlaySound, BgmDucking, SummonEnemies, ShowBanner, CameraShake, EnemyAnimation, ChangeBgm, RadialBlur,
        /// 世界の進む速さを変える。演出の時刻表と構図は実時間のまま。演出が終わると 1 に戻る。
        WorldSpeed,
        /// 主役か敵を、決めた場所と向きに立たせる。
        PlaceCharacter,
        /// 主役が操作なしで技を出す。
        PlayerAction,
        /// 一度きりの粒子を出す。
        PlayEffect,
        /// 敵が爆発して消える。
        ExplodeEnemies,
        /// 勝利の文字をこの時刻から出す。書かなければ演出が終わってから出る。
        ShowVictory
    };
    float Start = 0.0f;
    Kind Type = Kind::OpenDoor;
    /// OpenDoor と CloseDoor は扉の id、PlayerVictory と EnemyAnimation はアニメーション名、PlaySound は音の名前、
    /// ShowBanner は game_ui.json の字卡名、ChangeBgm は演出後も流し続ける BGM の名前、
    /// PlayerAction は技の名前、PlayEffect は particles.json のエフェクト名。
    std::string Name;
    /// PlayerVictory の切り替え秒数、BgmDucking の倍率（0〜1）、CameraShake の振れ幅（度）、RadialBlur の最大の強さ、
    /// WorldSpeed の倍率。
    float Value = 0.0f;
    /// PlayerVictory の再生速度。
    float Speed = 1.0f;
    /// CameraShake と RadialBlur の秒数、PlayerAction のボタンを押し続ける秒数、CameraShake の往復回数。
    float Seconds = 0.0f;
    float Cycles = 0.0f;
    /// SummonEnemies で現れる敵、EnemyAnimation で動く敵、ExplodeEnemies で消える敵の id。
    /// PlaceCharacter では置く敵を一体だけ書き、空なら主役。
    std::vector<std::string> Targets;
    /// PlaceCharacter の足元と PlayEffect の発射位置のワールド座標。
    DirectX::SimpleMath::Vector3 Position{};
    /// PlaceCharacter の向き（度）。0 で -Z を向く。
    float YawDegrees = 0.0f;

    std::string MarkerId;

    const char* GetTypeName() const
    {
        static constexpr const char* kEventNames[] = {"Open door", "Close door", "Player victory pose", "Play sound", "BGM volume", "Summon enemies", "Show banner",
            "Camera shake", "Enemy animation", "Change BGM", "Radial blur", "World speed", "Place character", "Player action", "Effect",
            "Explode enemies", "Victory text"};
        return kEventNames[static_cast<int>(Type)];
    }

    bool operator==(const CutsceneEvent&) const = default;
};

/// ステージの cutscene_<Id>.json の一本の演出。各列は Start の順に並ぶ。
struct CutsceneDefinition
{
    struct Pose
    {
        std::string MarkerId;
        DirectX::SimpleMath::Vector3 Position{};
        float YawDegrees = 0.0f;
        bool operator==(const Pose&) const = default;
    };
    struct FinalPose
    {
        std::string EnemyId;
        Pose Transform;
        bool operator==(const FinalPose&) const = default;
    };
    std::vector<FinalPose> FinalPoses;
    // 着地と終了の位置が違う場合だけ、着地用の予備位置を持つ。
    struct Landing
    {
        float Start = 0.0f;
        float Resume = 0.0f;
        float TimeoutSeconds = 0.0f;
        std::string EnemyId;
        std::optional<Pose> Fallback;
        bool operator==(const Landing&) const = default;
    };
    std::optional<Landing> WaitForLanding;
    std::string Id;
    bool IsSkippable = true;
    float DurationSeconds = 1.0f;
    /// 空でなければ再生する BGM。演出の時計はこの曲の再生位置になる。空なら実時間。
    std::string Music;
    std::vector<CutsceneShot> Shots;
    std::vector<CutsceneFade> Fades;
    std::vector<CutsceneEvent> Events;

#if defined(_DEBUG)
    /// particles.json のエフェクト名を書いている場所をすべて渡す。書き換えてもよい。
    template <typename Visit>
    void VisitEffectNames(const Visit& visit)
    {
        for (CutsceneEvent& event : Events)
        {
            if (event.Type == CutsceneEvent::Kind::PlayEffect)
            {
                visit(event.Name);
            }
        }
    }
#endif

    bool operator==(const CutsceneDefinition&) const = default;
};

/// 各列を Start の順にそろえる。同じ時刻は書いた順を保つ。再生はこの順を前提にする。
inline void SortByStart(CutsceneDefinition& definition)
{
    const auto byStart = [](const auto& left, const auto& right) { return left.Start < right.Start; };
    std::stable_sort(definition.Shots.begin(), definition.Shots.end(), byStart);
    std::stable_sort(definition.Fades.begin(), definition.Fades.end(), byStart);
    std::stable_sort(definition.Events.begin(), definition.Events.end(), byStart);
}

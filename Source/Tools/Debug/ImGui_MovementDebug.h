#pragma once

#include <optional>

#include <SimpleMath.h>

class CharacterMovementComponent;

/// 移動解算の途中経過を記録し、数値の窓と movement_debug.log で見せる。引っかかる・すり抜けるなど、移動の不具合を調べるときに使う。
/// 窓を開いている間だけ、SetTarget で選んだ一体を記録する。
namespace ImGui_MovementDebug
{
    // 壁の接触を、どちらの判定で見つけたか。
    enum class WallSource { None, Capsule, SteepRay };

    /// 一回の更新の記録。更新のたびに空から書き直す。
    struct Frame
    {
        bool WasGrounded = false;
        bool WasOnSteepSlope = false;
        bool IsGrounded = false;
        bool IsOnSteepSlope = false;
        bool IsRising = false;
        bool HasJumped = false;
        bool HasDoubleJumped = false;
        DirectX::SimpleMath::Vector3 StartPosition{};
        DirectX::SimpleMath::Vector3 Position{};
        DirectX::SimpleMath::Vector3 RequestedVelocity{};
        DirectX::SimpleMath::Vector3 MovedVelocity{};
        float VelocityY = 0.0f;
        int HorizontalCapsuleWalls = 0;
        int HorizontalSteepWalls = 0;
        DirectX::SimpleMath::Vector3 HorizontalWallNormal{};
        float HorizontalWallDepth = 0.0f;
        int VerticalWallPushes = 0;
        WallSource VerticalWallSource = WallSource::None;
        DirectX::SimpleMath::Vector3 VerticalWallNormal{};
        float VerticalWallDepth = 0.0f;
        int StepUps = 0;
        int CeilingReverts = 0;
        DirectX::SimpleMath::Vector3 CeilingNormal{};
        int LedgeReverts = 0;
        bool HasCenterSurface = false;
        float CenterNormalY = 0.0f;
        float CenterHeight = 0.0f;
        std::optional<float> WalkableHeight;
        std::optional<float> SteepHeight;
    };

    /// 一瞬で終わる出来事。次に起きるまで残す。
    struct Events
    {
        int CeilingHits = 0;
        DirectX::SimpleMath::Vector3 CeilingNormal{};
        float CeilingVelocityY = 0.0f;
        float CeilingFootY = 0.0f;
        int SteepEntries = 0;
        float SteepEntryVelocityY = 0.0f;
        float SteepEntryFootY = 0.0f;
        float SteepEntryNormalY = 0.0f;
        float RiseStartY = 0.0f;
        float ApexY = 0.0f;
    };

    struct Recording
    {
        Frame Current;
        Events Latest;
        // 最後に調べた壁の接触の種類。
        WallSource LastWallSource = WallSource::None;
    };

    // ----- 移動側から呼ぶ -----

    void SetTarget(const CharacterMovementComponent& movement);
    /// 更新の始めに呼ぶ。記録の対象でなければ、この更新の間 GetRecording は nullptr を返す。
    void BeginFrame(const CharacterMovementComponent& movement, float deltaTime);
    /// 記録中だけ、書き込み先を返す。
    Recording* GetRecording();
    /// 記録を終え、窓に出す値を入れ替えてログへ書く。
    void EndFrame();

    // ----- 窓 -----

    /// isOpen は Windows メニューの開閉状態。操作しながら見られるよう、F3 を閉じても出し続ける。
    void Draw(bool& isOpen);
}

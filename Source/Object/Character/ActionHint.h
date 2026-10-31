#pragma once


enum class InputAction;

// 表示する操作だけを識別する。待機・収刀などの内部状態は含めない。
enum class ActionHintId
{
    AttackA, AttackB, AttackC, HeavyAttack, AirHeavyAttack, AirAttack,
    Jump, DoubleJump, Dodge, ContinueRun, Count
};

struct ActionHint
{
    ActionHintId Id{};
    InputAction Input{};
    bool IsHeld = false;
};

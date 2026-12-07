#pragma once

class Transform;

/// 座標・回転・拡大率の入力欄を描き、変更されたかを返す。
namespace ImGui_Transform
{
    bool Draw(Transform& transform, bool isYawOnly = false, bool isUniformXZ = false);
}

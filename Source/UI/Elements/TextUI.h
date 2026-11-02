#pragma once

#include "Object/ObjectBase.h"

// 画面上の文字を表す具体的な UI オブジェクト。場面の ObjectManager に登録する。
// 文字列と書式の保持はここへ追加し、フォントと描画資源は既存の TextRenderer に任せる。
// 位置には ObjectBase の Transform を使い、SpriteUI と同じピクセル座標とする。
class TextUI final : public ObjectBase
{
public:
    RenderLayer GetRenderLayer() const override { return RenderLayer::UI; }
    // 未実装。文字列と書式を TextRenderer に提出する処理をここへ追加する。
    void Draw() override;
};

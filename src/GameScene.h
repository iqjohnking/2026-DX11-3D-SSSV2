#pragma once

#include "SceneBase.h"

// ゲーム本編の場面。物件と衝突データはこの場面が所有する。
class GameScene final : public SceneBase
{
public:
    SceneName GetName() const override { return SceneName::GAME; }
};

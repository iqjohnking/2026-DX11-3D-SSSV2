#pragma once

#include "SceneBase.h"

// タイトル画面。場面固有の内容は今後ここへ追加する。
class TitleScene final : public SceneBase
{
public:
    SceneName GetName() const override { return SceneName::TITLE; }
};

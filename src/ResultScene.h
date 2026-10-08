#pragma once

#include "SceneBase.h"

// 結果画面。場面固有の内容は今後ここへ追加する。
class ResultScene final : public SceneBase
{
public:
    SceneName GetName() const override { return SceneName::RESULT; }
};

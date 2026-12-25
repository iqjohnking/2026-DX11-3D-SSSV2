#include "Scene/SceneBase.h"

// ===== 準備 =====

// 光源と Toon は関卡配置の profile から設定する。基底は追加の読み込みを行わない。
bool SceneBase::Initialize(Game& game, std::string& error)
{
    (void)game;
    error.clear();
    return true;
}

bool SceneBase::PreloadResources(const std::atomic_bool& cancelled, std::string& error)
{
    error.clear();
    return !cancelled.load();
}

// ===== 毎フレーム =====

void SceneBase::Update(Game& game, float gameDeltaTime, float realDeltaTime)
{
    (void)game;
    (void)gameDeltaTime;
    (void)realDeltaTime;
}

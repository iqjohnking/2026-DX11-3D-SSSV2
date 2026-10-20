#include "SceneBase.h"

// 光源と Toon は関卡配置の profile から設定する。基底は追加の読み込みを行わない。
bool SceneBase::Initialize(Game& game, std::string& error)
{
    (void)game;
    error.clear();
    return true;
}

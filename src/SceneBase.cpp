#include "SceneBase.h"

#include <Windows.h>
#include "RenderingSettings.h"

bool SceneBase::Initialize(Game& game, std::string& error)
{
    (void)game;
    error.clear();
    std::string message;
    // 設定が壊れていても既定値と元ファイルを保持する。
    if (!RenderingSettings::LoadSceneSettings(*this, message))
        OutputDebugStringA((message + "\n").c_str());
    return true;
}

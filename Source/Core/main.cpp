/// @file
/// @brief Windows の入口。ウィンドウとゲームの起動は Application へ渡す。

#include "Core/Application.h"

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int showCommand)
{
    Application app;
    return app.Run(instance, showCommand);
}
